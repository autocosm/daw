#include "Tone.h"

#include <algorithm>
#include <mutex>
#include <numbers>
#include <sstream>

namespace daw::inst {

namespace {
  constexpr double NOTES[] = { .125, 1. / 6, .25, 1. / 3, .375, .5, .75, 1, 2, 4 }; // the lengths of a step, in quarter notes
  constexpr int LONGEST = 32, TURN = 64, HEIGHTS = 256;
  constexpr double SOFT = .003, FINEST = 4000; // the seconds it takes to a new level, and the most samples in a step
  const std::string SLOTS[] = { "c1", "c2", "c3", "c4", "c5", "c6", "c7", "c8" };

  double strength (double a) { return a < 0 ? -a * a : a * a; } // fine near the middle
  bool shaking (const Cable& c) { return c.from == "oscB" && (c.to == "cutoff" || c.to == "resonance"); } // the filter swings as fast as a note
  bool module (std::string_view id) { return id.size() == 2 && id[0] == 'm' && id[1] >= '1' && id[1] <= '4'; }

  std::vector<double> levels (const std::string& text) {
    std::vector<double> out;
    std::istringstream in (text);
    for (std::string x; (int) out.size() < LONGEST && in >> x; ) {
      char* end = nullptr;
      const double v = std::strtod (x.c_str(), &end);
      out.push_back (*end || ! std::isfinite (v) ? 0 : std::clamp (v, -1., 1.));
    }
    return out;
  }

  /* A wave that jumps to another height at every turn. The same heights every time, from another place for each note. */
  SamplePtr heights (double rate) {
    static std::mutex lock;
    static std::map<double, SamplePtr> made;
    const std::scoped_lock held (lock);
    auto& x = made[rate];
    if (x) return x;
    auto out = std::make_shared<Sample>();
    out->rate = rate;
    auto& d = out->sides.emplace_back();
    int64_t seed = 11;
    for (int i = 0; i < HEIGHTS; i++) { seed = seed * 16807 % 2147483647; d.insert (d.end(), TURN, (float) ((double) seed / 1073741823.5 - 1)); }
    return x = out;
  }
}

std::vector<Cable> cablesOf (const Settings& p) {
  std::vector<Cable> out;
  for (const auto& c : SLOTS) if (const auto &from = p.text (c + "From"), &to = p.text (c + "To"); ! from.empty() && ! to.empty()) out.push_back ({ c, from, to, p[c + "Amt"], {} });
  return out;
}
bool uses (const Settings& p, std::initializer_list<std::string_view> ends) {
  return std::ranges::any_of (cablesOf (p), [&] (const Cable& c) { return std::ranges::any_of (ends, [&] (auto e) { return e == c.to || e == "from " + c.from; }); });
}

// ---------- step sequencers

const Sequencers::Loop* Sequencers::loop (const std::string& m, const Settings& p) {
  if (! p.is (m + "Kind", "steps")) return nullptr;
  const auto& text = p.text (m + "Steps");
  const auto& shape = p.text (m + "Shape");
  const auto steps = levels (text);
  if (steps.empty()) return nullptr;
  const double length = NOTES[(size_t) std::clamp (p[m + "Note"], 0., 9.)] * beat;
  const auto key = text + ',' + shape + ',' + std::to_string (length);
  auto& x = made[m];
  if (x.key == key) return &x;
  const int n = (int) steps.size(), each = (int) std::min (FINEST, std::floor (length * RATE + .5));
  const double speed = each / RATE / length;
  const int soft = std::max (1, (int) std::min (each / 2., std::floor (SOFT * RATE * speed + .5)));
  std::vector<std::pair<double, double>> ends;
  for (int i = 0; i < n; i++) {
    const double v = steps[(size_t) i];
    ends.push_back (shape == "glide" ? std::pair { v, steps[(size_t) ((i + 1) % n)] } : shape == "fall" ? std::pair { v, -1. } : shape == "rise" ? std::pair { -1., v } : std::pair { v, v });
  }
  auto sound = std::make_shared<Sample>();
  sound->rate = RATE;
  auto& d = sound->sides.emplace_back();
  d.reserve ((size_t) (each * n));
  for (int i = 0; i < n; i++) {
    const auto [a, b] = ends[(size_t) i];
    const double before = ends[(size_t) ((i + n - 1) % n)].second;
    for (int k = 0; k < each; k++) {
      const double part = (double) k / each, v = a + (b - a) * (shape == "fall" ? 1 - (1 - part) * (1 - part) * (1 - part) : part);
      d.push_back ((float) (k < soft ? before + (v - before) * (.5 - .5 * std::cos (std::numbers::pi * k / soft)) : v));
    }
  }
  x = { std::move (sound), speed, length, each, n, key };
  return &x;
}
double Sequencers::place (const Loop& x, const Settings& p, const std::string& m, double t, double start) const {
  std::optional<double> song;
  if (p.is (m + "Run", "song")) song = hand.songTime (t);
  return std::fmod (std::fmod (song.value_or (t - start) / x.length + 1e-6, x.steps) + x.steps, x.steps);
}

// ---------- the cables of one note

Cables::Cables (Tone& x, double note_, double velocity_, double t_, std::optional<double> slid)
  : tone (x), hand (x.hand), ctx (x.ctx), note (note_), velocity (velocity_), t (t_), luck (chance (x.hand, t_, note_) * 2 - 1), was (x.patch) {
  set (x.patch, true);
  if (slid) recalm (t, slid, t + x.patch->p["glide"] * 2.5);
}

/* The block of a source, made when the first cable needs it. */
Node* Cables::source (const std::string& id) {
  if (const auto it = nodes.find (id); it != nodes.end()) return it->second;
  const auto& p = tone.patch->p;
  const double late = std::max (t, hand.now());
  const auto one = [&] (double v) -> Constant& { auto& c = ctx.make<Constant> (v); tone.begin (c, late); return c; };
  const auto env = [&] (std::unique_ptr<Env>& to, const Env::Shape& e) { auto& g = gain (0); one (1).connect (g); to = std::make_unique<Env> (g.gain, e, t); return &g; };
  Node* node = nullptr;
  if (id == "lfo1") node = &tone.lfo;
  else if (id == "lfo2") { node = wave = &gain (1); setWave (p, true); }
  else if (id == "env2") node = env (env2, { p["fAttack"], p["fDecay"], p["fSustain"] });
  else if (id == "env1") node = env (env1, { p["attack"], p["decay"], p["sustain"] });
  else if (id == "velocity") node = &one (velocity / 127);
  else if (id == "random") node = &one (luck);
  else if (id == "key") node = key = &one ((note - 60) / 12);
  else if (id == "wheel") { if (! tone.wheel) tone.wheel = &gain (1); node = tone.wheel; }
  else if (module (id)) {
    if (p.text (id + "Kind").empty()) return nullptr;
    node = &gain (1);
    modules[id].out = static_cast<Gain*> (node);
    setModule (id, *tone.patch);
  }
  else node = tone.jack (id); // something that only this kind of synth has
  nodes[id] = node;
  return node;
}

void Cables::setWave (const Settings& p, bool first) {
  const auto& kind = p.text ("lfo2Shape");
  const double rate = p["lfo2Rate"], late = std::max (t, hand.now());
  const auto to = [&] (Param& x, double v) { if (x.aimed) hand.aim (x, v, .01); else { x.set (v); x.aimed = v; } };
  const bool jumps = kind == "steps", other = first || jumps != (steps != nullptr);
  if (other) {
    if (Node* const old = steps ? static_cast<Node*> (steps) : lfo2) hand.at ([old, here = std::weak_ptr<int> (alive)] { if (! here.expired()) old->disconnect(); });
    steps = nullptr; lfo2 = nullptr;
    if (jumps) {
      steps = &ctx.make<Tape> (heights (ctx.rate));
      steps->setLoop (true);
      tone.begin (*steps, late, std::floor (chance (hand, late, note) * HEIGHTS) * TURN / ctx.rate);
      steps->connect (*wave);
    } else {
      lfo2 = &ctx.make<Oscillator> (waveOf (ctx.rate, kind));
      tone.begin (*lfo2, late);
      lfo2->connect (*wave);
    }
  }
  if (jumps) { to (steps->rate, rate * TURN / ctx.rate); return; }
  if (! other && shape != kind) hand.at ([o = lfo2, w = waveOf (ctx.rate, kind), here = std::weak_ptr<int> (alive)] { if (! here.expired()) o->setWave (w); });
  shape = kind;
  to (lfo2->frequency, rate);
}

void Cables::setModule (const std::string& id, const Patch& patch) {
  const auto& p = patch.p;
  auto& x = modules[id];
  const double late = std::max (t, hand.now());
  const auto start = [&] (auto& node, std::string named, auto... where) {
    if (x.node) hand.at ([old = x.node, here = std::weak_ptr<int> (alive)] { if (! here.expired()) old->disconnect(); });
    x.node = &node; x.key = std::move (named);
    node.connect (*x.out);
    tone.begin (node, late, where...);
  };
  const auto& kind = p.text (id + "Kind");
  if (kind == "knob") {
    const double v = p[id + "Value"];
    if (x.key == "knob") { hand.aim (x.knob->offset, v, .015); return; }
    x.knob = &ctx.make<Constant> (v);
    x.knob->offset.aimed = v;
    start (*x.knob, "knob");
    return;
  }
  const auto* loop = patch.sequencers ? patch.sequencers->loop (id, p) : nullptr;
  if (! loop) { if (x.node) x.node->disconnect(); x.node = nullptr; x.key.clear(); return; }
  auto named = loop->key + p.text (id + "Run");
  if (named == x.key) return;
  auto& s = ctx.make<Tape> (loop->sound);
  s.setLoop (true);
  s.rate.set (loop->speed);
  start (s, std::move (named), patch.sequencers->place (*loop, p, id, late, t) * loop->each / Sequencers::RATE);
}

std::vector<Cable> Cables::all (const Settings& p) const {
  auto out = tone.links (p);
  for (auto& c : cablesOf (p)) out.push_back (std::move (c));
  return out;
}
double Cables::reach (const Cable& c) const { return c.own ? *c.own : strength (c.amount) * tone.span (c.to).value_or (0); }

/* Plugs in, moves or takes out cables, also while the note sounds. */
void Cables::set (const PatchPtr& patch, bool first) {
  const Gather gather (ctx, tone.blocks);
  const auto& p = patch->p;
  const auto now = all (p);
  if (! first) { if (wave) setWave (p, false); for (auto& [id, _] : modules) setModule (id, *patch); }
  std::erase_if (plugs, [&] (Plug& x) {
    const auto c = std::ranges::find (now, x.cable.slot, &Cable::slot);
    if (c != now.end() && c->from == x.cable.from && c->to == x.cable.to) return false;
    hand.aim (x.gain->gain, 0, .01);
    hand.after (.1, [node = x.node, g = x.gain, here = std::weak_ptr<int> (alive)] { if (! here.expired()) { node->disconnect (*g); g->disconnect(); } });
    return true;
  });
  if (first) calmed = calm (p, now, p);
  was = patch;
  for (const auto& c : now) {
    const double v = reach (c) * (shaking (c) ? calmed : 1);
    if (const auto x = std::ranges::find (plugs, c.slot, [] (const Plug& k) { return k.cable.slot; }); x != plugs.end()) {
      if (x->v != v) { x->v = v; hand.aim (x->gain->gain, v, .015); }
      continue;
    }
    const auto ends = tone.reached (c.to);
    Node* const node = ends.empty() ? nullptr : source (c.from);
    if (! node) continue;
    const bool at = first || shaking (c);
    auto& g = gain (at ? v : 0);
    if (at) g.gain.aimed = v; else hand.aim (g.gain, v, .01);
    node->connect (g);
    for (const auto& end : ends) { Node& from = end.factor == 1 ? g : g.connect (gain (end.factor)); if (end.param) from.connect (*end.param); else from.connect (*end.node); }
    plugs.push_back ({ c, v, node, &g });
  }
}

/* How much of what oscillator B does to the filter is safe, from 0 to 1, also on the way from other settings or another pitch. */
double Cables::calm (const Settings& p, const std::vector<Cable>& now, const Settings& before, std::optional<double> from) {
  if (std::ranges::none_of (now, shaking)) return 1;
  using Two = std::array<double, 2>;
  const auto all_ = [&] (std::string_view to) { double n = 0; for (const auto& c : now) if (c.from == "oscB" && c.to == to) n += reach (c); return n; };
  const auto goes = [&] (const std::string& id) -> Two {
    const auto flat = [] (double x) { return Two { x, x }; };
    if (id == "velocity") return flat (velocity / 127);
    if (id == "key") return flat ((note - 60) / 12);
    if (id == "random") return flat (luck);
    if (module (id) && p.is (id + "Kind", "knob")) return flat (p[id + "Value"]);
    return { id == "env1" || id == "env2" || id == "wheel" ? 0. : -1., 1 };
  };
  const auto others = [&] (std::string_view to) {
    Two sum { 0, 0 };
    for (const auto& c : now) if (c.to == to && c.from != "oscB") {
      const auto [a, b] = goes (c.from);
      const double r = reach (c);
      sum[0] += std::min (a * r, b * r); sum[1] += std::max (a * r, b * r);
    }
    return sum;
  };
  return tone.calm (p, before, all_ ("cutoff"), all_ ("resonance"), others, from);
}

/* Changes that share at once, since one between two safe ones may not be safe. */
void Cables::jump (Plug& x, double v, double when) { auto& g = x.gain->gain; g.cancel (when); g.setAt (v, when); g.aimed = v; x.v = v; }

/* Gets ready for other settings, before the filter and the pitch move there. */
void Cables::brace (const PatchPtr& patch) {
  const auto& p = patch->p;
  const auto& old = was->p;
  const auto now = all (p);
  const double when = hand.ahead ? std::max (hand.before, t) : ctx.now(), had = calmed;
  calmed = calm (p, now, old, when < slide.end ? std::optional (slide.from) : std::nullopt);
  std::vector<std::string> turned;
  for (const auto& c : SLOTS) if (p.is (c + "From", "oscB") && p[c + "Amt"] != old[c + "Amt"]) turned.push_back (c + "Amt");
  const auto fine = [&] (double share) {
    auto x = p;
    for (const auto& id : turned) x.set (id, p[id] * share + old[id] * (1 - share));
    return calm (x, all (x), old) == 1;
  };
  if (std::min (had, calmed) == 1 && (turned.empty() || (fine (.25) && fine (.5) && fine (.75)))) return; // the usual soft way
  for (auto& x : plugs) if (shaking (x.cable)) {
    const auto c = std::ranges::find_if (now, [&] (const Cable& k) { return k.slot == x.cable.slot && k.from == x.cable.from && k.to == x.cable.to; });
    const double v = c != now.end() ? reach (*c) * calmed : 0;
    if (x.v != v || when < slide.end) jump (x, v, when);
  }
}

void Cables::recalm (double when, std::optional<double> from, double end) {
  const auto& p = tone.patch->p;
  const auto now = all (p);
  const double after = calmed = calm (p, now, p), during = from ? calm (p, now, p, from) : after;
  if (from) slide = { *from, end };
  for (const auto& c : now) if (shaking (c)) {
    const auto x = std::ranges::find (plugs, c.slot, [] (const Plug& k) { return k.cable.slot; });
    const double v = reach (c);
    if (x == plugs.end() || (x->v == v * after && during == after)) continue;
    jump (*x, v * during, when);
    if (during != after) jump (*x, v * after, end);
  }
}

void Cables::glide (double to, double when, std::optional<double> from) {
  const double time = tone.patch->p["glide"];
  note = to;
  if (key) key->offset.toward ((note - 60) / 12, when, .02);
  recalm (when, time > .001 ? from : std::nullopt, when + time * 2.5);
}
void Cables::end (double when, double r) {
  if (env1) env1->end (when, r / 5);
  if (env2) env2->end (when, std::max (tone.patch->p["fRelease"], .015) / 5);
}

} // namespace daw::inst
