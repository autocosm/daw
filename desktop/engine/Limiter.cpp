#include "Limiter.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>

namespace daw {
namespace {

constexpr double MOST = .008, QUICK = .0015; // seconds of look-ahead, and of the second stage
constexpr int TAPS = 32, H = TAPS / 2;       // the length of the filter that finds peaks between samples
const double ROOM = std::pow (10., -.05 / 20);
using Phases = std::array<std::array<double, TAPS>, 3>;
const Phases PHASES = [] {
  Phases all;
  for (int p = 1; p <= 3; p++) {
    auto& c = all[(size_t) p - 1];
    for (int i = 0; i < TAPS; i++) {
      const double x = i - H + 1 - p / 4., u = std::numbers::pi * x / H, w = .42 + .5 * std::cos (u) + .08 * std::cos (2 * u);
      c[(size_t) i] = (x != 0 ? std::sin (std::numbers::pi * x) / (std::numbers::pi * x) : 1) * w;
    }
    const double sum = std::accumulate (c.begin(), c.end(), 0.);
    for (auto& v : c) v /= sum;
  }
  return all;
}();
int samples (double seconds, double rate) { return (int) std::floor (seconds * rate + .5); }
double back (double seconds, double rate) { return 1 - std::exp (-1 / (seconds * rate)); }

} // namespace

void Limiter::Lowest::reach (int64_t to) {
  const auto mask = (int64_t) v.size() - 1;
  for (; next <= to; next++) {
    const float x = v[(size_t) (next & mask)];
    while (count && v[(size_t) (line[(size_t) ((head + count - 1) & mask)] & mask)] >= x) count--;
    line[(size_t) ((head + count++) & mask)] = next;
  }
}
double Limiter::Lowest::from (int64_t i) {
  const auto mask = (int64_t) v.size() - 1;
  while (count && line[(size_t) head] < i) { head = (head + 1) & mask; count--; }
  return count ? v[(size_t) (line[(size_t) head] & mask)] : 1;
}
double Limiter::Mean::add (int64_t i, double x, int width) {
  const auto mask = (int64_t) v.size() - 1, at = i & mask;
  if (width != wide || ! at) { // now and then from the start, so that rounding never adds up
    v[(size_t) at] = x; wide = width; sum = 0;
    for (int k = 0; k < width; k++) sum += v[(size_t) ((i - k) & mask)];
  } else { sum += x - v[(size_t) ((i - width) & mask)]; v[(size_t) at] = x; }
  return sum / width;
}
double Limiter::Side::step (int64_t p, double wants, const Speeds& s) {
  const auto mask = (int64_t) need.size() - 1, one = p - s.most, out = one - s.quick;
  need[(size_t) (p & mask)] = (float) wants;
  a.v[(size_t) (p & mask)] = (float) std::min (1., wants * s.over);
  a.reach (one + s.ahead);
  const double m = a.from (one);
  if (s.even) { // after a long stretch of work it comes back slowly, and after a single peak at once
    g = m < g ? m : std::min (m, g < slow ? g + (slow - g) * s.back + (1 - g) * s.late : g + (1 - g) * (slow > .97 ? s.back : s.late));
    slow += (g - slow) * (g < slow ? s.tire : s.late);
  } else { g = std::min (m, g + (1 - g) * s.back); slow = g; }
  const int half = s.even ? s.ahead >> 1 : 0;
  double v = even[0].add (one, g, s.ahead - half + 1);
  v = std::min (1., even[1].add (one, v, half + 1));
  done[(size_t) (one & mask)] = (float) v;
  const double left = need[(size_t) (one & mask)] / v;
  b.v[(size_t) (one & mask)] = (float) (left < 1 ? left : 1);
  b.reach (out + s.soon);
  h = std::min (b.from (out), h + (1 - h) * s.fast);
  return std::min ((double) need[(size_t) (out & mask)], done[(size_t) (out & mask)] * std::min (1., even[2].add (out, h, s.soon + 1)));
}

int Limiter::latency (double rate) { return samples (MOST, rate) + samples (QUICK, rate) + H; }

Limiter::Limiter (double r) : rate (r), most (samples (MOST, r)), quick (samples (QUICK, r)) {
  while (size < (size_t) (most + quick + TAPS) * 2) size *= 2;
  for (auto* v : { &x[0], &x[1], &between[0], &between[1], &top }) v->resize (size);
  clear();
}
void Limiter::clear() {
  for (auto* v : { &x[0], &x[1], &between[0], &between[1], &top }) std::ranges::fill (*v, 0.f);
  if (sides.empty()) sides.assign (2, Side (size)); else { const Side fresh (size); sides[0] = fresh; sides[1] = fresh; }
  n = (int64_t) size; loudest = -1000000000; apart = false;
  for (auto& s : sides) { s.a.next = n - H - most; s.b.next = s.a.next - quick; }
  now = { -1 };
  set ({});
}
void Limiter::set (const Settings& s) {
  if (s == now) return;
  now = s;
  const int wide = std::clamp (samples (s.ahead, rate), 0, most);
  const double release = std::max (.001, s.release);
  c = { most, quick, wide, std::min (quick, wide), s.kind < .5, s.kind > 1.5 ? std::pow (10., 3. / 20) : 1, back (release, rate), back (release * 6, rate), back (std::max (.02, s.release * 1.5), rate), back (.012, rate) };
}

void Limiter::run (const float* l, const float* r, float* outL, float* outR, float* taken, float* peak, int count) {
  const auto mask = (int64_t) size - 1;
  const auto at = [mask] (int64_t i) { return (size_t) (i & mask); };
  auto &[a, b] = x;
  auto &[ia, ib] = between;
  auto &one = sides[0], &two = sides[1];
  const bool wide = now.link < .9995;
  if (wide && ! apart) two = one;
  apart = wide;
  for (int i = 0; i < count; i++) {
    const int64_t t = n++, p = t - H, o = p - c.most - c.quick;
    const float u = std::isnan (l[i]) ? 0 : l[i], w = std::isnan (r[i]) ? 0 : r[i]; // it would stay for good
    a[at (t)] = u; b[at (t)] = w;
    if (u > .5f || u < -.5f || w > .5f || w < -.5f) loudest = t;
    double pa = 0, pb = 0;
    if (t - loudest < TAPS) for (const auto& f : PHASES) { // between this sample and the next
      double va = 0, vb = 0;
      for (int j = 0; j < TAPS; j++) { const auto q = at (p - H + 1 + j); va += f[(size_t) j] * a[q]; vb += f[(size_t) j] * b[q]; }
      pa = std::max (pa, std::abs (va)); pb = std::max (pb, std::abs (vb));
    }
    ia[at (p)] = (float) pa; ib[at (p)] = (float) pb;
    const double ha = std::max ({ (double) std::abs (a[at (p)]), pa, (double) ia[at (p - 1)] }), hb = std::max ({ (double) std::abs (b[at (p)]), pb, (double) ib[at (p - 1)] }), high = std::max (ha, hb);
    top[at (p)] = (float) high;
    const double all = high > ROOM ? ROOM / high : 1;
    double ga, gb;
    if (apart) {
      const double na = ha > ROOM ? ROOM / ha : 1, nb = hb > ROOM ? ROOM / hb : 1;
      ga = one.step (p, na + (all - na) * now.link, c); gb = two.step (p, nb + (all - nb) * now.link, c);
    } else ga = gb = one.step (p, all, c);
    outL[i] = (float) (a[at (o)] * ga); outR[i] = (float) (b[at (o)] * gb);
    if (taken) taken[i] = 1 - (float) std::min (ga, gb);
    if (peak) peak[i] = top[at (o)];
  }
}

} // namespace daw
