#include "Meter.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>

namespace daw::edit {

namespace {
  constexpr double NEAR = 1e-6; // seconds: closer than this is on the line
  constexpr double NEVER = std::numeric_limits<double>::infinity();
  double whole (double x) { return std::floor (x + .5); }
}

std::vector<Sign> Meter::clean (std::vector<Sign> list) {
  std::map<int, Sign> all { { 0, {} } };
  for (auto& m : list) if (std::ranges::count (UNITS, m.unit) && m.beats >= 1 && m.bar >= 0) { m.beats = std::min (m.beats, MOST); const int bar = m.bar; all[bar] = std::move (m); }
  std::vector<Sign> out;
  for (auto& [_, m] : all) out.push_back (std::move (m));
  return out;
}

Meter::Meter (const std::vector<Sign>& list, double bpm) : quarter (60 / bpm) {
  double t = 0;
  for (size_t i = 0; i < list.size(); i++) {
    Span s { list[i] };
    s.beat = quarter * 4 / s.unit; s.len = s.beat * s.beats; s.t = t;
    s.end = i + 1 < list.size() ? t + (list[i + 1].bar - s.bar) * s.len : NEVER;
    t = s.end;
    spans.push_back (std::move (s));
  }
}

const Meter::Span& Meter::at (double t) const { for (size_t i = spans.size(); i-- > 1; ) if (t >= spans[i].t - NEAR) return spans[i]; return spans.front(); }

Meter::Where Meter::where (double t) const {
  const auto& s = at (t);
  const double n = std::floor ((t - s.t + NEAR) / s.len), start = s.t + n * s.len, into = std::max (0.0, t - start);
  const int beat = std::min (s.beats - 1, (int) std::floor ((into + NEAR) / s.beat));
  return { s.bar + (int) n, beat, std::max (0.0, into / s.beat - beat), start, &s };
}
std::string Meter::say (double t) const {
  const auto w = where (t);
  char text[32];
  std::snprintf (text, sizeof text, "%.2f", w.beat + 1 + std::min (.99, whole (w.part * 100) / 100));
  std::string beat = text;
  while (beat.back() == '0') beat.pop_back();
  if (beat.back() == '.') beat.pop_back();
  return "Bar " + std::to_string (w.bar + 1) + ", beat " + beat;
}
double Meter::timeOf (int bar) const { for (size_t i = spans.size(); i-- > 0; ) if (bar >= spans[i].bar || i == 0) return spans[i].t + (bar - spans[i].bar) * spans[i].len; return 0; }
int Meter::barNear (double t) const { const auto& s = at (t); return s.bar + (int) whole ((t - s.t) / s.len); }
double Meter::barAfter (double t) const { const auto w = where (t); return t - w.start < NEAR * 2 ? w.start : w.start + w.span->len; }

double Meter::step (const Span& s, double least) const {
  const bool threes = s.unit >= 8 && s.beats > 3 && s.beats % 3 == 0;
  std::vector<double> parts;
  for (double n : { .25, .5, 1., 2. }) if (n * quarter <= s.beat + NEAR) parts.push_back (n * quarter);
  if (threes) parts.push_back (s.beat * 3); else if (s.beats % 2 == 0) parts.push_back (s.beat * 2);
  for (double p : parts) if (p >= least && p < s.len - NEAR) return p;
  double n = 1;
  while (n * s.len < least) n *= 2;
  return n * s.len;
}

std::vector<Meter::Line> Meter::lines (double from, double to, double least) const {
  std::vector<Line> out;
  for (const auto& s : spans) {
    if (s.end <= from || s.t > to) continue;
    const double by = step (s, least);
    const auto each = std::max<int64_t> (1, (int64_t) whole (s.len / by)), bars = std::max<int64_t> (1, (int64_t) whole (by / s.len));
    for (int64_t i = std::max<int64_t> (0, (int64_t) std::floor ((from - s.t) / by)); ; i++) {
      const auto n = i / each * bars;
      const double in = (double) (i % each) * by, t = s.t + (double) n * s.len + in;
      if (t > to || t >= s.end - NEAR) break;
      const double beat = in / s.beat;
      out.push_back ({ t, s.bar + (int) n, (int) std::floor (beat + NEAR), i % each == 0 ? 2 : std::abs (beat - whole (beat)) < NEAR ? 1 : 0 });
    }
  }
  return out;
}

double Meter::snap (double t, double least, bool down) const {
  const auto& s = at (t);
  const double by = step (s, least), from = by < s.len - NEAR ? s.t + std::floor ((t - s.t + NEAR) / s.len) * s.len : s.t;
  const double line = from + (down ? std::floor ((t - from) / by + NEAR) : whole ((t - from) / by)) * by;
  const double next = std::min (s.end, by < s.len - NEAR ? from + s.len : NEVER); // the grid starts again at each bar, and at each change
  return line > next || (! down && next - t < std::abs (line - t)) ? next : line;
}

} // namespace daw::edit
