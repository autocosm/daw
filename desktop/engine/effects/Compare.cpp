#include "Compare.h"
#include "Curves.h"

#include <algorithm>
#include <numbers>

namespace daw::fx {
namespace {

constexpr double EARLY = .03, STEPS = 6, FIRST = 25, PI = std::numbers::pi;

/* The turns that bring the phase of every band closest to zero, louder and more alike bands first. */
std::map<std::string, double> fitting (const std::vector<Together>& list) {
  struct Spot { double f, at, w; };
  double top = 0;
  for (const auto& x : list) top = std::max (top, std::sqrt (x.a * x.b));
  std::vector<Spot> use;
  for (const auto& x : list) if (const double both = std::sqrt (x.a * x.b); x.f < 12000 && both > top * 1e-5) use.push_back ({ x.f, std::atan2 (x.s, x.c), std::hypot (x.c, x.s) / both * std::pow (both / top, .35) });
  struct Way { const char* id; double low = 0, high = 0; };
  constexpr Way WAYS[] { { "rotate" }, { "turn1" }, { "turn2" }, { "turn3" }, { "turn4" }, { "freq1", 40, 250 }, { "freq2", 100, 1200 }, { "freq3", 600, 5000 }, { "freq4", 2500, 12000 }, { "q2", .4, 3 }, { "q3", .4, 3 } };
  using Set = std::array<double, 11>;
  const auto far = [&] (const Set& p) {
    double sum = 0, much = 0;
    for (const auto& x : use) {
      const auto at = [&] (size_t freq, double q) { const double r = x.f / p[freq], away = q * (r - 1 / r); return freq == 5 ? std::pow (r, 3) : freq == 8 ? std::pow (r, -3) : away * away; };
      const double turn = p[0] + p[1] / (1 + at (5, 1)) + p[2] / (1 + at (6, p[9])) + p[3] / (1 + at (7, p[10])) + p[4] / (1 + at (8, 1));
      sum += x.w * (1 - std::cos (x.at + turn * PI / 180));
    }
    for (size_t i = 0; i < 5; i++) much += std::abs (p[i]) / 180;
    return sum + .002 * (double) use.size() * much;
  };
  Set best {}; double least = 1e9;
  for (const double start : { 0., 90., -90., 180. }) {
    Set p { start, 0, 0, 0, 0, 100, 300, 1500, 6000, 1, 1 };
    double now = far (p);
    for (double step = 60; step > .8; step *= .72) for (size_t i = 0; i < p.size(); i++) for (const int way : { 1, -1 }) {
      const double was = p[i];
      p[i] = WAYS[i].high > 0 ? std::clamp (was * std::pow (2., way * step / 60), WAYS[i].low, WAYS[i].high) : std::clamp (was + way * step, -180., 180.);
      if (const double next = far (p); next < now) now = next; else p[i] = was;
    }
    if (now < least - 1e-6) { least = now; best = p; }
  }
  std::map<std::string, double> out;
  for (size_t i = 0; i < best.size(); i++) out[WAYS[i].id] = i > 4 ? best[i] : std::abs (best[i]) < 4 ? 0 : std::round (best[i]);
  return out;
}

} // namespace

void compare (const float* a, const float* b, size_t n, Sums& sums) {
  const size_t N = sums.a.size() * 2;
  std::vector<float> re (N), im (N);
  for (size_t i = 0; i < n; i++) { const double w = .5 - .5 * std::cos (2 * PI * ((double) i + .5) / (double) n); re[i] = (float) (a[i] * w); im[i] = (float) (b[i] * w); }
  fft (re, im);
  for (size_t k = 1; k < N / 2; k++) {
    const size_t m = N - k;
    const float ar = (re[k] + re[m]) / 2, ai = (im[k] - im[m]) / 2, br = (im[k] + im[m]) / 2, bi = (re[m] - re[k]) / 2;
    sums.a[k] += ar * ar + ai * ai; sums.b[k] += br * br + bi * bi;
    sums.c[k] += ar * br + ai * bi; sums.s[k] += ar * bi - ai * br; // see fft
  }
}
std::vector<Together> togetherness (const Sums& sums, double rate) {
  const double hz = rate / 2 / (double) sums.a.size();
  std::vector<Together> out;
  for (int i = 0; i < SIXTHS; i++) {
    Together x { FIRST * std::pow (2., i / STEPS) };
    const auto from = (size_t) std::max (1., std::round (x.f * std::pow (2., -.5 / STEPS) / hz)), to = std::max (from + 1, (size_t) std::round (x.f * std::pow (2., .5 / STEPS) / hz));
    for (size_t k = from; k < std::min (to, sums.a.size()); k++) { x.a += sums.a[k]; x.b += sums.b[k]; x.c += sums.c[k]; x.s += sums.s[k]; }
    out.push_back (x);
  }
  return out;
}
std::optional<Fitting> solve (const Sums& sums, double rate) {
  const size_t half = sums.a.size(), n = half * 2;
  const double hz = rate / (double) n;
  const auto lo = (size_t) std::round (35 / hz), hi = std::min (half - 1, (size_t) std::round (10000 / hz));
  std::vector<float> re (n), im (n);
  double top = 0;
  for (size_t k = lo; k < hi; k++) top = std::max (top, (double) std::hypot (sums.c[k], sums.s[k]));
  if (top <= 0) return {};
  for (size_t k = lo; k < hi; k++) { // quiet frequencies count for more than their level, since they tell the time best
    const double m = std::hypot (sums.c[k], sums.s[k]), g = m > top * 1e-7 ? std::pow (m, -.6) : 0;
    re[k] = re[n - k] = (float) (sums.c[k] * g); im[k] = (float) (sums.s[k] * g); im[n - k] = -im[k];
  }
  fft (re, im);
  const int most = (int) (EARLY * rate), N = (int) n;
  const auto at = [&] (int t) { return (double) re[(size_t) ((t + N) % N)]; };
  const auto score = [&] (int t) { return std::abs (at (t)) * (1 - .12 * std::abs (t) / most); };
  int best = 0;
  for (int t = -most; t <= most; t++) if (score (t) > score (best)) best = t;
  const double l = std::abs (at (best - 1)), m = std::abs (at (best)), r = std::abs (at (best + 1)), d = l - 2 * m + r, late = best + (d < 0 ? std::clamp ((l - r) / 2 / d, -.5, .5) : 0);
  Fitting out;
  out.flip = at (best) < 0;
  // the first without that delay
  Sums now = sums;
  double sum = 0, aa = 0, bb = 0;
  for (size_t k = lo; k < hi; k++) {
    const double w = 2 * PI / (double) n * late * (double) k, x = std::cos (w) * (out.flip ? -1 : 1), y = std::sin (w) * (out.flip ? -1 : 1);
    now.c[k] = (float) (sums.c[k] * x - sums.s[k] * y); now.s[k] = (float) (sums.c[k] * y + sums.s[k] * x);
    sum += now.c[k]; aa += sums.a[k]; bb += sums.b[k];
  }
  auto list = togetherness (now, rate);
  std::erase_if (list, [] (const auto& x) { return x.f <= 35 || x.f >= 10000; });
  double turned = 0, whole_ = 1e-30;
  for (const auto& x : list) { turned += std::hypot (x.c, x.s); whole_ += std::sqrt (x.a * x.b); }
  const double ms = -late / rate * 1000;
  out.alike = turned / whole_; out.delay = std::abs (ms) < .03 ? 0 : std::clamp (ms, -30., 30.); out.match = std::max (0., sum) / std::sqrt (aa * bb + 1e-60);
  out.fit = [list] { return fitting (list); };
  return out;
}

} // namespace daw::fx
