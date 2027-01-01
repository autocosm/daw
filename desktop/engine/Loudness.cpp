#include "Loudness.h"
#include "Units.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace daw {

namespace {
  constexpr double PI = std::numbers::pi;
  double factor (double dB) { return std::pow (10, dB / 20); }
  double decibels (double v) { return 20 * std::log10 (v + 1e-12); }

  /* The two filters of BS.1770 for any sample rate: a high shelf, then a low cut. */
  struct Weighting { double b0, b1, b2, a1, a2, c1, c2; };
  Weighting weighting (double rate) {
    const double Vh = factor (3.999843853973347), Vb = std::pow (Vh, .4996667741545416);
    const auto at = [&] (double f, double Q) { const double K = std::tan (PI * f / rate); return std::array { K, 1 + K / Q + K * K, K / Q }; };
    const auto [K, a0, q] = at (1681.974450955533, .7071752369554196);
    const auto [k, c0, p] = at (38.13547087602444, .5003270373238773);
    return { (Vh + Vb * q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * q + K * K) / a0, 2 * (K * K - 1) / a0, (1 - q + K * K) / a0, 2 * (k * k - 1) / c0, (1 - p + k * k) / c0 };
  }
  double lufs (double p) { return -.691 + 10 * std::log10 (p + 1e-20); }
  /* Loudness of all blocks together, without the quiet ones. */
  double gated (const std::vector<double>& blocks) {
    const auto mean = [&] (double over) { double sum = 0; size_t n = 0; for (const double p : blocks) if (lufs (p) > over) { sum += p; n++; } return n ? sum / (double) n : 0; };
    const double all = mean (-70);
    return all > 0 ? lufs (mean (std::max (-70., lufs (all) - 10))) : -std::numeric_limits<double>::infinity();
  }

  constexpr int TAPS = 32, BEFORE = TAPS / 2 - 1;
  /* What lies between two samples, at a quarter, half and three quarters of the way. */
  const std::array<std::array<double, TAPS>, 3>& phases() {
    static const auto made = [] {
      std::array<std::array<double, TAPS>, 3> out {};
      for (int p = 0; p < 3; p++) {
        double sum = 0;
        for (int i = 0; i < TAPS; i++) {
          const double x = i - TAPS / 2 + 1 - (p + 1) / 4., u = PI * x / (TAPS / 2);
          sum += out[(size_t) p][(size_t) i] = std::sin (PI * x) / (PI * x) * (.42 + .5 * std::cos (u) + .08 * std::cos (2 * u));
        }
        for (auto& c : out[(size_t) p]) c /= sum;
      }
      return out;
    }();
    return made;
  }
  /* The peak at each sample, on either side, with what lies between it and the next. What stays under `low` is only looked at in passing. */
  std::vector<float> peaksOf (const Mix& m, double low, const std::function<void (double)>& progress) {
    const auto n = (int64_t) m.l.size();
    std::vector<float> out ((size_t) n);
    for (const auto* side : { &m.l, &m.r }) for (int64_t from = 0; from < n; from += 64) {
      const auto* d = side->data();
      const int64_t to = std::min (n, from + 64);
      float big = 0;
      for (int64_t i = std::max<int64_t> (0, from - BEFORE), e = std::min (n, to + TAPS / 2); i < e; i++) big = std::max (big, std::abs (d[i]));
      if (big * 2 < low) { for (int64_t i = from; i < to; i++) out[(size_t) i] = std::max (out[(size_t) i], big); continue; }
      for (int64_t i = from; i < to; i++) {
        double top = std::abs (d[i]);
        if (i >= BEFORE && i + TAPS / 2 < n) for (const auto& c : phases()) { double v = 0; for (int t = 0; t < TAPS; t++) v += c[(size_t) t] * d[i - BEFORE + t]; top = std::max (top, std::abs (v)); }
        out[(size_t) i] = std::max (out[(size_t) i], (float) top);
      }
      if (progress && ! (from % 1048576)) progress (((side == &m.r ? 1 : 0) + (double) from / (double) n) / 2);
    }
    return out;
  }

  /* The limiter's gain at every sample when the mix is turned up by `k`. It starts down a moment before a peak, so nothing gets through, and comes back up
     over about a tenth of a second. Gives back the lowest. */
  double limit (const std::vector<float>& peaks, double k, double ceiling, double rate, std::vector<float>& out) {
    const auto n = (int64_t) peaks.size();
    const auto ahead = std::max<int64_t> (1, (int64_t) whole (.004 * rate));
    const double back = 1 - std::exp (-1 / (.09 * rate));
    const auto need = [&] (int64_t i) { const double p = peaks[(size_t) i] * k; return p > ceiling ? ceiling / p : 1.; };
    std::vector<int64_t> line ((size_t) ahead + 2); // the places of the lowest gains to come, lowest first
    size_t head = 0, size = 0;
    const auto push = [&] (int64_t i) {
      const double v = need (i);
      while (size && need (line[(head + size - 1) % line.size()]) >= v) size--;
      line[(head + size++) % line.size()] = i;
    };
    for (int64_t i = 0; i < std::min (ahead, n); i++) push (i);
    double g = size ? need (line[head]) : 1, low = 1; // a peak right at the start finds it down already
    std::vector<double> held ((size_t) ahead + 1, g); // the last gains, averaged so that it moves smoothly
    double sum = g * (double) held.size();
    size_t slot = 0;
    for (int64_t i = 0; i < n; i++) {
      if (i + ahead < n) push (i + ahead);
      while (size && line[head] < i) { head = (head + 1) % line.size(); size--; }
      const double m = size ? need (line[head]) : 1;
      g = std::min (m, g + (1 - g) * back);
      sum += g - held[slot]; held[slot] = g; slot = slot + 1 == held.size() ? 0 : slot + 1;
      const double v = std::min (1., sum / (double) held.size());
      out[(size_t) i] = (float) v;
      low = std::min (low, v);
    }
    return low;
  }
  constexpr double HARDEST = 12; // decibels: the most the limiter may take off
}

double loudness (const Mix& m, double k, std::span<const float> gain) {
  const auto w = weighting (m.rate);
  const size_t n = m.l.size(), hop = (size_t) whole (m.rate / 10);
  std::vector<double> power (n / hop + 1);
  for (const auto* side : { &m.l, &m.r }) {
    const auto* d = side->data();
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0, z1 = 0, z2 = 0;
    for (size_t i = 0, h = 0; i < n; h++) {
      double sum = 0;
      for (const size_t end = std::min (n, i + hop); i < end; i++) {
        const double x = d[i] * (gain.empty() ? k : k * gain[i]), y = w.b0 * x + w.b1 * x1 + w.b2 * x2 - w.a1 * y1 - w.a2 * y2, z = y - 2 * y1 + y2 - w.c1 * z1 - w.c2 * z2;
        x2 = x1; x1 = x; y2 = y1; y1 = y; z2 = z1; z1 = z;
        sum += z * z;
      }
      power[h] += sum;
    }
  }
  // blocks of .4 s, one every .1 s
  const size_t count = n / hop > 4 ? n / hop - 3 : 1, wide = std::max<size_t> (1, std::min (4 * hop, n));
  std::vector<double> blocks (count);
  for (size_t i = 0; i < count; i++) for (size_t j = i; j < std::min (i + 4, power.size()); j++) blocks[i] += power[j] / (double) wide;
  return gated (blocks);
}

double truePeak (const Mix& m) { const auto all = peaksOf (m, 0, {}); return all.empty() ? 0 : *std::ranges::max_element (all); }

Mastered master (Mix& m, double goal, double ceiling, const std::function<bool (double)>& progress) {
  const auto tell = [&] (double x) { if (progress && ! progress (x)) throw std::runtime_error ("Stopped."); };
  const double top = factor (ceiling), was = loudness (m);
  if (std::isinf (was)) return { was, 0, 0, true };
  tell (.2);
  double gain = goal - was;
  const auto peaks = peaksOf (m, top / factor (gain + 14), [&] (double x) { tell (.2 + .3 * x); });
  tell (.5);
  std::vector<float> curve (m.l.size());
  const double roof = ceiling + HARDEST - decibels (*std::ranges::max_element (peaks)), room = factor (-.05) * top; // turned up no further than `roof`
  gain = std::min (gain, roof);
  double low = 1, now = goal;
  for (int i = 0; i < 9; i++) {
    low = limit (peaks, factor (gain), room, m.rate, curve);
    now = loudness (m, factor (gain), curve);
    tell (.5 + .45 * (i + 1) / 9);
    const double off = goal - now;
    if (i == 8 || std::abs (off) < .05 || (off > 0 && gain >= roof)) break;
    gain = std::min (roof, gain + off * (off > 0 && low < .9 ? 1.5 : 1)); // a working limiter eats some of what is added
  }
  const bool isShort = now < goal - .3;
  const double k = factor (gain);
  for (auto* d : { &m.l, &m.r }) for (size_t i = 0; i < d->size(); i++) (*d)[i] = (float) ((*d)[i] * k * curve[i]);
  const double peak = truePeak (m);
  if (peak > top) { now -= decibels (peak / top); for (auto* d : { &m.l, &m.r }) for (auto& x : *d) x = (float) (x * top / peak); }
  tell (1);
  return { now, std::min (peak, top), -decibels (low), isShort };
}

Ear::Ear (double rate) {
  const auto w = weighting (rate);
  b[0] = w.b0; b[1] = w.b1; b[2] = w.b2; a[0] = w.a1; a[1] = w.a2; c[0] = w.c1; c[1] = w.c2;
}
double Ear::add (double l, double r) {
  double sum = 0;
  for (int s = 0; s < 2; s++) {
    const double in = s ? r : l, mid = b[0] * in + b[1] * x[s][0] + b[2] * x[s][1] - a[0] * y[s][0] - a[1] * y[s][1], out = mid - 2 * y[s][0] + y[s][1] - c[0] * z[s][0] - c[1] * z[s][1];
    x[s][1] = x[s][0]; x[s][0] = in; y[s][1] = y[s][0]; y[s][0] = mid; z[s][1] = z[s][0]; z[s][0] = out;
    sum += out * out;
  }
  return sum;
}

} // namespace daw
