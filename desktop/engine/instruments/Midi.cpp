/* MIDI: src/midi.js. Plays the instruments of a DLS bank once there is one, such as the computer's own. Until then, or for a sound that the bank
   lacks, it plays stand-ins (src/gm.js). A track can hold up to 16 instruments, called parts, and each note says which one it is for. */
#include "Dls.h"

#include <algorithm>

namespace daw::inst {
namespace {

constexpr int DRUMS = 128;
constexpr size_t MOST = 16;

/* A drum on the General MIDI drum map, made of noise and falling tones. */
class DrumHit final : public Voice {
public:
  DrumHit (Hand& h, Node& dest, int key, double velocity, double t_, double cents) : Voice (h), t (t_), k (std::exp2 (cents / 1200)), out (ctx.make<Gain> (.55 * std::pow (velocity / 127, 1.5))) {
    using T = Biquad::Type;
    using S = Periodic::Shape;
    note = key;
    out.connect (dest);
    static const std::map<int, double> toms { { 41, 70 }, { 43, 85 }, { 45, 105 }, { 47, 130 }, { 48, 155 }, { 50, 185 } };
    switch (key) {
      case 35: case 36: tone (150, 46, .09, .42, 1.2); hiss (T::lowpass, 3000, 0, .015, .5); break;
      case 38: case 40: tone (220, 165, .05, .16, .6, S::triangle); hiss (T::highpass, 1400, 0, .21, .8); break;
      case 37: tone (1700, 1500, .02, .05, .6, S::triangle); break;
      case 39: hiss (T::bandpass, 1500, 1.5, .18, 1.6); break;
      case 42: case 44: hiss (T::highpass, 8000, 0, .06, .7); break;
      case 46: hiss (T::highpass, 7500, 0, .4, .6); break;
      case 49: case 52: case 55: case 57: hiss (T::highpass, 5000, 0, 1.5, .7); break;
      case 51: case 53: case 59: hiss (T::highpass, 8500, 0, .8, .3); tone (5200, 5200, .1, .5, .06, S::square); break;
      case 41: case 43: case 45: case 47: case 48: case 50: tone (toms.at (key) * 1.6, toms.at (key), .1, .45, 1); hiss (T::lowpass, 2000, 0, .03, .3); break;
      case 54: case 69: case 70: case 82: hiss (T::highpass, 6500, 0, .1, .6); break;
      case 56: tone (800, 800, .1, .25, .25, S::square); tone (540, 540, .1, .25, .25, S::square); break;
      default: { const double f = 180 * std::exp2 (key % 24 / 12.); tone (f * 1.2, f, .03, .2, .7); }
    }
    ends = last + .02;
  }
  void release (double) override {} // drums ring out whether or not the key is held
  void kill (double at) override { out.gain.toward (0, at, .005); for (auto* s : stops) s->stop (at + .05); ends = std::min (ends, at + .1); }
private:
  Gain& env (double peak, double lasts) {
    auto& g = ctx.make<Gain>();
    g.gain.setAt (peak, t);
    g.gain.expTo (.0005, t + lasts);
    g.connect (out);
    last = std::max (last, t + lasts);
    return g;
  }
  void tone (double from, double to, double drop, double lasts, double peak, Periodic::Shape shape = Periodic::Shape::sine) {
    auto& o = ctx.make<Oscillator> (shape);
    o.frequency.setAt (from * k, t);
    o.frequency.expTo (to * k, t + drop);
    o.connect (env (peak, lasts));
    o.start (t); o.stop (t + lasts);
    stops.push_back (&o);
  }
  void hiss (Biquad::Type type, double freq, double q, double lasts, double peak) {
    auto& s = ctx.make<Tape> (noiseOf (ctx.rate));
    s.setLoop (true);
    s.connect (ctx.make<Biquad> (type, std::min (freq * k, ctx.rate * .45), q)).connect (env (peak, lasts));
    s.start (t, chance (hand, t, note)); s.stop (t + lasts);
    stops.push_back (&s);
  }
  const double t, k;
  double last = 0;
  Gain& out;
  std::vector<Source*> stops;
};

/* A note of one of the parts, whichever way it is made. */
class PartVoice final : public Voice {
public:
  PartVoice (Hand& h, std::string part_, bool drum_, bool hat_) : Voice (h), part (std::move (part_)), drum (drum_), hat (hat_) {}
  void release (double t) override { if (drum && ! inner) return; if (inner) inner->release (t); else for (auto& r : regions) r->release (t); }
  void kill (double t) override { if (inner) inner->kill (t); for (auto& r : regions) r->kill (t); }
  void bend (double most, double t) override { if (inner) inner->bend (most, t); for (auto& r : regions) r->bend (most); }
  double over() const override { double end = inner ? inner->over() : 0; for (const auto& r : regions) end = std::max (end, r->over()); return end; }
  void retire() override { if (inner) inner->retire(); Voice::retire(); }
  const std::string part;
  const bool drum, hat;
  VoicePtr inner;
  std::vector<std::unique_ptr<DlsVoice>> regions;
};

/* Plays steps onto a setting, beginning `into` seconds after the note did. */
void ride (Param& x, const Bend& steps, double into, double t, double scale = 1) {
  auto first = steps.front();
  for (const auto& s : steps) if (s.first <= into) first = s;
  x.setAt (first.second * scale, t);
  for (const auto& [at, v] : steps) if (at > into) x.toward (v * scale, t + at - into, .004);
}

class Midi final : public Instrument {
public:
  explicit Midi (Hand& h) : Instrument (h, Schema::source ("midi")), bank (DlsBank::current()) { most = 64; }

  void load (const Json& d) override {
    const Gather gather (ctx, blocks);
    const auto add = [&] (const Json& x) {
      auto& part = *parts.emplace_back (std::make_unique<Part> (Part { "", Settings (*p.schema), ctx.make<Biquad> (Biquad::Type::lowpass, 350, 0), ctx.make<Gain>() }));
      if (x.is_object()) {
        if (const auto id = x.find ("id"); id != x.end() && id->is_string()) part.id = id->get<std::string>();
        if (const auto params = x.find ("params"); params != x.end()) part.p.take (*params);
      }
      part.tone.connect (part.level).connect (output);
    };
    const auto list = d.is_object() ? d.find ("parts") : d.end();
    if (list != d.end() && list->is_array() && ! list->empty()) { for (const auto& x : *list) if (parts.size() < MOST) add (x); }
    else add (d); // before version 5 a track had one instrument
    apply ({});
  }
  void move (std::string_view key, const Value& v) override {
    const auto dot = key.find ('.');
    for (auto& x : parts) if (x->id == key.substr (0, dot)) x->p.set (key.substr (dot + 1), v);
  }
  void apply (std::string_view) override { for (auto& x : parts) { hand.aim (x->tone.frequency, x->p["tone"], .02); hand.aim (x->level.gain, x->p["level"], .01); } }

  std::string slot (int note, const How& how) const override { return part (how).id + std::to_string (note); }
  bool struck (const How& how) const override { return program (part (how)) == DRUMS; }

  VoicePtr start (int note, double velocity, double t, const How& how) override {
    auto& x = part (how);
    const auto& s = x.p;
    const int number = program (x);
    const bool drum = number == DRUMS;
    const auto* sound = bank ? bank->find (number % 128, drum) : nullptr;
    const int key = std::clamp (drum ? note : note + (int) s["octave"] * 12, 0, 127);
    if (drum && (key == 42 || key == 44 || key == 46)) // a closed hat cuts off an open one
      for (auto& v : voices) if (auto& other = static_cast<PartVoice&> (*v); other.hat && other.part == x.id) other.kill (t);
    std::vector<std::pair<const DlsBank::Region*, SamplePtr>> regions;
    if (sound) {
      for (const auto& r : sound->regions) if (key >= r.klo && key <= r.khi && velocity >= r.vlo && velocity <= r.vhi && regions.size() < 6) if (auto wave = bank->sample (*r.wave)) regions.emplace_back (&r, std::move (wave));
      if (regions.empty()) return nullptr; // the instrument has no sound on this key
    }

    auto v = std::make_shared<PartVoice> (hand, x.id, drum, drum && key == 46);
    const Gather gather (ctx, v->blocks);
    Node* dest = &x.tone;
    if (how.vol && ! how.vol->empty()) { // the file moved this channel's volume while the note was held
      auto& g = ctx.make<Gain>();
      ride (g.gain, *how.vol, how.into, t);
      g.connect (*dest);
      dest = &g;
    }
    if (sound) for (const auto& [r, wave] : regions) {
      v->regions.push_back (std::make_unique<DlsVoice> (hand, *dest, wave, *r, key, velocity, t, DlsVoice::Changes { s["tune"], s["vibrato"], s["attack"], s["release"] }));
      v->pitches.push_back (&v->regions.back()->src.detune);
    }
    else if (drum) v->inner = born<DrumHit> (hand, *dest, key, velocity, t, s["tune"]);
    else {
      v->inner = born<SynthVoice> (hand, *dest, standIn (x), key, velocity, t);
      v->pitches = v->inner->pitches;
    }
    if (how.bend && ! how.bend->empty() && ! v->pitches.empty()) {
      auto& wheel = ctx.make<Constant> (0);
      ride (wheel.offset, *how.bend, how.into, t, 100);
      for (auto* d : v->pitches) wheel.connect (*d);
      wheel.start (t);
      double low = 0;
      for (const auto& [_, b] : *how.bend) low = std::max (low, -b);
      for (auto& r : v->regions) r->bend (low);
    }
    return v;
  }

private:
  struct Part { std::string id; Settings p; Biquad& tone; Gain& level; };
  static int program (const Part& x) { return std::clamp ((int) x.p["program"], 0, DRUMS); }
  Part& part (const How& how) const { for (const auto& x : parts) if (x->id == how.part) return *x; return *parts.front(); }
  static PatchPtr standIn (const Part& x) {
    static const auto& all = Schema::catalog().at ("sources").at ("midi").at ("standIns");
    Settings s (Schema::source ("synth"));
    s.take (all[(size_t) program (x)]);
    for (const auto* id : { "oscAFine", "oscBFine" }) s.set (id, s[id] + x.p["tune"]);
    s.set ("lfoPitch", s["lfoPitch"] + x.p["vibrato"]);
    s.set ("attack", s["attack"] + x.p["attack"]);
    s.set ("release", s["release"] * x.p["release"]);
    return std::make_shared<Patch> (Patch { std::move (s) });
  }
  const std::shared_ptr<const DlsBank> bank;
  Group blocks;
  std::vector<std::unique_ptr<Part>> parts;
};

}
std::unique_ptr<Instrument> makeMidi (Hand& h) { return std::make_unique<Midi> (h); }
} // namespace daw::inst
