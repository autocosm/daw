#include "Notes.h"

#include <algorithm>

namespace daw {

using Json = nlohmann::ordered_json;

namespace {
  constexpr double RINGS = 4; // seconds after the end of a note in which it still follows the wheels

  double number (const Json& d, const char* key, double other = 0) { const auto it = d.find (key); return it != d.end() && it->is_number() ? it->get<double>() : other; }
  Bend bendOf (const Json& d, const char* key, double least, double most, bool sorted) {
    Bend out;
    if (! d.is_object()) return out;
    const auto it = d.find (key);
    if (it == d.end() || ! it->is_array()) return out;
    for (const auto& p : *it) if (p.is_array() && p.size() >= 2 && p[0].is_number() && p[1].is_number()) out.emplace_back (p[0].get<double>(), std::clamp (p[1].get<double>(), least, most));
    if (sorted) std::ranges::stable_sort (out, {}, [] (const auto& p) { return p.first; });
    return out;
  }
  /* The last point at or before a time, or -1. */
  int before (const Bend& list, double t) { return (int) (std::upper_bound (list.begin(), list.end(), t + 1e-9, [] (double x, const auto& p) { return x < p.first; }) - list.begin()) - 1; }
}

double along (const Bend& curve, double t) {
  int i = (int) curve.size() - 1;
  while (i >= 0 && curve[(size_t) i].first > t) i--;
  if (i < 0) return curve.front().second;
  const auto [a, x] = curve[(size_t) i];
  if (i + 1 == (int) curve.size() || curve[(size_t) i + 1].first <= a) return x;
  const auto& next = curve[(size_t) i + 1];
  return x + (next.second - x) * (t - a) / (next.first - a);
}
Bend later (const Bend& curve, double by) {
  if (curve.empty()) return {};
  Bend out { { 0, along (curve, by) } };
  for (const auto& [t, v] : curve) if (t > by) out.emplace_back (t - by, v);
  return out;
}

NoteBlock NoteBlock::from (const Json& d) {
  NoteBlock k;
  k.start = number (d, "start"); k.offset = number (d, "offset"); k.length = number (d, "length");
  if (const auto it = d.find ("mute"); it != d.end() && it->is_boolean()) k.mute = it->get<bool>();
  if (const auto it = d.find ("notes"); it != d.end() && it->is_array()) for (const auto& x : *it) {
    if (! x.is_object() || ! x.contains ("note") || ! x["note"].is_number() || ! x.contains ("t") || ! x["t"].is_number()) continue;
    Note n;
    n.t = number (x, "t"); n.d = number (x, "d"); n.note = std::clamp ((int) number (x, "note"), 0, 127); n.vel = std::clamp (number (x, "vel", 100), 0., 127.);
    if (const auto v = x.find ("v"); v != x.end() && v->is_string()) n.part = v->get<std::string>();
    n.bend = bendOf (x, "bend", -127, 127, false); n.vol = bendOf (x, "vol", 0, 16, false);
    k.notes.push_back (std::move (n));
  }
  if (const auto ctl = d.find ("ctl"); ctl != d.end()) {
    k.sustain = bendOf (*ctl, "sustain", 0, 1, true); k.bend = bendOf (*ctl, "bend", -48, 48, true); k.mod = bendOf (*ctl, "mod", 0, 1, true);
  }
  return k;
}

double NoteBlock::held (double t, double most) const {
  const int i = before (sustain, t);
  if (i < 0 || sustain[(size_t) i].second < .5) return t;
  for (size_t k = (size_t) i; k < sustain.size(); k++) if (sustain[k].second < .5) return std::max (t, std::min (most, sustain[k].first));
  return std::max (t, most);
}

Wheels NoteBlock::wheels (double from, double lasts) const {
  Wheels out;
  for (const auto& [list, to] : { std::pair { &bend, &out.bend }, std::pair { &mod, &out.mod } }) {
    if (list->empty()) continue;
    Bend whole { { -1e6, 0 }, { list->front().first, 0 } };
    whole.insert (whole.end(), list->begin(), list->end());
    auto curve = later (whole, from);
    const auto until = std::ranges::find_if (curve, [&] (const auto& p) { return p.first > lasts + RINGS; });
    if (until != curve.end()) curve.erase (until + 1, curve.end());
    if (std::ranges::any_of (curve, [] (const auto& p) { return p.second != 0; })) *to = std::move (curve);
  }
  return out;
}

std::vector<Hit> hits (const std::vector<NoteBlock>& blocks) {
  std::vector<Hit> all;
  for (const auto& k : blocks) if (! k.mute) for (const auto& n : k.notes) {
    if (n.t < k.offset - 1e-6 || n.t >= k.offset + k.length) continue; // trimmed away
    const double end = k.offset + k.length, off = std::min (n.t + n.d, end);
    all.push_back ({ k.start + n.t - k.offset, k.start - k.offset + (k.sustain.empty() ? off : k.held (off, end)), &n, &k });
  }
  std::ranges::stable_sort (all, {}, &Hit::start);
  return all;
}

} // namespace daw
