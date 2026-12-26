#include "Player.h"

#include <algorithm>

namespace daw {

namespace {
  constexpr double AHEAD = 3, FIRST = 1;  // seconds: how far ahead the disk is read, and how much has to be there to begin
  constexpr double PLANNED = 1;           // seconds that the plan is ahead of the sound, for when the planner is busy
  constexpr uint32_t PATIENCE = 1500;     // milliseconds: how long to wait for the disk,
  constexpr double LINGER = 4;            // and seconds for echoes after the end
  constexpr int64_t NEVER = std::numeric_limits<int64_t>::max(); // it needs nothing from the disk
  constexpr uint32_t KEEP = 2000;         // milliseconds that a piece stays after it was wanted
}

Player::Player() = default;
Player::~Player() { planner.end(); reader.end(); crew.reset(); }

void Player::prepare (double r, int most, const juce::AudioWorkgroup& group) {
  planner.end(); reader.end();
  rate = r; maxBlock = most; fadeLength = juce::jmax (32, (int) (r * .005));
  project = nullptr; sounds.clear(); acts.clear(); pending = nullptr; bin.clear(); used.clear();
  incoming = nullptr; current = nullptr; act = nullptr;
  sounding = false; over = 0;
  wish.play = false; target = 0; place = 0; songEnd = 0;
  if (! crew) crew = std::make_unique<Crew> (Crew::fitting(), true);
  if (group) crew->join (group);
  planner.startThread (juce::Thread::Priority::high); reader.startThread (juce::Thread::Priority::high);
}

void Player::open (std::shared_ptr<const Project> p, const SoundMap& s) {
  songEnd = p->end();
  { const juce::ScopedLock sl (lock); project = std::move (p); sounds = s; ++turn; }
  planner.notify();
}

void Player::seek (double seconds) {
  const auto to = std::max<int64_t> (0, (int64_t) whole (std::max (0.0, seconds) * rate));
  target = to;
  if (! wish.play) place = to;
  ++jump; ++turn;
  planner.notify();
}

void Player::setLoop (bool on) {
  if (wish.loop.exchange (on) == on) return;
  ++turn;
  planner.notify();
}

double Player::planned() const {
  const auto* a = current.load();
  return wish.play && a && a->jump == jump ? (double) (std::min (a->show.ready(), a->fetched.load()) - a->played) / rate : FOREVER;
}
bool Player::ready() const {
  const juce::ScopedLock sl (lock);
  return built == turn && ! pending;
}

// ---------- the sound card's thread
void Player::process (float* left, float* right, int n) noexcept {
  const auto start = juce::Time::getHighResolutionTicks();
  const juce::ScopedNoDenormals fast;
  for (int at = 0; at < n; ) {
    auto* next = incoming.load (std::memory_order_acquire); // it stays until we have gone on, whatever becomes of it
    if (next && (next->turn != turn || next == act)) next = nullptr;
    if (! sounding) {
      if (! wish.play || ! next) { juce::FloatVectorOperations::clear (left + at, n - at); juce::FloatVectorOperations::clear (right + at, n - at); break; }
      Act* had = next;
      if (! incoming.compare_exchange_strong (had, nullptr)) continue; // there is a newer one
      act = next; current = next; next = nullptr;
      sounding = true; fade = fadeLength; over = 0;
      place = (int64_t) (act->from * rate);
    }
    int run = std::min (n - at, maxBlock);
    bool change = ! wish.play || act->jump != jump;
    if (! change && next) { // the next one goes on where this one is then
      const auto left_ = next->follows == act ? next->joins - act->played : 0;
      change = fade < fadeLength || left_ <= fadeLength;
      if (! change) run = (int) std::min<int64_t> (run, left_ - fadeLength);
    }
    if (change) run = std::min (run, fade);
    renderSong (left + at, right + at, run);
    if (change) {
      for (int i = 0; i < run; i++) { const float g = (float) (fade - i) / (float) fadeLength; left[at + i] *= g; right[at + i] *= g; }
      if ((fade -= run) <= 0) {
        sounding = false;
        if (act->jump != jump) place = target.load();
        else if (! wish.play) { target = place.load(); ++jump; ++turn; } // so that Play goes on from here
      }
    } else if ((double) place > (act->end + LINGER) * rate && ! act->loop) {
      wish.play = false; sounding = false;
      place = (int64_t) (act->end * rate); target = place.load(); ++jump; ++turn;
    }
    at += run;
  }
  const float aim = wish.volume;
  for (int i = 0; i < n; i++) { volume += (aim - volume) * .002f; left[i] *= volume; right[i] *= volume; }
  ++blocks;
  const double time = (double) (juce::Time::getHighResolutionTicks() - start) / (double) juce::Time::getHighResolutionTicksPerSecond();
  busy = busy + (time * rate / n - busy) * .05;
}

/* The graph works in whole quanta. What is left of the last ones comes first. */
void Player::renderSong (float* left, float* right, int n) noexcept {
  auto& show = act->show;
  const auto& mix = show.graph.mix();
  for (int at = 0; at < n; ) {
    if (! over) {
      const auto ready = show.ready() - show.made();
      if (ready < audio::QUANTUM) { // the planner is late. The song waits for it
        juce::FloatVectorOperations::clear (left + at, n - at); juce::FloatVectorOperations::clear (right + at, n - at);
        ++missed;
        return;
      }
      held = over = (int) std::min<int64_t> ({ (n - at + audio::QUANTUM - 1) / audio::QUANTUM * audio::QUANTUM, show.graph.maxBlock, ready });
      const int before = show.graph.gaps();
      show.process (held, crew.get());
      if (show.made() == held) over -= show.early();
      if (const int more = show.graph.gaps() - before) missed += more;
    }
    const int run = std::min (n - at, over), from = held - over;
    if (mix.silent) { juce::FloatVectorOperations::clear (left + at, run); juce::FloatVectorOperations::clear (right + at, run); }
    else { juce::FloatVectorOperations::copy (left + at, mix.l.data() + from, run); juce::FloatVectorOperations::copy (right + at, mix.r.data() + from, run); }
    over -= run; at += run;
  }
  const auto played = show.made() - over;
  act->played = played;
  if (act->jump == jump) place = std::max ((int64_t) (act->from * rate), played - show.graph.latency() < show.early() ? 0 : show.song (played - show.graph.latency()));
}

bool Player::past (const std::pair<uint64_t, uint32_t>& since) const { return blocks >= since.first + 2 || juce::Time::getMillisecondCounter() - since.second > 3000; }

// ---------- the planner's thread
void Player::plan() {
  const auto now = juce::Time::getMillisecondCounter();
  std::vector<std::shared_ptr<Act>> gone, here; // `gone` is let go of at the very end, as nobody should wait for that
  {
    const juce::ScopedLock sl (lock);
    std::erase_if (acts, [&] (auto& a) {
      if (a.get() == incoming || a.get() == current || a == pending) { a->left.reset(); return false; }
      if (! a->left) a->left = { blocks, now };
      if (! past (*a->left)) return false;
      gone.push_back (std::move (a));
      return true;
    });
    here = acts;
  }
  if (built != turn) if (auto x = build()) { here.push_back (std::move (x)); reader.notify(); } // the disk begins at once,
  for (const auto& a : here) if (! a->left) while (a->show.ready() - a->show.made() < (int64_t) (PLANNED * rate) && ! planner.threadShouldExit()) a->show.plan();
  if (pending && (pending->fetched > 0 || juce::Time::getMillisecondCounter() - pending->made > PATIENCE)) { // not `now`: it may have been made after that
    incoming.store (pending.get(), std::memory_order_release);
    const juce::ScopedLock sl (lock);
    pending = nullptr;
  }
}

std::shared_ptr<Player::Act> Player::build() {
  std::shared_ptr<const Project> p;
  SoundMap s;
  int64_t now;
  { const juce::ScopedLock sl (lock); p = project; s = sounds; now = turn; }
  if (! p) return {};
  const auto start = juce::Time::getMillisecondCounterHiRes();
  const auto jumps = jump.load();
  const auto last = (int64_t) (p->end() * rate), a = (int64_t) whole (p->loop.start * rate), b = (int64_t) whole (p->loop.end * rate);
  const bool loop = wish.loop && p->loop.end - p->loop.start >= Show::SHORTEST;
  auto from = target.load();
  auto* before = current.load();
  int64_t joins = 0;
  if (before && wish.play && before->jump == jumps) {
    joins = before->played + (int64_t) (std::min (took * 1.5 + .05, PLANNED / 2) * rate);
    from = before->show.song (joins);
  } else {
    before = nullptr;
    if (from >= last) from = 0; // it had played to the end
    if (loop && (from < a || from >= b - 1)) from = a;
  }
  std::shared_ptr<Act> x;
  try { x = std::make_shared<Act> (*p, s, rate, maxBlock, (double) from / rate, ShowOptions { FOREVER, FOREVER, loop }); }
  catch (const std::exception&) { built = now; return {}; } // a project that cannot be played. What was there before goes on
  x->turn = now; x->jump = jumps; x->follows = before; x->joins = joins; x->made = juce::Time::getMillisecondCounter();
  if (x->show.graph.streams().empty()) x->fetched = NEVER;
  took = (juce::Time::getMillisecondCounterHiRes() - start) / 1000;
  const juce::ScopedLock sl (lock);
  built = now;
  acts.push_back (x);
  pending = x;
  return x;
}

// ---------- the reader's thread
void Player::read() {
  std::vector<std::shared_ptr<Act>> here;
  { const juce::ScopedLock sl (lock); for (const auto& a : acts) if (! a->left) here.push_back (a); }
  std::ranges::reverse (here); // the newest first
  const auto clock = juce::Time::getMillisecondCounter();
  const auto now = turn.load();
  const auto changed = [&] { return reader.threadShouldExit() || turn != now; };
  const auto fetch = [&] (Act& x, double after, double until, bool must) { // seconds from where it is now, also where the loop begins again
    auto& graph = x.show.graph;
    const auto get = [&] (double from, double to) { graph.pieces (from, to, [&] (Sound& s, int i) { if (must || ! changed()) s.need (i); used[{ &s, i }] = clock; }); };
    const auto played = x.played.load();
    const double t = played > 0 ? (double) x.show.song (played) / rate : x.from, to = t + until;
    const auto [a, b] = x.show.loop();
    get (t + after, std::min (to, b));
    if (to > b) get (a, a + to - b);
    if (must || ! changed()) x.fetched = played + (int64_t) (until * rate);
  };
  /* What is due soon comes first, and is read even if there is a newer song meanwhile: somebody who turns a knob makes one after the other. */
  std::erase_if (here, [] (const auto& x) { return x->show.graph.streams().empty(); });
  for (const auto& x : here) fetch (*x, -.2, FIRST, true);
  { const juce::ScopedLock sl (lock); if (pending) planner.notify(); } // and nobody finds out later than need be that it can be played
  for (const auto& x : here) fetch (*x, FIRST, AHEAD, false);

  /* What was not wanted for a while goes, but not before the sound card's thread has surely let go of it. */
  std::set<Sound*> all;
  for (const auto& x : here) for (const auto& s : x->show.graph.streams()) all.insert (s.get());
  for (auto* s : all) for (int i = 0; i < s->count(); i++) if (s->at (i)) {
    const auto last = used.find ({ s, i });
    if (last == used.end() || clock - last->second > KEEP) bin.push_back ({ s->drop (i), { blocks, clock } });
  }
  std::erase_if (bin, [&] (auto& o) { return past (o.since); });
  std::erase_if (used, [&] (auto& u) { return clock - u.second > 2 * KEEP; });
}

} // namespace daw
