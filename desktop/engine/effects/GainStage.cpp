/* Gain Stage: level, polarity, one or two sides, and no rumble: src/gain.js.

   All of it but the low cut is one row of four gains, for what goes from each side to each side, so no choice costs more than another and
   every one of them fades over in a moment. The low cut is only in the way of the sound when it is on. */
#include "Curves.h"
#include "Kinds.h"

#include <array>

namespace daw::fx {
namespace {

class GainStage final : public ParamEffect {
public:
  GainStage (Hand& h, const daw::Effect& saved) : ParamEffect (h, saved),
    join (ctx.make<Merger>()), straight (gain (1)), cut (gain (0)), low (filter (Biquad::Type::highpass, 350, FLAT)) {
    body.sides (2); // a mono sound fills both sides
    auto& from = ctx.make<Splitter>();
    body.connect (from);
    for (int i = 0; i < 4; i++) { cells[(size_t) i] = &gain (i == 0 || i == 3 ? 1 : 0); from.connect (*cells[(size_t) i], i >> 1); cells[(size_t) i]->connect (join, 0, i & 1); }
    join.connect (straight).connect (wet);
    low.connect (cut).connect (wet);
  }
  bool active() const override { return on && (p["gain"] != 0 || p["lowCut"] > 10 || ! p.is ("sound", "stereo") || ! p.is ("flip", "off") || ! p.is ("sides", "both")); }
  bool widens() const override { return engaged() && (((p.is ("flip", "left") || p.is ("flip", "right")) && ! p.is ("sound", "mono")) || moves ({ "flip", "sound" })); }
  double tail() const override { return .1; }

  void apply() override {
    const bool cutting = p["lowCut"] > 10, wants = cutting || moves ({ "lowCut" });
    const auto m = sidesOf (p);
    for (size_t i = 0; i < 4; i++) aimNew (cells[i]->gain, m[i]);
    if (wants && ! cuts) { cuts = true; join.connect (low); }
    aimNew (low.frequency, p["lowCut"]);
    aim (straight.gain, cutting ? 0 : 1); aim (cut.gain, cutting ? 1 : 0);
  }

private:
  Merger& join;
  Gain &straight, &cut;
  Biquad& low;
  std::array<Gain*, 4> cells;
  bool cuts = false; // whether the low cut gets sound
};

} // namespace
/* What goes from left to left, left to right, right to left and right to right. */
std::array<double, 4> sidesOf (const Settings& p) {
  std::array<double, 4> m { 1, 0, 0, 1 };
  if (p.is ("sides", "swap")) m = { 0, 1, 1, 0 }; else if (p.is ("sides", "left")) m = { 1, 1, 0, 0 }; else if (p.is ("sides", "right")) m = { 0, 0, 1, 1 };
  const double k = loud (p["gain"]), l = p.is ("flip", "both") || p.is ("flip", "left") ? -1 : 1, r = p.is ("flip", "both") || p.is ("flip", "right") ? -1 : 1;
  m = { m[0] * l * k, m[1] * r * k, m[2] * l * k, m[3] * r * k };
  if (! p.is ("sound", "mono")) return m;
  const double a = (m[0] + m[1]) / 2, b = (m[2] + m[3]) / 2;
  return { a, a, b, b };
}
std::unique_ptr<Effect> makeGain (Hand& h, const daw::Effect& e) { return std::make_unique<GainStage> (h, e); }
} // namespace daw::fx
