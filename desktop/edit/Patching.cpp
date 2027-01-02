#include "Patching.h"

#include <array>
#include <cmath>
#include <numbers>
#include <sstream>

namespace daw::edit::patch {

namespace {
  const std::string SLOTS[] { "c1", "c2", "c3", "c4", "c5", "c6", "c7", "c8" }, MODULES[] { "m1", "m2", "m3", "m4" };
  const std::vector<Socket> SOURCES { { "lfo1", "LFO 1" }, { "lfo2", "LFO 2" }, { "env2", "Envelope 2" }, { "env1", "Volume envelope" }, { "velocity", "Velocity" }, { "key", "Key" }, { "wheel", "Mod wheel" }, { "random", "Random" } };
  struct Synth { std::vector<Socket> more, targets; std::vector<Link> links; };
  const Synth NONE,
    SUBTRACTIVE { { { "oscB", "Oscillator B" } },
      { { "pitch", "Pitch", 24, "st" }, { "pitchB", "Pitch of B", 24, "st" }, { "width", "Pulse width", .45, "%" }, { "levelA", "Level of A", 1, "%" }, { "levelB", "Level of B", 1, "%" }, { "fm", "B bends A", 8, "" }, { "noise", "Noise", 1, "%" },
        { "cutoff", "Cutoff", 6, "oct" }, { "resonance", "Resonance", 24, "dB" }, { "volume", "Volume", 1, "%" }, { "pan", "Pan", 1, "%" }, { "lfo1", "Rate of LFO 1", 4, "oct" } },
      { { "lfo1", "pitch", "lfoPitch" }, { "lfo1", "cutoff", "lfoFilter" }, { "lfo1", "volume", "lfoAmp" }, { "env2", "cutoff", "fAmount" }, { "key", "cutoff", "keyTrack" }, { "oscB", "fm", "fm" } } },
    ADDITIVE { {},
      { { "pitch", "Pitch", 24, "st" }, { "morph", "Morph", 1, "%" }, { "bright", "Brightness", 1, "%" }, { "stretch", "Stretch", 1, "%" }, { "noise", "Breath", 1, "%" }, { "volume", "Volume", 1, "%" }, { "pan", "Pan", 1, "%" }, { "lfo1", "Rate of LFO 1", 4, "oct" } },
      { { "lfo1", "pitch", "lfoPitch" }, { "lfo1", "morph", "lfoMorph" }, { "lfo1", "volume", "lfoAmp" }, { "env2", "morph", "fMorph" }, { "env2", "bright", "fBright" }, { "velocity", "bright", "velBright" } } },
    STRINGS { {},
      { { "pitch", "Pitch", 24, "st" }, { "position", "Position", .4, "%" }, { "force", "Force", 1, "%" }, { "damp", "Damping", 1, "%" }, { "stiff", "Stiffness", 1, "%" }, { "pickup", "Pickup", .4, "%" }, { "own", "Instrument", 1, "%" },
        { "volume", "Volume", 1, "%" }, { "pan", "Pan", 1, "%" }, { "lfo1", "Rate of LFO 1", 4, "oct" } },
      { { "lfo1", "pitch", "lfoPitch" }, { "lfo1", "volume", "lfoAmp" }, { "velocity", "force", "velTone" } } },
    SAMPLER { {},
      { { "pitch", "Pitch", 24, "st" }, { "cutoff", "Brightness", 6, "oct" }, { "resonance", "Resonance", 24, "dB" }, { "volume", "Volume", 1, "%" }, { "pan", "Pan", 1, "%" }, { "lfo1", "Rate of LFO 1", 4, "oct" } },
      { { "lfo1", "pitch", "lfoPitch" }, { "lfo1", "cutoff", "lfoFilter" }, { "lfo1", "volume", "lfoAmp" }, { "env2", "cutoff", "fAmount" }, { "velocity", "cutoff", "fVel" } } };
  const Synth& of (const std::string& type) { return type == "synth" ? SUBTRACTIVE : type == "additive" ? ADDITIVE : type == "strings" ? STRINGS : type == "sampler" ? SAMPLER : NONE; }

  std::string word (const Json& p, const std::string& id) { if (! p.is_object()) return {}; const auto it = p.find (id); return it != p.end() && it->is_string() ? it->get<std::string>() : std::string(); }
  double number (const Json& p, const std::string& id) { if (! p.is_object()) return 0; const auto it = p.find (id); return it != p.end() && it->is_number() ? it->get<double>() : 0; }
  double strength (double a) { return a < 0 ? -a * a : a * a; } // fine near the middle
  std::string written (double v, double digits) {
    v = std::round (v * digits) / digits;
    if (v == 0) return "0";
    std::ostringstream out; out.imbue (std::locale::classic()); out << v;
    return out.str();
  }
  std::string freeSlot (const Json& p) { const auto now = cables (p); for (const auto& s : SLOTS) if (std::ranges::find (now, s, &Cable::slot) == now.end()) return s; return {}; }
  void clear (Json& p, const std::string& module) { for (const char* k : { "Kind", "Steps", "Note", "Shape", "Run", "Snap", "Value" }) p.erase (module + k); }
}

bool has (const std::string& type) { return ! of (type).targets.empty(); }
std::vector<Socket> sources (const std::string& type, const Json& p) {
  auto out = SOURCES;
  for (const auto& x : of (type).more) out.push_back (x);
  for (const auto& m : modules (p)) out.push_back ({ m.id, m.name });
  return out;
}
const std::vector<Socket>& targets (const std::string& type) { return of (type).targets; }
const std::vector<Link>& links (const std::string& type) { return of (type).links; }

std::vector<Cable> cables (const Json& p) {
  std::vector<Cable> out;
  for (const auto& s : SLOTS) if (const auto from = word (p, s + "From"), to = word (p, s + "To"); ! from.empty() && ! to.empty()) out.push_back ({ s, from, to, std::clamp (number (p, s + "Amt"), -1., 1.) });
  return out;
}
std::string plug (Json& p, const std::string& from, const std::string& to, std::optional<double> amount) {
  for (const auto& c : cables (p)) if (c.from == from && c.to == to) return c.slot;
  const auto slot = freeSlot (p);
  if (slot.empty()) return slot;
  p[slot + "From"] = from; p[slot + "To"] = to; p[slot + "Amt"] = amount.value_or (from[0] == 'm' ? 1 : .4);
  return slot;
}
void unplug (Json& p, const std::string& slot) { p[slot + "From"] = ""; p[slot + "To"] = ""; p[slot + "Amt"] = 0; }
std::string reading (const std::string& type, const Cable& c) {
  const auto& all = targets (type);
  const auto it = std::ranges::find (all, c.to, &Socket::id);
  Dial d; d.unit = it == all.end() ? "%" : it->unit; d.bipolar = true; d.min = -100; d.max = 100;
  return d.say (strength (c.amount) * (it == all.end() ? 1 : it->span));
}

std::vector<Module> modules (const Json& p) {
  std::vector<Module> out;
  int steps = 0, knobs = 0;
  for (const auto& m : MODULES) {
    const auto kind = word (p, m + "Kind");
    if (kind == "steps") out.push_back ({ m, "Steps " + std::to_string (++steps), true });
    else if (! kind.empty()) out.push_back ({ m, "Knob " + std::to_string (++knobs), false });
  }
  return out;
}
bool room (const Json& p) { return modules (p).size() < std::size (MODULES); }
std::string add (Json& p, Kind kind) {
  for (const auto& m : MODULES) if (word (p, m + "Kind").empty()) {
    clear (p, m);
    p[m + "Kind"] = kind == Kind::knob ? "knob" : "steps";
    if (kind == Kind::steps) p[m + "Steps"] = "0.9 -0.4 0.3 -0.8 0.6 -0.2 1 -0.6";
    if (kind == Kind::melody) { p[m + "Steps"] = "0 0 0.5 0 0.2917 0 0.5 0.4167"; p[m + "Snap"] = "notes"; p[m + "Note"] = 5; plug (p, m, "pitch", 1); }
    return m;
  }
  return {};
}
void remove (Json& p, const std::string& m) { for (const auto& c : cables (p)) if (c.from == m) unplug (p, c.slot); clear (p, m); }

std::vector<double> levels (const std::string& s) {
  std::vector<double> out;
  std::istringstream in (s);
  for (std::string x; (int) out.size() < LONGEST && in >> x; ) { const double v = juce::String (x).getDoubleValue(); out.push_back (std::isfinite (v) ? std::clamp (v, -1., 1.) : 0); }
  return out;
}
std::string text (const std::vector<double>& all) { std::string out; for (const double v : all) out += (out.empty() ? "" : " ") + written (v, 10000); return out; }
double length (int note) { constexpr double ALL[] { .125, 1. / 6, .25, 1. / 3, .375, .5, .75, 1, 2, 4 }; return ALL[std::clamp (note, 0, 9)]; }

const std::vector<std::string>& fills() { static const std::vector<std::string> all { "Flat", "Up", "Down", "Up and down", "Off-beats", "Every fourth", "Three and three and two", "Random" }; return all; }
std::vector<double> fill (const std::string& name, int n, juce::Random& luck) {
  std::vector<double> out;
  for (int i = 0; i < n; i++) {
    const double x = n < 2 ? .5 : (double) i / (n - 1);
    out.push_back (name == "Up" ? x * 2 - 1 : name == "Down" ? 1 - x * 2 : name == "Up and down" ? 1 - std::abs ((double) i / n * 2 - 1) * 2 : name == "Off-beats" ? (i % 4 == 2 ? 1 : -1) : name == "Every fourth" ? (i % 4 ? -1 : 1)
      : name == "Three and three and two" ? (i % 8 == 0 || i % 8 == 3 || i % 8 == 6 ? 1 : -1) : name == "Random" ? luck.nextDouble() * 2 - 1 : 0);
  }
  return out;
}

const std::vector<std::pair<std::string, std::vector<double>>>& tones() {
  static const auto all = [] {
    const auto tone_ = [] (auto f) { std::vector<double> out; for (int n = 1; n <= 32; n++) out.push_back (std::clamp ((double) f (n), 0., 1.)); return out; };
    const auto only = [&] (std::map<int, double> levels_) { return tone_ ([&] (int n) { const auto it = levels_.find (n); return it == levels_.end() ? 0 : it->second; }); };
    const auto peaks = [&] (std::vector<std::array<double, 3>> list) { return tone_ ([&] (int n) { double sum = 0; for (const auto& [at, wide, level] : list) sum += level * std::exp (-std::pow ((n - at) / wide, 2)); return sum; }); };
    return std::vector<std::pair<std::string, std::vector<double>>> {
      { "One sine", only ({ { 1, 1 } }) }, { "Saw", tone_ ([] (int n) { return 1. / n; }) }, { "Square", tone_ ([] (int n) { return (n % 2) / (double) n; }) }, { "Triangle", tone_ ([] (int n) { return (n % 2) / (double) (n * n); }) },
      { "Pulse", tone_ ([] (int n) { return std::abs (std::sin (n * std::numbers::pi * .12)) / n / .37; }) }, { "Organ", only ({ { 1, 1 }, { 2, .8 }, { 3, .7 }, { 4, .5 }, { 6, .35 }, { 8, .3 } }) },
      { "Octaves", only ({ { 1, 1 }, { 2, .7 }, { 4, .5 }, { 8, .35 }, { 16, .25 }, { 32, .15 } }) }, { "Bell", only ({ { 1, 1 }, { 3, .5 }, { 4, .25 }, { 7, .45 }, { 11, .3 }, { 17, .18 }, { 23, .1 } }) },
      { "All alike", tone_ ([] (int) { return 1; }) }, { "Nasal", peaks ({ { 1, 1, .4 }, { 7, 3, 1 }, { 15, 3, .4 } }) }, { "Hollow", only ({ { 1, 1 }, { 3, .7 }, { 5, .15 }, { 9, .3 }, { 11, .2 } }) },
      { "Glassy", only ({ { 1, 1 }, { 5, .3 }, { 8, .4 }, { 13, .25 }, { 21, .2 }, { 29, .12 } }) } };
  }();
  return all;
}
std::string tone (const std::vector<double>& all) {
  std::vector<std::string> out;
  for (const double v : all) out.push_back (written (std::clamp (v, 0., 1.), 1000));
  while (out.size() > 1 && out.back() == "0") out.pop_back();
  std::string s; for (const auto& x : out) s += (s.empty() ? "" : " ") + x;
  return s;
}

} // namespace daw::edit::patch
