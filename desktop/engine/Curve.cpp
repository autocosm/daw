#include "Curve.h"

#include <algorithm>
#include <cmath>

namespace daw {

float Curve::at (double frame) const {
  const auto next = std::upper_bound (points.begin(), points.end(), frame, [] (double f, const Point& p) { return f < p.frame; });
  if (next == points.begin()) return first;
  const auto& a = next[-1];
  if (next == points.end() || a.value == next->value) return a.value;
  return (float) (a.value + ((double) next->value - a.value) * (frame - a.frame) / (next->frame - a.frame));
}

bool Curve::fill (float* out, const Stretch& s, int jump) const {
  const int64_t end = s.from + s.n, turn = s.until - jump; // `turn`: from here on it heads for where the song jumps to
  if (points.empty()) { out[0] = first; return true; }
  const auto after = [this] (double frame) { return std::upper_bound (points.begin(), points.end(), frame, [] (double f, const Point& p) { return f < p.frame; }); };
  auto next = after ((double) s.from);
  const bool jumps = s.until != INT64_MAX && end > turn;
  if (! jumps && (next == points.end() || (next->frame > (double) end && (next == points.begin() || next[-1].value == next->value)))) { out[0] = at ((double) s.from); return true; }
  for (int i = 0; i < s.n; ) {
    const double frame = (double) (s.from + i);
    while (next != points.end() && next->frame <= frame) ++next;
    // up to the next point, all samples are on one line
    const int stop = next == points.end() ? s.n : (int) std::min<double> (s.n, std::max<double> (i + 1, std::ceil (next->frame - (double) s.from)));
    const float a = next == points.begin() ? first : next[-1].value;
    if (next == points.begin() || next == points.end() || a == next->value) std::fill (out + i, out + stop, a);
    else {
      const double t = next[-1].frame, slope = ((double) next->value - a) / (next->frame - t);
      for (int k = i; k < stop; k++) out[k] = (float) (a + slope * ((double) (s.from + k) - t));
    }
    i = stop;
  }
  if (jumps) {
    const float there = at ((double) s.next);
    for (int i = (int) std::max<int64_t> (0, turn - s.from); i < s.n; i++) out[i] += (there - out[i]) * (float) (s.from + i - turn) / (float) jump;
  }
  return false;
}

} // namespace daw
