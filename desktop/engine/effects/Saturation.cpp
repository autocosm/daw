/* Saturation: bends the wave, from a little warmth to fuzz: src/saturation.js. */
#include "Curves.h"
#include "Kinds.h"

#include <array>

namespace daw::fx {
namespace {

double knee (double x, double k) { return x / std::pow (1 + std::pow (std::abs (x), k), 1 / k); } // straight, then flat at 1; a higher k turns the corner faster
double sign (double x) { return x > 0 ? 1 : x < 0 ? -1 : 0; }

/* Kernel bends the sound into separate powers, and each goes through a filter of its own, so the overtones a note gets depend on how high
   it is. (A cut-down Volterra model, which describes a circuit by one kernel for each power.) */
struct Part { int power; double amount; std::optional<Biquad::Type> filter; double hz = 0, q = 0; };
const std::array<Part, 3> PARTS { { { 1, 1, {} }, { 2, .6, Biquad::Type::lowpass, 900, 0 }, // the octave stays in the low end
  { 3, .8, Biquad::Type::highpass, 1800, 3 } } }; // the third overtone only in the top

/* The curves. Input 1 is full level at no drive. */
double shape (const std::string& kind, double x) {
  const double a = std::abs (x);
  if (kind == "glass") return x + .15 * x * x; // a square turns one tone into its octave and nothing else, at any level
  if (kind == "tape") return std::tanh (x);
  if (kind == "iron") return knee (x, 3);
  if (kind == "tube") { const double t = std::tanh (.35); return (std::tanh (x + .35) - t) / (1 - t * t); } // uneven: adds even harmonics
  if (kind == "pentode") return (x < 0 ? .85 * knee (x / .85, 8) : knee (x, 5)) - .02 * std::tanh (x / .1); // a fast corner, and a small step where the two output tubes hand over
  if (kind == "clip") return a < .6 ? x : sign (x) * (.6 + .4 * std::tanh ((a - .6) / .4));
  if (kind == "diode") return std::asinh (3 * x) / 3; // diodes give way slowly: it never goes quite flat
  if (kind == "fuzz") return sign (x) * (1 - std::exp (-3 * a)) * (x < 0 ? .8 : 1);
  if (kind == "hard") return std::clamp (x, -1., 1.);
  if (kind == "fold") return std::sin (x * std::numbers::pi / 2); // past full level the wave turns back on itself
  double sum = 0;
  for (const auto& k : PARTS) sum += k.amount * std::pow (std::tanh (x), k.power);
  return sum;
}
/* `reach`: how far the curve is drawn, in full levels. `pull`: how much of the Drive knob it takes. `lean` lifts or cuts the lows on the
   way in and undoes it on the way out, so they bend more, or less, than the rest. */
struct More { double reach = 8, pull = 1, hz = 160, dB = 0; };
More more (const std::string& kind) {
  if (kind == "glass") return { 16, .5 };
  if (kind == "iron") return { 8, 1, 160, 7 }; // low notes fill a transformer's core first
  if (kind == "pentode") return { 8, 1, 140, -8 };
  if (kind == "diode") return { 128, 1, 500, -6 }; // a drive pedal leaves the lows cleaner
  if (kind == "fold") return { 16, .6 };
  return {};
}
double driven (const std::string& kind, double drive) { return loud (drive * more (kind).pull); }
template <class F> std::vector<float> table (const std::string& kind, F&& f) { return curve (16385, f, more (kind).reach); }

/* The level that keeps a medium-loud sound as loud as it was, whatever the drive. */
double balance (const std::string& name, double drive) {
  const std::string kind = name == "kernel" ? "tape" : name; // Kernel's filters take away most of what its curve adds
  const double d = driven (kind, drive);
  double mean = 0, sum = 0, was = 0;
  std::array<double, 64> y;
  for (size_t i = 0; i < 64; i++) { const double x = .3 * std::sin (((double) i + .5) / 32 * std::numbers::pi); was += x * x; y[i] = shape (kind, d * x); }
  for (const double v : y) mean += v / 64;
  for (const double v : y) sum += (v - mean) * (v - mean);
  return std::sqrt (was / sum);
}

class Saturation final : public ParamEffect {
public:
  Saturation (Hand& h, const daw::Effect& saved) : ParamEffect (h, saved),
    drive (gain (1)), bent (gain (1)), level (gain (1)), through (gain (0)), shaper (bend()),
    tone (filter (Biquad::Type::lowpass, 350, -3)), lean (filter (Biquad::Type::lowshelf)), back (filter (Biquad::Type::lowshelf)) { // opposite shelves cancel exactly, so a quiet sound passes unchanged
    body.connect (lean).connect (drive).connect (shaper).connect (bent);
    for (size_t i = 0; i < 3; i++) {
      const auto& k = PARTS[i];
      auto& s = bend();
      auto& out = gain (k.amount);
      s.setCurve (table ("kernel", [&] (double x) { return std::pow (std::tanh (x), k.power); }));
      if (k.filter) s.connect (filter (*k.filter, k.hz, k.q)).connect (out); else s.connect (out);
      parts[i] = { &s, &out };
    }
    auto& block = filter (Biquad::Type::highpass, 8); // uneven shapes push the wave off center
    bent.connect (back).connect (block).connect (tone).connect (level).connect (wet);
    // the clean part takes the same path through a straight shaper, so both arrive together
    auto& straight = bend();
    straight.setCurve ({ -8, 0, 8 });
    body.connect (gain (1. / 8)).connect (straight).connect (through).connect (wet);
    // what goes past it waits as long as the shapers take
    input.disconnect (dry);
    input.connect (delay (.05, latency())).connect (dry);
  }
  bool active() const override { return on && p["mix"] > 0; }
  double tail() const override { return .3; }

  void apply() override {
    if (kind != p.text ("kind")) {
      kind = p.text ("kind");
      hand.at ([this, k = kind] {
        drive.disconnect(); shaper.disconnect();
        for (auto& [_, out] : parts) out->disconnect();
        if (k == "kernel") for (auto& [s, out] : parts) { drive.connect (*s); out->connect (bent); }
        else { shaper.setCurve (table (k, [&] (double x) { return shape (k, x); })); drive.connect (shaper).connect (bent); }
        const auto m = more (k);
        lean.frequency.set (m.hz); back.frequency.set (m.hz);
        lean.gain.set (m.dB); back.gain.set (-m.dB);
      });
    }
    aim (drive.gain, driven (kind, p["drive"]) / more (kind).reach);
    aim (tone.frequency, p["tone"]);
    aim (level.gain, balance (kind, p["drive"]) * loud (p["level"]) * p["mix"]);
    aim (through.gain, 1 - p["mix"]);
  }

private:
  Shaper& bend() { return ctx.make<Shaper> (nullptr, 4); } // keeps new overtones from folding back
  Gain &drive, &bent, &level, &through;
  Shaper& shaper;
  Biquad &tone, &lean, &back;
  struct Side { Shaper* shaper; Gain* out; };
  std::array<Side, 3> parts;
  std::string kind;
};

} // namespace
Curve saturated (const Settings& p) {
  const auto kind = p.is ("kind", "kernel") ? std::string ("tape") : p.text ("kind"); // whose filters take away most of what its curve adds
  const double d = driven (kind, p["drive"]), k = balance (p.text ("kind"), p["drive"]), mix = p["mix"];
  return [=] (double x) { return shape (kind, d * x) * k * mix + x * (1 - mix); };
}
std::unique_ptr<Effect> makeSaturation (Hand& h, const daw::Effect& e) { return std::make_unique<Saturation> (h, e); }
} // namespace daw::fx
