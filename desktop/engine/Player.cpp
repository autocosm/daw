#include "Player.h"

#include <algorithm>
#include <utility>
#include <numbers>

namespace daw {

namespace {
  constexpr double AHEAD = 3, FIRST = 1;  // seconds: how far ahead the disk is read, and how much has to be there to begin
  constexpr double PLANNED = 1;           // seconds that the plan is ahead of the sound, for when the planner is busy
  constexpr uint32_t PATIENCE = 1500;     // milliseconds: how long to wait for the disk,
  constexpr double LINGER = 4;            // and seconds for echoes after the end
  constexpr int64_t NEVER = std::numeric_limits<int64_t>::max(); // it needs nothing from the disk
  constexpr uint32_t KEEP = 2000;         // milliseconds that a piece stays after it was wanted
  constexpr double SOON = .3;             // seconds: an edit is heard after about this time. Until then the new act plays along unheard,
  constexpr double LEAST = .5, MOST = 4;  // for so many seconds of the song,
  constexpr uint32_t PLAYED = 60000;      // milliseconds: whoever has not played by hand for so long needs no show for it
  constexpr double RINGS = 3;             // seconds that it runs on in silence, for echoes
  constexpr double WORTH = 1.6;           // if it does so this much faster than time, or it would take too long
}

Player::Act::Act (const Project& p, const SoundMap& s, double r, int most, double at, const ShowOptions& o) : show (p, s, r, most, at, o), end (p.end()), from (at), options (o) {
  const double quarter = 60 / p.bpm;
  double t = 0;
  for (size_t i = 0; i < p.meter.size(); i++) {
    const auto& m = p.meter[i];
    const double one = quarter * 4 / m.unit;
    beats.push_back ({ t, one, m.beats });
    if (i + 1 < p.meter.size()) t += (p.meter[i + 1].bar - m.bar) * m.beats * one;
  }
}

Player::Player() { hands.glass = &glass; hands.where = [this]() -> std::optional<double> { return playing() ? std::optional (position()) : std::nullopt; }; }
Player::~Player() { hands.end(); planner.end(); reader.end(); crew.reset(); }

void Player::prepare (double r, int most, const juce::AudioWorkgroup& group, int usual) {
  hands.end(); planner.end(); reader.end();
  rate = r; maxBlock = most; fadeLength = juce::jmax (32, (int) (r * .005));
  project = nullptr; maker = nullptr; wrong.clear(); stuck.clear(); levels.reset(); sounds.clear(); pending = nullptr; acts.clear(); bin.clear(); used.clear();
  incoming = nullptr; current = nullptr; leaving = nullptr; act = nullptr;
  sounding = false; blend = 0; count.at = -1; click = -1; inCount = false;
  spareL.assign ((size_t) most, 0); spareR.assign ((size_t) most, 0);
  wish.play = false; wish.endless = false; target = 0; place = 0; ended = -1; songEnd = 0;
  stood = {}; rested = -1; restNext = nullptr; resting = nullptr; restBefore = nullptr;
  out = 0; lent = 1; calm = 0; turnover = 0; quiet = 0; blockSong = NAN;
  hands.prepare (r, most);
  if (const double seconds = usual / r; ! crew || crew->seconds != seconds) { crew.reset(); crew = std::make_unique<Crew> (Crew::fitting(), true, seconds); }
  if (group) crew->join (group);
  planner.startThread (juce::Thread::Priority::high); reader.startThread (juce::Thread::Priority::high);
}

void Player::open (std::shared_ptr<const Project> p, const SoundMap& s, std::optional<double> at) { const double end = p->end(); open ([p = std::move (p)] { return p; }, end, s, at); }
void Player::open (Maker m, double end, const SoundMap& s, std::optional<double> at) {
  songEnd = end;
  { const juce::ScopedLock sl (lock); maker = std::move (m); levels.reset(); turned.clear(); stale = anew = false; sounds = s; if (! at) ++turn; }
  if (at) seek (*at); else planner.notify();
}

bool Player::steer (const Levels& x) {
  const juce::ScopedLock sl (lock);
  levels = x;
  bool all = true;
  for (const auto& a : acts) if (! a->left) { const bool can = a->show.graph.steer (x); if (! a->rests) all = can; } // the last one is that which stays
  return all;
}

void Player::tweak (std::vector<Turned> list, Maker song) {
  {
    const juce::ScopedLock sl (lock);
    if (list.empty()) anew = true;
    for (auto& t : list) {
      const auto had = std::ranges::find_if (turned, [&] (const auto& x) { return x.strip == t.strip && x.effect.id == t.effect.id && x.place.has_value() == t.place.has_value(); });
      if (had != turned.end()) *had = std::move (t); else turned.push_back (std::move (t));
    }
    maker = std::move (song); stale = true;
  }
  planner.notify();
}

std::pair<float, float> Player::peak (std::string_view id) {
  const juce::ScopedLock sl (lock);
  auto* a = wish.play && ! inCount ? current.load() : resting.load();
  return a ? a->show.graph.peak (id) : std::pair<float, float>();
}

double Player::worked (std::string_view id) {
  const juce::ScopedLock sl (lock);
  auto* a = current.load();
  return a ? a->show.graph.worked (id) : 0;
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
void Player::setRange (double start, double end) {
  { const juce::ScopedLock sl (lock); if (range && range->first == start && range->second == end) return; range = { start, end }; }
  if (! wish.loop) return;
  ++turn;
  planner.notify();
}

double Player::planned() const {
  const auto* a = current.load();
  return wish.play && a && a->jump == jump ? (double) (std::min (a->show.ready(), a->fetched.load()) - a->played) / rate : FOREVER;
}
std::string Player::refused() const { const juce::ScopedLock sl (lock); return wrong.empty() ? stuck : wrong; }
bool Player::ready() const {
  const juce::ScopedLock sl (lock);
  return built == turn && ! pending;
}

// ---------- the sound card's thread
void Player::process (float* left, float* right, int n) noexcept {
  const auto start = juce::Time::getHighResolutionTicks();
  const juce::ScopedNoDenormals fast;
  lastBlock = n;
  hands.begin (out, n);
  double song = NAN;
  if (sounding && act->jump == jump) song = (double) place / rate; else if (inCount && count.at >= 0) song = (double) (place - (count.bar - count.at)) / rate;
  ++writing; blockAt = start; blockSong = song; ++writing;
  for (int at = 0; at < n; ) {
    auto* next = incoming.load (std::memory_order_acquire); // it stays until we have gone on, whatever becomes of it
    if (next && (next->turn != turn || next == act)) next = nullptr;
    const auto take = [&] { // false if there is a newer one
      Act* had = next;
      current = next;
      if (! incoming.compare_exchange_strong (had, nullptr)) { current = sounding ? act : nullptr; return false; }
      act = next;
      return true;
    };
    int run = std::min (n - at, maxBlock);
    float *const l = left + at, *const r = right + at;

    if (! sounding) {
      if (! wish.play) { count.at = -1; inCount = false; }
      if (! wish.play || ! next) { juce::FloatVectorOperations::clear (l, run); juce::FloatVectorOperations::clear (r, run); ring (l, r, run); at += run; continue; }
      if (wish.count.exchange (false)) { // a bar of beats first
        const auto* b = &next->beats.front();
        for (const auto& x : next->beats) if (x.start <= next->from + 1e-6) b = &x;
        const auto one = std::max<int64_t> (1, (int64_t) whole (b->beat * rate));
        count = { 0, b->many * one, one, next->show.graph.latency() };
        inCount = true;
        place = (int64_t) (next->from * rate);
      }
      if (inCount && count.at >= 0 && count.at < count.bar) {
        run = (int) std::min<int64_t> (run, count.bar - count.at);
        juce::FloatVectorOperations::clear (l, run); juce::FloatVectorOperations::clear (r, run);
        beat (l, r, run, 0);
        at += run;
        continue;
      }
      inCount = false;
      if (! take()) continue;
      sounding = true; fade = fadeLength; blend = 0; leaving = nullptr; lent = 1 - calm;
      place = pressed = (int64_t) (act->from * rate);
      continue;
    }

    bool stops = ! wish.play || act->jump != jump;
    if (blend > 0) stops = false; // that comes first
    else if (! stops && next) {
      if (next->follows != act || fade < fadeLength) stops = true;
      else if (const auto left_ = next->joins - act->played; left_ > 0) run = (int) std::min<int64_t> (run, left_);
      else { // one goes on where the other is now
        auto* old = act;
        leaving = old;
        if (take()) blend = fadeLength; else leaving = nullptr;
        continue;
      }
    }
    const auto played = std::max<int64_t> (act->played, act->show.early());
    const float gain = lent;
    if (blend > 0) {
      run = std::min (run, blend);
      render (*act, l, r, run, out + at, gain, true);
      render (*leaving.load(), spareL.data(), spareR.data(), run, out + at, gain);
      for (int i = 0; i < run; i++) { const float g = (float) (blend - i) / (float) fadeLength; l[i] += (spareL[(size_t) i] - l[i]) * g; r[i] += (spareR[(size_t) i] - r[i]) * g; }
      if ((blend -= run) <= 0) leaving = nullptr;
    } else {
      if (stops) run = std::min (run, fade);
      render (*act, l, r, run, out + at, gain, true);
    }
    lent = std::min (1.f, gain + (float) run / (float) fadeLength);
    tell();
    if (stops) for (int i = 0; i < run; i++) { const float g = (float) (fade - i) / (float) fadeLength; l[i] *= g; r[i] *= g; }
    beat (l, r, run, played);
    if (stops) {
      if ((fade -= run) <= 0) {
        sounding = false;
        if (act->jump != jump) place = target.load();
        else if (! wish.play) { target = place.load(); ++jump; ++turn; } // so that Play goes on from here
      }
    } else if (! act->options.loop && ! wish.endless && act->end > 0 && (double) place > (act->end + LINGER) * rate && (double) pressed < act->end * rate) {
      wish.play = false; sounding = false;
      place = (int64_t) (act->end * rate); target = place.load(); ended = place.load(); ++jump; ++turn;
    }
    at += run;
  }
  rest (left, right, n, out);
  out += n;
  const float aim = wish.volume;
  for (int i = 0; i < n; i++) { volume += (aim - volume) * .002f; left[i] *= volume; right[i] *= volume; }
  ++blocks;
  const double time = (double) (juce::Time::getHighResolutionTicks() - start) / (double) juce::Time::getHighResolutionTicksPerSecond();
  if (time * rate > n) ++tooLong;
  const double share = time * rate / n;
  busy = busy + (share - busy) * .05;
  if (share > worst) worst = share;
}

/* The graph works in whole quanta. What is left of the last ones comes first. */
void Player::render (Act& x, float* left, float* right, int n, int64_t first, float gain, bool seen) noexcept {
  auto& show = x.show;
  show.graph.glass = seen ? &glass : nullptr;
  const auto& mix = show.graph.mix();
  for (int at = 0; at < n; ) {
    if (! x.over) {
      const auto ready = show.ready() - show.made();
      if (ready < audio::QUANTUM) { // the planner is late. The song waits for it
        juce::FloatVectorOperations::clear (left + at, n - at); juce::FloatVectorOperations::clear (right + at, n - at);
        if (! x.rests) ++missed;
        return;
      }
      x.held = x.over = (int) std::min<int64_t> ({ (n - at + audio::QUANTUM - 1) / audio::QUANTUM * audio::QUANTUM, show.graph.maxBlock, ready });
      const int before = show.graph.gaps();
      const int into = at - (show.made() ? 0 : show.early());
      const float rise = 1 / (float) fadeLength;
      hands.lend (show.graph, first + into, x.held, gain + rise * (float) into, rise);
      show.process (x.held, crew.get());
      show.graph.take();
      if (show.made() == x.held) x.over -= show.early();
      if (const int more = show.graph.gaps() - before) missed += more;
    }
    const int run = std::min (n - at, x.over), from = x.held - x.over;
    if (mix.silent) { juce::FloatVectorOperations::clear (left + at, run); juce::FloatVectorOperations::clear (right + at, run); }
    else { juce::FloatVectorOperations::copy (left + at, mix.l.data() + from, run); juce::FloatVectorOperations::copy (right + at, mix.r.data() + from, run); }
    x.over -= run; at += run;
  }
  x.played = show.made() - x.over;
}

/* Adds what is played by hand while the song stands still. */
void Player::rest (float* left, float* right, int n, int64_t first) noexcept {
  const float aim = sounding && wish.play && act->jump == jump ? 0 : 1;
  auto* now = resting.load();
  if (calm == 0 && aim == 0) { // the next one begins without the echoes of this one
    if (now) { resting = nullptr; restBefore = nullptr; turnover = 0; planner.notify(); }
    return;
  }
  if (turnover <= 0) if (auto* next = restNext.load (std::memory_order_acquire)) {
    restBefore = now; resting = next;
    turnover = now ? fadeLength : 0;
    if (! now) { calm = 0; quiet = 0; }
    restNext.compare_exchange_strong (next, nullptr);
    now = resting;
  }
  if (! now) return;
  if (! hands.sounding() && quiet > (int64_t) (RINGS * rate) + now->show.graph.latency()) { calm = aim; turnover = 0; restBefore = nullptr; return; }
  float top = 0;
  for (int at = 0; at < n; ) {
    int run = std::min (n - at, maxBlock);
    if (turnover > 0) run = std::min (run, turnover);
    render (*now, spareL.data(), spareR.data(), run, first + at, 1, ! sounding);
    for (int i = 0; i < run; i++) top = std::max ({ top, std::abs (spareL[(size_t) i]), std::abs (spareR[(size_t) i]) });
    const float step = 1 / (float) fadeLength;
    float g = calm;
    const auto add = [&] (float share, float slope) {
      g = calm;
      for (int i = 0; i < run; i++) {
        g = aim > g ? std::min (aim, g + step) : std::max (aim, g - step);
        const float x = g * (share + slope * (float) i);
        left[at + i] += spareL[(size_t) i] * x; right[at + i] += spareR[(size_t) i] * x;
      }
    };
    if (turnover > 0) {
      const float gone = (float) turnover / (float) fadeLength;
      add (1 - gone, step);
      render (*restBefore.load(), spareL.data(), spareR.data(), run, first + at);
      add (gone, -step);
      if ((turnover -= run) <= 0) restBefore = nullptr;
    } else add (1, 0);
    calm = g;
    at += run;
  }
  quiet = top > 1e-5f || hands.sounding() ? 0 : quiet + n;
}

std::optional<double> Player::heard (int64_t ticks, double late) const {
  double song;
  int64_t began;
  for (;;) { const auto w = writing.load(); began = blockAt; song = blockSong; if (w % 2 == 0 && writing == w) break; }
  if (std::isnan (song)) return {};
  return song + (double) (ticks - began) / (double) juce::Time::getHighResolutionTicksPerSecond() - late;
}

/* Where the song is that is heard now. */
void Player::tell() noexcept {
  if (act->jump != jump) return;
  const auto& show = act->show;
  const auto heard = act->played - show.graph.latency();
  place = heard < show.early() ? (int64_t) (act->from * rate) : show.song (heard);
}

/* The metronome, which is as late as the engine makes the song. `played` is where the act was at the first of these samples. */
void Player::beat (float* left, float* right, int n, int64_t played) noexcept {
  if (count.at >= 0) {
    for (int i = 0; i < n; ) { // up to the next beat
      const auto in = count.at - count.late;
      const auto to = in < 0 ? -in : in % count.beat ? count.beat - in % count.beat : 0;
      if (! to) strike (in == 0);
      const int run = (int) std::min<int64_t> (n - i, to ? to : count.beat);
      ring (left + i, right + i, run);
      i += run; count.at += run;
      if (count.at >= count.bar + count.late) { count.at = -1; if (i < n) beat (left + i, right + i, n - i, played + i); return; }
    }
    return;
  }
  if (! wish.click || ! sounding) { ring (left, right, n); return; }
  const auto& show = act->show;
  int i = (int) std::clamp<int64_t> (show.graph.latency() + show.early() - played, 0, n);
  ring (left, right, i);
  while (i < n) {
    const auto first = played - show.graph.latency() + i, song = show.song (first);
    int run = n - i;
    if (show.song (first + run - 1) - song != run - 1) { // a loop begins again in here
      int same = 1;
      for (int more = run; more - same > 1; ) { const int half = (same + more) / 2; (show.song (first + half - 1) - song == half - 1 ? same : more) = half; }
      run = same;
    }
    const auto end = song + run;
    for (auto now = song; now < end; ) {
      const auto* b = &act->beats.front(); const Beats* then = nullptr;
      for (const auto& x : act->beats) if ((int64_t) whole (x.start * rate) <= now) b = &x; else { then = &x; break; }
      auto number = (int64_t) std::max (0., std::ceil (((double) now / rate - b->start) / b->beat - 1e-9));
      const auto sample = [&] { return (int64_t) whole ((b->start + (double) number * b->beat) * rate); };
      while (sample() < now) number++;
      auto stop = sample();
      if (then) if (const auto turns = (int64_t) whole (then->start * rate); stop > turns) stop = turns; // where the next signature begins with a beat of its own
      if (stop == now) {
        strike (number % b->many == 0);
        number++;
        stop = std::max (now + 1, sample());
      }
      const int part = (int) (std::min (stop, end) - now);
      ring (left + i, right + i, part);
      i += part; now += part;
    }
  }
}
void Player::ring (float* left, float* right, int n) noexcept {
  if (click < 0) return;
  const auto over = (int64_t) (.05 * rate);
  for (int i = 0; i < n && click < over; i++, click++) {
    const double t = (double) click / rate;
    const auto x = (float) (std::sin (2 * std::numbers::pi * clickHz * t) * .25 * std::pow (.001 / .25, std::min (1., t / .04)));
    left[i] += x; right[i] += x;
  }
  if (click >= over) click = -1;
}

bool Player::past (const std::pair<uint64_t, uint32_t>& since) const { return blocks >= since.first + 2 || juce::Time::getMillisecondCounter() - since.second > 3000; }

// ---------- the planner's thread
void Player::plan() {
  const auto now = juce::Time::getMillisecondCounter();
  std::vector<std::shared_ptr<Act>> gone, here; // `gone` is let go of at the very end, as nobody should wait for that
  {
    const juce::ScopedLock sl (lock);
    std::erase_if (acts, [&] (auto& a) {
      if (a.get() == incoming || a.get() == current || a.get() == leaving || a == pending || a.get() == restNext || a.get() == resting || a.get() == restBefore) { a->left.reset(); return false; }
      if (! a->left) a->left = { blocks, now };
      if (! past (*a->left)) return false;
      gone.push_back (std::move (a));
      return true;
    });
    here = acts;
  }
  do {
    turnAll (here);
    if (built != turn) if (auto x = build()) { here.push_back (std::move (x)); reader.notify(); } // the disk begins at once,
    for (const auto& a : here) if (! a->left) while (a->show.ready() - a->show.made() < (int64_t) (PLANNED * rate) && ! planner.threadShouldExit()) a->show.plan();
  } while (! planner.threadShouldExit() && pending && pending->catching && ! catchUp());
  settle();
  if (pending && (pending->fetched - pending->played > (int64_t) (rate / 4) || juce::Time::getMillisecondCounter() - pending->made > PATIENCE)) { // not `now`: it may have been made after that
    incoming.store (pending.get(), std::memory_order_release);
    const juce::ScopedLock sl (lock);
    pending = nullptr;
  }
}

/* Has every act take what somebody has turned. */
void Player::turnAll (const std::vector<std::shared_ptr<Act>>& here) {
  std::vector<Turned> list;
  bool more;
  { const juce::ScopedLock sl (lock); list = std::exchange (turned, {}); more = anew; }
  bool all = true;
  for (const auto& a : here) if (! a->left) {
    const int64_t soon = a.get() == current || a.get() == leaving || a.get() == resting || a.get() == restBefore ? 2 * lastBlock : 0; // the sound card's thread goes on meanwhile
    a->show.hurry (soon);
    for (const auto& t : list) if (! a->show.turn (t, soon)) { if (a->rests) stood.version = -1; else all = false; }
  }
  if (! all || more) {
    const juce::ScopedLock sl (lock);
    anew = true;
    if (built != turn || pending || (wish.play && (incoming.load() || leaving.load()))) return; // one after the other: somebody who turns a knob goes on doing so
    anew = false; stood.version = -1;
    ++turn;
  }
}

/* Makes the project that is open now, if it is another one. For the planner. */
void Player::renew() {
  Maker make;
  { const juce::ScopedLock sl (lock); make = std::exchange (maker, nullptr); stale = false; }
  if (make) try { auto p = make(); const juce::ScopedLock sl (lock); project = std::move (p); ++version; wrong.clear(); } catch (const std::exception& e) { const juce::ScopedLock sl (lock); wrong = e.what(); } // a project that cannot be played. What was there before goes on
}

/* Gets the song ready that stands still, for what is played by hand. */
void Player::settle() {
  std::shared_ptr<const Project> p;
  SoundMap s;
  bool old;
  { const juce::ScopedLock sl (lock); old = stale && built == turn; }
  if (old && (stood.version != version || stood.place != (wish.play ? stood.place : target.load()) || ! (resting.load() || restNext.load()))) renew();
  { const juce::ScopedLock sl (lock); p = project; s = sounds; }
  if (! p) return;
  const bool plays = wish.play;
  const auto now = plays ? place.load() : target.load();
  if (stood.version != version || (! plays && stood.place != now)) {
    const bool same = stood.version == version && ! moves (*p);
    if (! same) { stood.project = std::make_shared<Project> (still (*p, (double) now / rate)); ++stands; hands.open (stood.project, p, s); }
    stood.version = version; stood.place = now;
  }
  const auto asked = hands.asked();
  if (! asked || juce::Time::getMillisecondCounter() - *asked > PLAYED) return;
  const bool there = resting.load() || restNext.load();
  if (there && (rested == stands || plays)) return;
  std::shared_ptr<Act> x;
  rested = stands;
  try { x = std::make_shared<Act> (*stood.project, s, rate, maxBlock, 0, ShowOptions()); } catch (const std::exception&) { return; }
  x->rests = true; x->fetched = NEVER;
  while (x->show.ready() - x->show.made() < (int64_t) (PLANNED * rate) && ! planner.threadShouldExit()) x->show.plan();
  { const juce::ScopedLock sl (lock); if (levels) x->show.graph.steer (*levels, true); acts.push_back (x); }
  restNext.store (x.get(), std::memory_order_release);
}

std::shared_ptr<Player::Act> Player::build() {
  SoundMap s;
  std::optional<std::pair<double, double>> round;
  int64_t now;
  { const juce::ScopedLock sl (lock); s = sounds; round = range; now = turn; }
  const auto start = juce::Time::getMillisecondCounterHiRes();
  renew();
  std::shared_ptr<const Project> p;
  { const juce::ScopedLock sl (lock); p = project; }
  const auto none = [&] { const juce::ScopedLock sl (lock); built = now; pending = nullptr; return std::shared_ptr<Act>(); };
  if (! p) return none();
  if (! round) round = { p->loop.start, p->loop.end };
  const auto jumps = jump.load();
  const auto a = (int64_t) whole (round->first * rate), b = (int64_t) whole (round->second * rate);
  const ShowOptions options { FOREVER, FOREVER, wish.loop && round->second - round->first >= Show::SHORTEST, round };
  auto from = target.load();
  auto* before = current.load();
  int64_t joins = 0;
  const bool racks = std::ranges::any_of (p->channels, [] (auto& c) { return ! c.effects.empty() || ! c.notes.empty(); }) || ! p->master.effects.empty();
  bool along = false;
  if (before && wish.play && before->jump == jumps) {
    joins = before->played + (int64_t) (std::min (took * 1.5 + .05, PLANNED / 2) * rate);
    along = racks && bare != now && before->options.loop == options.loop && (! options.loop || (before->options.range == options.range && round->second - round->first > .5)); // it does not remember every round of a short loop
    if (along) joins = std::max<int64_t> (before->show.early(), joins - (int64_t) (std::clamp (SOON * swift, LEAST, MOST) * rate));
    from = before->show.song (joins);
  } else {
    before = nullptr;
    if (from == ended) from = 0; // it had played to the end, and nobody moved it
    if (options.loop && (from < a || from >= b - 1)) from = a;
  }
  std::shared_ptr<Act> x;
  try { x = std::make_shared<Act> (*p, s, rate, maxBlock, (double) from / rate, options); }
  catch (const std::exception& e) { { const juce::ScopedLock sl (lock); stuck = e.what(); } return none(); }
  x->turn = now; x->jump = jumps; x->follows = before; x->joins = x->base = joins; x->catching = along; x->made = juce::Time::getMillisecondCounter();
  if (x->show.graph.streams().empty()) x->fetched = NEVER;
  took = (juce::Time::getMillisecondCounterHiRes() - start) / 1000;
  const juce::ScopedLock sl (lock);
  if (levels) x->show.graph.steer (*levels, true);
  built = now; stuck.clear();
  acts.push_back (x);
  pending = x;
  return x;
}

/* Has the new act play along unheard for a while. True once it is as far as the one that is heard, or it is not worth it. */
bool Player::catchUp() {
  auto& x = *pending;
  auto& show = x.show;
  if (built != turn || ! wish.play || x.follows != current) { // somebody has moved on, so there is nothing to catch up with
    if (built == turn) { bare = built.load(); built = -1; }
    return false;
  }
  const auto start = juce::Time::getMillisecondCounterHiRes();
  const auto soon = [&] { return x.follows->played + 2 * lastBlock + (int64_t) (.01 * rate); };
  const int n = std::min (show.graph.maxBlock, 8 * audio::QUANTUM);
  while (juce::Time::getMillisecondCounterHiRes() - start < 15) {
    if (x.base + show.made() - show.early() >= soon()) { x.joins = x.base + show.made() - show.early(); x.catching = false; break; }
    while (show.ready() - show.made() < n) show.plan();
    show.process (n, nullptr, true);
    x.played = show.made();
  }
  x.worked += (juce::Time::getMillisecondCounterHiRes() - start) / 1000;
  const double song = (double) show.made() / rate;
  if (x.worked > .001 && song > .2) swift = song / x.worked;
  if (! x.catching) return true;
  if (x.worked > .1 && song < WORTH * x.worked) { bare = built.load(); built = -1; } // the next round makes it anew, for the place where it is heard
  return false;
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
    const double t = played > x.show.early() ? (double) x.show.song (played) / rate : x.from, to = t + until;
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
  if (const std::unique_lock held (hands.reading, std::try_to_lock); held) std::erase_if (bin, [&] (auto& o) { return past (o.since); });
  std::erase_if (used, [&] (auto& u) { return clock - u.second > 2 * KEEP; });
}

} // namespace daw
