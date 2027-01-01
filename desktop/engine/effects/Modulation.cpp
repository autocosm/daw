/* Phaser, flanger and chorus: effects moved by a slow wave: src/modulation.js.

   A feedback loop can be no shorter than 128 samples, which is too slow for a phaser or a short flanger. Both are therefore built from
   the sum that the loop comes to; `sections` and Flanger::build say how. */
#include "Curves.h"
#include "Kinds.h"
#include "Sweep.h"

#include <complex>

namespace daw::fx {

const std::array<Note, 13> SWEEP_NOTES { { { "8/1", 32 }, { "4/1", 16 }, { "2/1", 8 }, { "1/1", 4 }, { "1/2 dot", 3 }, { "1/2", 2 }, { "1/4 dot", 1.5 }, { "1/4", 1 }, { "1/8 dot", .75 }, { "1/4 trip", 2. / 3 }, { "1/8", .5 }, { "1/8 trip", 1. / 3 }, { "1/16", .25 } } };

namespace { constexpr double TURN = 2 * std::numbers::pi; }

Sweep::Sweep (Hand& h, double hz, Node& out) : hand (h) {
  auto& ctx = h.ctx;
  auto& idle = ctx.make<Gain> (0);
  idle.connect (out);
  static const std::vector<float> one { 0, 1 }, none { 0, 0 };
  waves = { &ctx.make<Oscillator> (Periodic::Shape::sine, hz), &ctx.make<Oscillator> (std::make_shared<const Periodic> (ctx.rate, one, none, false), hz) };
  mark = { ctx.now(), 0, hz };
  for (auto* w : waves) { w->connect (idle); w->start (mark.t); }
}

Sweep::Tap& Sweep::tap (double offset, bool onlySine) {
  auto& ctx = hand.ctx;
  auto& t = *taps.emplace_back (std::make_unique<Tap> (Tap { offset, &ctx.make<Gain>(), { &ctx.make<Gain> (0), &ctx.make<Gain> (0) } }));
  for (size_t i = 0; i < 2; i++) waves[i]->connect (*t.mix[i]);
  if (onlySine) for (auto* g : t.mix) g->connect (*t.output);
  else {
    static const Wave bend = wave (curve (4097, [] (double x) { return std::asin (std::clamp (x, -1., 1.)) * 2 / std::numbers::pi; })); // makes a triangle wave of a sine
    auto& sum = ctx.make<Gain>();
    t.sine = &ctx.make<Gain>(); t.triangle = &ctx.make<Gain> (0);
    for (auto* g : t.mix) g->connect (sum);
    sum.connect (*t.sine).connect (*t.output);
    sum.connect (ctx.make<Shaper> (bend)).connect (*t.triangle).connect (*t.output);
  }
  set (t);
  return t;
}
void Sweep::set (Tap& t) {
  const auto put = [&] (Param& p, double v) { if (t.first) { p.set (v); p.aimed = v; } else hand.aim (p, v, .008); };
  const double a = turnsOf (shift + t.offset) * TURN;
  put (t.mix[0]->gain, std::cos (a)); put (t.mix[1]->gain, std::sin (a));
  if (t.sine) { put (t.sine->gain, straight ? 0 : 1); put (t.triangle->gain, straight ? 1 : 0); }
  t.first = false;
}
Sweep::Place Sweep::seen() const noexcept {
  if (! eyes[0]) return {};
  const auto &s = eyes[0]->output->pull(), &c = eyes[1]->output->pull();
  const auto at = [&] (int i) { return std::atan2 (s.silent ? 0.f : s.side (0)[i], c.silent ? 0.f : c.side (0)[i]) / (float) TURN; };
  const float a = at (0), b = at (QUANTUM - 1), d = b - a;
  return { b < 0 ? b + 1 : b, (float) ((d - std::round (d)) * hand.ctx.rate / (QUANTUM - 1)) };
}
void Sweep::setSpeed (double hz) {
  if (hz == mark.hz) return;
  const double t = std::max (hand.now(), mark.t);
  mark = { t, at (t), hz };
  for (auto* w : waves) w->frequency.setAt (hz, t);
}
void Sweep::align (const Clock& c, double turns) { shift = turns - at (std::max (c.t0, mark.t)) - mark.hz * std::min (0., c.t0 - mark.t); setAll(); }

namespace {

/* What the three have in common: the wave, its speed, and leaving everything below Low cut untouched. An effect works between `high` and
   `wet`, in a part made by `build`. Settings that change how it is wired swap that part for a new one. */
class Modulation : public ParamEffect {
public:
  Modulation (Hand& h, const daw::Effect& saved) : ParamEffect (h, saved),
    high (filter (Biquad::Type::highpass, 350, FLAT)), sweep (h, hz (p), output) {
    sweep.watch();
    high.sides (2); body.sides (2); // a mono sound fills both sides
    body.connect (high).connect (gain (-1)).connect (wet);
    body.connect (wet); // with the one before, the part below the cut
  }
  bool active() const override { return on && p["mix"] > 0; }
  void show (Glass::Now& to) noexcept override { to.values[0] = sweep.seen().turn; }
  bool widens() const override { return engaged() && (p["stereo"] > .5 || moves ({ "stereo" })); }

  void follow (const Clock& c) override {
    clock = c;
    sweep.setSpeed (hz (p));
    double turns = sweep.speed() * c.pos;
    if (walk) { turns = 0; walk (c.pos, [&] (const Settings& s, double dt) { turns += hz (s) * dt; }); }
    sweep.align (c, turns);
  }

  void apply() override {
    const auto now = plan();
    const bool straight = p.is ("shape", "triangle");
    sweep.setSpeed (hz (p));
    if (straight != sweep.straight) { sweep.straight = straight; sweep.setAll(); }
    aim (high.frequency, p["lowCut"]);
    if (now != planned || ! part) {
      const auto old = part;
      const double t = hand.now();
      planned = now;
      Group blocks;
      {
        const Gather gather (ctx, blocks);
        part = build();
        part->fade = &gain (old ? 0 : 1);
        part->output->connect (*part->fade).connect (wet);
        high.connect (*part->input);
      }
      part->blocks = std::move (blocks);
      if (old) {
        part->fade->gain.toward (1, t, .015); old->fade->gain.cancel (t); old->fade->gain.toward (0, t, .015);
        hand.after (.15, [this, old] { for (auto* x : old->taps) sweep.drop (*x); old->taps.clear(); ctx.retire (std::move (old->blocks)); });
      }
    }
    part->set();
    part->done = true;
  }

protected:
  struct Part {
    Node *input = nullptr, *output = nullptr;
    Gain* fade = nullptr;
    std::vector<Sweep::Tap*> taps;
    std::function<void()> set;
    bool done = false;
    Group blocks;
  };
  using PartPtr = std::shared_ptr<Part>;
  virtual PartPtr build() = 0;
  virtual std::string plan() const { return {}; }
  double hz (const Settings& s) const { return s.is ("sync", "tempo") ? 1 / (SWEEP_NOTES[(size_t) whole (s["note"])].quarters * clock.beat) : s["rate"]; }
  /* How much of the plain and of the worked sound: the plain stays full up to half way. */
  std::array<double, 2> parts() const { const double m = p["mix"]; return { std::min (1., 2 - 2 * m), std::min (1., 2 * m) }; }
  /* Plain, worked, feedback. The feedback fades out as Mix nears nothing, so that nothing is left of the effect there. */
  struct Loop { double d, m, g; };
  Loop loop() const { const auto [d, m] = parts(); return { d, m, p["feedback"] * m }; }
  void to (Param& x, double v) { if (part->done) aim (x, v); else { x.set (v); x.aimed = v; } }
  void turn (Sweep::Tap& t, double offset) { t.offset = offset; sweep.set (t); }

  Biquad& high;
  Sweep sweep;
  std::string planned;
  PartPtr part;
};

/* A loop's level: with feedback some frequencies grow and others shrink. This evens it out, half way between keeping the whole equally
   loud and keeping the lows equally loud. */
double even (double d, double m, double g) { const double x = m + d * g; return 1 / std::sqrt (std::sqrt (d * d + x * x / (1 - g * g)) * (d + m) / (1 - g)); }

// ---------- phaser

/* A phaser is a row of stages, each A = (w - s) / (w + s) for the frequency w being swept, mixed with the plain sound and fed back:
   (d + m A^n) / (1 - g A^n). Above and below the line this factors into pairs of stages, each a quadratic in s/w. So every pair is one
   resonant filter whose frequency is a fixed multiple of w: no loop is needed, and moving all the filters together by the same number of
   semitones sweeps w. Gives, for each pair, that multiple, the filter's Q, and how much of the sound to pass straight, through a low-pass
   and through a band-pass with that frequency and Q. */
struct Section { double ratio, q, straight, band, low; };
std::vector<Section> sections (int n, double d, double m, double g) {
  d = std::max (d, 1e-6);
  using Three = std::array<double, 3>;
  const auto pair = [] (double r, double angle) { const double c = r * std::cos (angle); return Three { 1 + 2 * c + r * r, 2 * (1 - r * r), 1 - 2 * c + r * r }; }; // of s², s and 1
  const double zr = std::pow (m / d, 1. / n), pr = std::pow (std::abs (g), 1. / n), scale = std::pow (d, 2. / n), pi = std::numbers::pi;
  std::vector<Section> out;
  for (int k = 0; k < n / 2; k++) {
    Three top = pair (zr, pi * (2 * k + 1) / n);
    for (auto& x : top) x *= scale;
    const auto [p2, p1, p0] = g < 0 ? pair (pr, pi * (2 * k + 1) / n) : k ? pair (pr, TURN * k / n) : Three { 1 - pr * pr, 2 * (1 + pr * pr), 1 - pr * pr };
    const double straight = top[0] / p2;
    out.push_back ({ std::sqrt (p0 / p2), std::sqrt (p0 * p2) / p1, straight, (top[1] - straight * p1) / p1, (top[2] - straight * p0) / p0 });
  }
  return out;
}

class Phaser final : public Modulation {
public:
  using Modulation::Modulation;
  double tail() const override {
    const auto [d, m, g] = loop();
    double most = 0;
    for (const auto& s : sections (stages(), d, m, g)) most = std::max (most, 4 * std::max (s.q, 1.) / (s.ratio * std::min (p["low"], p["high"])));
    return .1 + 2 / p["lowCut"] + most;
  }
private:
  int stages() const { return (int) p["stages"]; }
  std::string plan() const override { return p.text ("stages"); }
  PartPtr build() override {
    struct Pair { Biquad *low, *band; Gain *straight, *lowGain, *bandGain; };
    struct Side { Gain *level, *depth; Sweep::Tap* tap; std::vector<Pair> chain; };
    auto x = std::make_shared<Part>();
    auto& in = ctx.make<Splitter>();
    auto& out = ctx.make<Merger>();
    auto& middle = ctx.make<Constant>();
    middle.start (0);
    std::array<Side, 2> sides;
    const int n = stages();
    for (int side = 0; side < 2; side++) {
      auto& s = sides[(size_t) side];
      s.tap = &sweep.tap(); s.depth = &gain (0);
      auto& move = gain (1);
      s.tap->output->connect (*s.depth).connect (move); middle.connect (move); // in hundredths of a semitone from 1 kHz
      Node* from = s.level = &gain (1);
      in.connect (*from, side);
      for (int i = 0; i < n / 2; i++) {
        const Pair a { &filter (Biquad::Type::lowpass), &filter (Biquad::Type::bandpass), &gain (1), &gain (0), &gain (0) };
        auto& sum = gain (1);
        move.connect (a.low->detune); move.connect (a.band->detune);
        from->connect (*a.straight).connect (sum);
        from->connect (*a.low).connect (*a.lowGain).connect (sum);
        from->connect (*a.band).connect (*a.bandGain).connect (sum);
        from = &sum;
        s.chain.push_back (a);
      }
      from->connect (out, 0, side);
      x->taps.push_back (s.tap);
    }
    x->input = &in; x->output = &out;
    x->set = [this, sides, &middle, n] {
      const auto [d, m, g] = loop();
      const auto all = sections (n, d, m, g);
      const double k = even (d, m, g);
      to (middle.offset, 600 * std::log2 (p["low"] * p["high"] / 1e6));
      turn (*sides[1].tap, p["stereo"] / 360);
      for (const auto& s : sides) to (s.depth->gain, 600 * std::log2 (p["high"] / p["low"]));
      for (const auto& s : sides) {
        to (s.level->gain, k);
        for (size_t i = 0; i < all.size(); i++) {
          const auto& a = s.chain[i];
          const auto& y = all[i];
          to (a.low->frequency, 1000 * y.ratio); to (a.band->frequency, 1000 * y.ratio);
          to (a.low->q, decibels (y.q)); to (a.band->q, y.q);
          to (a.straight->gain, y.straight); to (a.lowGain->gain, y.low); to (a.bandGain->gain, y.band);
        }
      }
    };
    return x;
  }
};

// ---------- flanger

class Flanger final : public Modulation {
public:
  using Modulation::Modulation;
  double tail() const override { // as long as the feedback takes to fall 100 decibels, and once through the long delays
    const double most = std::max (p["near"], p["far"]), g = std::abs (loop().g);
    return .1 + 2 / p["lowCut"] + most * (16 + (g > .001 ? std::log (1e-5) / std::log (g) : 0));
  }
private:
  /* The loop 1 / (1 - x), where x is the delay times the feedback, equals (1 + x)(1 + x²)(1 + x⁴)(1 + x⁸) / (1 - x¹⁶). Each power is one
     longer delay, so only the last is a loop, sixteen times as long, and that is never too short. */
  PartPtr build() override {
    struct Power { Gain* gain; int n; };
    struct Side { Gain *line, *bend, *level, *plain, *worked; Sweep::Tap* tap; std::vector<Power> powers; };
    auto x = std::make_shared<Part>();
    auto& in = ctx.make<Splitter>();
    auto& out = ctx.make<Merger>();
    auto &base = ctx.make<Constant>(), &one = ctx.make<Constant>();
    auto& early = gain (-LOOP_LAG / ctx.rate);
    base.start (0); one.start (0); one.connect (early);
    static const Wave square = wave (curve (1025, [] (double v) { return v * v; }));
    std::array<Side, 2> sides;
    for (int side = 0; side < 2; side++) {
      auto& s = sides[(size_t) side];
      s.tap = &sweep.tap();
      s.line = &gain (0); s.bend = &gain (0); s.level = &gain (1);
      auto& time = gain (1); // seconds
      s.tap->output->connect (*s.line).connect (time); s.tap->output->connect (ctx.make<Shaper> (square)).connect (*s.bend).connect (time); base.connect (time);
      const auto late = [&] (int n) -> DelayLine& { auto& d = wide (.017 * n); auto& by = gain (n); time.connect (by); by.connect (d.time); return d; };
      in.connect (*s.level, side);
      Node* from = &gain (1);
      s.level->connect (*from);
      auto& round = late (16);
      auto& again = gain (0);
      early.connect (round.time);
      from->connect (round).connect (again).connect (*from);
      s.powers.push_back ({ &again, 16 });
      for (const int n : { 8, 4, 2, 1 }) {
        auto &d = late (n);
        auto &g = gain (0), &sum = gain (1);
        from->connect (sum); from->connect (d).connect (g).connect (sum);
        s.powers.push_back ({ &g, n });
        from = &sum;
      }
      s.plain = &gain (1); s.worked = &gain (0);
      auto& behind = late (1);
      from->connect (*s.plain).connect (out, 0, side);
      from->connect (behind).connect (*s.worked).connect (out, 0, side);
      x->taps.push_back (s.tap);
    }
    x->input = &in; x->output = &out;
    x->set = [this, sides, &base] {
      const auto [d, m, g] = loop();
      const double sign = p.is ("polarity", "minus") ? -1 : 1;
      /* The delay as c0 + c1 u + c2 u² for a wave u. Bent as far as it goes, it spends longer on the short delays, where equal steps sound larger. */
      const double c1 = (p["far"] - p["near"]) / 2, c2 = c1 / 2, c0 = (p["near"] + p["far"]) / 2 - c2;
      to (base.offset, c0);
      turn (*sides[1].tap, p["stereo"] / 360);
      for (const auto& s : sides) {
        to (s.line->gain, c1); to (s.bend->gain, c2);
        to (s.level->gain, even (d, m, g)); to (s.plain->gain, d); to (s.worked->gain, m * sign);
        for (const auto& [y, n] : s.powers) to (y->gain, std::pow (g * sign, n));
      }
    };
    return x;
  }
};

// ---------- chorus

class Chorus final : public Modulation {
public:
  using Modulation::Modulation;
  bool widens() const override { return engaged() && (voices() > 1 || moves ({ "voices" })) && (p["width"] > 0 || moves ({ "width" })); }
  double tail() const override { return .2 + 2 / p["lowCut"]; }
private:
  int voices() const { return (int) p["voices"]; }
  std::string plan() const override { return p.text ("voices"); }
  PartPtr build() override {
    struct Voice { Sweep::Tap* tap; Gain* depth; DelayLine* late; Panner* pan; };
    auto x = std::make_shared<Part>();
    auto &in = gain (1), &out = gain (1), &plain = gain (1), &send = gain (1);
    auto& tone = filter (Biquad::Type::lowpass, 350, FLAT);
    std::vector<Voice> all;
    const int n = voices();
    in.connect (plain).connect (out);
    in.connect (tone).connect (send);
    for (int i = 0; i < n; i++) {
      const Voice v { &sweep.tap ((double) i / n), &gain (0), &wide (.06), &ctx.make<Panner>() };
      v.tap->output->connect (*v.depth); v.depth->connect (v.late->time);
      send.connect (*v.late).connect (*v.pan).connect (out);
      all.push_back (v);
      x->taps.push_back (v.tap);
    }
    x->input = &in; x->output = &out;
    x->set = [this, all, &plain, &send, &tone, n] {
      const auto [d, m] = parts();
      const double k = 1 / std::hypot (d, m), depth = std::min (p["depth"], p["delay"] - .0005); // no voice comes before the plain sound
      to (plain.gain, d * k); to (send.gain, m * k / std::sqrt (n)); to (tone.frequency, p["highCut"]);
      int i = 0;
      for (const auto& v : all) { to (v.late->time, p["delay"]); to (v.depth->gain, depth); to (v.pan->pan, n > 1 ? p["width"] * (2. * i / (n - 1) - 1) : 0); i++; }
    };
    return x;
  }
};

/* What is left of a loop at a frequency where its moving part does x: (d + m x) / (1 - g x), evened out, with everything below Low cut as it was. */
double looped (const Settings& p, double f, std::complex<double> x) {
  const double mix = p["mix"], d = std::min (1., 2 - 2 * mix), m = std::min (1., 2 * mix), g = p["feedback"] * m, r = f / p["lowCut"];
  const auto made = even (d, m, g) * (d + m * x) / (1. - g * x), high = -r * r / std::complex<double> (1 - r * r, std::numbers::sqrt2 * r); // a high-pass of 12 dB per octave
  return 20 * std::log10 (std::abs (1. + (made - 1.) * high) + 1e-9);
}
} // namespace

double sweepHz (const Settings& p, double beat) { return p.is ("sync", "tempo") ? 1 / (SWEEP_NOTES[(size_t) whole (p["note"])].quarters * beat) : p["rate"]; }
double sweepWave (const Settings& p, double turns) { const double s = std::sin (turns * TURN); return p.is ("shape", "triangle") ? std::asin (s) * 2 / std::numbers::pi : s; }
double sweptTo (const Settings& p, double turns) {
  const double u = sweepWave (p, turns);
  if (p.has ("stages")) return std::sqrt (p["low"] * p["high"]) * std::pow (p["high"] / p["low"], u / 2);
  const double c1 = (p["far"] - p["near"]) / 2, c2 = c1 / 2;
  return (p["near"] + p["far"]) / 2 - c2 + c1 * u + c2 * u * u;
}
double sweptDb (const Settings& p, double f, double at) {
  if (p.has ("stages")) return looped (p, f, std::polar (1., -2 * std::atan (f / at) * p["stages"]));
  return looped (p, f, (p.is ("polarity", "minus") ? -1. : 1.) * std::polar (1., -TURN * f * at));
}
std::unique_ptr<Effect> makePhaser (Hand& h, const daw::Effect& e) { return std::make_unique<Phaser> (h, e); }
std::unique_ptr<Effect> makeFlanger (Hand& h, const daw::Effect& e) { return std::make_unique<Flanger> (h, e); }
std::unique_ptr<Effect> makeChorus (Hand& h, const daw::Effect& e) { return std::make_unique<Chorus> (h, e); }
} // namespace daw::fx
