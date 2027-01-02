/* Envelope Filter: a filter that opens and closes with the playing: src/envelope.js.

   Where the filter stands is a number from 0, at rest, to 1, all the way. Four ways to get it:
   - follow: the louder the sound, the further, between the levels Start and Full
   - hits: every new hit opens it once, even while the last note still rings
   - trigger: it opens for whatever is louder than Start
   - pedal: a knob, which automation can play like the pedal of a wah

   The level of what it reacts to goes through a table, which turns it into a level from which the detector always gives the same range, whatever Start,
   Full and Bend are. So Attack and Release take equally long at any setting, and a new table never clicks. For hits and trigger a switch in front of the
   detector lets that level through or not: 1 for as long as Hold after the last sample that was loud enough, as in the Noise Gate. For hits, "loud enough"
   means twice as loud as the sound has been on the whole just before. The detector's gain, turned back into decibels by another table, is the place, and
   moves the filters by as many cents as there are between Rest and Peak.

   Drive bends the wave at four times the sample rate, which takes 192 samples. Everything else waits for it. */
#include "Curves.h"
#include "Kinds.h"
#include "Sweep.h"

#include <complex>

namespace daw::fx {
namespace {

using Type = Biquad::Type;
constexpr double LOW = 20, HIGH = 20000, BASE = -60, DEEP = 40; // the last two: the detector's threshold, and how far it turns down for the whole way, in decibels
constexpr double TOP = BASE + DEEP / .95;
constexpr int SIZE = 16384, REACH = 8;

/* The bend of Drive: straight for quiet sounds, soft at the top, a little fuller on one side. */
double bent (double x) { const double y = x < 0 ? x / .9 : x; return y / std::pow (1 + std::pow (std::abs (y), 2.5), .4) * (x < 0 ? .9 : 1); }
/* Keeps a sound of ordinary loudness about as loud as it was. */
double eased (double drive) {
  const double g = loud (drive);
  double a = 0, b = 0;
  for (int i = 0; i < 32; i++) { const double x = .12 * std::sin ((i + .5) / 16 * std::numbers::pi), y = bent (g * x); a += x * x; b += y * y; }
  return std::sqrt (a / b);
}
struct Tables { Wave step, some, decode, bend; };
const Tables& tables() {
  static const Tables all {
    wave (curve (8193, [] (double x) { return std::abs (x) >= .5 ? 1 : 0; })),
    wave (curve (8193, [] (double x) { return x >= .4 ? 1 : 0; })),
    wave (curve (SIZE + 1, [] (double g) { return g <= 0 ? 1 : std::clamp ((decibels (g) / -DEEP - .012) / .97, 0., 1.); })), // from the detector's gain to the place. The very ends are cut off, so that rest is rest
    wave (curve (SIZE + 1, bent, REACH)) };
  return all;
}

} // namespace

std::vector<WahFilter> wahFilters (const Settings& p) {
  const int n = p["slope"] > 18 ? 2 : 1;
  const double res = p["res"], rest = p["rest"], open = p["open"];
  const auto& type = p.text ("type");
  const auto all = [n] (double q) { return std::vector<double> ((size_t) n, q); };
  if (type == "low" || type == "high") return { { type == "low" ? Type::lowpass : Type::highpass, rest, open, n == 2 ? std::vector { -5.33 + res * .5, 2.32 + res * .5 } : std::vector { FLAT + res }, loud (-.5 * res) } };
  if (type == "band") return { { Type::bandpass, rest, open, all (n == 2 ? .5 * loud (res * .75) : .7 * loud (res)), loud (2 + res * .42) } };
  if (type == "notch") return { { Type::notch, rest, open, all (.5 * loud (res * .5)), 1, 0, { 1, 2.6 } } };
  if (type == "peak") return { { Type::peaking, rest, open, all (n == 2 ? 2.2 : 1.1), loud (-.52 * res), res / n } };
  const auto third = [] (double f) { return 2440 + .47 * (f - 1090); }; // the third resonance of a mouth follows from the second
  std::vector<WahFilter> out;
  for (const auto& [a, b, level] : { std::tuple { p["f1a"], p["f1b"], 1. }, { p["f2a"], p["f2b"], .8 }, { third (p["f2a"]), third (p["f2b"]), .35 } })
    out.push_back ({ Type::bandpass, a, b, all (n == 2 ? 2 * loud (res * .5) : 3 * loud (res * .6)), level * loud (6 + res * .3) });
  return out;
}
double wahReach (const Settings& p, double L) {
  const double x = std::pow (std::clamp ((L - p["start"]) / std::max (3., p["full"] - p["start"]), 0., 1.), std::pow (4., -p["bend"]));
  return p.is ("mode", "follow") ? x : 1 - p["dyn"] * (1 - x);
}

/* What one filter does to a frequency. */
static std::complex<double> answer (Type type, double f0, double gain, double q, double rate, double f) {
  const bool low = type == Type::lowpass, high = type == Type::highpass;
  const double w0 = 2 * std::numbers::pi * f0 / rate, c = std::cos (w0), k = std::sin (w0) / 2 / (low || high ? loud (q) : q), A = std::pow (10., gain / 40), h = high ? 1 + c : 1 - c;
  const std::array<double, 3> b = low || high ? std::array { h / 2, high ? -h : h, h / 2 } : type == Type::bandpass ? std::array { k, 0., -k } : type == Type::notch ? std::array { 1., -2 * c, 1. } : std::array { 1 + k * A, -2 * c, 1 - k * A };
  const double e = type == Type::peaking ? k / A : k;
  const auto z = std::polar (1., -2 * std::numbers::pi * f / rate), zz = z * z;
  return (b[0] + b[1] * z + b[2] * zz) / (1 + e - 2 * c * z + (1 - e) * zz);
}
double wahDb (const Settings& p, const std::vector<WahFilter>& filters, double f, double place, double octaves, double rate) {
  std::complex<double> sum;
  for (const auto& v : filters) {
    std::complex<double> x = v.gain;
    const double at = v.rest * std::pow (v.open / v.rest, place) * std::pow (2., octaves);
    for (size_t k = 0; k < v.q.size(); k++) x *= answer (v.type, std::min (rate * .4999, at * v.times[k]), v.boost, v.q[k], rate, f);
    sum += x;
  }
  const double lowCut = p["lowCut"], x = f / lowCut, d = (1 - x * x) * (1 - x * x) + 2 * x * x;
  const std::complex<double> above = lowCut <= LOW ? std::complex<double> (1) : std::complex<double> (-x * x * (1 - x * x) / d, x * x * std::numbers::sqrt2 * x / d); // what is above Low cut
  return 10 * std::log10 (std::norm (1. + (sum - 1.) * p["mix"] * above) + 1e-9) + p["output"];
}

namespace {

class Envelope final : public ParamEffect {
public:
  Envelope (Hand& h, const daw::Effect& saved) : ParamEffect (h, saved),
    above (filter (Type::highpass, 350, FLAT)), less (gain (-1)), trim (gain()), into (gain()), hear (both()), foot (ctx.make<Constant> (0)), sweep (h, hz (p), output) {
    body.sides (2);
    input.disconnect (dry); wait (input, true).connect (dry); // what goes past it comes as late
    // out = the sound - what is above Low cut * mix + the same, filtered, * mix
    auto& plain = both();
    above.sides (2);
    body.connect (above).connect (less).connect (plain);
    body.connect (plain); wait (plain, true).connect (trim).connect (wet);
    into.connect (trim);
    // what it reacts to
    Node* last = nullptr;
    for (size_t i = 0; i < 4; i++) {
      auto& f = filter (i < 2 ? Type::highpass : Type::lowpass, 350, decibels (i % 2 == 0 ? .5412 : 1.3066)); // 24 decibels an octave
      f.sides (2);
      cuts[i] = &f;
      if (last) last->connect (f);
      last = &f;
    }
    last->connect (hear);
    body.connect (*cuts[0]);
    // where the filter is, for each side
    foot.offset.aimed = 0; foot.start (ctx.now());
    auto& idle = gain (0);
    idle.connect (output);
    for (auto*& w : where) { w = &gain(); foot.connect (*w); w->connect (idle); }
    sweep.watch();
  }
  bool active() const override { return on && (p["mix"] > 0 || std::abs (p["output"]) > .01); }
  void show (Glass::Now& to) noexcept override {
    ear (to, hear);
    for (size_t i = 0; i < 2; i++) to.values[i] = last (*where[i]);
    to.values[2] = sweep.seen().turn;
  }
  Node* solo() override { return &hear; }
  double tail() const override { return .3 + 2 / p["lowCut"]; }
  bool widens() const override { return engaged() && sides() == 2; }

  void follow (const Clock& c) override {
    clock = c;
    sweep.setSpeed (hz (p));
    double turns = sweep.speed() * c.pos;
    if (walk) { turns = 0; walk (c.pos, [&] (const Settings& s, double dt) { turns += hz (s) * dt; }); }
    sweep.align (c, turns);
  }

  void apply() override {
    const double low = std::min (p["low"], p["high"]), high = std::max (p["low"], p["high"]);
    for (size_t i = 0; i < 2; i++) aim (cuts[i]->frequency, low <= LOW ? 0 : low); // at the very ends a filter lets everything through as it is
    for (size_t i = 2; i < 4; i++) aim (cuts[i]->frequency, high >= HIGH ? ctx.rate / 2 : std::min (high, ctx.rate * .49));
    if (! lane || lane->shape != shape()) build(); else turn();
    aim (foot.offset, p.is ("mode", "pedal") ? p["pedal"] : 0);
    // Wobble
    const bool straight = p.is ("shape", "triangle");
    sweep.setSpeed (hz (p));
    if (! wobble && (p["wobble"] > 0 || moves ({ "wobble" }))) { wobble = &gain (0); sweep.tap().output->connect (*wobble); for (auto* w : where) wobble->connect (*w); }
    if (straight != sweep.straight) { sweep.straight = straight; sweep.setAll(); }
    if (wobble) aim (wobble->gain, p["wobble"] / 2);
    filters();
    aim (above.frequency, p["lowCut"] <= LOW ? 0 : p["lowCut"]);
    aim (less.gain, -p["mix"]); aim (into.gain, p["mix"]); aim (trim.gain, loud (p["output"]));
  }

private:
  // ---------- how far it is open
  /* What works out the place, for both sides together or for one. */
  struct Part {
    Gain *scale, *gate, *fade;
    Shaper* map;
    std::unique_ptr<Follower> det, slow; // `slow`: how loud it has been on the whole, for hits
    Gain *loud = nullptr, *count = nullptr, *held = nullptr; // of the switch
    Group ones; double built = 0; Hand::Work next;
  };
  struct Lane {
    std::string shape;
    std::array<double, 4> rule { NAN, NAN, NAN, NAN };
    std::vector<std::unique_ptr<Part>> parts;
    Group blocks;
  };
  std::string shape() const { return p.text ("mode") + ',' + p.text ("link"); }
  double hz (const Settings& s) const { return s.is ("sync", "tempo") ? 1 / (SWEEP_NOTES[(size_t) whole (s["note"])].quarters * clock.beat) : s["rate"]; }
  int sides() const { return p.is ("link", "apart") || p["spread"] > 0 || moves ({ "spread" }) ? 2 : 1; }
  /* Holds back what comes from a block for as long as Drive takes. */
  Node& wait (Node& from, bool two) { auto& d = two ? wide (.05) : delay (.05); d.time.set (held); return from.connect (d); }

  /* The one before plays on until this one has found its level. */
  void build() {
    const double t = hand.now();
    const auto old = lane;
    const bool apart = p.is ("link", "apart"), switched = ! p.is ("mode", "follow"), hits = p.is ("mode", "hits");
    const auto& T = tables();
    lane = std::make_shared<Lane>();
    lane->shape = shape();
    Group blocks;
    {
      const Gather gather (ctx, blocks);
      if (! p.is ("mode", "pedal")) {
        auto& start = both();
        auto& ears = ctx.make<Splitter>();
        start.connect (ears);
        for (int i = 0; i < (apart ? 2 : 1); i++) {
          auto& x = *lane->parts.emplace_back (std::make_unique<Part>());
          x.scale = &gain(); x.map = &ctx.make<Shaper>(); x.gate = &gain (switched ? 0 : 1); x.fade = &gain();
          x.scale->connect (*x.map).connect (*x.gate);
          x.det = std::make_unique<Follower> (hand, false, x.scale, x.gate);
          const auto feed = [&] (Node& to) { if (apart) ears.connect (to, i); else start.connect (to); };
          feed (x.det->input);
          if (switched) {
            x.loud = &gain (0); x.count = &gain(); x.held = &gain();
            x.count->sides (1);
            if (hits) {
              x.slow = std::make_unique<Follower> (hand);
              feed (x.slow->input);
              auto& even = gain (0);
              x.slow->output.connect (even.gain); x.det->level.connect (even).connect (*x.loud);
            } else x.det->level.connect (*x.loud);
            x.loud->connect (ctx.make<Shaper> (T.step)).connect (*x.count);
            x.held->connect (ctx.make<Shaper> (T.some)).connect (x.gate->gain);
          }
          x.det->output.connect (ctx.make<Shaper> (T.decode)).connect (*x.fade);
          for (int k = 0; k < 2; k++) if (! apart || k == i) x.fade->connect (*where[(size_t) k]);
        }
        hear.connect (start);
      }
      turn (true);
    }
    lane->blocks = std::move (blocks);
    if (! old || t - born < .05) { // nothing has come through yet, but the detector takes a few milliseconds to begin
      for (const auto& x : lane->parts) { auto& g = x->fade->gain; g.setAt (0, t); g.setAt (0, t + .01); g.lineTo (1, t + .012); }
      if (old) drop (*old);
      return;
    }
    const double when = t + (lane->parts.empty() ? 0 : .1);
    for (const auto* l : { lane.get(), old.get() }) {
      const double to = l == lane.get() ? 1 : 0;
      for (const auto& x : l->parts) { auto& g = x->fade->gain; g.cancel (t); g.setAt (1 - to, t); g.setAt (1 - to, when); g.lineTo (to, when + .04); }
    }
    hand.after (.25, [this, old] { drop (*old); });
  }
  void drop (Lane& l) {
    for (auto& x : l.parts) { Hand::forget (x->next); ctx.retire (std::move (x->ones)); }
    l.parts.clear();
    ctx.retire (std::move (l.blocks));
  }
  /* How long the switch stays on. The filter before goes on until the new one has heard as much, and only then comes the next. */
  void hold (Part& x, bool first) {
    if (x.next) return;
    const double seconds = x.built = p["hold"];
    Group made;
    {
      const Gather gather (ctx, made);
      auto all = std::make_shared<Sample>();
      all->rate = ctx.rate;
      all->sides.emplace_back ((size_t) std::max (1., std::floor (seconds * ctx.rate + .5)), 1.f);
      auto& node = ctx.make<Convolver> (std::move (all), false);
      node.sides (1);
      x.count->connect (node).connect (*x.held);
    }
    auto old = std::make_shared<Group> (std::exchange (x.ones, std::move (made)));
    if (first) return;
    x.next = hand.after (seconds + .01, [this, &x, old] { x.next = nullptr; ctx.retire (std::move (*old)); if (x.built != p["hold"]) hold (x, false); });
  }
  void turn (bool first = false) {
    const bool follows = p.is ("mode", "follow");
    const double start = p["start"], top = std::max (p["full"], start + 3);
    const std::array<double, 4> rule { start, top, p["bend"], follows ? -1 : p["dyn"] };
    const bool fresh = rule != lane->rule;
    lane->rule = rule;
    if (lane->parts.empty()) return;
    Wave table;
    if (fresh) table = wave (curve (SIZE + 1, [&] (double x) {
      if (x <= 0) return follows ? 0 : loud (BASE + (TOP - BASE) * (1 - p["dyn"]));
      return loud (BASE + (TOP - BASE) * wahReach (p, top + decibels (x))) * (follows ? std::min (1., x / loud (start - top)) : 1);
    }));
    for (auto& y : lane->parts) {
      auto* const x = y.get();
      if (fresh && first) { x->map->setCurve (table); x->scale->gain.set (loud (-top)); }
      else if (fresh) hand.at ([l = std::weak_ptr (lane), x, table, top] { if (const auto here = l.lock(); here && ! here->parts.empty()) { x->map->setCurve (table); x->scale->gain.set (loud (-top)); } });
      x->det->set ({ BASE, 20, 0, std::clamp (p["attack"] * .6, .001, 1.), std::min (p["release"], 1.) }); // the times to ask for, measured
      if (! x->loud) continue;
      const double most = .5 / loud (start) / (x->slow ? 2 : 1);
      if (first) { x->loud->gain.set (most); x->loud->gain.aimed = most; } else aimNew (x->loud->gain, most);
      if (x->slow) x->slow->set ({ start, 20, 0, .03, .12 });
      if (first) hold (*x, true);
      else if (x->built != p["hold"]) hand.at ([this, l = std::weak_ptr (lane), x] { if (const auto here = l.lock(); here && ! here->parts.empty() && x->built != p["hold"]) hold (*x, false); });
    }
  }

  // ---------- the filter
  struct Voice { Gain *far, *level; std::vector<Biquad*> stages; };
  struct Unit { Gain *clean, *hot, *cool; std::vector<Voice> voices; }; // for a side, or for both
  struct Body { std::string plan; std::vector<Unit> units; Gain* fade; Group blocks; };
  std::shared_ptr<Body> make (const std::string& plan) {
    auto made = std::make_shared<Body>();
    made->plan = plan;
    const int n = sides();
    const bool before = p.is ("place", "before");
    Group blocks;
    {
      const Gather gather (ctx, blocks);
      auto &in = both(), &out = both();
      made->fade = &gain();
      Splitter* const split = n == 2 ? &ctx.make<Splitter>() : nullptr;
      Merger* const join = n == 2 ? &ctx.make<Merger>() : nullptr;
      if (split) in.connect (*split);
      for (int s = 0; s < n; s++) {
        auto &from = gain(), &start = gain(), &mid = gain(), &end = gain();
        auto& u = made->units.emplace_back (Unit { &gain(), &gain (0), &gain (0), {} });
        auto& shaper = ctx.make<Shaper> (tables().bend, 4);
        if (n == 1) shaper.sides (2);
        if (split) split->connect (from, s); else in.connect (from);
        // Drive, before or after: the straight way beside the bent one, which is as late
        auto &a = before ? from : mid, &b = before ? start : end;
        a.connect (*u.clean); wait (*u.clean, n == 1).connect (b); a.connect (*u.hot).connect (shaper).connect (*u.cool).connect (b);
        if (before) mid.connect (end); else from.connect (start);
        for (const auto& f : wahFilters (p)) {
          Voice v { &gain (0), &gain (0), {} };
          where[(size_t) s]->connect (*v.far);
          Node* at = &start;
          for (size_t k = 0; k < f.q.size(); k++) {
            auto& x = ctx.make<Biquad> (f.type);
            if (n == 1) x.sides (2);
            v.far->connect (x.detune);
            at = &at->connect (x);
            v.stages.push_back (&x);
          }
          at->connect (*v.level).connect (mid);
          u.voices.push_back (std::move (v));
        }
        if (join) end.connect (*join, 0, s); else end.connect (out);
      }
      if (join) join->connect (out);
      out.connect (*made->fade).connect (into);
      above.connect (in);
    }
    made->blocks = std::move (blocks);
    return made;
  }
  void filters() {
    const auto plan = p.text ("type") + ',' + std::to_string ((int) p["slope"]) + ',' + p.text ("place") + ',' + std::to_string (sides());
    const auto old = now;
    const bool first = ! old || old->plan != plan;
    if (first) {
      const double t = hand.now();
      now = make (plan);
      if (old) {
        auto &g = now->fade->gain, &o = old->fade->gain;
        g.set (0); g.toward (1, t + .006, .012); o.cancel (t); o.toward (0, t + .006, .012);
        hand.after (.15, [this, old] { ctx.retire (std::move (old->blocks)); });
      }
    }
    const auto to = [&] (Param& x, double v) { if (first) { x.set (v); x.aimed = v; } else aimNew (x, v); };
    const double hot = std::clamp (p["drive"] / 2, 0., 1.), most = ctx.rate * .49;
    const auto list = wahFilters (p);
    for (size_t s = 0; s < now->units.size(); s++) {
      auto& u = now->units[s];
      const double side = now->units.size() == 2 ? std::pow (2., ((double) s - .5) * p["spread"]) : 1;
      to (u.clean->gain, 1 - hot); to (u.hot->gain, loud (p["drive"]) / REACH); to (u.cool->gain, hot * eased (p["drive"]));
      for (size_t i = 0; i < u.voices.size(); i++) {
        const auto& f = list[i];
        auto& v = u.voices[i];
        to (v.far->gain, 1200 * std::log2 (f.open / f.rest)); to (v.level->gain, f.gain);
        for (size_t k = 0; k < v.stages.size(); k++) { auto& x = *v.stages[k]; to (x.frequency, std::min (most, f.rest * side * f.times[k])); to (x.q, f.q[k]); if (f.type == Type::peaking) to (x.gain, f.boost); }
      }
    }
  }
  /* Listens to the other track if there is one, or else to this one. */
  void keyed() override {
    if (keyNode && own) { body.disconnect (*cuts[0]); keyIn.connect (*cuts[0]); own = false; }
    else if (! keyNode && ! own) { keyIn.disconnect (*cuts[0]); body.connect (*cuts[0]); own = true; }
  }

  Biquad& above;
  Gain &less, &trim, &into, &hear;
  Constant& foot;                // the pedal
  std::array<Gain*, 2> where {}; // what goes in here is how far it is open on each side
  std::array<Biquad*, 4> cuts {};
  Sweep sweep;
  Gain* wobble = nullptr;
  std::shared_ptr<Lane> lane;
  std::shared_ptr<Body> now;
  bool own = true;
};

} // namespace
std::unique_ptr<Effect> makeEnvelope (Hand& h, const daw::Effect& e) { return std::make_unique<Envelope> (h, e); }
} // namespace daw::fx
