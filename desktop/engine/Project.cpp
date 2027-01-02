#include "Project.h"
#include "Catalog.h"
#include "Upgrade.h"
#include "instruments/Recordings.h"

#include <algorithm>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>

namespace daw {

namespace {
  constexpr double SAME = 1e-4, LEAST = .002, LONGEST = 600; // seconds: two times this close are one; no fade is shorter, or longer

  double number (const Json& d, const char* key, double other = 0) {
    const auto it = d.find (key);
    return it != d.end() && it->is_number() ? it->get<double>() : other;
  }
  bool flag (const Json& d, const char* key, bool other = false) { const auto it = d.find (key); return it != d.end() && it->is_boolean() ? it->get<bool>() : other; }
  std::string text (const Json& d, const char* key, std::string other = {}) { const auto it = d.find (key); return it != d.end() && it->is_string() ? it->get<std::string>() : other; }
  const Json& at (const Json& d, const char* key) {
    static const Json nothing;
    if (! d.is_object()) return nothing;
    const auto it = d.find (key);
    return it != d.end() ? *it : nothing;
  }
  double rise (double x, double bend) { return x <= 0 ? 0 : x >= 1 ? 1 : bend != 0 ? std::pow (x, std::exp2 (-2 * bend)) : x; }
  double hundredths (double v) { return whole (v * 100) / 100; }

  void effectsFrom (Chain& c, const Json& list) {
    for (const auto& saved : list) for (const auto& d : upgraded (saved)) if (d.is_object())
      c.effects.push_back (Effect::from (d));
  }

  /* The knob that a lane of this chain turns, or null when the engine has none by that name. */
  const Knob* knobOf (const Channel* strip, const std::string& id) {
    if (id == "volume") return &Knob::volume;
    if (! strip) return nullptr;
    if (id == "pan" || id == "left" || id == "right") return &Knob::pan;
    if (id == "trimL" || id == "trimR") return &Knob::trim;
    if (id == "snd.audio.level") return &Knob::level;
    if (id.starts_with ("snd.drums.")) for (const auto& w : strip->ways) if (id == "snd.drums." + w.pad + ".volume" || id == "snd.drums." + w.pad + ".send." + w.to) return &Knob::volume;
    if (id.starts_with ("send.")) for (const auto& s : strip->sends) if (s.to == id.substr (5)) return &Knob::volume;
    return nullptr;
  }
  void lanesFrom (Chain& c, const Channel* strip, const Json& list) {
    if (! list.is_array()) return;
    for (const auto& d : list) {
      auto id = d.is_object() ? text (d, "id") : std::string();
      if (id.starts_with ("fx.")) for (const auto& e : c.effects) if (const auto begins = "fx." + e.id + "."; id.starts_with (begins)) id = begins + renamed (e.data, id.substr (begins.size()));
      const Knob* knob = knobOf (strip, id);
      if ((id.starts_with ("fx.") || (strip && id.starts_with ("snd."))) && at (d, "points").is_array()) c.motions.push_back ({ id, at (d, "points") });
      const Json& points = at (d, "points");
      if (! knob || ! points.is_array()) continue;
      Lane lane { id, {} };
      for (const auto& p : points)
        if (p.is_array() && p.size() > 1 && p[0].is_number() && p[1].is_number() && p[0].get<double>() >= 0)
          lane.points.push_back ({ p[0].get<double>(), std::clamp (p[1].get<double>(), knob->min, knob->max) });
      std::stable_sort (lane.points.begin(), lane.points.end(), [] (auto& a, auto& b) { return a.time < b.time; });
      if (! lane.points.empty()) c.lanes.push_back (std::move (lane));
    }
  }
}

Slope slopeOf (const Json& d) {
  Slope out;
  if (! d.is_array()) return out;
  for (const auto& p : d) if (p.is_array() && p.size() == 2 && p[0].is_number() && p[1].is_number()) out.emplace_back (p[0].get<double>(), p[1].get<double>());
  std::ranges::stable_sort (out, {}, &std::pair<double, double>::first);
  for (size_t i = out.size(); i-- > 1; ) if (out[i].first - out[i - 1].first <= SAME) out.erase (out.begin() + (std::ptrdiff_t) i);
  for (auto& p : out) p.second = std::clamp (p.second, -60., 60.);
  return out;
}
double slopeAt (const Slope& c, double gain, double t) {
  if (c.empty()) return gain;
  if (t <= c[0].first) return gain + c[0].second;
  for (size_t i = 1; i < c.size(); i++) if (t < c[i].first) {
    const auto [a, v] = c[i - 1]; const auto [b, w] = c[i];
    const double x = slopePlace (gain + v);
    return v == w ? gain + v : slopeFrom (x + (slopePlace (gain + w) - x) * (t - a) / (b - a));
  }
  return gain + c.back().second;
}

/* A block of sound without anything impossible, see Blocks.clean. */
Block Block::from (const Json& d, bool frozen) {
  Block b;
  b.id = text (d, "id"); b.name = text (d, "name"); b.fileId = text (d, "fileId");
  b.start = number (d, "start"); b.offset = number (d, "offset"); b.length = number (d, "length");
  b.mute = flag (d, "mute"); b.frozen = frozen; b.pad = frozen ? text (d, "pad") : "";
  b.gain = hundredths (std::clamp (number (d, "gain"), -36.0, 24.0));
  b.fadeIn = std::clamp (number (d, "fadeIn"), 0.0, LONGEST); b.fadeOut = std::clamp (number (d, "fadeOut"), 0.0, LONGEST);
  if ((b.fadeIn = std::min (b.fadeIn, b.length - b.fadeOut)) < LEAST) b.fadeIn = 0; // the two never meet
  if ((b.fadeOut = std::min (b.fadeOut, b.length - b.fadeIn)) < LEAST) b.fadeOut = 0;
  if (b.fadeIn > 0) b.bendIn = hundredths (std::clamp (number (d, "bendIn"), -1.0, 1.0));
  b.curve = slopeOf (at (d, "curve"));
  if (b.fadeOut > 0) b.bendOut = hundredths (std::clamp (number (d, "bendOut"), -1.0, 1.0));
  return b;
}

Strip stripOf (const Json& d) {
  Strip s;
  const auto level = [&] (const char* key) { return std::clamp (number (d, key), -200.0, 24.0); };
  const auto place = [&] (const char* key, double other) { return std::clamp (number (d, key, other), -1.0, 1.0); };
  s.volume = level ("volume"); s.pan = place ("pan", 0); s.left = place ("left", -1); s.right = place ("right", 1);
  s.trimL = level ("trimL"); s.trimR = level ("trimR"); s.base = std::clamp (number (d, "base", 1), 0.0, 16.0);
  s.stereo = flag (d, "stereo", true); s.split = flag (d, "split"); s.mute = flag (d, "mute"); s.solo = flag (d, "solo");
  if (at (d, "spread").is_number()) { s.right = place ("spread", 0); s.left = -s.right; } // version 2
  return s;
}

double Block::level (double t) const {
  return (! curve.empty() ? std::pow (10.0, slopeAt (curve, gain, offset + t) / 20) : gain != 0 ? std::pow (10.0, gain / 20) : 1.0) * (fadeIn > 0 && t < fadeIn ? rise (t / fadeIn, bendIn) : 1.0) * (fadeOut > 0 && length - t < fadeOut ? rise ((length - t) / fadeOut, bendOut) : 1.0);
}
bool Block::joins (const Block& b) const {
  return fileId == b.fileId && std::abs (end() - b.start) < SAME && std::abs (offset + length - b.offset) < SAME && ! mute && ! b.mute && fadeOut == 0 && b.fadeIn == 0 && gain == b.gain && curve == b.curve;
}

/* Taken from what each effect's `latency` says in the Chrome version. */
Effect Effect::from (const Json& d) { return { text (d, "id"), text (d, "type"), text (d, "key"), flag (d, "on", true), d }; }
int64_t Effect::latency (double rate) const {
  const Json& params = at (data, "params");
  const auto taps = [rate] (const std::string& quality) -> int64_t { const int64_t n = quality == "low" ? 4096 : quality == "medium" ? 8192 : quality == "high" ? 16384 : 0; return rate > 64000 ? n * 2 : n; };
  const auto samples = [rate] (double seconds) { return (int64_t) whole (seconds * rate); };
  if (type == "eq") return taps (text (data, "linear")) / 2;
  if (type == "saturation" || type == "envelope") return 192;
  if (type == "distortion") return 384;
  if (type == "maximizer") return samples (.008) + samples (.0015) + 16;
  if (type == "multiband") { const auto phase = text (params, "phase", "natural"); return phase == "natural" ? samples (std::clamp (number (params, "ahead"), 0.0, .02)) : taps (phase) / 2; }
  if (type == "gate") return samples (number (params, "ahead"));
  if (type == "debleed") return key.empty() ? 0 : samples (.02) + (rate > 64000 ? 4096 : 2048);
  if (type == "phase") {
    bool turned = number (params, "mono", 20) > 20;
    for (const char* knob : { "rotate", "turn1", "turn2", "turn3", "turn4" }) turned = turned || number (params, knob) != 0;
    return (number (params, "delay") < 0 ? samples (.03) : 0) + (turned ? taps (text (params, "quality", "medium")) / 2 : 0);
  }
  return 0;
}
int64_t Effect::sooner (double rate) const { return type == "debleed" ? latency (rate) : 0; }
bool Effect::idle() const {
  if (! text (data, "listen").empty()) return false; // somebody hears a part of it
  if (! on || (type == "debleed" && (key.empty() || ! at (data, "learned").is_object()))) return true; // that one has to learn first
  if (type != "eq" || std::abs (number (data, "gain")) > .01) return false;
  for (const auto& b : at (data, "bands")) {
    const auto kind = text (b, "type");
    const bool cut = kind.ends_with ("cut");
    if (flag (b, "on", ! cut) && (cut || kind == "notch" || std::abs (number (b, "gain")) > .01 || number (b, "duck") > 0)) return false;
  }
  return true;
}
std::vector<std::string> Effect::heeds() const {
  std::set<std::string> all;
  if (type == "eq") {
    for (const auto& b : at (data, "bands")) if (number (b, "duck") > 0 && ! text (b, "key").empty() && (text (b, "type") == "bell" || text (b, "type").ends_with ("shelf"))) all.insert (text (b, "key"));
  } else if (type == "multiband") {
    const Json& params = at (data, "params");
    for (int n = 1; n <= 6; n++) if (const auto i = std::to_string (n); ! key.empty() && text (params, ("hears" + i).c_str()) == "track" && text (params, ("on" + i).c_str()) != "none") all.insert (key);
  } else if (! key.empty()) all.insert (key);
  return { all.begin(), all.end() };
}

std::vector<std::string> Effect::keys() const {
  std::set<std::string> all;
  if (type != "eq") all.insert (key); else for (const auto& b : at (data, "bands")) all.insert (text (b, "key"));
  all.erase (std::string());
  return { all.begin(), all.end() };
}

const Lane* Chain::lane (std::string_view laneId) const { for (const auto& l : lanes) if (l.id == laneId) return &l; return nullptr; }

Project Project::from (const Json& d) {
  if (! d.is_object() || ! at (d, "channels").is_array()) throw std::runtime_error ("This is not a Homemade DAW project.");
  if (number (d, "version") > VERSION) throw std::runtime_error ("This project was saved by a newer version of the app. Update the app to open it.");
  Project p;
  p.json = d;
  if (const auto name = text (d, "name"); ! name.empty()) p.name = name;
  if (at (d, "volume").is_number()) p.volume = std::clamp (number (d, "volume"), 0.0, 4.0);
  if (const double bpm = number (d, "bpm"); bpm > 0) p.bpm = bpm;
  const Json& loop = at (d, "loop");
  p.loop = { number (loop, "start"), number (loop, "end"), flag (loop, "on") };

  std::map<int, Bar> bars { { 0, {} } };
  for (const auto& m : at (d, "meter")) {
    const Bar b { (int) whole (number (m, "bar", -1)), (int) std::clamp (whole (number (m, "beats")), 0.0, 32.0), (int) number (m, "unit") };
    if (b.bar >= 0 && b.beats >= 1 && (b.unit == 2 || b.unit == 4 || b.unit == 8 || b.unit == 16)) bars[b.bar] = b;
  }
  p.meter.clear();
  for (const auto& [_, b] : bars) p.meter.push_back (b);

  std::vector<const Json*> saved;
  const auto add = [&] (const Json& x, Channel::Kind kind) {
    Channel c;
    c.kind = kind; c.id = text (x, "id"); c.name = text (x, "name"); c.color = text (x, "color");
    c.strip = stripOf (at (x, "strip")); c.fx = flag (x, "fx");
    effectsFrom (c, at (x, "effects"));
    if (kind == Channel::Kind::track) {
      c.type = text (x, "type", "synth");
      for (const auto& k : at (x, "clips")) { if (text (k, "kind") == "audio") c.blocks.push_back (Block::from (k, false)); else c.notes.push_back (NoteBlock::from (k)); }
      for (const auto& k : at (x, "frozen")) { c.blocks.push_back (Block::from (k, true)); c.frozen = true; }
      if (at (at (x, "sources"), c.type.c_str()).is_object()) c.source = at (at (x, "sources"), c.type.c_str());
      c.level = number (at (at (at (x, "sources"), "audio"), "params"), "level", 1);
    }
    p.channels.push_back (std::move (c)); saved.push_back (&x);
  };
  for (const auto& x : at (d, "channels")) add (x, Channel::Kind::track);
  for (const auto& x : at (d, "buses")) add (x, Channel::Kind::bus);

  /* Where everything plays. A way that would lead round in a circle is left out, and so is one to a bus that is not there. Buses come
     first, as in Project.read, so that the same one is left out. */
  const std::function<bool (int, int)> reaches = [&] (int from, int to) {
    const auto by = [&] (const std::string& id) { const int n = p.find (id); return n >= 0 && (n == to || reaches (n, to)); };
    const auto& c = p.channels[(size_t) from];
    return by (c.to) || std::any_of (c.sends.begin(), c.sends.end(), [&] (auto& s) { return by (s.to); });
  };
  const auto canSend = [&] (int from, const std::string& id) { const int b = p.find (id); return b >= 0 && p.channels[(size_t) b].kind == Channel::Kind::bus && b != from && ! reaches (b, from); };
  std::vector<int> order;
  for (const auto kind : { Channel::Kind::bus, Channel::Kind::track }) for (int i = 0; i < (int) p.channels.size(); i++) if (p.channels[(size_t) i].kind == kind) order.push_back (i);
  for (int i : order) if (const auto to = text (*saved[(size_t) i], "to"); ! to.empty() && canSend (i, to)) p.channels[(size_t) i].to = to;
  for (int i : order) {
    auto& c = p.channels[(size_t) i];
    std::vector<Send> sends;
    for (const auto& s : at (*saved[(size_t) i], "sends"))
      if (const auto to = text (s, "to"); ! to.empty() && canSend (i, to) && std::none_of (sends.begin(), sends.end(), [&] (auto& x) { return x.to == to; }))
        sends.push_back ({ to, std::clamp (number (s, "level", -12), -60.0, 6.0), flag (s, "pre") });
    c.sends = std::move (sends);
  }
  for (auto& c : p.channels) if (c.type == "drums") for (const auto& x : at (c.source, "pads")) {
    const auto bus = [&] (const std::string& id) { const int b = p.find (id); return b >= 0 && p.channels[(size_t) b].kind == Channel::Kind::bus; };
    const auto id = text (x, "id"), out = text (x, "out");
    const double volume = std::clamp (number (x, "volume"), -60., 6.);
    if (out == "none" || bus (out)) c.away.push_back (id); // "none" is what an export writes to leave a drum out
    if (bus (out)) c.ways.push_back ({ id, out, true, false, 0, volume });
    std::set<std::string> had;
    for (const auto& s : at (x, "sends")) if (const auto to = text (s, "to"); bus (to) && had.insert (to).second) c.ways.push_back ({ id, to, false, flag (s, "pre"), std::clamp (number (s, "level", -12), -60., 6.), volume });
  }
  for (size_t i = 0; i < p.channels.size(); i++) lanesFrom (p.channels[i], &p.channels[i], at (*saved[i], "lanes"));
  for (auto& c : p.channels) if (c.type == "drums" && ! c.frozen) {
    for (const auto& x : at (c.source, "pads")) if (x.is_object() && c.drums.size() < 16) {
      auto& one = c.drums.emplace_back();
      one.pad = text (x, "id"); one.id = c.id + "/" + one.pad; one.name = text (x, "name");
      effectsFrom (one, at (x, "effects"));
    }
    std::erase_if (c.motions, [&] (const Motion& m) { // those of a drum's own effects
      for (auto& one : c.drums) if (const auto begins = "snd.drums." + one.pad + "."; m.id.starts_with (begins + "fx.")) {
        auto id = m.id.substr (begins.size());
        for (const auto& e : one.effects) if (const auto mine = "fx." + e.id + "."; id.starts_with (mine)) id = mine + renamed (e.data, id.substr (mine.size()));
        one.motions.push_back ({ id, m.points });
        return true;
      }
      return false;
    });
  }

  const Json& master = at (d, "master");
  p.master.id = "master"; p.master.name = "Master";
  effectsFrom (p.master, at (master, "effects"));
  lanesFrom (p.master, nullptr, at (master, "lanes"));
  return p;
}

std::vector<std::string> Channel::files() const {
  std::vector<std::string> out;
  if (kind != Kind::track || frozen || notes.empty()) return out;
  if (type == "audio") out.push_back (text (source, "fileId"));
  if (type == "drums") for (const auto& x : at (source, "pads")) if (text (x, "kind") == "file") out.push_back (text (at (x, "file"), "fileId"));
  std::erase (out, std::string());
  return out;
}

double Project::end() const {
  double end = 0;
  for (const auto& c : at (json, "channels")) for (const auto& k : at (c, "clips")) end = std::max (end, number (k, "start") + number (k, "length")); // notes too, so that a song lasts as long as it will with them
  return end;
}
int Project::find (std::string_view id) const {
  if (! id.empty()) for (size_t i = 0; i < channels.size(); i++) if (channels[i].id == id) return (int) i;
  return -1;
}

Project::Place Project::place (std::string_view id) const {
  const auto slash = id.find ('/');
  Place out { find (id.substr (0, slash)) };
  if (slash == id.npos || out.channel < 0 || channels[(size_t) out.channel].frozen) return out;
  const auto& all = channels[(size_t) out.channel].drums;
  const auto it = std::ranges::find (all, id, &Chain::id);
  return it == all.end() ? Place() : Place { out.channel, (int) (it - all.begin()) };
}

bool knowsEffect (std::string_view type) {
  static const std::set<std::string, std::less<>> all { "eq", "graphic", "gate", "gain", "width", "compressor", "multiband", "maximizer", "reverb", "saturation", "distortion", "phaser", "flanger", "chorus", "envelope", "debleed", "delay", "ring", "rotary", "space", "phase" };
  return all.contains (type);
}
bool knowsSource (std::string_view type) {
  static const std::set<std::string, std::less<>> all { "audio", "midi", "waveform", "synth", "additive", "strings", "sampler", "drums" };
  return all.contains (type);
}
std::vector<std::string> Project::missing() const {
  using Names = std::vector<std::string>;
  std::vector<std::pair<std::string, Names>> silent; // the tracks of every kind that cannot be played
  Names past, bare; // `bare`: those whose recordings are not here
  const auto once = [] (Names& all, const std::string& x) { if (std::ranges::find (all, x) == all.end()) all.push_back (x); };
  const auto called = [] (const char* part, const std::string& type) { const auto& all = at (Schema::catalog(), part); return text (at (all, type.c_str()), "label", type.empty() ? "something unknown" : type); };
  const auto look = [&] (const Chain& c) { for (const auto& e : c.effects) if (e.on && ! knowsEffect (e.type)) once (past, called ("effects", e.type) + " on " + c.name); };
  for (const auto& c : channels) {
    look (c);
    for (const auto& d : c.drums) look (d);
    if (c.kind != Channel::Kind::track) continue;
    if (c.type == "sampler" && ! c.notes.empty() && ! c.frozen && ! inst::Recordings::current()->has (inst::Recordings::kit (text (at (c.source, "params"), "instrument", "")))) bare.push_back (c.name);
    if (! c.notes.empty() && ! c.frozen && ! knowsSource (c.type)) {
      const auto kind = called ("sources", c.type);
      auto it = std::ranges::find (silent, kind, [] (const auto& x) { return x.first; });
      if (it == silent.end()) it = silent.insert (it, { kind, {} });
      it->second.push_back (c.name);
    }
  }
  look (master);
  const auto list = [] (const Names& all) { std::string out; for (size_t i = 0; i < all.size(); i++) out += (i == 0 ? "" : i + 1 < all.size() ? ", " : all.size() > 2 ? ", and " : " and ") + all[i]; return out; };
  Names out;
  for (const auto& [kind, names] : silent) out.push_back ((names.size() == 1 ? "Silent, since it is played by the " : "Silent, since they are played by the ") + kind + ": " + list (names) + ".");
  if (! bare.empty()) out.push_back ("Silent, since the recordings of the Sampler are not on this computer: " + list (bare) + ".");
  if (! past.empty()) out.push_back ("Effects that are skipped: " + list (past) + ".");
  if (! at (at (json, "stunts"), "list").empty()) out.push_back ("The stunts are skipped.");
  return out;
}

const Knob Knob::volume { -60, 6, true }, Knob::pan { -1, 1 }, Knob::trim { -60, 0, true }, Knob::level { 0, 1.5 };
double Knob::position (double v) const { v = std::clamp (v, min, max); return std::clamp (fader ? 1 - std::sqrt ((max - v) / (max - min)) : (v - min) / (max - min), 0.0, 1.0); }
double Knob::value (double x) const { x = std::clamp (x, 0.0, 1.0); return fader ? max - (max - min) * ((1 - x) * (1 - x)) : min + x * (max - min); }

double valueAt (const Lane& lane, const Knob& knob, double t) {
  const auto& p = lane.points;
  const auto next = std::upper_bound (p.begin(), p.end(), t + 1e-9, [] (double x, const Lane::Point& q) { return x < q.time; });
  if (next == p.begin()) return p.front().value;
  const auto& a = next[-1];
  if (next == p.end() || a.value == next->value || t - a.time < 1e-9) return a.value;
  const double x = knob.position (a.value);
  return knob.value (x + (knob.position (next->value) - x) * (t - a.time) / (next->time - a.time));
}

} // namespace daw
