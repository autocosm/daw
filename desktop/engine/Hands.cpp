#include "Hands.h"

#include <algorithm>

namespace daw {

using audio::QUANTUM;

namespace {
  int64_t ticks() { return juce::Time::getHighResolutionTicks(); }
  double secondsOf (int64_t t) { return (double) t / (double) juce::Time::getHighResolutionTicksPerSecond(); }
  constexpr double KEEP = 30, RING = .5; // seconds that an instrument stays after it was played last, and one that was replaced once it is silent
}

Hands::Player::Player (const Project& p, const Channel& c, double rate, int maxBlock, const inst::Files& files) : track (c.id), type (c.type), source (c.source), name (Glass::of (Glass::instrument (c.id))), ctx (rate), hand (ctx) {
  const fx::Clock clock { 60 / p.bpm, 0, 0 };
  Json mine = source;
  if (type == "drums" && mine.is_object() && mine.contains ("pads") && mine["pads"].is_array()) for (auto& x : mine["pads"]) if (x.is_object()) x["out"] = ""; // all of it goes into the track
  instrument = inst::make (hand, type, mine, clock, files);
  if (auto* machine = dynamic_cast<inst::Drums*> (instrument.get()); machine && std::ranges::any_of (c.drums, [] (const auto& d) { return ! d.effects.empty(); })) {
    std::map<std::string, std::vector<Line>> moving; // it stands still, see Still.h
    kit = std::make_unique<Kit> (links, hand, *machine, c, clock, moving, [] (size_t) { return Kit::Timing(); },
      [&] (Kit& now, size_t d, size_t, const std::string& id) -> audio::Node* { for (size_t i = 0; i < c.drums.size(); i++) if (i != d && c.drums[i].id == id) return now.tap (i); return nullptr; }, [] (const std::string&) { return false; });
  }
  if (instrument) instrument->output.sides (2);
  int size = 1;
  while (size < 4 * maxBlock + 4096) size *= 2;
  for (auto& r : ring) r.assign ((size_t) size, 0.f);
  ctx.commit();
}

/* Makes sound up to a sample, counted from the first that ever went out. */
void Hands::Player::produce (int64_t until, bool tell) noexcept {
  const auto size = ring[0].size();
  while (born + ctx.frame() < until) {
    ctx.begin();
    const auto& bus = instrument->output.pull();
    const auto at = born + ctx.frame();
    for (int c = 0; c < 2; c++) {
      const float* from = bus.side (bus.count > 1 ? c : 0);
      for (int i = 0; i < QUANTUM; i++) ring[c][(size_t) (at + i) & (size - 1)] = bus.silent ? 0 : from[i];
    }
    if (! bus.silent) last = at + QUANTUM;
    if (tell) {
      const auto had = told.now.ear[0];
      told.now = {}; told.there = true;
      instrument->show (told.now);
      if (told.now.ear[0]) std::copy_n (told.now.ear[0], QUANTUM, told.ear.begin());
      if (told.now.ear[0] || had) { told.now.ear[0] = told.ear.data(); told.now.values[1] = 1; } // a shape waits until somebody takes it
    }
    ctx.end();
  }
}

void Hands::prepare (double r, int most) {
  end();
  rate = r; maxBlock = most; block = most; began = 0; place = 0; took = .001;
  lent.resize (TRACKS);
  for (auto& x : lent) x.sound.size (most + 2 * QUANTUM);
  worker.startThread (juce::Thread::Priority::highest);
}
void Hands::end() {
  worker.signalThreadShouldExit(); worker.notify(); worker.stopThread (10000);
  for (auto& s : seats) s = nullptr;
  for (auto& s : scraps) s = nullptr;
  players.clear(); grains.clear(); gone.clear(); words.clear();
  opened = set = {};
  loud = false; wanted = 0;
}
void Hands::open (std::shared_ptr<const Project> still, std::shared_ptr<const Project> whole, const SoundMap& s) {
  { const std::scoped_lock sl (door); opened = { std::move (still), std::move (whole), s }; }
  worker.notify();
}
void Hands::post (Word w, std::optional<int64_t> at) {
  w.at = at.value_or (ticks());
  wanted = std::max<uint32_t> (1, juce::Time::getMillisecondCounter());
  { const std::scoped_lock sl (door); words.push_back (std::move (w)); }
  worker.notify();
}

// ---------- the worker's thread
void Hands::run() {
  const juce::ScopedNoDenormals fast;
  for (;;) {
    std::optional<Word> next;
    bool fresh = false;
    {
      const std::scoped_lock sl (door);
      if (! opened.still) return; // what was asked for waits until there is a project
      if (opened.still != set.still) { set = opened; fresh = true; }
      if (! words.empty()) { next = std::move (words.front()); words.pop_front(); }
    }
    if (fresh) renew();
    if (! next) break;
    if (next->kind == Word::scrub) grain (next->value); else work (*next);
  }
  // what goes on by itself
  const auto now = ticks();
  for (auto& p : players) {
    advance (*p, due (*p, now));
    p->ctx.commit();
    if (! p->instrument->sounding() && secondsOf (now - p->used) > (p->old ? RING : KEEP)) dismiss (p);
  }
  std::erase (players, nullptr);
  for (auto& g : grains) if (g->over) {
    for (auto& s : scraps) if (s == g.get()) s = nullptr;
    gone.push_back ({ nullptr, std::move (g), calls, now });
  }
  std::erase (grains, nullptr);
  std::erase_if (gone, [&] (const Gone& g) { return calls >= g.since + 3 || secondsOf (now - g.time) > 3; });
}

/* Instruments that have other settings now are replaced, but ring out. */
void Hands::renew() {
  for (auto& p : players) if (! p->old) {
    const int i = set.still->find (p->track);
    if (i >= 0 && set.still->channels[(size_t) i].type == p->type && set.still->channels[(size_t) i].source == p->source) continue;
    p->old = true; p->used = ticks();
  }
}
void Hands::dismiss (std::unique_ptr<Player>& p) {
  for (auto& s : seats) if (s == p.get()) s = nullptr;
  gone.push_back ({ std::move (p), nullptr, calls, ticks() });
}

Hands::Player* Hands::player (const std::string& track) {
  for (auto& p : players) if (! p->old && p->track == track) return p.get();
  const int i = set.still->find (track);
  if (i < 0 || set.still->channels[(size_t) i].kind != Channel::Kind::track) return nullptr;
  auto x = std::make_unique<Player> (*set.still, set.still->channels[(size_t) i], rate, maxBlock, filesOf (set.sounds));
  if (! x->instrument) return nullptr;
  x->hand.songTime = [this, p = x.get()] (double t) -> std::optional<double> { const auto song = where ? where() : std::nullopt; if (! song) return {}; return std::max (0., *song + t - p->ctx.now()); };
  x->used = ticks();
  auto seat = std::ranges::find_if (seats, [] (const auto& s) { return s == nullptr; });
  if (seat == seats.end()) { // the one that was played the longest ago goes
    auto oldest = std::ranges::min_element (players, {}, [] (const auto& p) { return p->used; });
    dismiss (*oldest);
    players.erase (oldest);
    seat = std::ranges::find_if (seats, [] (const auto& s) { return s == nullptr; });
  }
  *seat = x.get();
  players.push_back (std::move (x));
  return players.back().get();
}

Hands::Beat Hands::beat() const {
  for (;;) {
    const auto t = writing.load();
    const Beat b { began, place, block };
    if (t % 2 == 0 && writing == t) return b;
  }
}
/* The sample of its clock for something that somebody did at a time. When a callback begins, its clock is up to two quanta ahead of what went out. */
int64_t Hands::due (const Player& p, int64_t at) const {
  const auto b = beat();
  const double build = std::min (took * 1.5, .02) * rate, spare = .003 * rate;
  const auto since = [&] (int64_t t) { return std::clamp (secondsOf (t - b.began) * rate, -4. * b.n, 2. * b.n); };
  const auto born = p.born.load();
  const auto made = (born < 0 ? 0 : b.out - born) + 2 * QUANTUM;
  const double first = born < 0 ? b.n + spare + build : b.n + std::max (since (at) + spare + build, since (ticks()) + build);
  return made + std::max<int64_t> (0, (int64_t) first);
}
void Hands::advance (Player& p, int64_t frame) {
  frame = std::max (frame, (int64_t) std::llround (p.ctx.now() * rate));
  p.hand.run ((double) frame / rate);
  p.ctx.setNow (frame);
  p.instrument->sweep();
}

void Hands::work (const Word& w) {
  const auto start = ticks();
  const auto let = [] (Player& p, int note, const inst::How& how) {
    const auto slot = p.instrument->slot (note, how);
    if (! p.pedal) { p.instrument->off (note, p.ctx.now(), how); return; }
    if (std::ranges::find (p.hung, slot, &Player::Hung::slot) == p.hung.end()) p.hung.push_back ({ slot, note, how });
  };
  if (w.kind == Word::silence) {
    for (auto& p : players) { advance (*p, due (*p, w.at)); p->hung.clear(); p->instrument->hush(); p->ctx.commit(); }
    return;
  }
  if (w.kind == Word::off || w.kind == Word::turn) { // this is also for those that ring out
    for (auto& p : players) if (p->track == w.track) {
      advance (*p, due (*p, w.at));
      if (w.kind == Word::off) let (*p, w.note, { w.part });
      else if (w.note != (int) Wheel::sustain) { p->wheels[w.note] = w.value; p->instrument->steer (w.note == (int) Wheel::mod, w.value); }
      else if (p->pedal = w.value >= .5; ! p->pedal) { for (const auto& h : p->hung) p->instrument->off (h.note, p->ctx.now(), h.how); p->hung.clear(); }
      p->used = start;
      p->ctx.commit();
    }
    if (w.kind == Word::off || w.value == 0) return;
  }
  const bool there = std::ranges::any_of (players, [&] (const auto& p) { return ! p->old && p->track == w.track; });
  auto* p = player (w.track);
  if (! p) return;
  p->used = start;
  if (w.kind == Word::on) {
    advance (*p, due (*p, w.at));
    const inst::How how { w.part };
    std::erase_if (p->hung, [slot = p->instrument->slot (w.note, how)] (const auto& h) { return h.slot == slot; }); // it ends the earlier note by itself
    p->instrument->on (w.note, w.value, p->ctx.now(), how);
    p->ctx.commit();
    if (there) took = std::max (took * .9, secondsOf (ticks() - start));
  } else if (w.kind == Word::turn && ! there) { // a wheel that was moved before the first note
    if (w.note == (int) Wheel::sustain) p->pedal = true;
    else { advance (*p, due (*p, w.at)); p->instrument->steer (w.note == (int) Wheel::mod, w.value); p->ctx.commit(); }
  }
}

/* A tenth of a second of all recordings that are at a place, coming in and going out softly. */
void Hands::grain (double t) {
  if (grains.size() >= GRAINS || t < 0) return;
  auto g = std::make_unique<Grain>();
  g->length = (int) (.1 * rate);
  const auto from = (int64_t) (t * rate);
  for (const auto& c : set.whole->channels) {
    Stereo* to = nullptr;
    const auto* lane = c.type == "audio" ? c.lane ("snd.audio.level") : nullptr;
    const double level = lane ? valueAt (*lane, Knob::level, t) : c.level;
    for (const auto& b : c.blocks) {
      const auto it = set.sounds.find (b.fileId);
      if (b.mute || b.end() <= t || b.start >= t + .1 || it == set.sounds.end() || ! it->second || std::ranges::find (c.away, b.pad) != c.away.end()) continue;
      auto& s = *it->second;
      const auto starts = (int64_t) whole (b.start * rate), into = (int64_t) whole (b.offset * rate);
      if (! to) { to = &g->parts.emplace_back (c.id, Stereo()).second; to->size (g->length); to->silent = false; }
      const std::scoped_lock held (reading);
      const Sound::Piece* piece = nullptr;
      int have = -1;
      for (int i = 0; i < g->length; i++) {
        const auto at = from + i - starts;
        if (at < 0 || at >= (int64_t) (b.length * rate) || into + at >= s.length) continue;
        if (const int k = (int) ((into + at) >> Sound::BITS); k != have) { piece = s.need (k); have = k; }
        if (! piece) continue;
        const auto in = (size_t) ((into + at) & (Sound::SIZE - 1));
        const double x = (double) i / g->length;
        const auto gain = (float) (b.level ((double) at / rate) * (b.frozen ? 1 : level) * (1 - std::abs (2 * x - 1)));
        to->l[(size_t) i] += piece->side (0)[in] * gain; to->r[(size_t) i] += piece->side (s.sides - 1)[in] * gain;
      }
    }
  }
  if (g->parts.empty()) return;
  for (auto& s : scraps) if (! s) { s = g.get(); grains.push_back (std::move (g)); return; }
}

// ---------- the sound card's thread
void Hands::begin (int64_t out, int n) noexcept {
  ++writing; began = ticks(); place = out; block = n; ++writing;
  bool any = false;
  for (auto& s : seats) if (auto* p = s.load()) {
    if (p->born < 0) { p->last = out; p->born = out; }
    p->produce (out + n + QUANTUM, glass && glass->sees (p->name));
    any = any || p->last > out;
  }
  for (auto& s : scraps) if (auto* g = s.load()) {
    if (g->born < 0) g->born = out;
    if (out >= g->born + g->length) g->over = true; else any = true;
  }
  loud = any;
  ++calls;
}
void Hands::lend (Graph& graph, int64_t from, int n, float gain, float rise) noexcept {
  size_t many = 0;
  const auto of = [&] (std::string_view id) -> Stereo* {
    for (size_t i = 0; i < many; i++) if (lent[i].id == id) return &lent[i].sound;
    if (many == lent.size()) return nullptr;
    auto& x = lent[many++];
    x.id = id; x.sound.silent = false;
    std::fill_n (x.sound.l.data(), n, 0.f); std::fill_n (x.sound.r.data(), n, 0.f);
    return &x.sound;
  };
  auto* const seen = graph.glass;
  if (seen) seen->hand.there = false;
  for (auto& s : seats) if (auto* p = s.load(); p && p->born >= 0) {
    const bool tell = glass && glass->sees (p->name);
    p->produce (from + n, tell);
    if (seen && tell && p->told.there) {
      auto& to = seen->hand;
      if (to.there) inst::Instrument::join (to.now, p->told.now); else { to.now = p->told.now; to.there = true; }
      if (to.now.ear[0] == p->told.ear.data()) { to.ear = p->told.ear; to.now.ear[0] = to.ear.data(); }
      p->told.now.ear[0] = nullptr; p->told.now.values[1] = 0;
    }
    if (p->last <= from) continue;
    auto* to = of (p->track);
    if (! to) continue;
    const auto mask = p->ring[0].size() - 1;
    for (int i = (int) std::clamp<int64_t> (p->born - from, 0, n); i < n; i++) { const auto at = (size_t) (from + i) & mask; to->l[(size_t) i] += p->ring[0][at]; to->r[(size_t) i] += p->ring[1][at]; }
  }
  for (auto& s : scraps) if (auto* g = s.load(); g && g->born >= 0) {
    const int first = (int) std::clamp<int64_t> (g->born - from, 0, n), end = (int) std::clamp<int64_t> (g->born + g->length - from, 0, n);
    if (first < end) for (const auto& [id, sound] : g->parts) if (auto* to = of (id)) for (int i = first; i < end; i++) { const auto at = (size_t) (from + i - g->born); to->l[(size_t) i] += sound.l[at]; to->r[(size_t) i] += sound.r[at]; }
  }
  for (size_t k = 0; k < many; k++) {
    auto& x = lent[k];
    if (gain < 1) for (int i = 0; i < n; i++) { const float g = std::clamp (gain + rise * (float) i, 0.f, 1.f); x.sound.l[(size_t) i] *= g; x.sound.r[(size_t) i] *= g; }
    graph.lend (x.id, x.sound);
  }
}

} // namespace daw
