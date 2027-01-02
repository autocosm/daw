#include "Stretches.h"

#include <algorithm>
#include <cmath>

namespace daw::edit::moving {

namespace {
  double number (const Json& v, double otherwise = 0) { return v.is_number() ? v.get<double>() : otherwise; }
  const Clip* clipOf (const Song& s, const std::string& owner, const std::string& id) { const auto* t = s.track (owner); return t ? t->clip (id) : nullptr; }
}

std::optional<Steering::Kind> handOf (const std::string& id) {
  for (const auto k : { Steering::sustain, Steering::bend, Steering::mod }) if (id == HAND + Steering::NAMES[k]) return k;
  return {};
}
bool used (const Track& t, Steering::Kind k) { return std::ranges::any_of (t.clips, [&] (const auto& c) { return ! c.sound && ! Steering::of (c).lists[(size_t) k].empty(); }); }

std::vector<std::string> rowsOf (const Song& s, const std::string& owner) {
  std::vector<std::string> out;
  const auto* t = s.track (owner);
  if (t && ! t->bus) {
    if (std::ranges::any_of (t->clips, &Clip::sound)) out.push_back (GAIN);
    if (t->type != "audio") for (const auto k : { Steering::sustain, Steering::bend, Steering::mod }) if (used (*t, k)) out.push_back (HAND + Steering::NAMES[k]);
  }
  for (auto& id : idsOf (s, owner)) {
    if (t && id.starts_with ("snd.") && ! id.starts_with ("snd." + t->type + ".")) continue;
    if (specOf (s, owner, id)) out.push_back (std::move (id));
  }
  return out;
}

std::optional<Spec> rowSpec (const Song& s, const std::string& owner, const std::string& id, double wheel) {
  if (isGain (id)) {
    Spec x { id, "Mix", "Gain", {}, {}, true, {} };
    x.dial.id = "gain"; x.dial.label = "Gain"; x.dial.min = blocks::QUIETEST; x.dial.max = blocks::LOUDEST; x.dial.unit = "dB"; x.dial.bipolar = true;
    return x;
  }
  const auto hand = handOf (id);
  if (! hand) return specOf (s, owner, id);
  Spec x { id, "Mix", *hand == Steering::sustain ? "Sustain pedal" : *hand == Steering::bend ? "Pitch bend" : "Mod wheel", {}, {}, false, {} };
  x.dial.label = x.label;
  if (*hand == Steering::sustain) x.options = { { 0, "Up" }, { 1, "Down" } };
  else if (*hand == Steering::mod) x.dial.unit = "%";
  else {
    if (const auto* t = s.track (owner)) for (const auto& c : t->clips) if (! c.sound) { const auto was = Steering::of (c); for (const auto& p : was.lists[Steering::bend]) wheel = std::max (wheel, std::abs (p.second)); }
    x.dial.max = std::ceil (wheel); x.dial.min = -x.dial.max; x.dial.unit = "st"; x.dial.bipolar = true; x.dial.digits = 2;
  }
  return x;
}

std::vector<Stretch> stretchesOf (const Song& s, const std::string& owner, const std::string& id) {
  const auto hand = handOf (id);
  if (! hand && ! isGain (id)) { Stretch x; x.points = pointsOf (s, owner, id); return { std::move (x) }; }
  std::vector<Stretch> out;
  const auto* t = s.track (owner);
  if (! t) return out;
  for (const auto& c : t->clips) if (c.sound == ! hand) {
    Stretch x { c.id, c.start, c.end(), 0, {} };
    if (! hand) for (const auto& p : blocks::corners (c)) x.points.emplace_back (p.t - c.offset + c.start, p.dB);
    else {
      const auto list = Steering::of (c).lists[(size_t) *hand];
      x.first = Steering::value (*hand, list, c.offset);
      for (const auto& [at, v] : list) if (at >= c.offset - 1e-6 && at <= c.offset + c.length) x.points.emplace_back (at + c.start - c.offset, v);
    }
    out.push_back (std::move (x));
  }
  std::ranges::stable_sort (out, {}, &Stretch::from);
  return out;
}

std::optional<Json> at (const Song& s, const std::string& owner, const std::string& id, const Spec& spec, const Stretch& x, double t) {
  if (const auto hand = handOf (id)) {
    Bend list { { x.from, x.first } };
    for (const auto& p : x.points) list.emplace_back (p.first, number (p.second));
    return Json (Steering::value (*hand, list, t));
  }
  if (isGain (id)) { const auto* c = clipOf (s, owner, x.clip); return c ? std::optional<Json> (blocks::dbAt (*c, t - x.from)) : std::nullopt; }
  return x.points.empty() ? std::nullopt : std::optional (at (spec, x.points, t));
}

void put (Song& s, const std::string& owner, const std::string& id, const std::string& clip, const Points& points) {
  const auto hand = handOf (id);
  if (! hand && ! isGain (id)) { put (s, owner, id, points); return; }
  if (! clipOf (s, owner, clip)) return;
  auto& c = *s.edit (owner)->clip (clip);
  const double shift = c.offset - c.start, from = c.start, to = c.end();
  if (hand) {
    auto all = Steering::of (c);
    auto& list = all.lists[(size_t) *hand];
    Bend now;
    for (const auto& p : list) if (p.first < c.offset - 1e-6) now.push_back (p);
    for (const auto& p : points) now.emplace_back (std::max (c.offset, p.first + shift), number (p.second));
    for (const auto& p : list) if (p.first > c.offset + c.length) now.push_back (p);
    list = std::move (now);
    all.put (c);
    return;
  }
  constexpr double NEAR = .003;
  Slope line;
  for (const auto& p : blocks::points (c)) if (p.first < c.offset - NEAR || p.first > c.offset + c.length + NEAR) line.push_back (p); // what lies outside the block stays for when it is made longer
  if (points.empty() && line.empty()) { c.curve.clear(); blocks::setGain (c, 0); return; }
  double last = -1e12;
  for (size_t i = 0; i < points.size(); i++) {
    double t = points[i].first;
    if (i && i + 1 < points.size()) t = std::min (to - GAP, std::max (std::max (from, last) + GAP, t));
    last = t;
    line.emplace_back (t + shift, number (points[i].second));
  }
  blocks::setLine (c, std::move (line));
}

void clear (Song& s, const std::string& owner, const std::string& id) {
  const auto hand = handOf (id);
  if (! hand) { if (! isGain (id)) put (s, owner, id, Points()); return; }
  const auto* t = s.track (owner);
  if (! t) return;
  std::vector<std::string> ids;
  for (const auto& c : t->clips) if (! c.sound && ! Steering::of (c).lists[(size_t) *hand].empty()) ids.push_back (c.id);
  for (const auto& k : ids) { auto& c = *s.edit (owner)->clip (k); auto all = Steering::of (c); all.lists[(size_t) *hand].clear(); all.put (c); }
}

} // namespace daw::edit::moving
