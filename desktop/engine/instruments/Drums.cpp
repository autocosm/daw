/* Drum machine: src/drums.js. Up to 16 drums, each with a sound of its own from the MIDI instruments, the Subtractive synth or a file, and a MIDI
   note that plays it.

     sound → gate, which shapes the decay → pan → volume → the machine

   A drum that goes its own way, or sends to a bus, has more: after its volume, and before it for sends that don't mind the fader. */
#include "Drums.h"
#include "../Units.h"

#include <algorithm>

namespace daw::inst {
namespace {

constexpr double LONG = 4; // a decay of this many seconds leaves the sound its own length

double number (const Json& d, const char* key, double other, double lo = -1e9, double hi = 1e9) { const auto it = d.find (key); return it != d.end() && it->is_number() ? std::clamp (it->get<double>(), lo, hi) : other; }
std::string text (const Json& d, const char* key, std::string other = {}) { const auto it = d.find (key); return it != d.end() && it->is_string() ? it->get<std::string>() : other; }
bool flag (const Json& d, const char* key) { const auto it = d.find (key); return it != d.end() && it->is_boolean() && it->get<bool>(); }
Json part (const Json& d, const char* key) { const auto it = d.find (key); return it != d.end() && it->is_object() ? *it : Json::object(); }

class Hit final : public Voice {
public:
  Hit (Hand& h, std::string p, VoicePtr v) : Voice (h), pad (std::move (p)), inner (std::move (v)) {}
  void release (double) override {}
  void kill (double t) override { inner->kill (t); }
  double over() const override { return inner->over(); }
  void retire() override { inner->retire(); Voice::retire(); }
  const std::string pad;
  const VoicePtr inner;
  bool cut = false;
};

}

struct Drums::Pad {
  Pad (Hand& h, const Json& d, const fx::Clock& clock, const Files& files) : gate (h.ctx.make<Gain>()), level (h.ctx.make<Gain>()), place (h.ctx.make<Panner>()), id (text (d, "id")), kind (text (d, "kind", "bank")),
    note ((int) number (d, "note", 36, 0, 127)), group ((int) number (d, "group", 0, 0, 3)), mute (flag (d, "mute")), solo (flag (d, "solo")), home (text (d, "out").empty()),
    volume (number (d, "volume", 0, -60, 6)), pan (number (d, "pan", 0, -1, 1)), tune (number (d, "tune", 0, -24, 24)), decay (number (d, "decay", LONG, .02, LONG)) {
    gate.connect (place).connect (level);
    from = &gate;
    const auto& first = Schema::catalog().at ("sources").at ("drums").at ("sounds").at ("synth").at (0);
    Json data;
    if (kind == "synth") {
      const auto s = part (d, "synth");
      key = number (s, "key", first.at ("key")); drop = number (s, "drop", first.at ("drop")); dropTime = number (s, "dropTime", first.at ("dropTime"));
      const Json defaults = [] { Json all = Json::object(); for (const auto& x : Schema::source ("synth").all) if (! x.late) all[x.id] = x.choices.empty() ? Json (x.standard.number) : Json (x.standard.text); return all; }();
      data["params"] = defaults;
      data["params"].update (s.contains ("params") && s["params"].is_object() ? s["params"] : first.at ("params"));
      source = make (h, "synth", data, clock, files);
      const auto& q = data["params"];
      const auto some = [&] (const char* k, double more = 0) { return number (q, k, 0) > more; };
      mono = ! (some ("reverb") || some ("chorus") || some ("delay") || some ("unison", 1));
    } else if (kind == "file") {
      const auto f = part (d, "file");
      data = { { "fileId", text (f, "fileId") }, { "params", { { "mode", "once" }, { "pitch", true }, { "root", 60 }, { "start", number (f, "start", 0, 0, 1) }, { "end", number (f, "end", 1, 0, 1) }, { "fadeIn", .001 }, { "fadeOut", .005 }, { "level", 1 } } } };
      source = make (h, "audio", data, clock, files);
      if (const auto x = files ? files (data["fileId"]) : nullptr) mono = x->sides.size() == 1;
    } else {
      const auto b = part (d, "bank");
      key = number (b, "key", 38, 0, 127);
      data["params"] = { { "program", number (b, "program", 128, 0, 128) }, { "tune", tune * 100 }, { "level", 1 } };
      source = make (h, "midi", data, clock, files);
    }
    source->output.connect (gate);
  }
  Gain &gate, &level;
  Panner& place;
  bool mono = true;
  Gain *loud = nullptr, *soft = nullptr; // with the level of the machine in it, which its own output has otherwise
  const std::string id, kind;
  const int note, group;
  const bool mute, solo, home;
  double volume, pan, tune, decay, key = 60, drop = 0, dropTime = .05;
  bool changed = false; // its sound, by automation
  bool eared = false;   // an effect reacts to it
  Node* from = nullptr; // what its pan gets
  audio::Zone zone {};  // its volume and pan
  std::unique_ptr<Instrument> source;
};

Drums::Drums (Hand& h, Files f) : Instrument (h, Schema::source ("drums")), files (std::move (f)) { most = 64; }
Drums::~Drums() = default;

void Drums::load (const Json& d) {
  const auto list = d.is_object() ? d.find ("pads") : d.end();
  const bool own = list != d.end() && list->is_array() && ! list->empty();
  for (const auto& x : own ? *list : Schema::catalog().at ("sources").at ("drums").at ("kits").at ("Studio kit")) if (pads.size() < 16 && x.is_object()) {
    auto& pad = *pads.emplace_back (std::make_unique<Pad> (hand, x, clock, files));
    if (pad.home) pad.level.connect (output);
  }
  Instrument::load (d);
}

Drums::Pad* Drums::find (std::string_view id) const { for (auto& x : pads) if (x->id == id) return x.get(); return nullptr; }
/* A drum is heard unless it is muted, or others are soloed. */
bool Drums::open (const Pad& x) const { return std::ranges::any_of (pads, [] (auto& o) { return o->solo; }) ? x.solo : ! x.mute; }
Node* Drums::sound (const std::string& id) { auto* x = find (id); return x ? &x->gate : nullptr; }
Node* Drums::out (const std::string& id) { auto* x = find (id); return x ? &x->level : nullptr; }
bool Drums::mono (const std::string& id) const { const auto* x = find (id); return ! x || x->mono; }
void Drums::place (const std::string& id, Node& last) { if (auto* x = find (id)) { x->from->disconnect (x->place); x->from = &last; if (! x->eared || open (*x)) last.connect (x->place); } }
void Drums::listen (const std::string& id) { if (auto* x = find (id); x && ! x->eared) { x->eared = true; if (! open (*x)) x->from->disconnect (x->place); } }
void Drums::strip (const std::string& id, const Strip& to, int64_t frame) {
  auto* x = find (id);
  if (! x || (to.volume.value_or (x->volume) == x->volume && to.pan.value_or (x->pan) == x->pan)) return;
  x->volume = to.volume.value_or (x->volume); x->pan = to.pan.value_or (x->pan);
  ctx.rush (x->zone, frame, [&] { aim (x->level.gain, gainOf (x->volume)); aim (x->place.pan, x->pan); });
}

Node* Drums::way (const std::string& id, bool pre) {
  for (auto& x : pads) if (x->id == id) {
    auto*& to = pre ? x->soft : x->loud;
    if (! to) {
      to = &ctx.make<Gain> (p["level"]);
      to->gain.aimed = p["level"];
      if (pre) x->place.connect (*to); else x->level.connect (*to);
    }
    return to;
  }
  return nullptr;
}

void Drums::apply (std::string_view id) {
  Instrument::apply (id);
  for (auto& x : pads) apply (*x);
}
void Drums::apply (Pad& x) {
  auto* const was = std::exchange (ctx.zone, &x.zone); // so that somebody who turns it comes after this
  aim (x.level.gain, gainOf (x.volume));
  aim (x.place.pan, x.pan);
  ctx.zone = was;
  for (auto* g : { x.loud, x.soft }) if (g) aim (g->gain, p["level"]);
  if (x.kind == "bank") x.source->move (".tune", { x.tune * 100, {} });
  if (x.changed || x.kind == "bank") x.source->apply ({});
  x.changed = false;
}

void Drums::move (std::string_view key, const Value& v) {
  const auto dot = key.find ('.');
  if (dot == key.npos) { Instrument::move (key, v); return; }
  const auto what = key.substr (dot + 1);
  for (auto& pad : pads) if (auto& x = *pad; x.id == key.substr (0, dot)) {
    if (what == "volume") x.volume = v.number;
    else if (what == "pan") x.pan = v.number;
    else if (what == "tune") x.tune = v.number;
    else if (what == "decay") x.decay = v.number;
    else if (what == "synth.drop") x.drop = v.number;
    else if (what == "synth.dropTime") x.dropTime = v.number;
    else if (what.starts_with (x.kind + ".")) { x.source->move (what.substr (x.kind.size() + 1), v); x.changed = true; }
  }
}
void Drums::moved (std::string_view group, const std::vector<std::string>& changed) {
  if (group.empty()) { Instrument::moved (group, changed); return; }
  for (auto& x : pads) if (x->id == group) apply (*x);
}

VoicePtr Drums::start (int note, double velocity, double t, const How&) {
  const auto at = std::ranges::find_if (pads, [&] (auto& x) { return x->note == note; });
  if (at == pads.end()) return nullptr;
  auto& x = **at;
  if (! open (x) && ! x.eared) return nullptr;
  for (auto& v : voices) { // a drum cuts off its own last hit, and the others in its group
    auto& h = static_cast<Hit&> (*v);
    if (h.cut || ! (h.pad == x.id || (x.group && std::ranges::any_of (pads, [&] (auto& o) { return o->id == h.pad && o->group == x.group; })))) continue;
    h.cut = true;
    h.kill (t);
  }
  const auto inner = x.source->start ((int) (x.kind == "bank" ? x.key : x.key + x.tune), velocity, t, {});
  if (! inner) return nullptr;
  auto v = std::make_shared<Hit> (hand, x.id, inner);
  const Gather gather (ctx, v->blocks);
  auto& g = x.gate.gain;
  g.setAt (1, t);
  if (x.decay < LONG) g.toward (0, t + std::min (.01, x.decay / 4), x.decay / 3);
  if (x.kind == "synth") {
    const auto& s = x.source->p;
    if (x.drop != 0) { // the fall in pitch that makes a kick or a tom
      auto& fall = ctx.make<Constant>();
      fall.offset.setAt (x.drop * 100, t);
      fall.offset.toward (0, t, x.dropTime / 3);
      for (auto* o : inner->pitches) fall.connect (*o);
      fall.start (t);
    }
    inner->release (t + s["attack"] + (s["sustain"] > .01 ? std::min (s["decay"], .5) : s["decay"] * 1.5)); // a hit lasts as long as its envelope, however short its step
  }
  return v;
}

std::unique_ptr<Instrument> makeDrums (Hand& h, const Files& files) { return std::make_unique<Drums> (h, files); }

} // namespace daw::inst
