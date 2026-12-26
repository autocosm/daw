#include "History.h"

#include <algorithm>
#include <cmath>

namespace daw::edit {

Step& History::mark (const Song& now) {
  future.clear();
  if (past.size() >= MOST) past.erase (past.begin());
  return past.emplace_back (now);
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
    if (! (t == *shared)) shared = Shared<Track> (std::move (t));
  }
  s = std::move (next);
  return true;
}

} // namespace daw::edit
