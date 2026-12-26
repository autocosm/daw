#include "Steering.h"

#include <algorithm>
#include <cmath>

namespace daw::edit {

namespace {
  constexpr double FINEST[] { 0, .03, .015 }; // how far a curve may be simplified
  constexpr double GRID = .02, REST = .12;    // seconds: between two changes on a slope, and without one until it counts as holding still
  int before (const Bend& list, double t) { return (int) (std::upper_bound (list.begin(), list.end(), t + 1e-9, [] (double x, const auto& p) { return x < p.first; }) - list.begin()) - 1; }
}

Steering Steering::of (const Clip& k) {
  Steering out;
  if (! k.more->is_object()) return out;
  const auto ctl = k.more->find ("ctl");
  if (ctl == k.more->end() || ! ctl->is_object()) return out;
  for (size_t i = 0; i < 3; i++) if (const auto it = ctl->find (NAMES[i]); it != ctl->end() && it->is_array())
    for (const auto& p : *it) if (p.is_array() && p.size() >= 2 && p[0].is_number() && p[1].is_number()) out.lists[i].emplace_back (p[0].get<double>(), p[1].get<double>());
  return out;
}
void Steering::put (Clip& k) const {
  if (none()) { if (k.more->is_object() && k.more->contains ("ctl")) k.more.edit().erase ("ctl"); return; }
  Json ctl = Json::object();
  for (size_t i = 0; i < 3; i++) if (! lists[i].empty()) { auto& a = ctl[NAMES[i]] = Json::array(); for (const auto& [t, v] : lists[i]) a.push_back ({ t, v }); }
  auto& more = k.more.edit();
  if (! more.is_object()) more = Json::object();
  more["ctl"] = std::move (ctl);
}

double Steering::value (Kind kind, const Bend& list, double t) { const int i = before (list, t); return i < 0 ? 0 : kind == sustain ? list[(size_t) i].second : along (list, t); }

double Steering::held (double t, double most) const {
  const auto& list = lists[sustain];
  const int i = before (list, t);
  if (i < 0 || list[(size_t) i].second < .5) return t;
  for (auto j = (size_t) i; j < list.size(); j++) if (list[j].second < .5) return std::max (t, std::min (most, list[j].first));
  return std::max (t, most);
}

Steering Steering::cut (double from, double to) const {
  Steering out;
  for (size_t i = 0; i < 3; i++) {
    Bend points;
    if (const double v = value ((Kind) i, lists[i], from); v != 0) points.emplace_back (0, v);
    for (const auto& [t, v] : lists[i]) if (t > from && t <= to) points.emplace_back (t - from, v);
    if (std::ranges::any_of (points, [] (const auto& p) { return p.second != 0; })) out.lists[i] = std::move (points);
  }
  return out;
}

Bend Steering::lay (Kind kind, const Bend& list, const Bend& played) {
  if (played.empty()) return list;
  const double a = played.front().first, b = played.back().first;
  Bend sooner, later, points;
  for (const auto& p : list) if (p.first < a) sooner.push_back (p); else if (p.first > b) later.push_back (p);
  if (kind == sustain) {
    for (const auto& p : played) if (p.second != (points.empty() ? value (kind, sooner, a) : points.back().second)) points.push_back (p);
    if (! later.empty() && ! points.empty()) if (const double was = value (kind, list, b); was != points.back().second) points.emplace_back (b + 1e-3, was);
  } else {
    const double old = value (kind, list, a);
    if (! sooner.empty() || old != 0) points.emplace_back (a, old);
    for (const auto& p : played) { if (! points.empty() && p.first - points.back().first > REST) points.emplace_back (p.first - GRID, points.back().second); points.push_back (p); }
    if (! later.empty()) if (const double x = value (kind, list, b); x != points.back().second) points.emplace_back (b, x);
    points = thin (points, FINEST[kind]);
  }
  sooner.insert (sooner.end(), points.begin(), points.end()); sooner.insert (sooner.end(), later.begin(), later.end());
  return sooner;
}

Bend thin (const Bend& points, double most) {
  if (points.size() < 3) return points;
  std::vector<bool> keep (points.size());
  keep.front() = keep.back() = true;
  std::vector<std::pair<size_t, size_t>> todo { { 0, points.size() - 1 } };
  while (! todo.empty()) {
    const auto [a, b] = todo.back(); todo.pop_back();
    const auto [ta, ya] = points[a]; const auto [tb, yb] = points[b];
    double far = most; size_t at = 0;
    for (size_t k = a + 1; k < b; k++) { const double d = std::abs (points[k].second - (tb > ta ? ya + (yb - ya) * (points[k].first - ta) / (tb - ta) : ya)); if (d > far) { far = d; at = k; } }
    if (at) { keep[at] = true; todo.emplace_back (a, at); todo.emplace_back (at, b); }
  }
  Bend out;
  for (size_t i = 0; i < points.size(); i++) if (keep[i]) out.push_back (points[i]);
  return out;
}

} // namespace daw::edit
