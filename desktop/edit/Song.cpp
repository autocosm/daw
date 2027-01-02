#include "Song.h"
#include "../engine/Upgrade.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <random>
#include <stdexcept>

namespace daw::edit {

namespace {
  constexpr int HUES = 18, COLORS = 4 * HUES;

  double number (const Json& d, const char* key, double other = 0) { const auto it = d.find (key); return it != d.end() && it->is_number() ? it->get<double>() : other; }
  bool flag (const Json& d, const char* key, bool other = false) { const auto it = d.find (key); return it != d.end() && it->is_boolean() ? it->get<bool>() : other; }
  std::string text (const Json& d, const char* key, const std::string& other = {}) {
    const auto it = d.find (key);
    return it == d.end() ? other : it->is_string() ? it->get<std::string>() : it->is_number_integer() ? std::to_string (it->get<int64_t>()) : other;
  }
  const Json& at (const Json& d, const char* key) {
    static const Json nothing;
    if (! d.is_object()) return nothing;
    const auto it = d.find (key);
    return it != d.end() ? *it : nothing;
  }
  /* Whole numbers are written without a point, as JavaScript does. */
  Json num (double v) { return v == std::floor (v) && std::abs (v) < 1e15 ? Json ((int64_t) v) : Json (v); }
  /* What is left of an object without the keys that are known here. */
  Json rest (const Json& d, std::initializer_list<const char*> known) {
    Json out = d.is_object() ? d : Json::object();
    for (const auto* k : known) out.erase (k);
    return out;
  }
  void add (Json& d, const Json& more) { if (more.is_object()) for (const auto& [k, v] : more.items()) if (! d.contains (k)) d[k] = v; }

  Clip clipFrom (const Json& d) {
    Clip k;
    k.id = text (d, "id", newId()); k.name = text (d, "name"); k.fileId = text (d, "fileId"); k.sound = text (d, "kind") == "audio";
    k.start = std::max (0., number (d, "start")); k.offset = number (d, "offset"); k.length = std::max (0., number (d, "length")); k.mute = flag (d, "mute");
    if (k.sound) { // as the engine reads it
      const auto b = Block::from (d);
      k.gain = b.gain; k.fadeIn = b.fadeIn; k.fadeOut = b.fadeOut; k.bendIn = b.bendIn; k.bendOut = b.bendOut; k.curve = b.curve;
    } else {
      Notes list;
      for (const auto& x : at (d, "notes")) {
        if (! x.is_object() || ! at (x, "note").is_number() || ! at (x, "t").is_number()) continue;
        Note n { number (x, "t"), number (x, "d"), std::clamp ((int) number (x, "note"), 0, 127), std::clamp (number (x, "vel", 100), 0., 127.), text (x, "v"), {} };
        if (auto more = rest (x, { "t", "d", "note", "vel", "v" }); ! more.empty()) n.more = std::make_shared<const Json> (std::move (more));
        list.push_back (std::move (n));
      }
      k.notes = Shared<Notes> (std::move (list));
    }
    k.more = rest (d, { "id", "name", "kind", "fileId", "start", "offset", "length", "mute", "gain", "fadeIn", "fadeOut", "bendIn", "bendOut", "curve", "notes" });
    return k;
  }
  Json clipTo (const Clip& k) {
    Json d { { "id", k.id }, { "kind", k.sound ? "audio" : "notes" }, { "name", k.name } };
    if (k.sound) d["fileId"] = k.fileId;
    d["start"] = num (k.start); d["offset"] = num (k.offset); d["length"] = num (k.length);
    if (k.mute) d["mute"] = true;
    for (const auto& [key, v] : { std::pair { "gain", k.gain }, { "fadeIn", k.fadeIn }, { "fadeOut", k.fadeOut }, { "bendIn", k.bendIn }, { "bendOut", k.bendOut } }) if (v != 0) d[key] = num (v);
    if (! k.curve.empty()) { auto& list = d["curve"] = Json::array(); for (const auto& [t, v] : k.curve) list.push_back (Json::array ({ num (t), num (v) })); }
    if (! k.sound) {
      auto& list = d["notes"] = Json::array();
      for (const auto& n : *k.notes) {
        Json x { { "t", num (n.t) }, { "d", num (n.d) }, { "note", n.note }, { "vel", num (n.vel) } };
        if (! n.part.empty()) x["v"] = n.part;
        if (n.more) add (x, *n.more);
        list.push_back (std::move (x));
      }
    }
    add (d, *k.more);
    return d;
  }

  std::vector<Fx> effectsFrom (const Json& list) {
    std::vector<Fx> out;
    for (const auto& saved : list) for (auto& d : upgraded (saved)) if (d.is_object()) out.push_back ({ text (d, "id", newId()), text (d, "type"), flag (d, "on", true), Shared<Json> (std::move (d)) });
    return out;
  }
  Json effectsTo (const std::vector<Fx>& list) {
    auto out = Json::array();
    for (const auto& e : list) { Json d = *e.data; d["id"] = e.id; d["type"] = e.type; d["on"] = e.on; out.push_back (std::move (d)); }
    return out;
  }

  Json stripTo (const Strip& s) {
    return { { "volume", num (s.volume) }, { "pan", num (s.pan) }, { "left", num (s.left) }, { "right", num (s.right) }, { "stereo", s.stereo }, { "split", s.split }, { "trimL", num (s.trimL) }, { "trimR", num (s.trimR) },
             { "base", num (s.base) }, { "mute", s.mute }, { "solo", s.solo } };
  }

  Track trackFrom (const Json& d, bool bus, int& dyed) {
    Track t;
    t.bus = bus; t.id = text (d, "id", newId()); t.name = text (d, "name"); t.to = text (d, "to"); t.fx = bus && flag (d, "fx");
    t.strip = stripOf (at (d, "strip"));
    t.effects = effectsFrom (d.contains ("effects") ? at (d, "effects") : Json::array ({ { { "type", "eq" } } })); // projects from before effects get a flat EQ
    for (const auto& s : at (d, "sends")) if (const auto to = text (s, "to"); ! to.empty() && std::ranges::none_of (t.sends, [&] (auto& x) { return x.to == to; }))
      t.sends.push_back ({ to, std::clamp (number (s, "level", -12), -60., 6.), flag (s, "pre") });
    t.lanes = at (d, "lanes");
    const int color = at (d, "color").is_number_integer() ? at (d, "color").get<int>() : -1;
    if (bus) {
      t.color = ! t.fx && color >= 0 && color < COLORS ? color : -1;
      t.more = rest (d, { "id", "name", "color", "to", "fx", "strip", "effects", "sends", "lanes" });
      return t;
    }
    t.color = color >= 0 && color < COLORS ? color : nthColor (dyed++); // no colors before version 10
    static const char* const kinds[] { "audio", "midi", "waveform", "synth", "additive", "strings", "sampler", "drums" };
    t.type = text (d, "type", "synth");
    for (const auto& k : at (d, "clips")) if (k.is_object()) t.clips.push_back (clipFrom (k));
    if (at (d, "frozen").is_array() && ! at (d, "frozen").empty()) t.frozen = at (d, "frozen");
    if (at (d, "sources").is_object()) for (const auto& [type, s] : at (d, "sources").items()) t.sources.emplace_back (type, s);
    for (auto& [type, s] : t.sources) if (type == "drums" && at (*s, "pads").is_array()) for (auto& p : s.edit()["pads"]) if (p.is_object() && p.contains ("effects")) { // they are changed like those of a track
      if (auto list = effectsFrom (p["effects"]); ! list.empty()) t.kit[text (p, "id")] = std::move (list);
      p.erase ("effects");
    }
    if (std::ranges::find (kinds, t.type) == std::end (kinds) && ! t.source (t.type)) t.type = "synth";
    t.more = rest (d, { "id", "name", "color", "to", "type", "strip", "clips", "frozen", "effects", "sends", "sources", "lanes" });
    return t;
  }
  Json trackTo (const Track& t) {
    Json d { { "id", t.id }, { "name", t.name } };
    if (! t.bus || t.color >= 0) d["color"] = t.color;
    d["to"] = t.to;
    if (! t.bus) d["type"] = t.type;
    d["strip"] = stripTo (t.strip);
    if (! t.bus) {
      auto& clips = d["clips"] = Json::array();
      for (const auto& k : t.clips) clips.push_back (clipTo (k));
      d["frozen"] = t.isFrozen() ? *t.frozen : Json();
    }
    d["effects"] = effectsTo (t.effects);
    if (! t.sends.empty()) { auto& list = d["sends"] = Json::array(); for (const auto& s : t.sends) list.push_back ({ { "to", s.to }, { "level", num (s.level) }, { "pre", s.pre } }); }
    if (! t.bus) { auto& all = d["sources"] = Json::object(); for (const auto& [type, s] : t.sources) {
      all[type] = *s;
      if (type == "drums" && ! t.kit.empty() && at (*s, "pads").is_array()) for (auto& p : all[type]["pads"]) if (const auto it = t.kit.find (text (p, "id")); it != t.kit.end()) p["effects"] = effectsTo (it->second);
    } }
    if (t.fx) d["fx"] = true;
    if (t.lanes->is_array() && ! t.lanes->empty()) d["lanes"] = *t.lanes;
    add (d, *t.more);
    return d;
  }
}

std::string newId() {
  static std::mutex lock;
  static std::mt19937_64 chance { std::random_device {}() ^ ((uint64_t) std::random_device {}() << 32) };
  const std::scoped_lock held (lock);
  std::string id;
  for (int i = 0; i < 8; i++) id += "0123456789abcdefghijklmnopqrstuvwxyz"[chance() % 36];
  return id;
}

bool Note::operator== (const Note& x) const { return t == x.t && d == x.d && note == x.note && vel == x.vel && part == x.part && (more == x.more || (more && x.more && *more == *x.more)); }

bool Track::lane (std::string_view laneId) const {
  if (! lanes->is_array()) return false;
  return std::ranges::any_of (*lanes, [&] (const Json& l) { return text (l, "id") == laneId && at (l, "points").is_array() && ! at (l, "points").empty(); });
}
const Json& Track::drums() const {
  static const Json none = Json::array();
  const auto* s = ! bus && type == "drums" ? source (type) : nullptr;
  const auto& list = s ? at (*s, "pads") : none;
  return list.is_array() ? list : none;
}
const Json* Track::drum (std::string_view x) const { for (const auto& p : drums()) if (text (p, "id") == x) return &p; return nullptr; }
bool Track::operator== (const Track& x) const {
  return id == x.id && name == x.name && to == x.to && type == x.type && bus == x.bus && fx == x.fx && color == x.color && strip == x.strip && clips == x.clips && effects == x.effects && kit == x.kit
    && std::ranges::equal (sends, x.sends, [] (auto& a, auto& b) { return a.to == b.to && a.level == b.level && a.pre == b.pre; }) && sources == x.sources && isFrozen() == x.isFrozen() && (! isFrozen() || frozen == x.frozen) && lanes == x.lanes && more == x.more;
}

Song Song::from (const Json& d) {
  if (! d.is_object() || ! at (d, "channels").is_array()) throw std::runtime_error ("This is not a Homemade DAW project.");
  if (number (d, "version") > Project::VERSION) throw std::runtime_error ("This project was saved by a newer version of the app. Update the app to open it.");
  Song s;
  s.id = text (d, "id", s.id); s.name = text (d, "name", UNNAMED);
  if (s.name.empty()) s.name = UNNAMED;
  s.volume = std::clamp (number (d, "volume", s.volume), 0., 4.);
  if (const double bpm = number (d, "bpm"); bpm > 0) s.bpm = std::clamp (bpm, 1., 999.);
  std::vector<Sign> signs;
  for (const auto& m : at (d, "meter")) if (m.is_object()) signs.push_back ({ text (m, "id", newId()), (int) whole (number (m, "bar", -1)), (int) whole (number (m, "beats")), (int) number (m, "unit") });
  s.meter = Meter::clean (std::move (signs));
  for (auto& m : s.meter) if (m.id.empty()) m.id = newId();
  if (const auto& l = at (d, "loop"); l.is_object()) s.loop = { std::max (0., number (l, "start")), std::max (0., number (l, "end")), flag (l, "on") };
  s.dyed = at (d, "dyed").is_number_integer() ? at (d, "dyed").get<int>() : 0;
  for (const auto& x : at (d, "channels")) if (x.is_object()) s.tracks.emplace_back (trackFrom (x, false, s.dyed));
  for (const auto& x : at (d, "buses")) if (x.is_object()) s.buses.emplace_back (trackFrom (x, true, s.dyed));
  std::ranges::stable_sort (s.buses, {}, [] (const auto& b) { return b->fx; }); // effects buses last, which older projects have in any order
  s.dyedBuses = at (d, "dyedBuses").is_number_integer() ? at (d, "dyedBuses").get<int>() : 0;
  for (size_t i = s.buses.size(); i-- > 0; ) if (! s.buses[i]->fx && s.buses[i]->color < 0) s.buses[i].edit().color = busColor (s.dyedBuses++); // they were all gray once. The oldest is the last
  s.effects = effectsFrom (at (at (d, "master"), "effects"));
  s.lanes = at (at (d, "master"), "lanes");
  s.more = rest (d, { "version", "id", "name", "volume", "bpm", "meter", "loop", "dyed", "dyedBuses", "channels", "buses", "master" });
  return s;
}

Json Song::json() const {
  Json d { { "version", Project::VERSION }, { "id", id }, { "name", name }, { "volume", num (volume) }, { "bpm", num (bpm) } };
  auto& signs = d["meter"] = Json::array();
  for (const auto& m : meter) signs.push_back ({ { "id", m.id }, { "bar", m.bar }, { "beats", m.beats }, { "unit", m.unit } });
  d["loop"] = { { "start", num (loop.start) }, { "end", num (loop.end) }, { "on", loop.on } };
  d["dyed"] = dyed;
  if (dyedBuses) d["dyedBuses"] = dyedBuses;
  auto& channels = d["channels"] = Json::array();
  for (const auto& t : tracks) channels.push_back (trackTo (*t));
  auto& all = d["buses"] = Json::array();
  for (const auto& b : buses) all.push_back (trackTo (*b));
  auto& master = d["master"] = Json { { "effects", effectsTo (effects) } };
  if (lanes->is_array() && ! lanes->empty()) master["lanes"] = *lanes;
  add (d, *more);
  return d;
}

double Song::end() const { double end = 0; for (const auto& t : tracks) for (const auto& k : t->clips) end = std::max (end, k.end()); return end; }
int Song::clips() const { size_t n = 0; for (const auto& t : tracks) n += t->clips.size(); return (int) n; }
bool Song::operator== (const Song& x) const {
  return name == x.name && volume == x.volume && bpm == x.bpm && meter == x.meter && loop == x.loop && dyed == x.dyed && dyedBuses == x.dyedBuses && tracks == x.tracks && buses == x.buses && effects == x.effects && lanes == x.lanes && more == x.more;
}

const Track* Song::track (std::string_view x) const { for (const auto& t : tracks) if (t->id == x) return t.get(); return nullptr; }
const Track* Song::strip (std::string_view x) const { if (const auto* t = track (x)) return t; for (const auto& b : buses) if (b->id == x) return b.get(); return nullptr; }
Track* Song::edit (std::string_view x) { for (auto* list : { &tracks, &buses }) for (auto& t : *list) if (t->id == x) return &t.edit(); return nullptr; }
Json* Song::editDrum (const std::string& x) {
  const Place at_ (x);
  const auto* had = track (at_.track);
  if (! had || ! had->drum (at_.drum)) return nullptr;
  for (auto& [type, s] : edit (at_.track)->sources) if (type == "drums") for (auto& p : s.edit()["pads"]) if (text (p, "id") == at_.drum) return &p;
  return nullptr;
}
int Song::place (std::string_view x) const { for (size_t i = 0; i < tracks.size(); i++) if (tracks[i]->id == x) return (int) i; return -1; }
std::optional<Song::Found> Song::find (std::string_view clip) const { for (const auto& t : tracks) if (const auto* k = t->clip (clip)) return Found { t.get(), k }; return {}; }
bool Song::has (std::string_view x) const { const Place p (x); const auto* t = strip (p.track); return t && (p.drum.empty() || t->drum (p.drum)); }
std::string Song::stripName (std::string_view x) const {
  const Place p (x);
  const auto* t = strip (p.track);
  const auto* d = t && ! p.drum.empty() ? t->drum (p.drum) : nullptr;
  return d ? text (*d, "name") : t ? t->name : "Master";
}

std::vector<std::string> drumStrips (const Track& t) { std::vector<std::string> out; for (const auto& p : t.drums()) out.push_back (t.id + "/" + text (p, "id")); return out; }
bool unfolded (const Track& t) { return ! t.bus && t.type == "drums" && flag (*t.more, "unfolded"); }
void unfold (Track& t, bool open) { if (open == flag (*t.more, "unfolded")) return; auto& x = t.more.edit(); if (! x.is_object()) x = Json::object(); if (open) x["unfolded"] = true; else x.erase ("unfolded"); }

int nthColor (int n) {
  static constexpr int order[] { 1, 2, 0, 3 }; // the rows: first the bright ones, then medium, light and dark
  return order[n / HUES % 4] * HUES + n % HUES;
}
int busColor (int n) { return 3 * HUES + n % HUES; }

} // namespace daw::edit
