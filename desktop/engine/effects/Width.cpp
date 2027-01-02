/* Width: how far the stereo sound spreads, set apart for up to four bands beside each other: src/width.js.

   Left and right become a middle, M = (L + R) / 2, and sides, S = (L - R) / 2. In each band the sides that go out are
     width × S  -  pan × M  +  spread × D
   where D is the middle made different from itself, by phase alone (Smooth) or a short delay (Delay). The middle always goes out as it came.

   M and S travel as the two sides of one signal through a set of crossovers of 24 dB per octave, and D through another just like it. The
   parts of a crossover add up to an allpass filter, and each part goes through the ones of the crossovers it does not meet, so all bands stay
   in step. Bands that are not in use do what the last one does. */
#include "Curves.h"
#include "Kinds.h"

#include <array>

namespace daw::fx {
namespace {

using T = Biquad::Type;
constexpr double DEEP = .8;  // how loud 100% of Spread is against the middle
constexpr double NEVER = 8;  // hertz: Mono below at its lowest
constexpr std::array<double, 8> TURNS { 210, 420, 780, 1400, 2500, 4300, 7200, 11500 }; // where Smooth turns the phase

class Width final : public ParamEffect {
public:
  Width (Hand& h, const daw::Effect& saved) : ParamEffect (h, saved),
    thin (cut (T::highpass, 130)), smooth (gain (1)), delayed (gain (0)), late (delay (.05, p["delay"])) {
    body.sides (2);
    auto& s = ctx.make<Splitter>();
    auto& two = ctx.make<Merger>();
    auto &half = gain (.5), &turn = gain (-1), &other = gain (1);
    middle = &gain (.5);
    body.connect (s);
    s.connect (*middle, 0); s.connect (*middle, 1); s.connect (half, 0); s.connect (turn, 1); turn.connect (half);
    // the middle, made different
    Node* last = &thin;
    for (const double f : TURNS) last = &last->connect (filter (T::allpass, f, 1.1));
    last->connect (smooth).connect (other);
    late.time.aimed = p["delay"];
    thin.connect (late).connect (delayed).connect (other);
    middle->connect (two, 0, 0); half.connect (two, 0, 1);
    // the bands
    auto &mids = gain(), &sides = gain();
    const auto all = bands (two), spreads = bands (other); // these get no sound, and cost next to nothing, while nothing spreads
    for (size_t i = 0; i < 4; i++) {
      auto& each = ctx.make<Splitter>();
      auto& g = parts[i];
      g = { &gain (1), &gain (1), &gain (0), &gain (0) };
      all[i]->connect (each);
      each.connect (*g.open, 0); g.open->connect (mids); each.connect (*g.width, 1); each.connect (*g.pan, 0); spreads[i]->connect (*g.spread);
      for (auto* x : { g.width, g.pan, g.spread }) x->connect (sides);
    }
    low = { &cut (T::allpass, NEVER), &cut (T::highpass, NEVER), &cut (T::highpass, NEVER) };
    auto& turned = gain (-1);
    auto& join = ctx.make<Merger>();
    mids.connect (*low[0]);
    auto& wide = sides.connect (*low[1]).connect (*low[2]);
    wide.connect (turned);
    for (int c = 0; c < 2; c++) { low[0]->connect (join, 0, c); (c ? turned : wide).connect (join, 0, c); }
    join.connect (wet);
  }
  bool active() const override {
    if (! on) return false;
    if (! listening.empty()) return true;
    if (p["under"] > 20.5) return true;
    for (int n = 1; n <= count(); n++) { const auto d = does (n); if (std::abs (d.width - 1) > 1e-6 || d.spread > 1e-6 || std::abs (d.pan) > 1e-6) return true; }
    return false;
  }
  /* Spread and pan make a mono sound stereo. */
  bool widens() const override {
    if (! engaged()) return false;
    for (int n = 1; n <= 4; n++) { const auto d = does (n); if ((n <= count() && (d.spread > 0 || d.pan != 0)) || moves ({ "spread" + std::to_string (n), "pan" + std::to_string (n) })) return true; }
    return false;
  }
  double tail() const override { return .15; }

  void apply() override {
    bool spreads = false;
    const int only = listening.empty() ? 0 : std::atoi (listening.c_str()); // one band of it, and
    const bool mono = listening.ends_with ("mono");                          // what a single speaker makes of it
    for (int i = 1; i <= 4; i++) {
      const int n = std::min (i, count());
      const auto d = does (n);
      const auto& g = parts[(size_t) i - 1];
      const double open = only && only != n ? 0 : 1, wide = mono ? 0 : open;
      aimNew (g.open->gain, open); aimNew (g.width->gain, d.width * wide); aimNew (g.pan->gain, -d.pan * wide); aimNew (g.spread->gain, d.spread * DEEP * wide);
      spreads = spreads || d.spread > 0 || moves ({ "spread" + std::to_string (i) });
    }
    std::vector<double> at;
    for (int i = 1; i < count(); i++) at.push_back (p["split" + std::to_string (i)]);
    std::ranges::sort (at);
    for (int n = 1; n <= 3; n++) for (auto* b : cuts[(size_t) n - 1]) aimNew (b->frequency, n < count() ? at[(size_t) n - 1] : p["split" + std::to_string (n)]);
    if (spreads && ! fed) { fed = true; middle->connect (thin); } // the middle is only made different while a band spreads
    for (auto* b : low) aimNew (b->frequency, p["under"] > 20.5 ? p["under"] : NEVER);
    aimNew (smooth.gain, p.is ("style", "smooth") ? 1 : 0); aimNew (delayed.gain, p.is ("style", "delay") ? 1 : 0);
    aimNew (late.time, p["delay"]);
  }

protected:
  bool instead() const override { return false; }

private:
  struct Does { double width, spread, pan; };
  struct Part { Gain *open, *width, *pan, *spread; };
  int count() const { return (int) p["bands"]; }
  /* What a band does, with All in it. */
  Does does (int band) const {
    const auto n = std::to_string (band);
    if (p.is ("on" + n, "off")) return { 1, 0, 0 };
    return { p["width" + n] * p["all"], p["spread" + n] * p["all"], p["pan" + n] };
  }
  Biquad& cut (T type, double hz) { return filter (type, hz, type == T::allpass ? HALF : FLAT); }
  Biquad& at (T type, int n) { auto& b = cut (type, p["split" + std::to_string (n)]); cuts[(size_t) n - 1].push_back (&b); return b; }
  Node& twice (Node& from, T type, int n) { return from.connect (at (type, n)).connect (at (type, n)); }
  std::array<Node*, 4> bands (Node& from) {
    auto& over = twice (from, T::highpass, 1);
    auto& above = twice (over, T::highpass, 2);
    return { &twice (from, T::lowpass, 1).connect (at (T::allpass, 2)).connect (at (T::allpass, 3)), &twice (over, T::lowpass, 2).connect (at (T::allpass, 3)), &twice (above, T::lowpass, 3), &twice (above, T::highpass, 3) };
  }
  Biquad& thin;
  Gain &smooth, &delayed;
  DelayLine& late;
  Gain* middle;
  std::array<std::vector<Biquad*>, 3> cuts;
  std::array<Part, 4> parts;
  std::array<Biquad*, 3> low;
  bool fed = false;
};

} // namespace
WideBand wideBand (const Settings& p, int n) {
  const int count = (int) p["bands"];
  std::vector<double> at;
  for (int i = 1; i < count; i++) at.push_back (p["split" + std::to_string (i)]);
  std::ranges::sort (at);
  const auto k = std::to_string (n);
  const bool on = ! p.is ("on" + k, "off");
  return { n > 1 ? at[(size_t) n - 2] : 20, n < count ? at[(size_t) n - 1] : 20000, on ? p["width" + k] * p["all"] : 1, on ? p["spread" + k] * p["all"] : 0, on ? p["pan" + k] : 0 };
}
std::unique_ptr<Effect> makeWidth (Hand& h, const daw::Effect& e) { return std::make_unique<Width> (h, e); }
} // namespace daw::fx
