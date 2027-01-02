#include "History.h"

#include <algorithm>
#include <cmath>

namespace daw::edit {

Step& History::mark (const Song& now) {
  future.clear();
  if (past.size() >= MOST) past.erase (past.begin());
  return past.emplace_back (now);
}

namespace {
  const Json* padOf (const Json& s, const Json& id) { if (const auto it = s.find ("pads"); s.is_object() && it != s.end()) for (const auto& p : *it) if (p.is_object() && p.contains ("id") && p["id"] == id) return &p; return nullptr; }
  /* A drum machine: which drums there are and what each plays goes back, and how they are set does not, as on other tracks. */
  void rewind (Json& next, const Json& now, const std::string& track, const Step& back) {
    if (! next.is_object() || ! now.is_object() || ! next.contains ("pads") || ! now.contains ("pads")) return;
    const auto keep = [] (Json& to, const Json& from, const char* key) { if (from.contains (key)) to[key] = from[key]; else to.erase (key); };
    if (now.contains ("params") && now["params"].contains ("level")) next["params"]["level"] = now["params"]["level"];
    for (auto& p : next["pads"]) {
      if (! p.is_object() || ! p.contains ("id") || ! p["id"].is_string()) continue;
      const auto* had = padOf (now, p["id"]);
      if (! had) continue;
      const auto strip = track + "/" + p["id"].get<std::string>();
      for (const char* key : { "tune", "decay" }) keep (p, *had, key);
      for (const auto& [part, mark] : { std::pair { "bank", "preset" }, { "synth", "preset" }, { "file", "fileId" } }) if (p.contains (part) && had->contains (part) && p[part].value (mark, Json()) == (*had)[part].value (mark, Json())) p[part] = (*had)[part];
      if (std::ranges::count (back.levels, strip)) continue;
      for (const char* key : { "volume", "pan", "mute", "solo" }) if (! (key[0] == 'm' && back.flag == Step::Flag::mute) && ! (key[0] == 's' && back.flag == Step::Flag::solo)) keep (p, *had, key);
      if (p.contains ("sends") && had->contains ("sends")) for (auto& x : p["sends"]) for (const auto& y : (*had)["sends"]) if (x.is_object() && y.is_object() && x.value ("to", Json()) == y.value ("to", Json())) keep (x, y, "level");
    }
  }
}

bool History::step (Song& s, std::vector<Step>& from, std::vector<Step>& to) {
  if (from.empty()) return false;
  Step back = std::move (from.back());
  from.pop_back();
  auto& other = to.emplace_back (s);
  other.levels = back.levels; other.placed = back.placed; other.sounds = back.sounds; other.flag = back.flag; other.master = back.master;
  const Song& now = other.song;
  Song next = std::move (back.song);
  if (next.id != now.id) { s = std::move (next); return true; } // another project comes back as a whole

  next.name = now.name;
  if (! back.master) next.volume = now.volume;
  const double k = now.bpm / next.bpm;
  const Loop loop { now.loop.start * k, now.loop.end * k, now.loop.on }; // it follows the tempo
  if (std::abs (loop.start - next.loop.start) < 1e-9 && std::abs (loop.end - next.loop.end) < 1e-9) next.loop.on = loop.on; else next.loop = loop; // and comes back exactly
  if (const auto it = now.more->find ("mastering"); it != now.more->end()) { if (! next.more->contains ("mastering") || (*next.more)["mastering"] != *it) next.more.edit()["mastering"] = *it; }
  else if (next.more->contains ("mastering")) next.more.edit().erase ("mastering");

  const auto in = [] (const std::vector<std::string>& list, const std::string& id) { return std::ranges::count (list, id) > 0; };
  for (auto* list : { &next.tracks, &next.buses }) for (auto& shared : *list) {
    const auto* had = now.strip (shared->id);
    if (! had || had == shared.get()) continue;
    Track t = *shared;
    if (! in (back.levels, t.id)) {
      const Strip was = t.strip;
      t.strip = had->strip;
      if (was.stereo != had->strip.stereo || was.split != had->strip.split || in (back.placed, t.id)) { t.strip.stereo = was.stereo; t.strip.split = was.split; t.strip.base = was.base; t.strip.pan = was.pan; t.strip.left = was.left; t.strip.right = was.right; }
      if (back.flag == Step::Flag::mute) t.strip.mute = was.mute;
      if (back.flag == Step::Flag::solo) t.strip.solo = was.solo;
      for (auto& x : t.sends) for (const auto& y : had->sends) if (x.to == y.to) x.level = y.level;
    }
    if (! t.bus && ! in (back.sounds, t.id)) for (auto& [type, settings] : t.sources) for (const auto& [kind, now_] : had->sources) if (kind == type) settings = now_;
    if (const bool mine = std::ranges::any_of (back.levels, [&] (const auto& x) { return x.starts_with (t.id + "/"); }); ! t.bus && (in (back.sounds, t.id) || mine || (back.flag != Step::Flag::none && ! t.drums().empty())))
      for (auto& [type, settings] : t.sources) if (type == "drums") {
        const Json was = *shared->source (type);
        for (const auto& [kind, now_] : had->sources) if (kind == type) { settings = was; rewind (settings.edit(), *now_, t.id, back); }
      }
    unfold (t, unfolded (*had));
    if (! (t == *shared)) shared = Shared<Track> (std::move (t));
  }
  s = std::move (next);
  return true;
}

} // namespace daw::edit
