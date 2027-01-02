#include "Routes.h"
#include "../engine/Catalog.h"
#include "Drums.h"
#include "Import.h"
#include "Steering.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace daw::edit {

namespace {
  constexpr double OFF = -60, SILENT = -200; // decibels: a fader that is all the way down, and a side that is
  std::string text (const Json& o, const char* key) { const auto it = o.is_object() ? o.find (key) : o.end(); return o.is_object() && it != o.end() && it->is_string() ? it->get<std::string>() : std::string(); }
  const Track* busOf (const Song& s, std::string_view id) { for (const auto& b : s.buses) if (b->id == id) return b.get(); return nullptr; }

  /* Calls back with all buses that a strip plays into or sends to. */
  template <class F> bool anyWay (const Track& t, F&& f) {
    if (! t.to.empty() && f (t.to)) return true;
    if (std::ranges::any_of (t.sends, [&] (const auto& x) { return f (x.to); })) return true;
    if (t.type != "drums" || t.bus) return false;
    const auto* d = t.source ("drums");
    if (! d || ! d->is_object() || ! d->contains ("pads")) return false;
    for (const auto& p : (*d)["pads"]) {
      if (const auto out = text (p, "out"); ! out.empty() && f (out)) return true;
      if (p.is_object() && p.contains ("sends")) for (const auto& x : p["sends"]) if (const auto to = text (x, "to"); ! to.empty() && f (to)) return true;
    }
    return false;
  }
  bool reaches (const Song& s, const Track& from, std::string_view to, int depth = 0) {
    return depth < 64 && anyWay (from, [&] (const std::string& id) { if (id == to) return true; const auto* b = busOf (s, id); return b && reaches (s, *b, to, depth + 1); });
  }

  /* Takes out the lanes whose ids begin with something. */
  void dropLanes (Shared<Json>& lanes, const std::string& begins, Json* to = nullptr) {
    if (! lanes->is_array()) return;
    auto rest = Json::array();
    for (const auto& l : *lanes) if (text (l, "id").starts_with (begins)) { if (to) to->push_back (l); } else rest.push_back (l);
    if (rest.size() != lanes->size()) lanes = rest.empty() ? Json() : std::move (rest);
  }
  std::vector<Fx>* chain (Song& s, std::string_view strip) {
    if (strip.empty()) return &s.effects;
    if (! s.has (strip)) return nullptr;
    const Place at (strip);
    auto& t = *s.edit (at.track);
    return at.drum.empty() ? &t.effects : &t.kit[at.drum];
  }
  /* A drum without effects has no list. */
  void prune (Song& s, std::string_view strip) { if (const Place at (strip); ! at.drum.empty()) if (auto* t = s.edit (at.track)) std::erase_if (t->kit, [] (const auto& x) { return x.second.empty(); }); }
  Shared<Json>* lanesOf (Song& s, std::string_view strip) { if (strip.empty()) return &s.lanes; auto* t = s.edit (Place (strip).track); return t ? &t->lanes : nullptr; }
  Json sent (const Send& x) { return { { "to", x.to }, { "level", x.level == std::floor (x.level) ? Json ((int) x.level) : Json (x.level) }, { "pre", x.pre } }; }
  /* Changes the sends of a strip. */
  template <class F> void sends (Song& s, const std::string& strip, F&& f) {
    if (Place (strip).drum.empty()) { if (auto* t = s.edit (strip)) f (t->sends); return; }
    auto* pad = s.editDrum (strip);
    if (! pad) return;
    auto list = sendsOf (s, strip);
    f (list);
    auto& out = (*pad)["sends"] = Json::array();
    for (const auto& x : list) out.push_back (sent (x));
  }
  bool hasMix (const std::string& type) { return Schema::effect (type).find ("mix") >= 0; }
  double levelOf (const Json& params, double other) { const auto it = params.is_object() ? params.find ("level") : params.end(); return params.is_object() && it != params.end() && it->is_number() ? it->get<double>() : other; }
}

// ---------- ways
bool canSend (const Song& s, std::string_view strip, std::string_view bus) {
  if (bus.empty()) return true;
  const auto* b = busOf (s, bus);
  return b && bus != strip && ! reaches (s, *b, strip);
}
void playInto (Song& s, const std::vector<std::string>& strips, const std::string& bus) {
  for (const auto& id : strips) if (canSend (s, id, bus)) {
    if (auto* pad = s.editDrum (id)) { (*pad)["out"] = bus; removeSend (s, id, bus); }
    else if (auto* t = s.edit (id)) t->to = bus;
  }
}

namespace {
  /* The newest is the leftmost of its kind, and effects buses come after the others, so that they are beside the master. */
  Track& newBus (Song& s, const std::string& name, bool fx) {
    Track b;
    b.id = newId(); b.name = name; b.bus = true; b.fx = fx; b.color = fx ? -1 : busColor (s.dyedBuses++);
    const auto at = fx ? std::ranges::count_if (s.buses, [] (const auto& x) { return ! x->fx; }) : 0;
    return s.buses.insert (s.buses.begin() + at, Shared<Track> (std::move (b)))->edit();
  }
  bool called (const Song& s, const std::string& name) { return std::ranges::any_of (s.buses, [&] (const auto& b) { return b->name == name; }); }
}
std::string addBus (Song& s, const std::vector<std::string>& strips, const std::string& wanted) {
  auto name = wanted;
  if (name.empty() && strips.size() == 1) if (const auto* d = Place (strips[0]).drum.empty() ? nullptr : s.track (Place (strips[0]).track)->drum (Place (strips[0]).drum)) { // a drum gives its bus its name
    const auto own = text (*d, "name");
    name = own;
    for (int n = 2; called (s, name); n++) name = own + " " + std::to_string (n);
  }
  for (int n = 1; name.empty(); n++) if (const auto free = "Bus " + std::to_string (n); ! called (s, free)) name = free;
  auto& b = newBus (s, name, false);
  b.effects.push_back (freshEffect ("eq"));
  const auto id = b.id;
  const auto to_ = [&] (const std::string& x) { const Place p (x); const auto out = outOf (s, x); const auto* t = s.strip (p.track); return ! t ? std::string() : ! p.drum.empty() && out.empty() ? t->to : out; }; // a drum, where its track plays
  if (const auto to = strips.empty() ? std::string() : to_ (strips[0]); std::ranges::all_of (strips, [&] (const auto& x) { return to_ (x) == to; })) playInto (s, { id }, to);
  playInto (s, strips, id);
  return id;
}
std::string addEffectsBus (Song& s, const std::string& type, const std::vector<std::string>& strips) {
  const auto label = effectName (type);
  auto name = label;
  for (int n = 2; called (s, name); n++) name = label + " " + std::to_string (n);
  auto& b = newBus (s, name, true);
  const auto id = b.id;
  addEffect (s, id, type);
  for (const auto& x : strips) addSend (s, x, id);
  return id;
}
void removeBus (Song& s, const std::string& id) {
  const auto* bus = busOf (s, id);
  if (! bus) return;
  const auto next = bus->to;
  std::vector<std::string> all;
  for (const auto* list : { &s.tracks, &s.buses }) for (const auto& t : *list) if (t->id != id && anyWay (*t, [&] (const auto& x) { return x == id; })) all.push_back (t->id);
  for (const auto& x : all) {
    auto& t = *s.edit (x);
    if (t.to == id) t.to = next;
    if (sendOf (t, id)) removeSend (s, x, id);
    for (auto& [type, settings] : t.sources) if (type == "drums" && settings->is_object() && settings->contains ("pads")) for (auto& p : settings.edit()["pads"]) {
      if (text (p, "out") == id) p["out"] = next;
      if (p.is_object() && p.contains ("sends") && p["sends"].is_array()) { auto rest = Json::array(); for (const auto& d : p["sends"]) if (text (d, "to") != id) rest.push_back (d); p["sends"] = std::move (rest); }
      if (const auto pad = text (p, "id"); ! pad.empty()) dropLanes (t.lanes, "snd.drums." + pad + ".send." + id);
    }
  }
  std::erase_if (s.buses, [&] (const auto& b) { return b->id == id; });
}


std::vector<std::string> peersOf (const Song& s, std::string_view strip) {
  std::vector<std::string> out;
  const Place at (strip);
  const auto* t = s.strip (at.track);
  if (t && ! at.drum.empty()) { for (const auto& p : t->drums()) out.push_back (at.track + "/" + text (p, "id")); return out; }
  if (t) for (const auto& x : t->bus ? s.buses : s.tracks) if (x->fx == t->fx) out.push_back (x->id);
  return out;
}
void placeStrip (Song& s, const std::string& strip, int to) {
  if (const Place p (strip); s.editDrum (strip)) {
    for (auto& [type, settings] : s.edit (p.track)->sources) if (type == "drums") {
      auto& pads = settings.edit()["pads"];
      for (size_t i = 0; i < pads.size(); i++) if (! pads[i].contains ("hue")) pads[i]["hue"] = i; // its color goes along
      const auto at = std::ranges::find_if (pads, [&] (const auto& x) { return text (x, "id") == p.drum; });
      auto mine = *at;
      pads.erase (at);
      pads.insert (pads.begin() + std::clamp (to, 0, (int) pads.size()), std::move (mine));
    }
    return;
  }
  const auto* t = s.strip (strip);
  if (! t) return;
  auto& list = t->bus ? s.buses : s.tracks;
  const bool fx = t->fx;
  const auto it = std::ranges::find (list, strip, [] (const auto& x) { return x->id; });
  const auto mine = *it;
  list.erase (it);
  const int first = t->bus && fx ? (int) std::ranges::count_if (list, [] (const auto& x) { return ! x->fx; }) : 0;
  const int many = (int) std::ranges::count_if (list, [&] (const auto& x) { return x->fx == fx; });
  list.insert (list.begin() + first + std::clamp (to, 0, many), mine);
}

const Send* sendOf (const Track& t, std::string_view bus) { for (const auto& x : t.sends) if (x.to == bus) return &x; return nullptr; }
void addSend (Song& s, const std::string& strip, const std::string& bus) {
  if (s.has (strip) && ! bus.empty() && std::ranges::count (sendsOf (s, strip), bus, &Send::to) == 0 && canSend (s, strip, bus)) sends (s, strip, [&] (auto& list) { list.push_back ({ bus }); });
}
void removeSend (Song& s, const std::string& strip, const std::string& bus) {
  if (std::ranges::count (sendsOf (s, strip), bus, &Send::to) == 0) return;
  sends (s, strip, [&] (auto& list) { std::erase_if (list, [&] (const auto& x) { return x.to == bus; }); });
  dropLanes (*lanesOf (s, strip), Place (strip).lanes() + "send." + bus);
}
void setSend (Song& s, const std::string& strip, const std::string& bus, double level) { sends (s, strip, [&] (auto& list) { for (auto& x : list) if (x.to == bus) x.level = std::clamp (level, -60., 6.); }); }
void setSendPre (Song& s, const std::string& strip, const std::string& bus, bool pre) { sends (s, strip, [&] (auto& list) { for (auto& x : list) if (x.to == bus) x.pre = pre; }); }
Track drumStrip (const Track& host, const std::string& id) {
  Track t;
  t.id = host.id + "/" + id; t.type = "drum"; t.frozen = host.frozen;
  const auto* pad = host.drum (id);
  if (! pad) return t;
  const auto number = [&] (const char* key) { const auto it = pad->find (key); return it != pad->end() && it->is_number() ? it->get<double>() : 0.; };
  const auto flag = [&] (const char* key) { const auto it = pad->find (key); return it != pad->end() && it->is_boolean() && it->get<bool>(); };
  t.name = text (*pad, "name"); t.to = text (*pad, "out"); t.color = drums::colorOf (host, id);
  t.strip.stereo = t.strip.split = false; t.strip.volume = number ("volume"); t.strip.pan = number ("pan"); t.strip.mute = flag ("mute"); t.strip.solo = flag ("solo");
  if (const auto it = host.kit.find (id); it != host.kit.end()) t.effects = it->second;
  Song s; s.tracks.emplace_back (host);
  t.sends = sendsOf (s, t.id);
  const auto before = "snd.drums." + id + ".";
  auto lanes = Json::array();
  if (host.lanes->is_array()) for (auto l : *host.lanes) if (const auto x = text (l, "id"); x.starts_with (before)) { l["id"] = x.substr (before.size()); lanes.push_back (std::move (l)); }
  if (! lanes.empty()) t.lanes = std::move (lanes);
  return t;
}
void turnStrip (Song& s, const std::string& strip, const std::function<void (Strip&)>& f) {
  const Place at (strip);
  if (at.drum.empty()) { if (auto* t = s.edit (strip)) f (t->strip); return; }
  const auto* host = s.track (at.track);
  if (! s.has (strip)) return;
  const auto was = drumStrip (*host, at.drum).strip;
  auto now = was;
  f (now);
  auto& pad = *s.editDrum (strip);
  if (now.volume != was.volume) pad["volume"] = now.volume;
  if (now.pan != was.pan) pad["pan"] = now.pan;
  if (now.mute != was.mute) pad["mute"] = now.mute;
  if (now.solo != was.solo) drums::solo (s, strip, now.solo);
}
void nameStrip (Song& s, const std::string& strip, const std::string& name) { if (name.empty()) return; if (auto* p = s.editDrum (strip)) (*p)["name"] = name; else if (auto* t = s.edit (strip)) t->name = name; }
void dyeStrip (Song& s, const std::string& strip, int color) { if (auto* p = s.editDrum (strip)) (*p)["color"] = color; else if (auto* t = s.edit (strip)) t->color = color; }
std::string outOf (const Song& s, std::string_view strip) {
  const Place at (strip);
  const auto* t = s.strip (at.track);
  if (! t || at.drum.empty()) return t ? t->to : std::string();
  const auto* pad = t->drum (at.drum);
  return pad ? text (*pad, "out") : std::string();
}
std::vector<Send> sendsOf (const Song& s, std::string_view strip) {
  const Place at (strip);
  const auto* t = s.strip (at.track);
  if (! t || at.drum.empty()) return t ? t->sends : std::vector<Send>();
  std::vector<Send> out;
  if (const auto* pad = t->drum (at.drum)) if (const auto it = pad->find ("sends"); it != pad->end() && it->is_array()) for (const auto& x : *it) if (const auto to = text (x, "to"); ! to.empty())
    out.push_back ({ to, std::clamp (levelOf (x, -12), -60., 6.), x.contains ("pre") && x["pre"].is_boolean() && x["pre"].get<bool>() });
  return out;
}

// ---------- effects
const std::vector<Fx>& chainOf (const Song& s, std::string_view strip) { static const std::vector<Fx> none; if (strip.empty()) return s.effects;
  const Place at (strip);
  const auto* t = s.strip (at.track);
  if (! t) return none;
  if (at.drum.empty()) return t->effects;
  const auto it = t->kit.find (at.drum);
  return it == t->kit.end() ? none : it->second;
}
const Fx* effectOf (const Song& s, std::string_view strip, std::string_view id) { for (const auto& e : chainOf (s, strip)) if (e.id == id) return &e; return nullptr; }
Fx* effectOf (Song& s, std::string_view strip, std::string_view id) { if (! effectOf (std::as_const (s), strip, id)) return nullptr; if (auto* list = chain (s, strip)) for (auto& e : *list) if (e.id == id) return &e; return nullptr; }

const std::vector<std::pair<std::string, std::string>>& effectKinds() {
  static const auto all = [] { std::vector<std::pair<std::string, std::string>> out; for (const auto& [type, x] : Schema::catalog().at ("effects").items()) if (knowsEffect (type)) out.emplace_back (type, x.at ("label").get<std::string>()); return out; }();
  return all;
}
std::string effectName (std::string_view type, bool brief) {
  if (brief) for (const auto& [t, name] : { std::pair { "compressor", "Comp" }, { "distortion", "Dist" }, { "envelope", "Env Filter" }, { "gate", "Gate" }, { "gain", "Gain" }, { "graphic", "Graphic" }, { "phase", "Phase Ctrl" }, { "ring", "Ring Mod" }, { "saturation", "Satur" }, { "space", "Adv. Reverb" } }) if (type == t) return name;
  const auto& all = Schema::catalog().at ("effects");
  const auto it = all.find (std::string (type));
  return it == all.end() ? "Unknown effect" : it->at ("label").get<std::string>();
}
std::vector<std::string> effectNames (const std::vector<Fx>& list) {
  std::vector<std::string> out;
  for (const auto& e : list) {
    const auto same = std::ranges::count (list, e.type, &Fx::type);
    int n = 1;
    for (const auto& x : list) { if (&x == &e) break; n += x.type == e.type; }
    out.push_back (effectName (e.type) + (same > 1 ? " " + std::to_string (n) : ""));
  }
  return out;
}
std::vector<std::pair<std::string, std::string>> busKinds() {
  std::vector<std::pair<std::string, std::string>> out;
  for (const char* first : { "reverb", "space", "delay" }) out.emplace_back (first, effectName (first));
  for (const auto& x : effectKinds()) if (hasMix (x.first) && std::ranges::none_of (out, [&] (const auto& y) { return y.first == x.first; })) out.push_back (x);
  return out;
}

std::string addEffect (Song& s, const std::string& strip, const std::string& type) {
  auto* list = chain (s, strip);
  if (! list) return {};
  auto e = freshEffect (type);
  if (const auto* t = s.strip (strip); t && t->fx && list->empty() && hasMix (type)) e.data.edit()["params"]["mix"] = 1; // only what it adds, since the plain sound is there already
  const auto id = e.id;
  const auto at = type == "gain" ? list->begin() : type != "maximizer" && ! list->empty() && list->back().type == "maximizer" ? list->end() - 1 : list->end();
  list->insert (at, std::move (e));
  return id;
}
void removeEffect (Song& s, const std::string& strip, const std::string& id) {
  if (! effectOf (std::as_const (s), strip, id)) return;
  std::erase_if (*chain (s, strip), [&] (const auto& e) { return e.id == id; });
  prune (s, strip);
  dropLanes (*lanesOf (s, strip), Place (strip).lanes() + "fx." + id + ".");
}
void moveEffect (Song& s, const std::string& strip, const std::string& id, const std::string& to, int at) {
  const auto* found = effectOf (std::as_const (s), strip, id);
  if (! found || (! to.empty() && ! s.has (to))) return;
  Fx e = *found;
  auto& from = *chain (s, strip);
  std::erase_if (from, [&] (const auto& x) { return x.id == id; });
  if (strip != to) {
    auto lanes = Json::array();
    const auto before = Place (strip).lanes();
    dropLanes (*lanesOf (s, strip), before + "fx." + id + ".", &lanes);
    for (auto& l : lanes) l["id"] = Place (to).lanes() + text (l, "id").substr (before.size());
    if (! lanes.empty()) { auto& there = lanesOf (s, to)->edit(); if (! there.is_array()) there = Json::array(); for (auto& l : lanes) there.push_back (std::move (l)); }
    /* It cannot react to the strip that it is on. */
    if (! to.empty() && text (*e.data, "key") == to) { auto& d = e.data.edit(); d["key"] = ""; d.erase ("learned"); }
    if (const auto it = e.data->find ("bands"); it != e.data->end() && it->is_array()) for (size_t i = 0; i < it->size(); i++) if (! to.empty() && text ((*e.data)["bands"][i], "key") == to) e.data.edit()["bands"][i]["key"] = "";
  }
  auto& list = *chain (s, to);
  list.insert (list.begin() + std::clamp (at, 0, (int) list.size()), std::move (e));
  prune (s, strip);
}

// ---------- several note tracks as one
namespace {
  std::string together (const std::vector<std::string>& all) {
    std::string out;
    for (size_t i = 0; i < all.size(); i++) out += (i == 0 ? "" : i + 1 < all.size() ? ", " : all.size() > 2 ? ", and " : " and ") + all[i];
    return out;
  }
  std::vector<const Track*> tracksOf (const Song& s, const std::vector<std::string>& ids) { std::vector<const Track*> out; for (const auto& t : s.tracks) if (std::ranges::find (ids, t->id) != ids.end()) out.push_back (t.get()); return out; }
  std::vector<double> placed (const Strip& s) { const auto m = modeOf (s); return m == Mode::mono ? std::vector { s.pan } : m == Mode::stereo ? std::vector { s.left, s.right } : std::vector { s.left, s.right, s.trimL, s.trimR }; }
  template <class F> bool alike (const std::vector<const Track*>& list, F&& f) { return std::ranges::all_of (list, [&] (const auto* t) { return f (*t) == f (*list[0]); }); }
  std::vector<std::tuple<std::string, double, bool>> sending (const Track& t) { std::vector<std::tuple<std::string, double, bool>> out; for (const auto& x : t.sends) out.emplace_back (x.to, x.level, x.pre); return out; }
}

Merge canConsolidate (const Song& s, const std::vector<std::string>& ids) {
  Merge out;
  const auto list = tracksOf (s, ids);
  std::vector<std::string> other, cold, wet, moving, hushed;
  for (const auto* t : list) {
    if (t->type != "midi") other.push_back (t->name);
    if (t->isFrozen()) cold.push_back (t->name);
    if (std::ranges::any_of (t->effects, works)) wet.push_back (t->name);
    if ((t->lanes->is_array() && ! t->lanes->empty()) || std::ranges::any_of (t->clips, [] (const auto& k) { return ! k.sound && ! Steering::of (k).lists[Steering::mod].empty(); })) moving.push_back (t->name);
    if (t->strip.mute) hushed.push_back (t->name);
  }
  if (list.size() < 2) { out.refusal = "Choose two or more MIDI tracks first."; return out; }
  if (! other.empty()) { out.refusal = "Only MIDI tracks can be consolidated. " + together (other) + (other.size() == 1 ? " is not one." : " are not."); return out; }
  if (! cold.empty()) { out.refusal = together (cold) + (cold.size() == 1 ? " is frozen. Unfreeze it first." : " are frozen. Unfreeze them first."); return out; }
  if (! wet.empty()) out.lost.push_back ("Effects on " + together (wet) + " are left behind. The new track starts with its own empty effects chain.");
  if (! alike (list, [] (const Track& t) { return std::pair (modeOf (t.strip), placed (t.strip)); })) out.lost.push_back ("These tracks are panned differently. The new track starts in the center.");
  if (! alike (list, [] (const Track& t) { return t.to; })) out.lost.push_back ("These tracks play into different buses. The new track plays into the master.");
  if (! alike (list, sending)) out.lost.push_back ("These tracks have different sends. The new track starts without any.");
  if (! moving.empty()) out.lost.push_back ("Automation and mod wheel moves on " + together (moving) + " are left behind. Pedal and pitch bend stay in the notes.");
  if (! hushed.empty() && hushed.size() < list.size()) out.lost.push_back (together (hushed) + (hushed.size() == 1 ? " is" : " are") + " muted now, but will play on the new track.");
  return out;
}

std::vector<std::string> consolidate (Song& s, const std::vector<std::string>& ids) {
  if (! canConsolidate (s, ids).refusal.empty()) return {};
  std::vector<Track> list;
  for (const auto* t : tracksOf (s, ids)) list.push_back (*t);
  std::vector<const Track*> all;
  for (const auto& t : list) all.push_back (&t);
  const int at = s.place (list[0].id);
  double top = OFF, start = 1e300, end = -1e300;
  for (const auto& t : list) {
    top = std::max (top, t.strip.volume);
    for (const auto& k : t.clips) if (! k.sound && ! k.mute) { start = std::min (start, k.start); end = std::max (end, k.end()); } // muted blocks would be heard again
  }

  std::vector<Voice> voices;
  for (const auto& t : list) {
    const double gain = t.strip.volume <= OFF ? 0 : std::pow (10., (t.strip.volume - top) / 20);
    const auto* source = t.source ("midi");
    const auto parts = source && source->is_object() && source->contains ("parts") && (*source)["parts"].is_array() ? (*source)["parts"] : freshSource ("midi")["parts"];
    const auto known = [&] (const std::string& id) { return std::ranges::any_of (parts, [&] (const auto& p) { return text (p, "id") == id; }); };
    for (size_t i = 0; i < parts.size(); i++) {
      Voice v;
      const auto id = text (parts[i], "id"), name = text (parts[i], "name");
      auto params = parts[i].value ("params", Json::object());
      params["level"] = levelOf (params, .8) * gain;
      v.part = { { "name", parts.size() > 1 && ! name.empty() ? name : t.name }, { "preset", text (parts[i], "preset") }, { "params", std::move (params) } };
      for (const auto& k : t.clips) if (! k.sound && ! k.mute) {
        const auto wheels = Steering::of (k);
        const double stop = k.offset + k.length;
        for (const auto& n : *k.notes) {
          if (n.t < k.offset - 1e-6 || n.t >= stop || ! (n.part == id || (i == 0 && ! known (n.part)))) continue;
          Note x = n;
          const double off = wheels.held (std::min (n.t + n.d, stop), stop);
          x.part.clear(); x.t = k.start + n.t - k.offset - start; x.d = off - n.t;
          /* A note's own bend and what the wheel does meanwhile, as one curve. That kind goes in steps. */
          NoteBlock ctl;
          ctl.bend = wheels.lists[Steering::bend];
          if (const auto wheel = ctl.wheels (n.t, off - n.t).bend; ! wheel.empty()) {
            std::vector<std::pair<double, double>> own;
            if (n.more && n.more->contains ("bend")) for (const auto& p : (*n.more)["bend"]) if (p.is_array() && p.size() == 2 && p[0].is_number() && p[1].is_number()) own.emplace_back (p[0].get<double>(), p[1].get<double>());
            auto points = Json::array();
            std::optional<double> last;
            for (int step = 0; step <= (int) std::ceil (wheel.back().first / .02); step++) {
              const double at_ = step * .02;
              double v_ = along (wheel, at_);
              for (size_t j = own.size(); j-- > 0; ) if (own[j].first <= at_ + 1e-6) { v_ += own[j].second; break; }
              if (last != v_) points.push_back (Json::array ({ at_, v_ }));
              last = v_;
            }
            Json more = n.more ? *n.more : Json::object();
            more["bend"] = std::move (points);
            x.more = std::make_shared<const Json> (std::move (more));
          }
          v.notes.push_back ({ std::move (x), 0 });
        }
      }
      voices.push_back (std::move (v));
    }
  }

  std::vector<std::string> made;
  const auto gone = [&] (const std::string& id) { return std::ranges::any_of (list, [&] (const auto& t) { return t.id == id; }); };
  while (! voices.empty()) {
    const auto taken = [&] (const std::string& n) { return std::ranges::any_of (s.tracks, [&] (const auto& t) { return t->name == n && ! gone (t->id); }); };
    std::string name = "Consolidated MIDI";
    for (int i = 2; taken (name); i++) name = "Consolidated MIDI " + std::to_string (i);
    const auto id = addTrack (s, "midi", name, at + (int) made.size());
    auto& t = *s.edit (id);
    if (made.size() < list.size()) { t.color = list[made.size()].color; s.dyed--; }
    Clip k;
    k.name = name; k.start = start; k.length = end - start;
    voices = pour (t, std::move (voices), end > start ? std::vector { k } : std::vector<Clip>(), true);
    if (alike (all, [] (const Track& x) { return std::pair (modeOf (x.strip), placed (x.strip)); })) t.strip = list[0].strip;
    t.strip.volume = top;
    t.strip.mute = std::ranges::all_of (list, [] (const auto& x) { return x.strip.mute; }); t.strip.solo = std::ranges::all_of (list, [] (const auto& x) { return x.strip.solo; });
    if (alike (all, [] (const Track& x) { return x.to; })) t.to = list[0].to;
    if (alike (all, sending)) t.sends = list[0].sends;
    made.push_back (id);
  }
  auto& first = *s.edit (made[0]);
  for (const auto& t : list) for (const auto& k : t.clips) if (k.sound) first.clips.push_back (k); // left from when the track had another source
  removeTracks (s, ids);
  heedInstead (s, ids, made[0]);
  return made;
}

// ---------- two audio tracks as one
std::string cannotJoin (const Song& s, const std::string& left, const std::string& right) {
  const auto *a = s.track (left), *b = s.track (right);
  if (! a || ! b || a == b) return "Choose two audio tracks first.";
  if (a->type != "audio" || b->type != "audio" || a->isFrozen() || b->isFrozen() || std::ranges::any_of (a->clips, [] (const auto& k) { return ! k.sound; }) || std::ranges::any_of (b->clips, [] (const auto& k) { return ! k.sound; })) return "Only audio tracks can be joined as left and right.";
  if (a->clips.empty() || b->clips.empty()) return (a->clips.empty() ? a : b)->name + " has no audio yet.";
  auto x = a->clips, y = b->clips;
  for (auto* list : { &x, &y }) std::ranges::stable_sort (*list, {}, &Clip::start);
  if (x.size() != y.size()) return "The blocks on these two tracks do not start together. Line them up first.";
  for (size_t i = 0; i < x.size(); i++) if (std::abs (x[i].start - y[i].start) > .005 || std::abs (x[i].offset - y[i].offset) > .005) return "The blocks on these two tracks do not start together. Line them up first.";
  for (size_t i = 0; i < x.size(); i++) if (x[i].mute != y[i].mute || x[i].gain != y[i].gain || x[i].fadeIn != y[i].fadeIn || x[i].fadeOut != y[i].fadeOut || x[i].bendIn != y[i].bendIn || x[i].bendOut != y[i].bendOut || x[i].curve != y[i].curve) return "The blocks on these two tracks have different gains or fades. Make them the same first.";
  return {};
}
std::string joinSides (Song& s, const std::string& left, const std::string& right, const Pairing& pair) {
  if (! cannotJoin (s, left, right).empty()) return {};
  const Track a = *s.track (left), b = *s.track (right);
  auto x = a.clips, y = b.clips;
  for (auto* list : { &x, &y }) std::ranges::stable_sort (*list, {}, &Clip::start);
  const auto nameOf = [] (const std::string& l, const std::string& r) { const auto both = findSides ({ l, r }); return both.empty() ? l : both[0].name; };
  const auto level = [] (const Track& t) {
    const auto* source = t.source ("audio");
    const double sound = levelOf (source && source->is_object() ? source->value ("params", Json::object()) : Json::object(), 1);
    return t.strip.volume <= OFF ? SILENT : t.strip.volume + 20 * std::log10 (std::max (1e-6, sound));
  };
  const double l = level (a), r = level (b), top = std::clamp (std::max (l, r), OFF, 6.);

  const auto id = addTrack (s, "audio", nameOf (a.name, b.name), std::min (s.place (left), s.place (right)));
  s.dyed--;
  auto& t = *s.edit (id);
  t.color = a.color; t.to = a.to; t.sends = a.sends;
  t.effects = a.effects;
  auto lanes = Json::array();
  if (a.lanes->is_array()) for (const auto& lane : *a.lanes) if (text (lane, "id").starts_with ("fx.")) lanes.push_back (lane);
  t.lanes = lanes.empty() ? Json() : std::move (lanes);
  std::map<std::pair<std::string, std::string>, std::pair<std::string, double>> made;
  for (size_t i = 0; i < x.size(); i++) {
    auto k = x[i];
    const auto name = nameOf (k.name, y[i].name);
    const std::pair key { k.fileId, y[i].fileId };
    if (! made.contains (key)) made[key] = pair (key.first, key.second, name);
    const auto& [sound, seconds] = made[key];
    k.id = newId(); k.name = name; k.fileId = sound;
    k.length = std::min (std::max (k.length, y[i].length), std::max (0., seconds - k.offset));
    t.clips.push_back (std::move (k));
  }
  for (auto& [type, settings] : t.sources) if (type == "audio") settings.edit()["fileId"] = t.clips[0].fileId;
  auto& strip = t.strip;
  strip.volume = top; strip.stereo = true; strip.left = -1; strip.right = 1;
  strip.split = std::abs (l - r) > .05; strip.trimL = std::max (SILENT, l - top); strip.trimR = std::max (SILENT, r - top);
  if (! strip.split) strip.trimL = strip.trimR = 0;
  strip.mute = a.strip.mute && b.strip.mute; strip.solo = a.strip.solo || b.strip.solo;
  removeTracks (s, { left, right });
  heedInstead (s, { left, right }, id);
  return id;
}

/* Effects that reacted to tracks which are gone react to another one. */
void heedInstead (Song& s, const std::vector<std::string>& gone, const std::string& now) {
  const auto was = [&] (const Json& x) { const auto k = text (x, "key"); return ! k.empty() && std::ranges::find (gone, k) != gone.end(); };
  const auto fix = [&] (std::vector<Fx>& list) {
    for (auto& e : list) {
      if (was (*e.data)) e.data.edit()["key"] = now;
      if (const auto it = e.data->find ("bands"); it != e.data->end() && it->is_array()) for (size_t i = 0; i < it->size(); i++) if (was ((*e.data)["bands"][i])) e.data.edit()["bands"][i]["key"] = now;
    }
  };
  const auto any = [&] (const std::vector<Fx>& list) { return std::ranges::any_of (list, [&] (const auto& e) { if (was (*e.data)) return true; const auto it = e.data->find ("bands"); return it != e.data->end() && it->is_array() && std::ranges::any_of (*it, was); }); };
  if (any (s.effects)) fix (s.effects);
  for (auto* all : { &s.tracks, &s.buses }) for (auto& t : *all) {
    if (any (t->effects)) fix (t.edit().effects);
    if (std::ranges::any_of (t->kit, [&] (const auto& x) { return any (x.second); })) for (auto& [_, list] : t.edit().kit) fix (list);
  }
}

} // namespace daw::edit
