/* Graphic EQ: ten sliders, an octave apart: src/graphic.js.

   `curve` is how the sliders act together:
   - exact: the sound ends up exactly where the sliders are. Neighbors overlap, so how far each filter really goes is worked out (`solve`).
   - punchy: a small move is broad and a big one narrow, so that a push stays on its spot. Neighbors add up a little.
   - broad: wide and soft, and neighbors add up a lot.

   Only filters that do something are in the way of the sound, so a few sliders cost less than one compressor and none cost nothing. */
#include "Curves.h"
#include "Kinds.h"

#include <array>

namespace daw::fx {
namespace {

constexpr size_t N = 10;
using Ten = std::array<double, N>;
constexpr Ten HZ { 31.5, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000 }, WIDE { 1.2, 1.2, 1.2, 1.2, 1.2, 1.2, 1.2, 1.2, 1.05, .75 };
constexpr std::array<const char*, N> IDS { "g31", "g63", "g125", "g250", "g500", "g1000", "g2000", "g4000", "g8000", "g16000" };
constexpr double REACH = 8;

/* The level of a bell filter at a frequency, in decibels. */
double bell (double f0, double db, double q, double f, double rate) {
  if (db == 0) return 0;
  const double A = std::pow (10., db / 40), w0 = 2 * std::numbers::pi * f0 / rate, alpha = std::sin (w0) / 2 / q, mid = -2 * std::cos (w0), w = 2 * std::numbers::pi * f / rate;
  const double c1 = std::cos (w), s1 = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w);
  const auto size = [&] (double a, double b, double c) { const double x = a + b * c1 + c * c2, y = b * s1 + c * s2; return x * x + y * y; };
  return 10 * std::log10 (size (1 + alpha * A, mid, 1 - alpha * A) / size (1 + alpha / A, mid, 1 - alpha / A));
}
/* Which filter moves bring one slider's frequency up by a decibel and leave the others. */
std::array<Ten, N> back (double rate) {
  std::array<std::array<double, 2 * N>, N> a {};
  for (size_t i = 0; i < N; i++) for (size_t j = 0; j < N; j++) { a[i][j] = bell (HZ[j], 6, WIDE[j], HZ[i], rate) / 6; a[i][N + j] = i == j; }
  for (size_t i = 0; i < N; i++) { // the largest is always on the diagonal, since a filter does most at its own frequency
    const double d = a[i][i];
    for (auto& x : a[i]) x /= d;
    for (size_t k = 0; k < N; k++) if (k != i) { const double x = a[k][i]; for (size_t j = 0; j < 2 * N; j++) a[k][j] -= x * a[i][j]; }
  }
  std::array<Ten, N> out;
  for (size_t i = 0; i < N; i++) std::copy_n (a[i].begin() + N, N, out[i].begin());
  return out;
}

/* The sliders as they are set, and what the filters make of them. */
struct Sliders {
  Settings p;
  double rate;
  const std::array<Ten, N>& undoing;
  double width (double g, size_t i) const { return p.is ("curve", "exact") ? WIDE[i] : p.is ("curve", "punchy") ? .6 + std::abs (g) / 8 : .55; }
  Ten asked() const { Ten out; for (size_t i = 0; i < N; i++) out[i] = p[IDS[i]] * p["amount"]; return out; } // decibels at each slider's frequency
  /* What each filter has to do, in decibels. */
  Ten solve() const {
    const Ten want = asked();
    if (! p.is ("curve", "exact")) return want;
    Ten g {};
    if (std::ranges::any_of (want, [] (double v) { return v != 0; })) for (int n = 0; n < 3; n++) {
      Ten off;
      for (size_t i = 0; i < N; i++) { double sum = 0; for (size_t j = 0; j < N; j++) sum += bell (HZ[j], g[j], WIDE[j], HZ[i], rate); off[i] = want[i] - sum; }
      for (size_t i = 0; i < N; i++) { double sum = 0; for (size_t j = 0; j < N; j++) sum += undoing[i][j] * off[j]; g[i] += sum; }
    }
    for (auto& v : g) if (std::abs (v) < .08) v = 0;
    return g;
  }
  /* By how much Loudness turns everything, so that music with an even spectrum stays as loud. Decibels. */
  double evened (const Ten& g) const {
    if (! p.is ("keep", "on")) return 0;
    double sum = 0;
    int n = 0;
    for (double f = 50; f < 12000; f *= 1.26, n++) { double db = 0; for (size_t i = 0; i < N; i++) db += bell (HZ[i], g[i], width (g[i], i), f, rate); sum += std::pow (10., db / 10); }
    return -10 * std::log10 (sum / n);
  }
  double level (const Ten& g, double f) const { double dB = 0; for (size_t i = 0; i < N; i++) dB += bell (HZ[i], g[i], width (g[i], i), f, rate); return dB; }
};

class Graphic final : public ParamEffect {
public:
  Graphic (Hand& h, const daw::Effect& saved) : ParamEffect (h, saved), undoing (back (ctx.rate)),
    drive (gain (1 / REACH)), undo (gain (1)), level (gain (1)), clean (gain (1)), bent (gain (0)), shaper (ctx.make<Shaper>()) {
    for (size_t i = 0; i < N; i++) filters[i] = &filter (Biquad::Type::peaking, std::min (HZ[i], ctx.rate * .45), WIDE[i], 0);
    auto& block = filter (Biquad::Type::highpass, 6); // an uneven curve pushes the wave off center
    drive.connect (shaper).connect (block).connect (undo).connect (bent).connect (level);
    clean.connect (level).connect (wet);
  }
  bool active() const override { return on && (p["output"] != 0 || p["color"] > 0 || std::ranges::any_of (Sliders { p, ctx.rate, undoing }.asked(), [] (double v) { return std::abs (v) > .01; })); }
  double tail() const override { return .4; }

  void apply() override {
    const Sliders all { p, ctx.rate, undoing };
    const Ten g = all.solve();
    const double d = .08 + 1.4 * p["color"];
    thread (g);
    for (size_t i = 0; i < N; i++) { aimNew (filters[i]->gain, g[i]); aimNew (filters[i]->q, all.width (g[i], i)); }
    aim (drive.gain, d / REACH); aim (undo.gain, 1 / d);
    aim (clean.gain, p["color"] > 0 ? 0 : 1); aim (bent.gain, p["color"] > 0 ? 1 : 0);
    aim (level.gain, loud (p["output"] + all.evened (g)));
  }

private:
  /* Lets the sound through the filters that are needed. One that is no longer needed stays until its gain has come down. */
  void thread (const Ten& g) {
    bool all = moves ({ "amount", "curve" });
    for (const auto* one : IDS) all = all || moves ({ one });
    const bool color = p["color"] > 0 || moves ({ "color" });
    std::array<bool, N> has;
    for (size_t i = 0; i < N; i++) has[i] = g[i] != 0 || all;
    if (color && ! curved) { curved = true; shaper.setCurve (curve (32769, [] (double x) { const double y = x / std::sqrt (1 + .4 * x * (.4 * x)); return y + .15 * y * y; }, REACH)); }
    std::vector<std::pair<Node*, Node*>> now;
    Node* from = &body;
    for (size_t i = 0; i < N; i++) if (has[i]) { now.emplace_back (from, filters[i]); from = filters[i]; }
    now.emplace_back (from, &clean);
    if (color) now.emplace_back (from, &drive);
    if (now == links) return;
    const auto in = [] (auto& x, auto& list) { return std::ranges::find (list, x) != list.end(); };
    for (const auto& x : links) if (! in (x, now)) x.first->disconnect (*x.second);
    for (const auto& x : now) if (! in (x, links)) x.first->connect (*x.second);
    links = std::move (now);
  }
  const std::array<Ten, N> undoing;
  std::array<Biquad*, N> filters;
  Gain &drive, &undo, &level, &clean, &bent;
  Shaper& shaper; // color: a curve that bends more the further the sound is driven into it
  bool curved = false;
  std::vector<std::pair<Node*, Node*>> links; // what is in the way of the sound now
};

} // namespace
GraphicCurve graphicCurve (const Settings& p, double rate) {
  auto ways = std::make_shared<const std::array<Ten, N>> (back (rate));
  auto all = std::make_shared<const Sliders> (Sliders { p, rate, *ways });
  const Ten g = all->solve();
  return { [ways, all, g] (double f) { return all->level (g, f); }, all->evened (g) };
}
std::unique_ptr<Effect> makeGraphic (Hand& h, const daw::Effect& e) { return std::make_unique<Graphic> (h, e); }
} // namespace daw::fx
