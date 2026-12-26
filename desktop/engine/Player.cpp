#include "Player.h"

#include <algorithm>

namespace daw {

namespace {
  constexpr double AHEAD = 3, FIRST = 1;  // seconds: how far ahead the disk is read, and how much has to be there to begin
  constexpr double PATIENCE = 1.5, LINGER = 4; // seconds: how long to wait for that, and for echoes after the end
  constexpr double SHORTEST = .1;         // seconds: a loop is no shorter
  constexpr uint32_t KEEP = 2000;         // milliseconds that a piece stays after it was wanted
}

Player::Player() : juce::Thread ("DAW disk") {}
Player::~Player() {
  signalThreadShouldExit(); notify(); stopThread (5000);
  crew.reset();
  delete incoming.exchange (nullptr); delete outgoing.exchange (nullptr); delete song;
}

void Player::prepare (double r, int most, const juce::AudioWorkgroup& group) {
  if (isThreadRunning()) { signalThreadShouldExit(); notify(); stopThread (5000); }
  rate = r; maxBlock = most; fadeLength = juce::jmax (32, (int) (r * .005));
  { const juce::ScopedLock sl (lock); newest = nullptr; unused.clear(); }
  delete incoming.exchange (nullptr); delete outgoing.exchange (nullptr); delete song;
  song = nullptr; sounding = false; now = 0; bin.clear(); used.clear();
  wish.play = false; wish.seek = -1; place = 0; songEnd = 0;
  if (! crew) crew = std::make_unique<Crew> (Crew::fitting(), true);
  if (group) crew->join (group);
  startThread (Priority::high);
}

void Player::open (std::shared_ptr<const Project> p, const SoundMap& sounds) {
  auto s = std::make_unique<Song>();
  s->graph = std::make_unique<Graph> (*p, sounds, rate, maxBlock);
  s->end = p->end();
  if (p->loop.end - p->loop.start >= SHORTEST) { s->loopStart = frameOf (p->loop.start, rate); s->loopEnd = frameOf (p->loop.end, rate); }
  songEnd = s->end;
  const juce::ScopedLock sl (lock);
  newest = s.get();
  if (auto* had = incoming.exchange (s.release())) unused.emplace_back (had); // nobody has seen it yet
  notify();
}

void Player::seek (double seconds) {
  const auto to = std::max<int64_t> (0, frameOf (std::max (0.0, seconds), rate));
  wish.seek = to; asked = to;
  if (! wish.play) place = to;
  notify();
}
double Player::position() const { return std::max (0.0, (double) place / rate); }
int Player::gaps() const { return missed; }

// ---------- the sound card's thread
void Player::begin (int64_t frame) noexcept {
  const int64_t last = (int64_t) (song->end * rate);
  if (frame >= last) frame = 0; // it had played to the end
  if (wish.loop && song->loopEnd && (frame < song->loopStart || frame >= song->loopEnd - 1)) frame = song->loopStart;
  now = begun = frame; ++round; again = false;
  place = frame; asked = frame;
  song->graph->clear();
  sounding = true; fade = fadeLength; waited = 0;
  ++request;
}

void Player::process (float* left, float* right, int n) noexcept {
  const auto start = juce::Time::getHighResolutionTicks();
  const juce::ScopedNoDenormals fast;
  for (int at = 0; at < n; ) {
    const bool fresh = incoming.load() && ! outgoing.load(); // until the song before the last one is cleared away, this one goes on
    const bool change = sounding && (! wish.play || wish.seek >= 0 || fresh);
    if (! sounding) {
      // nothing is heard, so everything may change
      if (fresh) { auto* next = incoming.exchange (nullptr); outgoing = song; song = next; }
      if (const auto to = wish.seek.exchange (-1); to >= 0) { now = to; place = to; }
      if (! wish.play || ! song) { juce::FloatVectorOperations::clear (left + at, n - at); juce::FloatVectorOperations::clear (right + at, n - at); break; }
      begin (now);
    }
    const int run = std::min ({ n - at, maxBlock, change ? fade : n });
    if (answered != request && ! song->graph->streams().empty() && waited < (int) (PATIENCE * rate)) { // the disk is still busy with what comes first
      juce::FloatVectorOperations::clear (left + at, run); juce::FloatVectorOperations::clear (right + at, run);
      waited += run;
      if (change) sounding = false;
      at += run;
      continue;
    }
    renderSong (left + at, right + at, run);
    if (change) {
      for (int i = 0; i < run; i++) { const float g = (float) (fade - i) / (float) fadeLength; left[at + i] *= g; right[at + i] *= g; }
      if ((fade -= run) <= 0) { sounding = false; now = place; }
    } else if (now > (int64_t) ((song->end + LINGER) * rate) && ! (wish.loop && song->loopEnd)) { wish.play = false; sounding = false; now = (int64_t) (song->end * rate); place = now; }
    at += run;
  }
  const float aim = wish.volume;
  for (int i = 0; i < n; i++) { volume += (aim - volume) * .002f; left[i] *= volume; right[i] *= volume; }
  ++blocks;
  const double took = (double) (juce::Time::getHighResolutionTicks() - start) / (double) juce::Time::getHighResolutionTicksPerSecond();
  busy = busy + (took * rate / n - busy) * .05;
}

void Player::renderSong (float* left, float* right, int n) noexcept {
  Stretch parts[8];
  int count = 0;
  const bool loop = wish.loop && song->loopEnd;
  for (int at = 0; at < n && count < 8; count++) {
    if (loop && now >= song->loopEnd) { now = begun = song->loopStart; ++round; again = true; }
    auto& s = parts[count];
    s.at = at; s.from = now; s.begun = begun; s.start = (double) begun / rate; s.round = round;
    s.n = n - at;
    if (loop) { s.until = song->loopEnd; s.next = song->loopStart; s.stop = (double) s.until / rate; s.n = (int) std::min<int64_t> (s.n, s.until - now); }
    at += s.n; now += s.n;
  }
  auto& g = *song->graph;
  const int before = g.gaps();
  g.process (parts, count, n, crew.get());
  if (const int more = g.gaps() - before) missed += more;
  if (g.mix().silent) { juce::FloatVectorOperations::clear (left, n); juce::FloatVectorOperations::clear (right, n); }
  else { juce::FloatVectorOperations::copy (left, g.mix().l.data(), n); juce::FloatVectorOperations::copy (right, g.mix().r.data(), n); }
  int64_t heard = now - g.latency();
  if (again && heard < begun) heard += song->loopEnd - song->loopStart; // what is heard is still from the last time round
  place = std::max<int64_t> (heard, 0);
}

// ---------- the disk's thread
void Player::run() { while (! threadShouldExit()) { stream(); juce::Thread::wait (20); } }

void Player::stream() {
  /* First what was played before, and only then the newest one: a song that comes back after this look is one we may be reading from,
     and stays until the next round. */
  const std::unique_ptr<Song> played (outgoing.exchange (nullptr));
  std::vector<std::unique_ptr<Song>> gone;
  Song* s = nullptr;
  { const juce::ScopedLock sl (lock); gone.swap (unused); s = newest; }
  if (! s) return;

  const auto clock = juce::Time::getMillisecondCounter();
  const int asking = request;
  const bool urgent = asking != answered;
  const double t = (double) (urgent ? asked : place) / rate, a = (double) s->loopStart / rate, b = (double) s->loopEnd / rate;
  const bool loop = wish.loop && s->loopEnd && t < b;
  const auto changed = [&] { return threadShouldExit() || request != asking; };
  const auto read = [&] (double from, double to) {
    s->graph->pieces (from, to, [&] (Sound& x, int i) { if (! changed()) x.need (i); used[{ &x, i }] = clock; });
  };
  read (t - .2, t + FIRST);
  if (! changed()) answered = asking;
  read (t + FIRST, t + AHEAD);
  if (loop && t + AHEAD > b) read (a, a + t + AHEAD - b);

  /* What was not wanted for a while goes, but not before the sound card's thread has surely let go of it. */
  const uint64_t block = blocks;
  for (const auto& x : s->graph->streams()) for (int i = 0; i < x->count(); i++) if (x->at (i)) {
    const auto last = used.find ({ x.get(), i });
    if (last == used.end() || clock - last->second > KEEP) bin.push_back ({ x->drop (i), block, clock });
  }
  std::erase_if (bin, [&] (auto& o) { return blocks >= o.block + 2 || clock - o.clock > 3000; });
  std::erase_if (used, [&] (auto& u) { return clock - u.second > 2 * KEEP; });
}

} // namespace daw
