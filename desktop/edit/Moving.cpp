#include "Moving.h"
#include "Drums.h"
#include "Patching.h"
#include "Routes.h"
#include "Steering.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace daw::edit::moving {

namespace {
  constexpr double LAG = .1;    // seconds in which a recording comes back to the old curve
  constexpr int HALF = 6;       // band i + 6 of an EQ is the other half of the split band i
  const Json NOTHING;

  std::string text (const Json& o, const char* key) { if (! o.is_object()) return {}; const auto it = o.find (key); return it != o.end() && it->is_string() ? it->get<std::string>() : std::string(); }
  double number (const Json& v, double other = 0) { return v.is_number() ? v.get<double>() : other; }
  std::vector<std::string> split (const std::string& id) { std::vector<std::string> out; for (size_t from = 0; ; ) { const auto dot = id.find ('.', from); out.push_back (id.substr (from, dot - from)); if (dot == id.npos) return out; from = dot + 1; } }
  std::string rest (const std::vector<std::string>& all, size_t from) { std::string out; for (size_t i = from; i < all.size(); i++) out += (i > from ? "." : "") + all[i]; return out; }
  const Json& lanesOf (const Song& s, const std::string& owner) { if (owner.empty()) return *s.lanes; const auto* t = s.strip (owner); return t ? *t->lanes : NOTHING; }
  const std::vector<Option>& onOff() { static const std::vector<Option> all { { false, "Off" }, { true, "On" } }; return all; }

  /* "Filter" and "Cutoff" are "Filter cutoff", but "LFO 1" and "LFO 1 rate" are not doubled. */
  std::string both (const std::string& group, std::string label) {
    if (group.empty() || label.starts_with (group)) return label;
    if (label.size() > 1 && label[0] >= 'A' && label[0] <= 'Z' && label[1] >= 'a' && label[1] <= 'z') label[0] = (char) (label[0] + 32);
    return group + " " + label;
  }
  bool movable (const Json* d) { return d && ! d->value ("fixed", false) && (d->contains ("options") || (d->contains ("min") && (*d)["min"].is_number())) && (! d->value ("hidden", false) || d->value ("late", false)); }
  /* Whether the name of a group has to stand before those of its settings, as with one of two envelopes. */
  bool needed (const std::string& part) { for (const char* x : { "Oscillator", "Envelope", "Volume envelope", "Filter", "LFO", "Module", "Cable" }) if (part.starts_with (x)) return true; return false; }
  Spec made (const Json& d, const std::string& id, const std::string& group, const std::string& part, const std::string& label) {
    Spec s { id, group, needed (part) ? both (part, label) : label, Dial::from (d), {}, false, part };
    if (const auto it = d.find ("options"); it != d.end()) for (const auto& o : *it) s.options.push_back ({ o.at (0), o.at (1).get<std::string>() });
    s.dial.label = s.label;
    return s;
  }
  Spec made (const Dial& d, const std::string& id, const std::string& group, const std::string& label) { Spec s { id, group, label, d, {}, false, {} }; s.dial.label = label; return s; }
  std::string busName (const Song& s, const std::string& id) { const auto* b = s.strip (id); return b ? b->name : "a bus"; }

  // ---------- effects
  struct Band { int at = -1; std::string key; };
  Band bandOf (const std::string& key) { const auto dot = key.find ('.'); return dot != key.npos && dot > 1 && key[0] == 'b' && std::all_of (key.begin() + 1, key.begin() + (std::ptrdiff_t) dot, [] (char c) { return c >= '0' && c <= '9'; }) ? Band { std::stoi (key.substr (1, dot - 1)), key.substr (dot + 1) } : Band(); }
  bool shared (const std::string& key) { return key == "type" || key == "threshold" || key == "attack" || key == "release"; }
  std::string bandName (const Json& data, int i) {
    constexpr const char* fixed[] { "Low cut", "Low shelf", "", "", "", "", "High shelf", "High cut" };
    if (i < 8 && *fixed[i]) return fixed[i];
    const auto place = valueOf ("eq", data, "b" + std::to_string (i) + ".place");
    const auto p = place.is_string() ? place.get<std::string>() : std::string ("both");
    return "Band " + std::to_string (i > 7 ? i - HALF - 1 : i - 1) + (p == "left" ? ".L" : p == "right" ? ".R" : p == "mid" ? ".M" : p == "side" ? ".S" : "");
  }
  std::optional<Spec> effectSpec (const Fx& e, const std::string& name, const std::string& id, const std::string& key) {
    if (key == "on") { Spec s { id, name, "On", {}, onOff(), false, {} }; return s; }
    if (e.type != "eq") {
      const auto* d = described (e.type, key, false);
      if (! d || d->value ("fixed", false) || ! (d->contains ("options") || (d->contains ("min") && (*d)["min"].is_number()))) return {};
      auto s = made (*d, id, name, {}, d->at ("label").get<std::string>());
      s.part = placed (e.type, *d, *e.data).first;
      if (key == "sync") for (size_t i = 0; i < s.options.size(); i++) { auto word = s.options[i].label; for (auto& c : word) if (c >= 'A' && c <= 'Z') c = (char) (c + 32); s.label += (i ? " or " : ", ") + word; }
      return s;
    }
    if (key == "gain") return made (dialOf ("eq", "gain"), id, name, "Output");
    const auto [at, what] = bandOf (key);
    if (at < 0 || at > 11) return {};
    static const std::pair<const char*, const char*> NAMES[] { { "freq", "frequency" }, { "gain", "gain" }, { "q", "Q" }, { "duck", "ducking" }, { "threshold", "ducking threshold" }, { "attack", "ducking attack" }, { "release", "ducking release" }, { "on", "on" }, { "slope", "slope" }, { "type", "kind" } };
    const auto* n = std::ranges::find (NAMES, what, [] (const auto& x) { return std::string_view (x.first); });
    if (n == std::end (NAMES)) return {};
    const auto band = bandName (*e.data, at);
    auto s = made (dialOf ("eq", key), id, name, band + " " + n->second);
    s.part = band;
    if (what == "on") s.options = onOff();
    if (what == "slope") s.options = { { 12, "12 dB" }, { 24, "24 dB" }, { 48, "48 dB" } };
    if (what == "type") s.options = { { "bell", "Bell" }, { "notch", "Notch" } };
    return s;
  }
  std::string effectName_ (const std::vector<Fx>& chain, const std::string& id) { const auto names = effectNames (chain); for (size_t i = 0; i < chain.size(); i++) if (chain[i].id == id) return names[i]; return {}; }
  /* The settings of an effect that do something now. */
  std::vector<std::string> keysOf (const Fx& e) {
    std::vector<std::string> out { "on" };
    if (e.type == "eq") {
      out.push_back ("gain");
      const auto get = [&] (int i, const char* key) { return valueOf ("eq", *e.data, "b" + std::to_string (i) + "." + key); };
      for (int i = 0; i < 12; i++) {
        if (i > 7 && get (i, "place") == "both") continue;
        const auto type = get (i, "type");
        const bool cut = type == "lowcut" || type == "highcut";
        const auto key = get (i, "key");
        const auto add = [&] (const char* k) { out.push_back ("b" + std::to_string (i) + "." + k); };
        add ("on"); add ("freq");
        if (! cut && type != "notch") add ("gain");
        add ("q");
        if (cut) add ("slope");
        else if (key.is_string() && key != "") { add ("duck"); if (i < 8) for (const char* k : { "threshold", "attack", "release" }) add (k); }
      }
      return out;
    }
    for (const auto& f : fieldsOf (e.type, *e.data)) out.push_back (f.id);
    return out;
  }

  // ---------- instruments
  /* What an id beginning with "snd." stands for: the settings that have it, and its name there. */
  struct Sound { const Json* in = nullptr; std::string type, key; const Json* pad = nullptr; };
  const Json* listed (const Json& s, const char* list, const std::string& id) { if (s.is_object()) if (const auto it = s.find (list); it != s.end() && it->is_array()) for (const auto& x : *it) if (text (x, "id") == id) return &x; return nullptr; }
  Sound soundOf (const Track& t, const std::vector<std::string>& way) {
    const auto* s = way.size() > 2 ? t.source (way[1]) : nullptr;
    if (! s || ! s->is_object()) return {};
    const auto params = [&] (const Json& x) { const auto it = x.find ("params"); return it == x.end() ? &NOTHING : &*it; };
    if (way[1] == "midi") { const auto* p = way.size() > 3 ? listed (*s, "parts", way[2]) : nullptr; return p ? Sound { params (*p), "midi", way[3] } : Sound(); }
    if (way[1] == "drums" && way.size() > 3) { const auto* p = listed (*s, "pads", way[2]); return p ? Sound { p, "drum", rest (way, 3), p } : Sound(); }
    return { params (*s), way[1], rest (way, 2) };
  }
  const Json* sendIn (const Json& pad, const std::string& bus) { if (pad.contains ("sends") && pad["sends"].is_array()) for (const auto& d : pad["sends"]) if (text (d, "to") == bus) return &d; return nullptr; }
  std::optional<Spec> soundSpec (const Song& song, const Track& t, const std::string& id, const std::vector<std::string>& way) {
    const auto s = soundOf (t, way);
    if (! s.in || id == "snd.drums.swing") return {}; // swing moves notes when it is turned, and nothing after that
    if (s.pad) {
      const auto name = text (*s.pad, "name");
      if (way[3] == "send") return way.size() > 4 && sendIn (*s.pad, way[4]) ? std::optional (made (Dial::send, id, name, "Send to " + busName (song, way[4]))) : std::nullopt;
      const auto all = drumFields (*s.pad);
      const auto f = std::ranges::find (all, s.key, &Field::id);
      if (f == all.end()) return {};
      Spec x { id, name, needed (f->group) ? both (f->group, f->label) : f->label, f->dial, f->options, false, f->group };
      x.dial.label = x.label;
      return x;
    }
    const auto* d = described (s.type, s.key, true);
    if (! movable (d)) return {};
    const auto name = s.type == "midi" ? [&] { const auto* all = t.source ("midi"); const auto* p = listed (*all, "parts", way[2]); return (*all)["parts"].size() > 1 ? partName (*p) : kindName ("midi"); }() : kindName (s.type);
    const auto& key = s.key;
    const bool late = d->value ("late", false);
    if (late && key.size() > 1 && key[0] == 'c' && key[1] >= '0' && key[1] <= '9') { // a cable
      if (! key.ends_with ("Amt")) return {};
      const auto slot = key.substr (0, key.size() - 3);
      std::string label = "Cable " + slot.substr (1);
      for (const auto& c : patch::cables (*s.in)) if (c.slot == slot) {
        const auto named = [] (const std::vector<patch::Socket>& all, const std::string& socket) { for (const auto& x : all) if (x.id == socket) return x.name; return std::string(); };
        auto from = named (patch::sources (s.type, *s.in), c.from), to = named (patch::targets (s.type), c.to);
        label = both ("Cable from " + (from.empty() ? std::string ("a module") : from) + " to", to.empty() ? c.to : to);
      }
      auto x = made (*d, id, name, {}, label);
      x.dial.unit = "%"; x.dial.bipolar = true; x.part = "Cables and modules";
      return x;
    }
    if (late && key.size() > 2 && key[0] == 'm' && key[1] >= '0' && key[1] <= '9') { auto x = made (*d, id, name, std::string ("Module ") + key[1], d->at ("label").get<std::string>()); x.part = "Cables and modules"; return x; }
    const auto [part, label] = placed (s.type, *d, NOTHING);
    return made (*d, id, name, part, label);
  }
}

// ---------- what can move
double Spec::position (const Json& v) const {
  if (! options.empty()) { const auto it = std::ranges::find (options, v, &Option::value); return it == options.end() ? 0 : (double) (it - options.begin()) / std::max (1., (double) options.size() - 1); }
  if (slope) { const double a = slopePlace (dial.min), b = slopePlace (dial.max); return std::clamp ((slopePlace (number (v)) - a) / (b - a), 0., 1.); }
  return std::clamp (dial.position (std::clamp (number (v, dial.standard), dial.min, dial.max)), 0., 1.);
}
Json Spec::value (double x) const {
  x = std::clamp (x, 0., 1.);
  if (! options.empty()) return options[(size_t) std::lround (x * (double) (options.size() - 1))].value;
  if (slope) { const double a = slopePlace (dial.min), b = slopePlace (dial.max); return 6 * std::sinh (a + x * (b - a)); }
  return dial.value (x);
}
std::string Spec::say (const Json& v) const {
  if (! options.empty()) { const auto it = std::ranges::find (options, v, &Option::value); return it == options.end() ? std::string() : it->label; }
  return v.is_number() ? dial.say (v.get<double>()) : std::string();
}

std::pair<std::string, std::string> laneFor (const std::string& strip, const std::string& id) {
  const Place at (strip);
  auto lane = id;
  if (const auto b = id.find (".b"); id.starts_with ("fx.") && b != id.npos) if (const auto x = bandOf (id.substr (b + 1)); x.at > 7 && shared (x.key)) lane = id.substr (0, b + 2) + std::to_string (x.at - HALF) + "." + x.key;
  return { at.track, at.lanes() + lane };
}

std::optional<Spec> specOf (const Song& s, const std::string& owner, const std::string& id) {
  const auto* t = owner.empty() ? nullptr : s.strip (owner);
  if (! owner.empty() && ! t) return {};
  const auto way = split (id);
  if (way[0] == "fx" && way.size() > 2) {
    const auto* e = effectOf (s, owner, way[1]);
    return e ? effectSpec (*e, effectName_ (chainOf (s, owner), way[1]), id, rest (way, 2)) : std::nullopt;
  }
  if (way[0] == "snd" && t && way.size() > 2) {
    if (way[1] == "drums" && way.size() > 5 && way[3] == "fx") {
      const auto strip = owner + "/" + way[2];
      const auto* pad = t->drum (way[2]);
      const auto* e = pad ? effectOf (s, strip, way[4]) : nullptr;
      auto x = e ? effectSpec (*e, text (*pad, "name") + ", " + effectName_ (chainOf (s, strip), way[4]), id, rest (way, 5)) : std::nullopt;
      return x;
    }
    return soundSpec (s, *t, id, way);
  }
  if (way[0] == "send" && t && way.size() == 2) return sendOf (*t, way[1]) ? std::optional (made (Dial::send, id, "Mix", "Send to " + busName (s, way[1]))) : std::nullopt;
  if (id == "volume") return made (Dial::volume, id, "Mix", "Volume");
  if (! t) return {};
  Dial trim = Dial::volume;
  trim.max = 0;
  for (const auto& [key, label, dial] : { std::tuple { "pan", "Pan", &Dial::pan }, { "left", "Left pan", &Dial::pan }, { "right", "Right pan", &Dial::pan }, { "trimL", "Left level", (const Dial*) &trim }, { "trimR", "Right level", (const Dial*) &trim } }) if (id == key) return made (*dial, id, "Mix", label);
  return {};
}

std::vector<Group> choices (const Song& s, const std::string& owner) {
  std::vector<Group> out;
  const auto* t = owner.empty() ? nullptr : s.strip (owner);
  if (! owner.empty() && ! t) return out;
  const auto add = [&] (const std::vector<std::string>& ids, std::string name = {}) {
    Group g { std::move (name), {} };
    for (const auto& id : ids) if (auto x = specOf (s, owner, id)) g.items.push_back (std::move (*x));
    if (g.items.empty()) return;
    if (g.name.empty()) g.name = g.items.front().group;
    out.push_back (std::move (g));
  };
  const auto effect = [&] (const Fx& e, const std::string& before) { std::vector<std::string> ids; for (const auto& k : keysOf (e)) ids.push_back (before + "fx." + e.id + "." + k); add (ids); };
  std::vector<std::string> mix { "volume" };
  if (t) {
    if (t->strip.stereo) { mix.insert (mix.end(), { "left", "right" }); if (t->strip.split) mix.insert (mix.end(), { "trimL", "trimR" }); } else mix.push_back ("pan");
    for (const auto& x : t->sends) mix.push_back ("send." + x.to);
  }
  add (mix, "Mix");
  if (const auto* src = t && ! t->bus ? t->source (t->type) : nullptr; src && src->is_object()) {
    static const Json none = Json::object();
    const auto params = [&] (const Json& x) -> const Json& { const auto it = x.find ("params"); return it == x.end() ? none : *it; };
    const auto begins = "snd." + t->type + ".";
    std::vector<std::string> ids;
    if (t->type == "midi") { if (src->contains ("parts")) for (const auto& p : (*src)["parts"]) { ids.clear(); for (const auto& f : settingsOf ("midi", params (p))) ids.push_back (begins + text (p, "id") + "." + f.id); add (ids); } }
    else if (t->type == "drums") {
      add ({ "snd.drums.level" });
      for (const auto& p : t->drums()) {
        const auto pad = text (p, "id"), before = begins + pad + ".";
        ids.clear();
        for (const auto& f : drumFields (p)) ids.push_back (before + f.id);
        if (p.contains ("sends") && p["sends"].is_array()) for (const auto& d : p["sends"]) ids.push_back (before + "send." + text (d, "to"));
        add (ids, text (p, "name"));
        for (const auto& e : chainOf (s, owner + "/" + pad)) effect (e, before);
      }
    } else {
      for (const auto& f : settingsOf (t->type, params (*src))) ids.push_back (begins + f.id);
      if (patch::has (t->type)) {
        for (const auto& c : patch::cables (params (*src))) ids.push_back (begins + c.slot + "Amt");
        for (const auto& m : patch::modules (params (*src))) ids.push_back (begins + m.id + (m.steps ? "Note" : "Value"));
      }
      add (ids);
    }
  }
  for (const auto& e : chainOf (s, owner)) effect (e, {});
  return out;
}

// ---------- the setting itself
Json read (const Song& s, const std::string& owner, const std::string& id) {
  const auto* t = owner.empty() ? nullptr : s.strip (owner);
  if (! owner.empty() && ! t) return {};
  const auto way = split (id);
  const auto effect = [] (const Fx* e, const std::string& key) { return ! e ? Json() : key == "on" ? Json (e->on) : valueOf (e->type, *e->data, key); };
  if (way[0] == "fx" && way.size() > 2) return effect (effectOf (s, owner, way[1]), rest (way, 2));
  if (way[0] == "snd" && t) {
    if (way.size() > 5 && way[1] == "drums" && way[3] == "fx") return effect (effectOf (s, owner + "/" + way[2], way[4]), rest (way, 5));
    const auto x = soundOf (*t, way);
    if (! x.in) return {};
    if (x.pad && way[3] == "send") { const auto* d = way.size() > 4 ? sendIn (*x.pad, way[4]) : nullptr; return d ? Json (d->contains ("level") ? number ((*d)["level"], Dial::send.standard) : Dial::send.standard) : Json(); }
    return x.pad ? drumValue (*x.pad, x.key) : settingOf (x.type, *x.in, x.key);
  }
  if (! t) return id == "volume" ? Json (s.volume <= .001 ? Dial::volume.min : std::clamp (20 * std::log10 (s.volume), Dial::volume.min, Dial::volume.max)) : Json();
  if (way[0] == "send" && way.size() == 2) { const auto* x = sendOf (*t, way[1]); return x ? Json (x->level) : Json(); }
  const auto& x = t->strip;
  return id == "volume" ? Json (x.volume) : id == "pan" ? Json (x.pan) : id == "left" ? Json (x.left) : id == "right" ? Json (x.right) : id == "trimL" ? Json (x.trimL) : id == "trimR" ? Json (x.trimR) : Json();
}

void write (Song& s, const std::string& owner, const std::string& id, const Json& v) {
  if (v.is_null() || read (s, owner, id) == v) return;
  const auto way = split (id);
  const auto effect = [&] (const std::string& strip, const std::string& which, const std::string& key) {
    auto* e = effectOf (s, strip, which);
    if (! e) return;
    if (key == "on") { e->on = v.is_boolean() && v.get<bool>(); return; }
    auto& d = e->data.edit();
    const auto preset = d.is_object() && d.contains ("preset") ? std::optional (d["preset"]) : std::nullopt;
    setField (e->type, d, key, v);
    if (preset) d["preset"] = *preset; else d.erase ("preset");
  };
  if (way[0] == "fx") { if (way.size() > 2) effect (owner, way[1], rest (way, 2)); return; }
  if (way[0] == "snd") {
    if (way.size() > 5 && way[1] == "drums" && way[3] == "fx") { effect (owner + "/" + way[2], way[4], rest (way, 5)); return; }
    auto* t = s.edit (owner);
    if (! t) return;
    for (auto& [type, shared_] : t->sources) if (type == way[1]) {
      auto& all = shared_.edit();
      if (type == "midi" || (type == "drums" && way.size() > 3)) {
        for (auto& x : all[type == "midi" ? "parts" : "pads"]) if (text (x, "id") == way[2]) {
          if (type == "midi") setSetting ("midi", x["params"], rest (way, 3), v);
          else if (way[3] == "send") { if (x.contains ("sends")) for (auto& d : x["sends"]) if (text (d, "to") == rest (way, 4)) d["level"] = v; }
          else setDrum (x, rest (way, 3), v);
        }
      } else setSetting (type, all["params"], rest (way, 2), v);
    }
    return;
  }
  if (! v.is_number()) return;
  const double x = v.get<double>();
  if (owner.empty()) { if (id == "volume") s.volume = x <= Dial::volume.min ? 0 : std::pow (10, x / 20); return; }
  auto* t = s.edit (owner);
  if (! t) return;
  if (way[0] == "send") { for (auto& d : t->sends) if (way.size() == 2 && d.to == way[1]) d.level = x; return; }
  auto& p = t->strip;
  for (const auto& [key, at_] : { std::pair { "volume", &p.volume }, { "pan", &p.pan }, { "left", &p.left }, { "right", &p.right } }) if (id == key) *at_ = x;
  for (const auto& [key, at_] : { std::pair { "trimL", &p.trimL }, { "trimR", &p.trimR } }) if (id == key) *at_ = x <= -60 ? -200 : x; // all the way down is off
}

// ---------- lanes
std::vector<std::string> idsOf (const Song& s, const std::string& owner) { std::vector<std::string> out; if (const auto& all = lanesOf (s, owner); all.is_array()) for (const auto& l : all) if (const auto id = text (l, "id"); ! id.empty()) out.push_back (id); return out; }
Points pointsOf (const Song& s, const std::string& owner, const std::string& id) {
  Points out;
  if (const auto& all = lanesOf (s, owner); all.is_array()) for (const auto& l : all) if (text (l, "id") == id && l.contains ("points") && l["points"].is_array())
    for (const auto& p : l["points"]) if (p.is_array() && p.size() > 1 && p[0].is_number()) out.emplace_back (p[0].get<double>(), p[1]);
  return out;
}
void put (Song& s, const std::string& owner, const std::string& id, const Points& points) {
  auto* lanes = &s.lanes;
  if (! owner.empty()) { auto* t = s.edit (owner); if (! t) return; lanes = &t->lanes; }
  auto list = Json::array();
  bool there = false;
  Json mine { { "id", id }, { "points", Json::array() } };
  for (const auto& [t, v] : points) mine["points"].push_back (Json::array ({ t, v }));
  if ((*lanes)->is_array()) for (const auto& l : **lanes) { if (text (l, "id") != id) list.push_back (l); else if (! points.empty() && ! there) { there = true; list.push_back (mine); } }
  if (! points.empty() && ! there) list.push_back (std::move (mine));
  *lanes = list.empty() ? Json() : std::move (list);
  if (! points.empty()) write (s, owner, id, points.front().second);
}

Json at (const Spec& spec, const Points& p, double t) {
  const auto after = std::upper_bound (p.begin(), p.end(), t + 1e-9, [] (double x, const Point& q) { return x < q.first; });
  if (after == p.begin()) return p.front().second;
  const auto& a = *(after - 1);
  if (after == p.end() || spec.hold() || a.second == after->second || t - a.first < 1e-9) return a.second;
  const double x = spec.position (a.second);
  return spec.dial.value (x + (spec.position (after->second) - x) * (t - a.first) / (after->first - a.first));
}
std::optional<Json> now (const Song& s, const std::string& owner, const std::string& id, double t) {
  const auto p = pointsOf (s, owner, id);
  if (p.empty()) return {};
  const auto spec = specOf (s, owner, id);
  return spec ? std::optional (at (*spec, p, t)) : std::nullopt;
}

std::pair<Points, size_t> with (Points p, double t, Json v) {
  std::erase_if (p, [&] (const auto& q) { return std::abs (q.first - t) <= 1e-4; });
  const auto i = (size_t) std::ranges::count_if (p, [&] (const auto& q) { return q.first < t; });
  p.insert (p.begin() + (std::ptrdiff_t) i, { t, std::move (v) });
  return { std::move (p), i };
}
Points shifted (const Spec& spec, const Points& p, const std::vector<size_t>& which, size_t lead, double by, const Json& v, double from, double to, double gap) {
  std::set<size_t> mine;
  for (const auto i : which) if (i < p.size()) mine.insert (i);
  if (mine.empty() || lead >= p.size()) return p;
  const double rise = spec.options.empty() ? spec.position (v) - spec.position (p[lead].second) : 0;
  double low = from - p[*mine.begin()].first, top = to - .001 - p[*mine.rbegin()].first;
  for (const auto i : mine) {
    if (i && ! mine.contains (i - 1)) low = std::max (low, p[i - 1].first - p[i].first);
    if (i + 1 < p.size() && ! mine.contains (i + 1)) top = std::min (top, p[i + 1].first - p[i].first);
  }
  if (gap > 0) { low += gap; top -= gap; if (mine.contains (0) || mine.contains (p.size() - 1)) by = 0; }
  by = std::clamp (by, std::min (low, 0.), std::max (top, 0.));
  auto out = p;
  for (const auto i : mine) out[i] = { p[i].first + by, i == lead ? v : ! spec.options.empty() ? mine.size() > 1 ? p[i].second : v : spec.value (spec.position (p[i].second) + rise) };
  return out;
}
Copied copy (const Spec& spec, const Points& p, const std::vector<size_t>& which) {
  Copied out { ! spec.options.empty(), {} };
  const std::set<size_t> mine (which.begin(), which.end());
  for (const auto i : mine) if (i < p.size()) out.points.push_back ({ p[i].first - p[*mine.begin()].first, p[i].second, spec.position (p[i].second) });
  return out;
}
Pasted paste (const Spec& spec, const Points& p, const Copied& held, double t, double until) {
  Pasted out;
  double end = t;
  for (const auto& q : p) if (q.first < t) out.points.push_back (q);
  out.first = out.points.size();
  for (const auto& h : held.points) {
    if (t + h.t >= until) break;
    const bool same = ! spec.options.empty() ? std::ranges::find (spec.options, h.value, &Option::value) != spec.options.end()
                                             : h.value.is_number() && h.value >= spec.dial.min && h.value <= spec.dial.max && ! held.options && std::abs (spec.position (h.value) - h.place) < 1e-6;
    end = t + h.t;
    out.points.emplace_back (end, same ? h.value : spec.value (h.place));
  }
  out.many = out.points.size() - out.first;
  for (const auto& q : p) if (q.first > end || (out.many == 0 && q.first >= t)) out.points.push_back (q);
  return out;
}

Points thinned (const Spec& spec, const Points& p, double most) {
  Bend places;
  for (const auto& [t, v] : p) places.emplace_back (t, spec.position (v));
  Points out;
  const auto kept = thin (places, most);
  for (size_t i = 0, k = 0; i < p.size() && k < kept.size(); i++) if (kept[k] == places[i]) { out.push_back (p[i]); k++; }
  return out;
}
Points recorded (const Spec& spec, const Points& old, const Points& played, double end, bool held) {
  if (played.empty() || (played.size() < 2 && ! held)) return old;
  const double start = played.front().first;
  end = std::max (end, played.back().first);
  Points mine, out;
  if (spec.hold()) { for (size_t i = 0; i < played.size(); i++) if (! i || played[i].second != played[i - 1].second) mine.push_back (played[i]); }
  else {
    mine = played;
    mine.emplace_back (end, played.back().second);
    mine = thinned (spec, mine);
  }
  if (old.empty()) return mine;
  const auto now_ = [&] (double t) { return at (spec, old, t); };
  for (const auto& q : old) if (q.first < start) out.push_back (q);
  if (! spec.hold()) out.emplace_back (start, now_ (start));
  out.insert (out.end(), mine.begin() + (held ? 0 : 1), mine.end());
  if (spec.hold()) { for (const auto& q : old) if (q.first > end) out.push_back (q); return out; }
  const double back = end + LAG;
  if (old.back().first > end) { out.emplace_back (back, now_ (back)); for (const auto& q : old) if (q.first > back) out.push_back (q); }
  return out;
}

} // namespace daw::edit::moving
