/* Distortion: the crunch of guitar amps and pedals: src/distortion.js, where the way through it is described.

     tight, lean, focus  ->  drive, first bend  ->  a cut at both ends  ->  second bend  ->  low, mid, high, top  ->  gate  ->  cabinet and mic

   Both bends run at four times the sample rate, which takes 192 samples each. A voice with one bend waits as long, so that nothing has to
   line up anew. */
#include "Curves.h"
#include "Kinds.h"

#include <array>

namespace daw::fx {
namespace {

using T = Biquad::Type;
constexpr double REACH = 8, OPEN = 20000;
constexpr int LATE = 192;

double knee (double x, double k) { return x / std::pow (1 + std::pow (std::abs (x), k), 1 / k); }
double tube (double x, double off) { const double t = std::tanh (off); return (std::tanh (x + off) - t) / (1 - t * t); } // gives way on one side first
double sign (double x) { return x > 0 ? 1 : x < 0 ? -1 : 0; }

/* `bends`: the one or two curves. `push`: decibels in front of each, and `share`: how much of Drive goes to the first. `lean`: a low shelf
   before the bend. `air`: what is above stays out of it. `low` and `high`: the cut between the two. */
struct Voice {
  std::string name;
  std::vector<double (*) (double)> bends;
  double push[2], share, leanHz, leanDb, air, low, high;
};
const std::vector<Voice> VOICES {
  { "overdrive", { [] (double x) { return .9 * knee (x, 2) + .06 * x; } }, { 0, 0 }, 1, 600, -9, 9000, 20, 6500 },
  { "crunch", { [] (double x) { return tube (x, .35); }, [] (double x) { return knee (x, 4); } }, { 0, 0 }, .6, 200, -3, 11000, 70, 8000 },
  { "lead", { [] (double x) { return tube (x, .45); }, [] (double x) { return std::tanh (x); } }, { 6, 6 }, .5, 260, -7, 8500, 140, 5200 },
  { "modern", { [] (double x) { return knee (x, 3); }, [] (double x) { return knee (x, 9); } }, { 8, 8 }, .5, 320, -14, 9500, 220, 8500 },
  { "razor", { [] (double x) { return knee (x, 12); } }, { 6, 0 }, 1, 300, -8, 7500, 20, 9500 },
  { "fuzz", { [] (double x) { const double a = x < 0 ? .75 : 1; return a * knee (x / a, 2.5); }, [] (double x) { return sign (x) * (1 - std::exp (-2.5 * std::max (0., std::abs (x) - .05))); } }, { 6, 10 }, .6, 150, 3, 6000, 40, 3800 },
  { "octave", { [] (double x) { return std::abs (knee (x, 3)) * 1.1 + .15 * x; }, [] (double x) { return knee (x, 5); } }, { 4, 4 }, .5, 250, -8, 7000, 110, 7000 },
  { "torn", { [] (double x) { return sign (x) * knee (std::max (0., std::abs (x) - .35) * 1.5, 6); } }, { 2, 0 }, 1, 200, -2, 10000, 20, 9000 },
  { "crush", { [] (double x) { return whole (knee (x, 6) * 5) / 5; } }, { 0, 0 }, 1, 200, 0, 14000, 20, 16000 } };

/* The cabinets: low cut, box, hollow, cone, edge (a bell each) and two high cuts. `loud`: by how many decibels it sounds louder than none. */
struct Bell { double hz, dB, q; };
struct Cab { const char* name; double loud, cutHz, cutQ; std::array<Bell, 4> bells; double top[2]; };
const std::array<Cab, 6> CABS { {
  { "combo", 1.9, 95, .9, { { { 150, 3, 1.3 }, { 450, -3, .8 }, { 2200, 4, 1.2 }, { 3700, 3, 2.2 } } }, { 5200, 6500 } }, // the first also stands for none
  { "radio", 3.7, 340, 1.2, { { { 700, 4, 1.2 }, { 1100, -3, 2 }, { 1900, 6, 1.6 }, { 2700, 3, 3 } } }, { 3300, 3900 } },
  { "twin", 1.9, 82, .9, { { { 125, 3, 1.2 }, { 400, -4, .8 }, { 2600, 3, 1.1 }, { 4300, 5, 2 } } }, { 6000, 7500 } },
  { "stack", 2.4, 74, 1.1, { { { 112, 5, 1.4 }, { 420, -4, .9 }, { 2300, 5, 1.1 }, { 3600, 3, 2.4 } } }, { 4700, 6000 } },
  { "bass", .6, 42, .9, { { { 85, 3, 1.1 }, { 500, -4, .8 }, { 1300, 3, 1.2 }, { 2800, 2, 1.8 } } }, { 4300, 5600 } },
  { "full", .4, 48, .7, { { { 110, 1.5, 1 }, { 600, -1.5, .7 }, { 3000, 1.5, 1 }, { 6500, 1.5, 1.4 } } }, { 11000, 14000 } } } };

struct Filter { T type; double hz, dB, q; }; // `q` in decibels for cuts

const Voice& voiceOf (const std::string& name) { for (const auto& v : VOICES) if (v.name == name) return v; return VOICES[1]; }
const Cab& cabOf (const std::string& name) { for (const auto& c : CABS) if (name == c.name) return c; return CABS[0]; }
/* The gains before the two bends. */
std::array<double, 2> gainsOf (const Settings& p, const Voice& v) { return { loud (p["drive"] * v.share + v.push[0]), loud (p["drive"] * (1 - v.share) + v.push[1]) }; }
double offOf (const Settings& p) { return p["lean"] * .9; }
/* What both bends make of a wave, given as samples over whole turns, without the filters. */
std::vector<double> bentBy (const Settings& p, const Voice& v, std::vector<double> x) {
  const auto g = gainsOf (p, v);
  for (size_t n = 0; n < v.bends.size(); n++) {
    double mean = 0;
    for (auto& y : x) { y = v.bends[n] (std::clamp (y * g[n] + (n ? 0 : offOf (p)), -REACH, REACH)); mean += y; }
    for (auto& y : x) y -= mean / (double) x.size();
  }
  return x;
}
/* The filters before the bend, after it, and of the cabinet. */
std::vector<Filter> before (const Settings& p, const Voice& v) {
  const bool clean = p["clean"] > 20;
  const double cut = std::max (p["tight"], clean ? p["clean"] : 0);
  return { { T::highpass, cut, 0, FLAT }, { T::highpass, clean ? cut : 10, 0, FLAT }, { T::lowshelf, v.leanHz, v.leanDb, 0 }, { T::peaking, p["focusFreq"], p["focus"], .8 },
    { T::lowpass, v.name == "razor" ? v.air * std::pow (2., -p["drive"] / 40) : v.air, 0, FLAT } };
}
std::vector<Filter> after (const Settings& p) { return { { T::lowshelf, p["lowFreq"], p["low"], 0 }, { T::peaking, p["midFreq"], p["mid"], p["midQ"] }, { T::highshelf, p["highFreq"], p["high"], 0 }, { T::lowpass, p["top"], 0, FLAT } }; }
std::vector<Filter> boxOf (const Settings& p) { // straight at the middle of the cone it is brighter, at its edge darker and fuller
  const auto& c = cabOf (p.text ("cab"));
  const double e = p["mic"] - .3;
  constexpr double tilt[4] { 2, 0, -5, -9 };
  std::vector<Filter> out { { T::highpass, c.cutHz, 0, decibels (c.cutQ) } };
  for (size_t i = 0; i < 4; i++) out.push_back ({ T::peaking, c.bells[i].hz, c.bells[i].dB + tilt[i] * e, c.bells[i].q });
  out.push_back ({ T::lowpass, c.top[0] * std::pow (2., -.9 * e), 0, -.5 }); out.push_back ({ T::lowpass, c.top[1] * std::pow (2., -.9 * e), 0, FLAT });
  return out;
}

class Distortion final : public ParamEffect {
public:
  Distortion (Hand& h, const daw::Effect& saved) : ParamEffect (h, saved),
    tights { &filter (T::highpass, 40, FLAT), &filter (T::highpass, 10, FLAT) }, shelf (filter (T::lowshelf, 200, 0)), focus (filter (T::peaking, 900, .8)), air (filter (T::lowpass, 11000, FLAT)),
    gain1 (gain (1 / REACH)), gain2 (gain (1 / REACH)), bend1 (bend()), bend2 (bend()), off (ctx.make<Constant> (0)),
    gap { &filter (T::highpass, 70, FLAT), &filter (T::lowpass, 8000, FLAT) }, pass (wait (LATE)), join (gain (1)),
    low (filter (T::lowshelf, 140, 0)), mid (filter (T::peaking, 700, .9)), high (filter (T::highshelf, 3200, 0)), top (filter (T::lowpass, OPEN, FLAT)),
    gate (gain (1)), even (gain (1)), swap (gain (1)), out (gain (1)), bare (gain (1)), boxed (gain (0)),
    late (wait (2 * LATE)), under { &filter (T::lowpass, 20, FLAT), &filter (T::lowpass, 20, FLAT) }, lows (gain (0)), through (gain (0)) {
    // before the bend
    off.offset.aimed = 0;
    off.start (0);
    off.connect (bend1);
    row ({ &body, tights[0], tights[1], &shelf, &focus, &air, &gain1, &bend1, gap[0], gap[1] });
    gain2.connect (bend2); // the second bend, or a wait as long
    // after it
    row ({ &join, &filter (T::highpass, 18, FLAT), &low, &mid, &high, &top, &gate }); // what leans has its middle elsewhere
    box[0] = &filter (T::highpass, 80, 0);
    for (size_t i = 1; i < 5; i++) box[i] = &filter (T::peaking, 1000, 1);
    box[5] = &filter (T::lowpass, 6000, 0); box[6] = &filter (T::lowpass, 8000, FLAT);
    for (size_t i = 0; i < 6; i++) box[i]->connect (*box[i + 1]);
    row ({ box[6], &boxed, &even });
    row ({ &gate, &bare, &even, &swap, &out, &wet });
    // what goes past it: clean lows, the dry part of Mix, and all of it when it is off
    body.connect (late);
    row ({ under[0], under[1], &lows, &out });
    late.connect (through).connect (wet);
    input.disconnect (dry);
    input.connect (wait (2 * LATE)).connect (dry);
  }
  bool active() const override { return on && p["mix"] > 0; }
  void show (Glass::Now& to) noexcept override { ear (to, gain1); } // the sound as it meets the bend, an eighth as loud
  double tail() const override { return .5; }

  void apply() override {
    const auto& v = voiceOf (p.text ("voice"));
    const bool cab = ! p.is ("cab", "none"), clean = p["clean"] > 20;
    if (voice != v.name) { // the curves cannot glide, so it is quiet for a moment while they change
      const bool first = voice.empty();
      const double t = hand.now();
      voice = v.name;
      if (first || t - born < .05) change();
      else {
        swap.gain.cancel (t); swap.gain.toward (0, t, .004); swap.gain.toward (1, t + .045, .006);
        hand.after (.025, [this] { change(); });
      }
    }
    // the side ways are only joined when they are needed
    if ((cab || moves ({ "cab" })) && ! hasBox) { hasBox = true; gate.connect (*box[0]); }
    if ((clean || moves ({ "clean" })) && ! hasLows) { hasLows = true; late.connect (*under[0]); }

    // before the bend
    const double cut = std::max (p["tight"], clean ? p["clean"] : 0);
    const auto set = [&] (std::initializer_list<Biquad*> nodes, const std::vector<Filter>& as) { size_t i = 0; for (auto* n : nodes) this->set (*n, as[i++]); };
    set ({ tights[0], tights[1], &shelf, &focus, &air }, before (p, v));
    // after it
    set ({ &low, &mid, &high, &top }, after (p));
    if (cab) { const auto now = boxOf (p); for (size_t i = 0; i < box.size(); i++) this->set (*box[i], now[i]); }
    aimNew (gap[0]->frequency, v.low); aimNew (gap[1]->frequency, std::min (v.high, ctx.rate * .49));
    const auto g = gainsOf (p, v);
    aimNew (gain1.gain, g[0] / REACH); aimNew (gain2.gain, g[1] / REACH); aimNew (off.offset, offOf (p) / REACH, .04);
    aimNew (bare.gain, cab ? 0 : 1); aimNew (boxed.gain, cab ? loud (-cabOf (p.text ("cab")).loud) : 0);
    if (clean) for (auto* f : under) aimNew (f->frequency, cut);
    aimNew (lows.gain, clean ? 1 : 0);
    aimNew (even.gain, balance (v)); aimNew (out.gain, loud (p["level"]) * std::pow (p["mix"], .75)); aimNew (through.gain, std::pow (1 - p["mix"], .75)); // between what keeps the clean lows even and what keeps the crunch as loud
    watch();
  }

private:
  Shaper& bend() { return ctx.make<Shaper> (nullptr, 4); }
  DelayLine& wait (int samples) { return delay (.05, samples / ctx.rate); }
  void set (Biquad& n, const Filter& f) {
    aimNew (n.frequency, std::min (f.hz, ctx.rate * .49));
    const bool shelving = f.type == T::lowshelf || f.type == T::highshelf;
    if (shelving || f.type == T::peaking) aimNew (n.gain, f.dB);
    if (! shelving) aimNew (n.q, f.q);
  }
  /* Keeps a sound that dies away from medium loud about as loud as it was, whatever the drive. */
  double balance (const Voice& v) const {
    double was = 0, now = 0;
    for (const double k : { 1., .5, .25, .12 }) {
      std::vector<double> x (48);
      for (size_t i = 0; i < 48; i++) { const double a = ((double) i + .5) / 24 * std::numbers::pi; x[i] = (.24 * std::sin (a) + .1 * std::sin (2 * a + 1)) * k; was += x[i] * x[i]; }
      for (const double y : bentBy (p, v, x)) now += y * y;
    }
    return std::sqrt (was / std::max (1e-9, now));
  }
  void change() {
    static const auto tables = [] {
      std::map<std::string, std::vector<Wave>> all;
      for (const auto& v : VOICES) for (auto* f : v.bends) all[v.name].push_back (wave (curve (32769, f, REACH)));
      return all;
    }();
    const auto& t = tables.at (voice);
    bend1.setCurve (t[0]);
    if (t.size() > 1) bend2.setCurve (t[1]);
    if (t.size() == count) return;
    if (count == 1) { gap[1]->disconnect (pass); pass.disconnect(); }
    if (count == 2) { gap[1]->disconnect (gain2); bend2.disconnect(); }
    count = t.size();
    if (count == 1) { gap[1]->connect (pass); pass.connect (join); } else { gap[1]->connect (gain2); bend2.connect (join); }
  }
  /* The gate: the compressor tells how far the sound is over the threshold, and a step turns that into open or closed. It listens to what
     comes in, and closes what goes out. The bends come 384 samples late, so it always opens in time. */
  void watch() {
    if (! guard) {
      if (p["gate"] <= -80 && ! moves ({ "gate" })) return;
      guard = std::make_unique<Follower> (hand);
      auto& step = ctx.make<Shaper>();
      step.setCurve (curve (2049, [] (double v) { const double x = std::clamp ((.94 - v) / .16, 0., 1.); return x * x * (3 - 2 * x) - 1; })); // added to the gate's gain of 1
      auto& smooth = filter (T::lowpass, 60, -6);
      amount = &gain (0);
      body.connect (guard->input);
      guard->output.connect (step).connect (smooth).connect (*amount).connect (gate.gain);
    }
    guard->set ({ std::max (-100., p["gate"]), 20, 0, .001, .09 });
    aim (amount->gain, p["gate"] > -80 ? 1 : 0);
  }

  std::array<Biquad*, 2> tights;
  Biquad &shelf, &focus, &air;
  Gain &gain1, &gain2;
  Shaper &bend1, &bend2;
  Constant& off;
  std::array<Biquad*, 2> gap;
  DelayLine& pass;
  Gain& join;
  Biquad &low, &mid, &high, &top;
  Gain &gate, &even, &swap, &out, &bare, &boxed;
  std::array<Biquad*, 7> box;
  DelayLine& late;
  std::array<Biquad*, 2> under;
  Gain &lows, &through;
  bool hasBox = false, hasLows = false;
  std::string voice;
  size_t count = 0; // of bends that are joined
  std::unique_ptr<Follower> guard;
  Gain* amount = nullptr;
};

} // namespace
Crunch crunch (const Settings& p, double rate) {
  const auto& v = voiceOf (p.text ("voice"));
  const auto total = [rate] (std::vector<Filter> list) -> Curve {
    std::vector<Stage> all;
    for (const auto& f : list) if (const bool cut = f.type == T::highpass || f.type == T::lowpass; cut || f.dB != 0) all.push_back ({ f.type, std::min (f.hz, rate * .49), f.dB, cut ? loud (f.q) : f.q });
    return [all, rate] (double f) { double dB = 0; for (const auto& s : all) dB += stageDb (s, rate, f); return dB; };
  };
  auto shaped = after (p);
  if (! p.is ("cab", "none")) for (const auto& f : boxOf (p)) shaped.push_back (f);
  const auto still = [p, &v] (double x) { const auto g = gainsOf (p, v); for (size_t i = 0; i < v.bends.size(); i++) { const double off = i ? 0 : offOf (p); x = v.bends[i] (std::clamp (x * g[i] + off, -REACH, REACH)) - v.bends[i] (off); } return x; };
  return { total (before (p, v)), total (shaped), still, [p, &v] (std::vector<double> x) { return bentBy (p, v, std::move (x)); }, gainsOf (p, v)[0] };
}
std::unique_ptr<Effect> makeDistortion (Hand& h, const daw::Effect& e) { return std::make_unique<Distortion> (h, e); }
} // namespace daw::fx
