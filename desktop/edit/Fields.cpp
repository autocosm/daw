#include "Fields.h"
#include "../engine/Catalog.h"
#include "../engine/instruments/Recordings.h"
#include "Edits.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace daw::edit {

namespace {
  constexpr int HALF = 6; // band i + 6 of an EQ is the other half of the split band i
  std::string text (const Json& o, const std::string& key) { if (! o.is_object()) return {}; const auto it = o.find (key); return it != o.end() && it->is_string() ? it->get<std::string>() : std::string(); }
  double number (const Json& o, const std::string& key, double other = 0) { if (! o.is_object()) return other; const auto it = o.find (key); return it != o.end() && it->is_number() ? it->get<double>() : other; }
  bool yes (const Json& o, const std::string& key) { if (! o.is_object()) return false; const auto it = o.find (key); return it != o.end() && it->is_boolean() && it->get<bool>(); }
  std::string upper (std::string s) { if (! s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = (char) (s[0] - 32); return s; }
  /* "eqFreq12" is "eqFreq" and 12, and 0 if there is no number. */
  std::pair<std::string, int> apart (const std::string& id) {
    size_t i = id.size();
    while (i > 0 && id[i - 1] >= '0' && id[i - 1] <= '9') i--;
    return { id.substr (0, i), i < id.size() ? std::stoi (id.substr (i)) : 0 };
  }

  /* What the catalog says about a kind of instrument or effect, by the id of the setting. */
  struct Shape { std::vector<std::pair<std::string, const Json*>> list; std::map<std::string, const Json*> by; Json standard = Json::object(); };
  const Shape& shapeOf (const char* part, const std::string& type) {
    static const auto all = [] {
      std::map<std::string, Shape> out;
      for (const char* p : { "sources", "effects" }) for (const auto& [t, x] : Schema::catalog().at (p).items()) {
        auto& s = out[std::string (p) + t];
        if (x.contains ("settings")) for (const auto& d : x.at ("settings")) {
          const auto id = d.at ("id").template get<std::string>();
          s.list.emplace_back (id, &d); s.by[id] = &d;
          if (d.contains ("def")) s.standard[id] = d.at ("def");
        }
      }
      return out;
    }();
    static const Shape none;
    const auto it = all.find (part + type);
    return it == all.end() ? none : it->second;
  }

  /* The settings of one thing, with what they are by themselves where a file has nothing. */
  struct Now {
    const Shape& shape; const Json& params;
    const Json& operator() (const std::string& id) const {
      static const Json none;
      if (params.is_object()) if (const auto it = params.find (id); it != params.end()) return *it;
      const auto it = shape.standard.find (id);
      return it == shape.standard.end() ? none : *it;
    }
    bool is (const std::string& id, const char* word) const { const auto& v = (*this) (id); return v.is_string() && v.get_ref<const std::string&>() == word; }
    double num (const std::string& id) const { const auto& v = (*this) (id); return v.is_number() ? v.get<double>() : 0; }
    bool on (const std::string& id) const { const auto& v = (*this) (id); return v.is_boolean() && v.get<bool>(); }
    bool own (const std::string& id) const { return (*this) (id) != shape.standard.value (id, Json()); }
    int count (const std::string& id) const { const auto& v = (*this) (id); return v.is_number() ? v.get<int>() : v.is_string() ? std::atoi (v.get_ref<const std::string&>().c_str()) : 0; }
  };

  Field fieldOf (const Json& d, std::string group, std::string label) {
    Field f;
    f.id = d.at ("id").get<std::string>(); f.group = std::move (group); f.label = std::move (label);
    if (const auto it = d.find ("options"); it != d.end()) for (const auto& o : *it) f.options.push_back ({ o.at (0), o.at (1).get<std::string>() });
    f.dial = Dial::from (d);
    f.dial.label = f.label;
    return f;
  }
  /* Its value from what somebody set, or from a file. */
  Json clean (const Json& d, const Json& v) {
    if (const auto it = d.find ("options"); it != d.end()) { for (const auto& o : *it) if (o.at (0) == v) return v; return d.at ("def"); }
    if (const auto it = d.find ("def"); it != d.end() && it->is_string()) return v.is_string() ? v : *it; // any text at all
    const auto dial = Dial::from (d);
    if (! v.is_number() || ! std::isfinite (v.get<double>())) return d.value ("def", Json (0));
    double x = std::clamp (v.get<double>(), dial.min, dial.max);
    if (dial.step > 0 || d.contains ("names")) x = std::round (x / std::max (dial.step, 1e-9 + (d.contains ("names") ? 1. : 0.))) * std::max (dial.step, d.contains ("names") ? 1. : 0.);
    return x == std::floor (x) && std::abs (x) < 1e9 ? Json ((int64_t) x) : Json (x);
  }

  // ---------- which ones do something
  bool shown (const std::string& type, const std::string& id, const Now& p) {
    const auto [stem, n] = apart (id);
    const bool tempo = p.is ("sync", "tempo");
    const auto k = std::to_string (n);
    if (type == "audio") return id != "root" || p.on ("pitch");
    if (type == "waveform") return id != "width" || p.is ("shape", "pulse");
    if (type == "synth") return id == "oscAWidth" ? p.is ("oscAShape", "pulse") : id == "oscBWidth" ? p.is ("oscBShape", "pulse") : true;
    if (type == "strings") { // each of its instruments has knobs of its own
      static const std::map<std::string, const char*> own { { "mute", "fretted" }, { "slap", "fretted" }, { "harmonic", "fretted" }, { "strum", "fretted" }, { "vibDepth", "bowed" }, { "vibRate", "bowed" }, { "vibDelay", "bowed" }, { "tremolo", "bowed" },
                                                            { "knock", "keys" }, { "lift", "keys" }, { "bounce", "keys" }, { "buzz", "sitar" }, { "slide", "sitar" }, { "slideTime", "sitar" }, { "drum", "raw" } };
      if (id == "pickup") return p.is ("listen", "pickup");
      const auto it = own.find (id);
      return it == own.end() || p.is ("kind", it->second);
    }
    if (type == "sampler" && (id == "endless" || id == "width")) {
      const auto& name = p ("instrument");
      const auto& kit = inst::Recordings::kit (name.is_string() ? name.get_ref<const std::string&>() : std::string());
      return id == "width" ? kit.sides > 1 : kit.rings();
    }
    if (type == "compressor") return id != "color" || ! p.is ("flavor", "vca");
    if (type == "gate") { const bool rule = p.is ("mode", "expand"); return id == "close" || id == "hold" ? ! rule : id == "ratio" || id == "knee" ? rule : true; }
    if (type == "envelope") {
      const bool follow = p.is ("mode", "follow"), pedal = p.is ("mode", "pedal"), switched = ! follow && ! pedal, talk = p.is ("type", "talk");
      if (id == "start" || id == "attack" || id == "release" || id == "low" || id == "high") return ! pedal;
      if (id == "full" || id == "bend") return follow || (switched && p.num ("dyn") > 0);
      if (id == "dyn" || id == "hold") return switched;
      if (id == "pedal") return pedal;
      if (id == "rest" || id == "open") return ! talk;
      if (id == "f1a" || id == "f2a" || id == "f1b" || id == "f2b") return talk;
      return id == "rate" ? ! tempo : id == "note" ? tempo : true;
    }
    if (type == "distortion") return id != "mic" || ! p.is ("cab", "none");
    if (type == "phaser" || type == "flanger" || type == "chorus") return id == "rate" ? ! tempo : id == "note" ? tempo : true;
    if (type == "width") {
      const int bands = p.count ("bands");
      if (id == "delay") return p.is ("style", "delay");
      if (stem == "split") return n < bands;
      return n <= bands;
    }
    if (type == "ring") {
      if (id == "shape") return ! p.is ("kind", "up") && ! p.is ("kind", "down") && ! p.is ("kind", "split");
      if (id == "freq") return ! p.is ("tune", "note");
      if (id == "pitch") return p.is ("tune", "note");
      return id == "rate" ? ! tempo : id == "note" ? tempo : true;
    }
    if (type == "delay") {
      const bool slap = p.is ("mode", "slap"), steps = p.is ("mode", "steps"), dual = p.is ("mode", "dual"), pair = dual || p.is ("mode", "pingpong");
      if (id == "sync" || id == "feedback") return ! slap;
      if (id == "note") return ! slap && ! steps && tempo;
      if (id == "time") return ! slap && ! steps && ! tempo;
      if (id == "noteR") return dual && tempo;
      if (id == "timeR") return dual && ! tempo;
      if (id == "slap") return slap;
      if (id == "step") return steps && tempo;
      if (id == "stepTime") return steps && ! tempo;
      if (id == "steps") return steps;
      if (id == "width") return pair;
      if (n > 0 && (stem == "level" || stem == "pan")) return steps && n <= p.count ("steps");
      return true;
    }
    if (type == "multiband") {
      if (n == 0 || stem == "on") return true;
      if (p.is ("on" + k, "none")) return false;
      return stem == "from" || stem == "to" ? p.is ("hears" + k, "range") : true;
    }
    if (type == "space") {
      const bool cut = ! p.is ("shape", "open");
      if (id == "predelay") return ! tempo;
      if (id == "preNote") return tempo;
      if (id == "hold") return cut && ! tempo;
      if (id == "holdNote") return cut && tempo;
      if (stem == "bandFreq" || stem == "bandQ") return p.num ("band" + k) != 1;
      if (stem == "eqSlope") return p.own ("eqFreq" + k);
      if (stem == "eqQ" || stem == "eqPlace" || (stem == "eqFreq" && p.shape.by.contains ("eqGain" + k))) return p.num ("eqGain" + k) != 0;
      return true;
    }
    if (type == "phase" && id == "quality") {
      if (p.num ("mono") > 20 || p.num ("rotate") != 0) return true;
      for (int i = 1; i < 5; i++) if (p.num ("turn" + std::to_string (i)) != 0) return true;
      return false;
    }
    return true;
  }
  /* Those that a picture shows in the Chrome version have their number in their name. Here they stand together. */
  std::pair<std::string, std::string> placeOf (const std::string& type, const Json& d, const Now& p) {
    const auto id = d.at ("id").get<std::string>();
    auto label = d.at ("label").get<std::string>(), group = d.value ("group", std::string());
    if (id == "lfo2Shape") return { "LFO 2", "Shape" };
    if (id == "lfo2Rate") return { "LFO 2", "Rate" };
    if (type == "delay" && p.is ("mode", "dual") && (id == "note" || id == "time")) label = "Left";
    if (! d.value ("hidden", false)) return { group, label };
    const auto [stem, n] = apart (id);
    const auto k = std::to_string (n);
    if (type == "graphic") return { "Bands", label };
    if (type == "distortion") return { "Tone", label };
    if (type == "phase") return { "Turns by frequency", label };
    if (type == "debleed") return { "Point " + k, upper (label.substr (8)) };
    if (type == "envelope" && id[0] == 'f' && id.size() == 3) return { "Vowels", label };
    if (type == "width" && (n == 0 || stem == "split")) return { "Bands", label };
    if (type == "delay") return { stem == "level" ? "Level of each step" : "Pan of each step", k };
    if (type == "space") return { stem.starts_with ("eq") ? "EQ of the reverb" : "Decay by frequency", label };
    if (const auto begins = "Band " + k; n > 0 && label.starts_with (begins)) return { begins, label == begins ? "On" : upper (label.substr (begins.size() + 1)) };
    return { group, label };
  }
  std::vector<Field> listOf (const std::string& part, const std::string& type, const Json& params) {
    const auto& shape = shapeOf (part.c_str(), type);
    const Now now { shape, params };
    std::vector<Field> out;
    for (const auto& [id, d] : shape.list) {
      if (! d->contains ("label") || (part == "sources" && d->value ("hidden", false)) || ! shown (type, id, now)) continue; // cables and harmonics are drawn, not turned
      const auto [group, label] = placeOf (type, *d, now);
      out.push_back (fieldOf (*d, group, label));
    }
    /* Groups stay together where the settings of one come in several places. */
    std::vector<std::string> order;
    for (const auto& f : out) if (std::ranges::find (order, f.group) == order.end()) order.push_back (f.group);
    std::ranges::stable_sort (out, {}, [&] (const Field& f) { return std::ranges::find (order, f.group) - order.begin(); });
    return out;
  }
  Json get (const char* part, const std::string& type, const Json& params, const std::string& id) {
    const auto& shape = shapeOf (part, type);
    const auto it = shape.by.find (id);
    return it == shape.by.end() ? Json() : clean (*it->second, Now { shape, params } (id));
  }
  void put (const char* part, const std::string& type, Json& params, const std::string& id, const Json& v) {
    const auto& shape = shapeOf (part, type);
    if (! params.is_object()) params = Json::object();
    if (const auto it = shape.by.find (id); it != shape.by.end()) params[id] = clean (*it->second, v);
  }

  // ---------- the EQ
  const Json& eq() { return Schema::catalog().at ("effects").at ("eq"); }
  bool numbered (int i) { return i > 1 && i != 6 && i != 7; }
  int whole (int i) { return i > 7 ? i - HALF : i; }
  const char* const FIRST[][2] { { "both", "both" }, { "left", "left" }, { "right", "left" }, { "mid", "mid" }, { "side", "mid" } };
  std::string firstOf (const std::string& place) { for (const auto& [p, f] : FIRST) if (place == p) return f; return "both"; }
  std::string twinOf (const std::string& place) { return place == "left" ? "right" : place == "mid" ? "side" : "both"; }
  Json knob (const char* id, const char* label, double standard, double min, double max, const char* curve, const char* unit, bool bipolar = false) {
    Json d { { "id", id }, { "label", label }, { "def", standard }, { "min", min }, { "max", max }, { "unit", unit } };
    if (*curve) d["curve"] = curve;
    if (bipolar) d["bipolar"] = true;
    return d;
  }
  const std::vector<Json>& bandKnobs() {
    static const std::vector<Json> all {
      knob ("freq", "Frequency", 1000, 20, 20000, "log", "Hz"), knob ("gain", "Gain", 0, -24, 24, "", "dB", true), knob ("q", "Q", 1, .1, 30, "log", "q"),
      { { "id", "slope" }, { "label", "dB per octave" }, { "def", 12 }, { "options", Json::array ({ Json::array ({ 12, "12" }), Json::array ({ 24, "24" }), Json::array ({ 48, "48" }) }) } },
      knob ("duck", "Duck by", 0, 0, 24, "", "dB"), knob ("threshold", "Threshold", -30, -60, 0, "", "dB"), knob ("attack", "Attack", .005, .001, .2, "log", "s"), knob ("release", "Release", .12, .02, 1, "log", "s"),
    };
    return all;
  }
  const Json* bandKnob (const std::string& id) { for (const auto& d : bandKnobs()) if (d.at ("id") == id) return &d; return nullptr; }
  Json bandsOf (const Json& data) {
    auto out = eq().at ("bands").at ("flat");
    if (data.is_object()) if (const auto it = data.find ("bands"); it != data.end() && it->is_array()) for (size_t i = 0; i < std::min (out.size(), it->size()); i++) if ((*it)[i].is_object()) for (const auto& [k, v] : (*it)[i].items()) out[i][k] = v;
    return out;
  }
  /* The place in the list of bands and the setting that "b2.freq" stands for. */
  std::pair<int, std::string> bandOf (const std::string& field) {
    const auto dot = field.find ('.');
    return field.size() > 1 && field[0] == 'b' && dot != std::string::npos && dot > 1 && field[1] >= '0' && field[1] <= '9' ? std::pair (std::atoi (field.c_str() + 1), field.substr (dot + 1)) : std::pair (-1, std::string());
  }
  std::vector<Option> onOff() { return { { true, "On" }, { false, "Off" } }; }

  std::vector<Field> eqFields (const Json& data) {
    std::vector<Field> out;
    const auto bands = bandsOf (data);
    const auto word = [] (const Json& list, const std::string& id) { for (const auto& x : list) if (x.at (0) == id) return x.at (1).template get<std::string>(); return id; };
    out.push_back (fieldOf (knob ("gain", "Output", 0, -24, 24, "", "dB", true), "", "Output"));
    Field phase; phase.id = "linear"; phase.label = phase.dial.label = "Phase"; phase.dial.id = phase.id;
    for (const auto& x : eq().at ("phases")) phase.options.push_back ({ x.at (0), x.at (0) == "" ? "Natural" : "Linear, " + x.at (0).get<std::string>() });
    out.push_back (std::move (phase));
    for (int i : { 0, 1, 2, 8, 3, 9, 4, 10, 5, 11, 6, 7 }) {
      const auto& b = bands[(size_t) i];
      const auto place = text (b, "place"), type = text (b, "type");
      if (i > 7 && text (bands[(size_t) (i - HALF)], "place") == "both") continue;
      const auto at = "b" + std::to_string (i) + ".";
      const auto group = numbered (i) ? "Band " + std::to_string (whole (i) - 1) + (place == "both" ? "" : ", " + std::string (place == "left" ? "left" : place == "right" ? "right" : place)) : word (eq().at ("bands").at ("types"), type);
      const auto choice = [&] (const char* id, const char* label, std::vector<Option> o) { Field f; f.id = at + id; f.group = group; f.label = label; f.dial.id = f.id; f.dial.label = label; f.options = std::move (o); out.push_back (std::move (f)); };
      const auto turn = [&] (const char* id) { auto f = fieldOf (*bandKnob (id), group, bandKnob (id)->at ("label").get<std::string>()); f.id = f.dial.id = at + id; if (id == std::string_view ("freq")) f.dial.standard = eq().at ("bands").at ("flat")[(size_t) i].at ("freq").get<double>(); out.push_back (std::move (f)); };
      const bool cut = type == "lowcut" || type == "highcut", shelf = type == "lowshelf" || type == "highshelf";
      choice ("on", "On", onOff());
      if (! yes (b, "on")) continue;
      if (numbered (i)) choice ("type", "Kind", { { "bell", "Bell" }, { "notch", "Notch" } });
      turn ("freq");
      if (cut) turn ("slope"); else if (type != "notch") turn ("gain");
      if (! shelf) turn ("q");
      if (! numbered (i)) { std::vector<Option> o; for (const auto& x : eq().at ("bands").at ("places")) o.push_back ({ x.at (0), x.at (1).get<std::string>() }); choice ("place", "Works on", std::move (o)); }
      else if (i < 8) choice ("split", "Works on", { { "both", "Stereo" }, { "left", "L and R apart" }, { "mid", "Mid and side" } });
      if (cut || type == "notch") continue;
      choice ("key", "Duck when", { { "", "Never" } });
      out.back().heeds = true;
      if (! text (b, "key").empty()) for (const char* id : { "duck", "threshold", "attack", "release" }) turn (id);
    }
    return out;
  }
  Json eqValue (const Json& data, const std::string& field) {
    if (field == "gain") return number (data, "gain");
    if (field == "linear" || field == "show") return text (data, field);
    const auto [i, id] = bandOf (field);
    const auto bands = bandsOf (data);
    if (i < 0 || i >= (int) bands.size()) return {};
    if (id == "split") return firstOf (text (bands[(size_t) i], "place"));
    const auto it = bands[(size_t) i].find (id);
    return it == bands[(size_t) i].end() ? Json() : *it;
  }
  void setEq (Json& data, const std::string& field, const Json& v) {
    if (field == "gain") { data["gain"] = v.is_number() ? std::clamp (v.get<double>(), -24., 24.) : 0.; data["preset"] = ""; return; }
    if (field == "linear" || field == "show") { data[field] = v.is_string() ? v : Json (""); return; }
    const auto [i, id] = bandOf (field);
    auto bands = bandsOf (data);
    if (i < 0 || i >= (int) bands.size()) return;
    auto& b = bands[(size_t) i];
    if (id == "split") {
      const int at = whole (i);
      const auto to = v.is_string() ? v.get<std::string>() : std::string ("both");
      const auto was = text (bands[(size_t) at], "place");
      if (! numbered (i) || firstOf (to) == firstOf (was)) return;
      const auto from = b;
      if (to == "both") { bands[(size_t) at] = from; bands[(size_t) at]["place"] = "both"; bands[(size_t) (at + HALF)] = eq().at ("bands").at ("flat")[(size_t) (at + HALF)]; }
      else {
        if (was == "both") bands[(size_t) (at + HALF)] = from;
        bands[(size_t) at]["place"] = firstOf (to); bands[(size_t) (at + HALF)]["place"] = twinOf (firstOf (to));
      }
    } else {
      if (const auto* d = bandKnob (id)) b[id] = clean (*d, v);
      else if (id == "on") b[id] = v.is_boolean() && v.get<bool>();
      else if (id == "type") { if (numbered (i) && (v == "bell" || v == "notch")) b[id] = v; }
      else if (id == "place") { if (! numbered (i)) b[id] = v; }
      else if (id == "key") { b[id] = v.is_string() ? v : Json (""); if (b[id] != "" && number (b, "duck") <= 0) b["duck"] = 6; }
      else return;
      if (numbered (i) && text (b, "place") != "both") for (const char* k : { "type", "key", "duck", "threshold", "attack", "release" }) { const auto same = b[k]; bands[(size_t) whole (i)][k] = bands[(size_t) (whole (i) + HALF)][k] = same; } // one node, one kind, listening to one track
    }
    data["bands"] = std::move (bands);
    data["preset"] = "";
  }
}

const Json* described (const std::string& type, const std::string& field, bool instrument) { const auto& all = shapeOf (instrument ? "sources" : "effects", type).by; const auto it = all.find (field); return it == all.end() ? nullptr : it->second; }
std::pair<std::string, std::string> placed (const std::string& type, const Json& d, const Json& data) {
  static const Json none;
  return placeOf (type, d, Now { shapeOf (data.is_null() ? "sources" : "effects", type), data.is_object() && data.contains ("params") ? data["params"] : none });
}

// ---------- effects
std::vector<Field> fieldsOf (const std::string& type, const Json& data) {
  if (type == "eq") return eqFields (data);
  static const Json none;
  const auto it = data.is_object() ? data.find ("params") : data.end();
  const auto& params = data.is_object() && it != data.end() ? *it : none;
  auto out = listOf ("effects", type, params);
  const auto heeds = [&] (const char* label, const char* alone) { Field f; f.id = "key"; f.label = label; f.dial.id = "key"; f.dial.label = label; f.options = { { "", alone } }; f.heeds = true; out.insert (std::ranges::find_if (out, [] (const auto& x) { return ! x.group.empty(); }), std::move (f)); };
  if (type == "compressor") heeds ("Reacts to", "Itself");
  if (type == "multiband") heeds ("Other track", "None");
  if (type == "gate") heeds ("Other track", "None");
  if (type == "phase") heeds ("Compare with", "Left and right");
  if (type == "ring") heeds ("Carrier", "Oscillator");
  if (type == "envelope") heeds ("Other track", "None");
  if (type == "debleed") heeds ("Take out", "Choose a track");
  return out;
}
Dial dialOf (const std::string& type, const std::string& field) {
  if (type == "eq") {
    const auto [i, id] = bandOf (field);
    const auto* d = bandKnob (id);
    auto out = Dial::from (d ? *d : knob ("gain", "Output", 0, -24, 24, "", "dB", true));
    if (id == "freq" && i >= 0 && i < 12) out.standard = eq().at ("bands").at ("flat")[(size_t) i].at ("freq").get<double>();
    return out;
  }
  const auto& shape = shapeOf ("effects", type);
  const auto it = shape.by.find (field);
  return it == shape.by.end() ? Dial() : Dial::from (*it->second);
}
std::vector<Option> optionsOf (const std::string& type, const std::string& field) {
  const auto& shape = shapeOf ("effects", type);
  const auto it = shape.by.find (field);
  return it == shape.by.end() ? std::vector<Option>() : fieldOf (*it->second, {}, {}).options;
}
Json valueOf (const std::string& type, const Json& data, const std::string& field) {
  if (type == "eq") return eqValue (data, field);
  if (field == "key") return text (data, "key");
  static const Json none;
  return get ("effects", type, data.is_object() && data.contains ("params") ? data["params"] : none, field);
}
void setField (const std::string& type, Json& data, const std::string& field, Json v) {
  if (! data.is_object()) data = Json::object();
  if (type == "eq") { setEq (data, field, v); return; }
  if (field == "key") {
    if (! v.is_string()) v = "";
    if (v != text (data, "key")) data.erase ("learned"); // what De-Bleed has learned is about that track
    data["key"] = v;
    return;
  }
  put ("effects", type, data["params"], field, v);
  data["preset"] = "";
}

const std::vector<Preset>& presetsOf (const std::string& type) {
  static const auto all = [] {
    std::map<std::string, std::vector<Preset>> out;
    for (const auto& [t, x] : Schema::catalog().at ("effects").items()) for (const auto& p : x.at ("presets")) out[t].push_back ({ p.value ("use", std::string()), p.at ("name").get<std::string>(), p.value ("params", Json::object()) });
    return out;
  }();
  static const std::vector<Preset> none;
  const auto it = all.find (type);
  return it == all.end() ? none : it->second;
}
void usePreset (Fx& e, const Preset& p, bool onBus) {
  auto& d = e.data.edit();
  if (e.type == "eq") {
    auto bands = eq().at ("bands").at ("flat");
    for (const auto& [i, changes] : p.params.items()) { const auto n = (size_t) std::atoi (i.c_str()); if (n < bands.size()) for (const auto& [k, v] : changes.items()) bands[n][k] = v; }
    d["bands"] = std::move (bands); d["gain"] = 0;
  } else {
    const auto& shape = shapeOf ("effects", e.type);
    const bool wet = onBus && d.contains ("params") && number (d["params"], "mix") == 1;
    Json now = Json::object();
    for (const auto& [id, x] : shape.list) if (p.params.contains (id)) now[id] = p.params[id]; else if (! x->value ("late", false) && x->contains ("def")) now[id] = x->at ("def");
    if (wet) now["mix"] = 1;
    d["params"] = std::move (now);
  }
  d["preset"] = p.name;
}

// ---------- instruments
Dial dialIn (const std::string& type, const std::string& id) { const auto& all = shapeOf ("sources", type).by; const auto it = all.find (id); return it == all.end() ? Dial() : Dial::from (*it->second); }
std::vector<Option> optionsIn (const std::string& type, const std::string& id) {
  std::vector<Option> out;
  const auto& all = shapeOf ("sources", type).by;
  if (const auto it = all.find (id); it != all.end() && it->second->contains ("options")) for (const auto& o : it->second->at ("options")) out.push_back ({ o.at (0), o.at (1).get<std::string>() });
  return out;
}
std::vector<Field> settingsOf (const std::string& type, const Json& params) { return listOf ("sources", type, params); }
Json settingOf (const std::string& type, const Json& params, const std::string& field) { return get ("sources", type, params, field); }
void setSetting (const std::string& type, Json& params, const std::string& field, Json v) { put ("sources", type, params, field, v); }

namespace {
  const Json& drumKnobs (const char* which) { return Schema::catalog().at ("sources").at ("drums").at ("knobs").at (which); }
  const char* extra (const Json& pad) { const auto k = text (pad, "kind"); return k == "synth" ? "synth" : k == "file" ? "file" : ""; }
  /* "synth.drop" is in the settings of that kind, "volume" in those of the drum. */
  const Json* drumKnob (const std::string& id) {
    for (const auto& [which, before] : { std::pair { "pad", "" }, { "drop", "synth." }, { "span", "file." } }) for (const auto& d : drumKnobs (which)) if (id == before + d.at ("id").get<std::string>()) return &d;
    return nullptr;
  }
  /* The other settings of a drum that is a synth are those of the Subtractive one, but for its cables and its second LFO. */
  const Json* drumSynth (const std::string& id) {
    if (! id.starts_with ("synth.")) return nullptr;
    const auto& all = shapeOf ("sources", "synth").by;
    const auto it = all.find (id.substr (6));
    return it == all.end() || it->second->value ("late", false) || (text (*it->second, "group") == "Playing" && it->first != "level") ? nullptr : it->second;
  }
  const Json& synthOf (const Json& pad) { static const Json none = Json::object(); return pad.is_object() && pad.contains ("synth") && pad["synth"].is_object() && pad["synth"].contains ("params") ? pad["synth"]["params"] : none; }
}
std::vector<Field> drumFields (const Json& pad) {
  std::vector<Field> out;
  const auto add = [&] (const char* which, const std::string& before) { for (const auto& d : drumKnobs (which)) { auto f = fieldOf (d, "Drum", d.at ("label").get<std::string>()); f.id = f.dial.id = before + f.id; out.push_back (std::move (f)); } };
  add ("pad", "");
  const std::string_view more = extra (pad);
  if (! more.empty()) add (more == "synth" ? "drop" : "span", std::string (more) + ".");
  if (more == "synth") for (auto& f : settingsOf ("synth", synthOf (pad))) if (drumSynth ("synth." + f.id)) {
    f.group = f.group == "Envelope 2" ? "Filter envelope" : f.group == "LFO 1" ? "LFO" : f.group == "Playing" ? "Loudness" : f.group;
    f.id = f.dial.id = "synth." + f.id;
    out.push_back (std::move (f));
  }
  return out;
}
Json drumValue (const Json& pad, const std::string& field) {
  if (drumSynth (field)) return settingOf ("synth", synthOf (pad), field.substr (6));
  const auto* d = drumKnob (field);
  if (! d) return {};
  const auto dot = field.find ('.');
  static const Json none;
  const auto& in = dot == std::string::npos ? pad : pad.is_object() && pad.contains (field.substr (0, dot)) ? pad[field.substr (0, dot)] : none;
  const auto id = d->at ("id").get<std::string>();
  return clean (*d, in.is_object() && in.contains (id) ? in[id] : d->at ("def"));
}
void setDrum (Json& pad, const std::string& field, Json v) {
  if (drumSynth (field)) { setSetting ("synth", pad["synth"]["params"], field.substr (6), v); return; }
  const auto* d = drumKnob (field);
  if (! d) return;
  const auto dot = field.find ('.');
  auto& in = dot == std::string::npos ? pad : pad[field.substr (0, dot)];
  const auto id = d->at ("id").get<std::string>();
  in[id] = clean (*d, v);
  if (field == "file.start" || field == "file.end") { // the two push each other
    const double at = number (in, id);
    if (id == "start") in["end"] = std::max (number (in, "end", 1), std::min (1., at + .001)); else in["start"] = std::min (number (in, "start"), std::max (0., at - .001));
  }
}

namespace {
  const char* listName (const std::string& source) { return source == "midi" ? "parts" : source == "drums" ? "pads" : ""; }
  /* A name without the end of a file's. */
  std::string stem (const std::string& n) { const auto dot = n.find_last_of ('.'); return dot == std::string::npos || dot == 0 ? n : n.substr (0, dot); }
  std::string kindOf (const Json& pad) { const auto k = text (pad, "kind"); return k.empty() ? "bank" : k; }
}
int chosenPart (const std::string& source, const Json& s) {
  const std::string key = listName (source);
  if (key.empty() || ! s.is_object() || ! s.contains (key) || ! s[key].is_array() || s[key].empty()) return -1;
  const auto now = text (s, "now");
  for (size_t i = 0; i < s[key].size(); i++) if (! now.empty() && text (s[key][i], "id") == now) return (int) i;
  return 0;
}
std::vector<Preset> libraryOf (const std::string& source, const Json& settings) {
  std::vector<Preset> out;
  const auto& all = Schema::catalog().at ("sources");
  if (source == "drums") {
    const int at = chosenPart (source, settings);
    const auto kind = at < 0 ? std::string ("bank") : kindOf (settings["pads"][(size_t) at]);
    if (kind == "file") return out;
    for (const auto& x : all.at ("drums").at ("sounds").at (kind)) out.push_back ({ x.value ("cat", std::string()), x.at ("name").get<std::string>(), x });
    if (kind == "synth") for (const auto& x : all.at ("synth").at ("presets")) out.push_back ({ x.value ("cat", std::string()), x.at ("name").get<std::string>(), x });
    return out;
  }
  if (const auto it = all.find (source); it != all.end()) for (const auto& p : it->at ("presets")) out.push_back ({ p.value ("cat", std::string()), p.at ("name").get<std::string>(), p.value ("params", Json::object()) });
  return out;
}
/* Whether a drum is called after its note or its sound, and not as somebody wished. */
static bool plain (const Json& pad) {
  const auto name = text (pad, "name");
  const auto& names = Schema::catalog().at ("sources").at ("drums").at ("names");
  const auto part = [&] (const char* k, const char* id) { return pad.contains (k) ? text (pad[k], id) : std::string(); };
  return name == "Drum" || name == names.value (std::to_string ((int) number (pad, "note")), std::string ("Drum")) || name == part ("bank", "preset") || name == part ("synth", "preset") || (pad.contains ("file") && name == stem (part ("file", "name")));
}
void useInstrument (const std::string& source, Json& s, const Preset& p) {
  if (! s.is_object()) s = freshSource (source);
  const int at = chosenPart (source, s);
  if (source == "midi") { if (at >= 0) { auto& part = s["parts"][(size_t) at]; part["params"]["program"] = p.params.value ("program", 0); part["preset"] = p.name; } return; } // the tone stays as somebody set it
  if (source == "drums") {
    if (at < 0) return;
    auto& pad = s["pads"][(size_t) at];
    const auto kind = kindOf (pad);
    const bool usual = plain (pad);
    if (kind == "bank") pad["bank"] = { { "program", p.params.value ("program", 128) }, { "key", p.params.value ("key", 60) }, { "preset", p.name } };
    else if (kind == "synth") {
      Json params = freshSource ("synth")["params"];
      if (const auto it = p.params.find ("params"); it != p.params.end()) for (const auto& [k, v] : it->items()) params[k] = v;
      pad["synth"] = { { "preset", p.name }, { "key", p.params.value ("key", 60) }, { "drop", p.params.value ("drop", 0) }, { "dropTime", p.params.value ("dropTime", .05) }, { "params", std::move (params) } };
    }
    if (usual) pad["name"] = p.name;
    return;
  }
  Json params = freshSource (source)["params"];
  for (const auto& [k, v] : p.params.items()) params[k] = v;
  s["params"] = std::move (params); s["preset"] = p.name;
}
void setSample (Track& t, const std::string& id, const std::string& sound, const std::string& name) {
  for (auto& [type, x] : t.sources) {
    if (type != t.type) continue;
    auto& s = x.edit();
    if (type == "audio") {
      s["fileId"] = sound;
      s["params"]["start"] = 0; s["params"]["end"] = 1;
    } else if (type == "drums" && s.contains ("pads")) for (auto& pad : s["pads"]) if (text (pad, "id") == id) {
      if (plain (pad)) pad["name"] = juce::String::fromUTF8 (stem (name).c_str()).substring (0, 40).toStdString();
      pad["kind"] = "file"; pad["file"] = { { "fileId", sound }, { "name", name }, { "start", 0 }, { "end", 1 } };
    }
  }
}
std::string partName (const Json& part) {
  if (const auto n = text (part, "preset"); ! n.empty()) return n;
  const int program = part.contains ("params") ? (int) number (part["params"], "program") : 0;
  for (const auto& p : Schema::catalog().at ("sources").at ("midi").at ("presets")) if (p.at ("params").value ("program", -1) == program) return p.at ("name").get<std::string>();
  return "Instrument";
}
std::string presetName (const std::string& source, const Json& s) {
  const int at = chosenPart (source, s);
  if (at < 0) return text (s, "preset");
  const auto& x = s[listName (source)][(size_t) at];
  if (source == "midi") return partName (x);
  const auto kind = kindOf (x);
  return x.contains (kind) ? text (x[kind], kind == "file" ? "name" : "preset") : std::string();
}

void chooseRecordings (Json& s, const std::string& instrument) {
  const std::string type = "sampler";
  if (! s.is_object()) s = freshSource (type);
  const auto params = s.value ("params", Json::object());
  if (settingOf (type, params, "instrument") == instrument) return;
  const auto all = libraryOf (type, s);
  const auto own = std::ranges::find (all, text (s, "preset"), &Preset::name);
  const bool untouched = own != all.end() && [&] { Json plain = s; useInstrument (type, plain, *own); return std::ranges::all_of (shapeOf ("sources", type).list, [&] (const auto& x) { return settingOf (type, params, x.first) == settingOf (type, plain["params"], x.first); }); }();
  if (untouched) for (const auto& p : all) if (settingOf (type, p.params, "instrument") == instrument) { useInstrument (type, s, p); return; }
  setSetting (type, s["params"], "instrument", instrument);
  s["preset"] = "";
}

std::string addPart (Json& s, const std::string& preset) {
  if (! s.is_object() || ! s.contains ("parts") || ! s["parts"].is_array() || s["parts"].size() >= MOST_PARTS) return {};
  auto part = freshSource ("midi")["parts"][0];
  const auto id = text (part, "id");
  s["parts"].push_back (std::move (part));
  s["now"] = id;
  if (! preset.empty()) for (const auto& p : libraryOf ("midi", s)) if (p.name == preset) { useInstrument ("midi", s, p); break; }
  return id;
}
void removePart (Track& t, const std::string& id) {
  Json* s = nullptr;
  for (auto& [type, x] : t.sources) if (type == "midi") s = &x.edit();
  if (! s || ! s->is_object() || ! s->contains ("parts") || (*s)["parts"].size() < 2) return;
  auto& parts = (*s)["parts"];
  size_t at = 0;
  while (at < parts.size() && text (parts[at], "id") != id) at++;
  if (at == parts.size()) return;
  const bool first = at == 0;
  parts.erase (parts.begin() + (long) at);
  if (text (*s, "now") == id) (*s)["now"] = text (parts[std::min (at, parts.size() - 1)], "id");
  std::set<std::string> known; // notes of an instrument that is not there are played by the first one
  for (const auto& p : parts) known.insert (text (p, "id"));
  const auto mine = [&] (const Note& n) { return n.part == id || (first && ! known.contains (n.part)); };
  for (auto& k : t.clips) if (! k.sound && std::ranges::any_of (*k.notes, mine)) std::erase_if (k.notes.edit(), mine);
  std::erase_if (t.clips, [] (const auto& k) { return ! k.sound && k.notes->empty(); });
  if (t.lanes->is_array()) { auto rest = Json::array(); for (const auto& l : *t.lanes) if (! text (l, "id").starts_with ("snd.midi." + id + ".")) rest.push_back (l); if (rest.size() != t.lanes->size()) t.lanes = rest.empty() ? Json() : std::move (rest); }
}

// ---------- somebody's own
void Shelf::read() { try { all = Json::parse (file.loadFileAsString().toStdString()); } catch (const std::exception&) { all = Json::object(); } if (! all.is_object()) all = Json::object(); }
bool Shelf::write() const { return file.getParentDirectory().createDirectory().wasOk() && file.replaceWithText (juce::String::fromUTF8 (all.dump (1).c_str()), false, false, "\n"); }
std::vector<Preset> Shelf::of (const std::string& source) const {
  std::vector<Preset> out;
  if (const auto it = all.find (source); it != all.end() && it->is_array()) for (const auto& p : *it) if (! text (p, "name").empty()) out.push_back ({ "Yours", text (p, "name"), p.value ("params", Json::object()), true });
  return out;
}
bool Shelf::save (const std::string& source, const std::string& name, const Json& params) {
  read(); // another window may have saved some
  auto rest = Json::array();
  for (const auto& p : of (source)) if (p.name != name) rest.push_back ({ { "name", p.name }, { "params", p.params } });
  rest.push_back ({ { "name", name }, { "params", params } });
  all[source] = std::move (rest);
  return write();
}
bool Shelf::remove (const std::string& source, const std::string& name) {
  read();
  auto rest = Json::array();
  for (const auto& p : of (source)) if (p.name != name) rest.push_back ({ { "name", p.name }, { "params", p.params } });
  all[source] = std::move (rest);
  return write();
}

} // namespace daw::edit
