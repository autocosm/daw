#include "Lanes.h"
#include "effects/Eq.h"

#include <algorithm>
#include <cmath>

namespace daw {

namespace {
  double position (const Setting& s, double v) { v = std::clamp (v, s.min, s.max); if (s.fader) return 1 - std::sqrt ((s.max - v) / (s.max - s.min)); return std::clamp (s.log ? std::log (v / s.min) / std::log (s.max / s.min) : (v - s.min) / (s.max - s.min), 0., 1.); }
  double valueOf (const Setting& s, double x) {
    x = std::clamp (x, 0., 1.);
    const double v = s.fader ? s.max - (s.max - s.min) * ((1 - x) * (1 - x)) : s.log ? s.min * std::pow (s.max / s.min, x) : s.min + x * (s.max - s.min);
    return s.step != 0 ? whole (v / s.step) * s.step : v;
  }
  /* The last point at or before a time, or -1. */
  int before (const Line& l, double t) { return (int) (std::upper_bound (l.points.begin(), l.points.end(), t + 1e-9, [] (double x, const auto& p) { return x < p.first; }) - l.points.begin()) - 1; }

  /* Settings that cost a lot to change go in larger steps. */
  double everyOf (std::string_view type, std::string_view key) {
    static const std::map<std::string, std::map<std::string, double, std::less<>>, std::less<>> coarse = [] {
      std::map<std::string, std::map<std::string, double, std::less<>>, std::less<>> all {
        { "reverb", { { "decay", .5 }, { "bright", .4 } } }, { "compressor", { { "color", .1 } } }, { "eq", { { "duck", .06 } } },
        { "gate", { { "hold", .25 }, { "range", .04 }, { "ratio", .04 }, { "knee", .04 }, { "threshold", .03 } } }, { "debleed", { { "low", .1 }, { "high", .1 } } },
        { "envelope", { { "hold", .25 }, { "start", .03 }, { "full", .03 }, { "dyn", .03 }, { "bend", .03 } } },
        { "sampler", { { "reverbSize", .5 }, { "drive", .06 } } }, { "strings", { { "reverbSize", .5 }, { "drive", .06 }, { "bodySize", .4 }, { "bodyRing", .4 }, { "alongRoot", .4 } } },
        { "synth", { { "reverbSize", .5 }, { "drive", .06 } } }, { "additive", { { "reverbSize", .5 }, { "drive", .06 }, { "tilt", .06 }, { "odd", .06 }, { "morph", .04 } } } };
      for (const char* k : { "size", "decay", "distance", "density", "bright", "hold", "holdNote" }) all["space"][k] = .5;
      for (const char* k : { "width", "depth", "height", "decay", "scatter", "micX", "micY", "micZ", "spread", "angle", "turn" }) all["room"][k] = .16;
      for (int n = 1; n <= 6; n++) {
        const auto i = std::to_string (n);
        for (const char* k : { "bandFreq", "band", "bandQ" }) all["space"][k + i] = .5;
        for (const char* k : { "threshold", "range", "ratio", "knee", "gain" }) all["multiband"][k + i] = .04;
        for (const char* k : { "low", "high", "from", "to" }) all["multiband"][k + i] = .1;
      }
      return all;
    }();
    const auto of = coarse.find (type);
    if (of == coarse.end()) return GRID;
    const auto dot = key.rfind ('.');
    const auto it = of->second.find (dot == key.npos ? key : key.substr (dot + 1));
    return it == of->second.end() ? GRID : it->second;
  }
}

Value Line::at (double t) const {
  const int i = before (*this, t);
  const auto& a = points[(size_t) std::max (i, 0)];
  if (i < 0 || i + 1 == (int) points.size() || hold) return a.second;
  const auto& b = points[(size_t) i + 1];
  if (a.second == b.second || t - a.first < 1e-9) return a.second;
  const double x = position (setting, a.second.number);
  return { valueOf (setting, x + (position (setting, b.second.number) - x) * (t - a.first) / (b.first - a.first)), {} };
}

std::optional<Setting> settingOf (const Effect& e, std::string_view key) {
  Setting s;
  s.id = key;
  const auto options = [&] (std::vector<std::string> list) { s.choices = std::move (list); return s; };
  if (key == "on") return options ({ "false", "true" });
  if (e.type != "eq") {
    const auto& schema = Schema::effect (e.type);
    const int i = schema.find (key);
    if (i < 0 || schema.all[(size_t) i].fixed) return {};
    return schema.all[(size_t) i];
  }
  const auto range = [&] (double lo, double hi, bool log = false) { s.min = lo; s.max = hi; s.log = log; return s; };
  if (key == "gain") return range (-24, 24);
  const auto dot = key.find ('.');
  if (key.empty() || key[0] != 'b' || dot == key.npos) return {};
  if (const int band = std::atoi (std::string (key.substr (1, dot - 1)).c_str()); band < 0 || band >= fx::BANDS) return {};
  const auto what = key.substr (dot + 1);
  if (what == "freq") return range (20, 20000, true);
  if (what == "gain") return range (-24, 24);
  if (what == "q") return range (.1, 30, true);
  if (what == "duck") return range (0, 24);
  if (what == "threshold") return range (-60, 0);
  if (what == "attack") return range (.001, .2, true);
  if (what == "release") return range (.02, 1, true);
  if (what == "on") return options ({ "false", "true" });
  if (what == "slope") return options ({ "12", "24", "48" });
  if (what == "type") return options ({ "bell", "notch" });
  return {};
}

std::optional<Line> lineOf (const Motion& m, std::string group, std::string key, const Setting& s, std::string_view type) {
  Line l { m.id, std::move (group), key, s, {}, ! s.choices.empty() || s.step != 0, everyOf (type, key) };
  for (const auto& p : m.points) {
    if (! p.is_array() || p.size() < 2 || ! p[0].is_number() || p[0].get<double>() < 0) continue;
    if (s.choices.empty()) { if (p[1].is_number()) l.points.push_back ({ p[0].get<double>(), { std::clamp (p[1].get<double>(), s.min, s.max), {} } }); continue; }
    Setting none = s;
    none.standard = { 0, "\n" }; // stands for what is not one of the choices
    if (auto v = none.read (p[1]); v.text != "\n") l.points.push_back ({ p[0].get<double>(), std::move (v) });
  }
  std::ranges::stable_sort (l.points, {}, [] (const auto& p) { return p.first; });
  if (l.points.empty()) return {};
  return l;
}

Effect steady (Effect e, const std::vector<Line>& lines) {
  for (const auto& l : lines) {
    const auto& v = l.points.front().second;
    const Json x = l.setting.choices.empty() ? Json (v.number) : Json (v.text);
    if (l.key == "on") { e.on = v.text == "true"; e.data["on"] = e.on; continue; }
    if (e.type != "eq") { e.data["params"][l.key] = x; continue; }
    const auto dot = l.key.find ('.');
    if (dot == l.key.npos) { e.data[l.key] = x; continue; }
    const auto n = (size_t) std::atoi (l.key.c_str() + 1);
    const auto what = l.key.substr (dot + 1);
    const auto bands = e.data.find ("bands");
    if (bands == e.data.end() || ! bands->is_array() || n >= bands->size()) continue;
    const Json as = what == "slope" ? Json (std::atoi (v.text.c_str())) : what == "on" ? Json (v.text == "true") : x;
    (*bands)[n][what] = as;
    // the two halves of a split band move together
    if (n > 1 && n < 6 && n + 6 < bands->size() && (what == "type" || what == "threshold" || what == "attack" || what == "release") && (*bands)[n].value ("place", "both") != "both") (*bands)[n + 6][what] = as;
  }
  return e;
}

std::vector<Change> changes (const std::vector<Line>& lines, double from, double to) {
  std::map<std::pair<int64_t, std::string>, size_t> places;
  std::vector<Change> all;
  const double end = to - 1e-9, first = from - 1e-9;
  for (const auto& l : lines) {
    const auto& p = l.points;
    const auto add = [&] (double t, Value v) {
      const auto [it, fresh] = places.try_emplace ({ (int64_t) whole (t * 1e6), l.group }, all.size());
      if (fresh) all.push_back ({ t, l.group, {}, JUMP });
      auto& c = all[it->second];
      const auto had = std::ranges::find (c.moves, &l, [] (const auto& m) { return m.first; });
      if (had != c.moves.end()) had->second = std::move (v); else c.moves.push_back ({ &l, std::move (v) });
      if (! l.hold) c.near = std::max (c.near, l.every);
    };
    for (size_t i = (size_t) std::max (0, before (l, from)); i < p.size() && p[i].first < end + JUMP; i++) {
      const auto& [t, v] = p[i];
      const auto* next = i + 1 < p.size() ? &p[i + 1] : nullptr;
      if (t >= first && t < end && ! (next && next->first == t)) add (t, v);
      if (! next || l.hold) continue;
      if (! (next->second == v) && next->first > t)
        for (double k = std::max (std::floor (t / l.every + 1e-6) + 1, std::ceil (first / l.every)); k * l.every < std::min (next->first - 1e-6, end); k++) add (k * l.every, l.at (k * l.every));
      const double soon = next->first - JUMP; // stay on the old way until just before a jump
      if (i + 2 < p.size() && p[i + 2].first == next->first && soon > t && soon >= first && soon < end) add (soon, l.at (soon));
    }
  }
  std::ranges::stable_sort (all, {}, &Change::time);
  return all;
}

void walk (Settings p, const std::vector<Line>& lines, double until, const std::function<void (const Settings&, double)>& step) {
  std::set<double> marks;
  for (const auto& l : lines) for (const auto& q : l.points) if (q.first < until) marks.insert (q.first);
  const auto set = [&] (double t) { for (const auto& l : lines) p.set (l.key, l.at (t)); };
  double t = 0;
  auto m = marks.begin();
  for (double k = 1; t < until; ) {
    while (m != marks.end() && *m <= t) ++m;
    while (k * GRID <= t + 1e-9) k++;
    const double next = std::min ({ k * GRID, m == marks.end() ? FOREVER : *m, until });
    set (t);
    step (p, next - t);
    t = next;
  }
  set (std::max (0., until));
  step (p, 0);
}

} // namespace daw
