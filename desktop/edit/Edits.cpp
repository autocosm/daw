#include "Edits.h"
#include "../engine/Catalog.h"
#include "Blocks.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <set>

namespace daw::edit {

namespace {
  constexpr double SILENT = -200; // decibels: a side that is all the way down

  /* The loudness that a split strip keeps: that of the two sides where they are now. */
  double evenly (double left, double right) {
    const auto place = [] (double p) { const double at = (p + 1) * std::numbers::pi / 4; return std::pair { std::cos (at), std::sin (at) }; };
    const auto [al, ar] = place (left); const auto [bl, br] = place (right);
    return std::numbers::sqrt2 / std::hypot (al + bl, ar + br);
  }

  using Points = std::vector<std::pair<double, double>>;
  std::string idOf (const Json& x) { const auto it = x.find ("id"); return it != x.end() && it->is_string() ? it->get<std::string>() : std::string(); }
  std::optional<Points> pointsOf (const Json& lanes, std::string_view id) {
    if (lanes.is_array()) for (const auto& l : lanes) if (l.is_object() && idOf (l) == id && l.contains ("points") && l["points"].is_array()) {
      Points out;
      for (const auto& p : l["points"]) if (p.is_array() && p.size() == 2 && p[0].is_number() && p[1].is_number()) out.emplace_back (p[0].get<double>(), p[1].get<double>());
      if (! out.empty()) return out;
    }
    return {};
  }
  double along (const Points& p, double t) {
    if (t <= p.front().first) return p.front().second;
    for (size_t i = p.size(); i-- > 0; ) if (p[i].first <= t + 1e-9) {
      if (i + 1 == p.size() || t - p[i].first < 1e-9) return p[i].second;
      return p[i].second + (p[i + 1].second - p[i].second) * (t - p[i].first) / (p[i + 1].first - p[i].first);
    }
    return p.front().second;
  }
  Json lane (const char* id, const Points& points) { auto list = Json::array(); for (const auto& [t, v] : points) list.push_back (Json::array ({ t, v })); return { { "id", id }, { "points", std::move (list) } }; }

  /* The lanes of a strip that is about to become stereo or mono: one pan becomes two that keep the sound where it is, and back. */
  void turnLanes (Track& t, bool stereo) {
    if (! t.lanes->is_array()) return;
    auto out = Json::array();
    for (const auto& l : *t.lanes) if (const auto id = idOf (l); id != "pan" && id != "left" && id != "right" && id != "trimL" && id != "trimR") out.push_back (l);
    if (stereo) {
      const auto pan = pointsOf (*t.lanes, "pan");
      if (! pan) return;
      Points left, right;
      const auto add = [&] (double at, double v) { const double room = 1 - std::abs (v); left.emplace_back (at, v - room); right.emplace_back (at, v + room); };
      for (size_t i = 0; i < pan->size(); i++) {
        const auto [at, v] = (*pan)[i];
        if (i) if (const auto [a, x] = (*pan)[i - 1]; x * v < 0 && at > a) add (a + (at - a) * x / (x - v), 0); // a point in the middle, where the way out turns round
        add (at, v);
      }
      out.push_back (lane ("left", left)); out.push_back (lane ("right", right));
    } else if (const auto left = pointsOf (*t.lanes, "left"), right = pointsOf (*t.lanes, "right"); left || right) {
      std::set<double> times;
      for (const auto* side : { &left, &right }) if (*side) for (const auto& p : **side) times.insert (p.first);
      Points pan;
      for (const double at : times) pan.emplace_back (at, ((left ? along (*left, at) : t.strip.left) + (right ? along (*right, at) : t.strip.right)) / 2);
      out.push_back (lane ("pan", pan));
    }
    t.lanes = out.empty() ? Json() : std::move (out);
  }

  /* Every time in lists of [time, value]. */
  void scalePoints (Json& points, double k) { if (points.is_array()) for (auto& p : points) if (p.is_array() && ! p.empty() && p[0].is_number()) p[0] = p[0].get<double>() * k; }
  void scaleLanes (Shared<Json>& lanes, double k) { if (lanes->is_array() && ! lanes->empty()) for (auto& l : lanes.edit()) if (l.is_object() && l.contains ("points")) scalePoints (l["points"], k); }

  bool taken (const Song& s, const std::string& name) { return std::ranges::any_of (s.tracks, [&] (auto& t) { return t->name == name; }); }
  int insert (Song& s, Track t, int at) {
    const int place = at < 0 ? (int) s.tracks.size() : std::min (at, (int) s.tracks.size());
    s.tracks.insert (s.tracks.begin() + place, Shared<Track> (std::move (t)));
    return place;
  }
}

// ---------- tracks
std::string kindName (std::string_view type) {
  if (type == "drum") return "Drum";
  const auto& all = Schema::catalog().at ("sources");
  const auto it = all.find (std::string (type));
  return it == all.end() ? std::string (type) : it->at ("label").get<std::string>();
}

namespace {
  /* As in the catalog, where a switch is true or false and a word is a word. */
  Json standard (const Json& described) {
    Json out = Json::object();
    for (const auto& x : described) if (! x.value ("late", false) && x.contains ("def")) out[x.at ("id").get<std::string>()] = x.at ("def");
    return out;
  }
}
Json freshSource (const std::string& type) {
  const auto& all = Schema::catalog().at ("sources");
  const auto it = all.find (type);
  if (it == all.end()) return Json::object();
  const auto params = standard (it->at ("settings"));
  if (type == "midi") return { { "parts", Json::array ({ { { "id", newId() }, { "name", "" }, { "preset", it->at ("presets")[0].at ("name") }, { "params", params } } }) } };
  if (type == "drums") {
    Json pads = it->at ("kits").at ("Studio kit");
    for (auto& p : pads) p["id"] = newId();
    return { { "params", params }, { "preset", "Studio kit" }, { "pads", std::move (pads) } };
  }
  Json out { { "params", params }, { "preset", "" } };
  if (type == "audio") out["fileId"] = "";
  return out;
}
Fx freshEffect (const std::string& type) {
  const auto& all = Schema::catalog().at ("effects");
  Fx e { newId(), type, true, {} };
  Json d { { "id", e.id }, { "type", type }, { "on", true } };
  if (const auto it = all.find (type); it != all.end()) {
    if (it->contains ("settings")) d["params"] = standard (it->at ("settings"));
    if (it->contains ("bands")) { d["preset"] = "Flat"; d["bands"] = it->at ("bands").at ("flat"); d["gain"] = 0; }
  }
  e.data = std::move (d);
  return e;
}

std::string addTrack (Song& s, const std::string& type, const std::string& name, int at) {
  Track t;
  t.id = newId(); t.name = name; t.color = nthColor (s.dyed++);
  for (size_t n = s.tracks.size() + 1; t.name.empty(); n++) if (const auto free = "Channel " + std::to_string (n); ! taken (s, free)) t.name = free;
  setKind (t, type);
  t.effects.push_back (freshEffect ("eq"));
  const auto id = t.id;
  insert (s, std::move (t), at);
  return id;
}

void setKind (Track& t, const std::string& type) {
  t.type = type;
  if (! t.source (type)) t.sources.emplace_back (type, freshSource (type));
}

std::string nameAfter (const Song& s, const std::string& name) {
  auto stem = name;
  int n = 1;
  if (const auto space = name.find_last_of (' '); space != std::string::npos && space + 1 < name.size() && name.size() - space < 8 && std::all_of (name.begin() + (std::ptrdiff_t) space + 1, name.end(), [] (char c) { return c >= '0' && c <= '9'; })) { stem = name.substr (0, space); n = std::stoi (name.substr (space + 1)); }
  if (stem.size() > 36) { size_t end = 36; while (end > 0 && ((unsigned char) stem[end] & 0xc0) == 0x80) end--; stem.resize (end); } // not in the middle of a letter
  for (int i = n + 1; ; i++) if (const auto next = stem + " " + std::to_string (i); ! taken (s, next)) return next;
}

std::string addCopy (Song& s, const Track& from, int at) {
  Track t = from;
  t.id = newId(); t.name = nameAfter (s, from.name); t.color = nthColor (s.dyed++);
  for (auto& k : t.clips) k.id = newId();
  if (t.isFrozen()) for (auto& k : t.frozen.edit()) k["id"] = newId();
  std::map<std::string, std::string> now;
  for (auto& e : t.effects) { const auto had = e.id; now[had] = e.id = newId(); }
  for (auto& [_, list] : t.kit) for (auto& e : list) {
    const auto had = e.id;
    now[had] = e.id = newId();
    const auto other = [&] (const Json& x) { const auto it = x.find ("key"); return it != x.end() && it->is_string() && it->get<std::string>().starts_with (from.id + "/"); }; // one that reacts to another drum of its kit
    const auto fix = [&] (Json& x) { x["key"] = t.id + x["key"].get<std::string>().substr (from.id.size()); };
    if (e.data->is_object() && other (*e.data)) fix (e.data.edit());
    if (const auto it = e.data->find ("bands"); it != e.data->end() && it->is_array()) for (size_t i = 0; i < it->size(); i++) if ((*e.data)["bands"][i].is_object() && other ((*e.data)["bands"][i])) fix (e.data.edit()["bands"][i]);
  }
  if (t.lanes->is_array()) {
    auto lanes = Json::array();
    for (auto l : *t.lanes) {
      const auto id = idOf (l);
      if (const auto at_ = id.starts_with ("fx.") ? 0 : id.starts_with ("snd.drums.") ? id.find (".fx.") : id.npos; at_ != id.npos) {
        const auto first = at_ ? at_ + 4 : 3, dot = id.find ('.', first);
        if (const auto it = now.find (id.substr (first, dot - first)); it != now.end() && dot != id.npos) l["id"] = id.substr (0, first) + it->second + id.substr (dot);
      }
      if (id.starts_with ("send.") && ! s.strip (id.substr (5))) continue;
      lanes.push_back (std::move (l));
    }
    t.lanes = lanes.empty() ? Json() : std::move (lanes);
  }
  const auto bus = [&] (const std::string& id) { return std::ranges::any_of (s.buses, [&] (auto& b) { return b->id == id; }); };
  if (! t.to.empty() && ! bus (t.to)) t.to.clear(); // it stays with the master if that bus is gone
  std::erase_if (t.sends, [&] (auto& x) { return ! bus (x.to); });
  const auto id = t.id;
  insert (s, std::move (t), at);
  return id;
}

void removeTracks (Song& s, const std::vector<std::string>& ids) { std::erase_if (s.tracks, [&] (auto& t) { return std::ranges::count (ids, t->id) > 0; }); }

void moveTracks (Song& s, const std::vector<std::string>& ids, int to) {
  std::vector<Shared<Track>> moved, before, after;
  for (int i = 0; i < (int) s.tracks.size(); i++) { auto& t = s.tracks[(size_t) i]; (std::ranges::count (ids, t->id) ? moved : i < to ? before : after).push_back (t); }
  s.tracks = std::move (before);
  for (auto* list : { &moved, &after }) s.tracks.insert (s.tracks.end(), list->begin(), list->end());
}

// ---------- strips
Mode modeOf (const Strip& s) { return ! s.stereo ? Mode::mono : s.split ? Mode::split : Mode::stereo; }

void setMode (Track& t, Mode mode) {
  auto& s = t.strip;
  const double middle = (s.left + s.right) / 2;
  if (mode == Mode::mono) { if (s.stereo) turnLanes (t, false); s.stereo = false; s.pan = middle; return; }
  if (! s.stereo) {
    turnLanes (t, true);
    s.stereo = true;
    if (std::abs (s.pan - middle) >= .005) { const double room = 1 - std::abs (s.pan); s.left = s.pan - room; s.right = s.pan + room; } // else the sides go back to their old places
  }
  s.split = mode == Mode::split; s.base = evenly (s.left, s.right);
}

double sideLevel (const Strip& s, bool right) { return s.volume <= OFF ? SILENT : s.volume + (right ? s.trimR : s.trimL); }
void setSideLevel (Strip& s, bool right, double dB) {
  const double mine = dB <= OFF ? SILENT : dB, other = sideLevel (s, ! right), top = std::max (mine, other);
  const auto under = [top] (double x) { return std::max (SILENT, x - top); };
  if (top <= OFF) { s.volume = OFF; s.trimL = s.trimR = 0; return; }
  s.volume = top; s.trimL = under (right ? other : mine); s.trimR = under (right ? mine : other);
}

// ---------- time
void setBpm (Song& s, double bpm) {
  const double k = s.bpm / bpm;
  if (k == 1) return;
  s.bpm = bpm;
  s.loop.start *= k; s.loop.end *= k;
  if (const auto cues = s.more->find ("cues"); cues != s.more->end() && cues->is_object() && cues->contains ("list")) for (auto& c : s.more.edit()["cues"]["list"]) if (c.is_object() && c.contains ("t") && c["t"].is_number()) c["t"] = c["t"].get<double>() * k;
  scaleLanes (s.lanes, k);
  for (auto& b : s.buses) if (b->lanes->is_array()) scaleLanes (b.edit().lanes, k);
  std::vector<blocks::Crossing> pairs;
  for (const auto& t : s.tracks) for (auto& p : blocks::crossed (*t)) pairs.push_back (std::move (p));
  for (auto& shared : s.tracks) {
    auto& t = shared.edit();
    scaleLanes (t.lanes, k);
    t.frozen = Json(); // recorded at the old tempo
    for (auto& c : t.clips) {
      c.start *= k;
      if (c.sound) continue;
      c.offset *= k; c.length *= k;
      for (auto& n : c.notes.edit()) {
        n.t *= k; n.d *= k;
        if (n.more && (n.more->contains ("bend") || n.more->contains ("vol"))) { Json more = *n.more; for (const char* key : { "bend", "vol" }) if (more.contains (key)) scalePoints (more[key], k); n.more = std::make_shared<const Json> (std::move (more)); }
      }
      if (const auto it = c.more->find ("ctl"); it != c.more->end() && it->is_object()) for (auto& [_, list] : c.more.edit()["ctl"].items()) scalePoints (list, k);
    }
  }
  blocks::recross (s, pairs);
}

std::string setSign (Song& s, int bar, int beats, int unit) {
  for (auto& m : s.meter) if (m.bar == bar) { m.beats = std::clamp (beats, 1, Meter::MOST); m.unit = unit; return m.id; }
  s.meter.push_back ({ newId(), bar, std::clamp (beats, 1, Meter::MOST), unit });
  const auto id = s.meter.back().id;
  std::ranges::sort (s.meter, {}, &Sign::bar);
  return id;
}
void moveSign (Song& s, const std::string& id, int bar, int by) {
  const auto it = std::ranges::find (s.meter, id, &Sign::id);
  if (it == s.meter.end()) return;
  while (bar != it->bar && std::ranges::any_of (s.meter, [&] (auto& m) { return m.bar == bar; })) bar += by;
  if (it->bar == 0 || bar < 1) return; // the first one stays where the song begins
  it->bar = bar;
  std::ranges::sort (s.meter, {}, &Sign::bar);
}
void removeSign (Song& s, const std::string& id) { std::erase_if (s.meter, [&] (auto& m) { return m.id == id && m.bar > 0; }); }

bool works (const Fx& fx) {
  if (! fx.on) return false;
  if (fx.type == "eq") { Effect e; e.type = fx.type; e.on = true; e.data = *fx.data; return ! e.idle(); }
  const auto& schema = Schema::effect (fx.type);
  Settings now (schema);
  if (fx.data->is_object()) if (const auto it = fx.data->find ("params"); it != fx.data->end()) now.read (*it);
  if (now.has ("mix")) return now["mix"] > 0;
  if (fx.type != "gain" && fx.type != "graphic" && fx.type != "width" && fx.type != "phase") return true;
  return std::ranges::any_of (schema.all, [&] (const Setting& x) { return ! (now.at (x.id) == x.standard); }); // these four do nothing until something is set
}

} // namespace daw::edit
