#include "Synth.h"

#include <algorithm>
#include <mutex>
#include <numbers>

namespace daw::inst {

namespace {
  /* Noise that fades by 60 dB and darkens as it goes. The same every time, so that parts recorded at different times join. */
  SamplePtr impulse (double rate, double length) {
    static std::mutex lock;
    static std::map<std::pair<double, int>, SamplePtr> made;
    const int n = (int) std::ceil (rate * length);
    const std::scoped_lock held (lock);
    if (const auto it = made.find ({ rate, n }); it != made.end()) return it->second;
    if (made.size() > 15) made.erase (made.begin());
    auto out = std::make_shared<Sample>();
    out->rate = rate;
    int64_t seed = 815;
    for (int c = 0; c < 2; c++) {
      auto& d = out->sides.emplace_back ((size_t) n);
      double y = 0;
      for (int i = 0; i < n; i++) {
        const double x = (double) i / n;
        seed = seed * 16807 % 2147483647;
        y += ((double) seed / 1073741823.5 - 1 - y) * (.75 - .6 * x);
        d[(size_t) i] = (float) (y * std::pow (10., -3 * x) * std::min (1., i / 200.));
      }
    }
    return made[{ rate, n }] = out;
  }
}

SynthEffects::SynthEffects (Hand& h) : input (h.ctx.make<Gain>()), output (h.ctx.make<Gain>()), hand (h), ctx (h.ctx), shaper (ctx.make<Shaper> (nullptr, 2)), bus (gain (1)) {
  input.connect (shaper).connect (bus).connect (output);
}

void SynthEffects::makeChorus (const fx::Clock& clock) {
  chorus = &gain (0);
  auto& idle = gain (0); // unheard, but it keeps the waves running between notes, when the silent delays rest
  struct Side { double pan, rate, time; Gain* depth; } sides[] = { { -.8, .53, .012, nullptr }, { .8, .71, .017, nullptr } };
  for (auto& s : sides) {
    auto& d = ctx.make<DelayLine> (.1);
    s.depth = &gain (.0025);
    d.time.set (s.time);
    s.depth->connect (d.time);
    bus.connect (d).connect (ctx.make<Panner> (s.pan)).connect (*chorus);
  }
  idle.connect (output);
  for (const auto& s : sides) { // each wave starts where it would be if it had always run, so that parts recorded at different times join
    const double t = ctx.now(), turn = std::numbers::pi * 2 * s.rate * (clock.pos + t);
    auto& l = ctx.make<Oscillator> (std::make_shared<const Periodic> (ctx.rate, std::vector { 0.f, (float) std::sin (turn) }, std::vector { 0.f, (float) std::cos (turn) }, false), s.rate);
    l.connect (*s.depth); l.connect (idle); l.start (t);
  }
  chorus->connect (output);
}
void SynthEffects::makeEcho() {
  echo = &ctx.make<DelayLine> (2.); echoMix = &gain (0); echoBack = &gain (0);
  bus.connect (*echo);
  echo->connect (ctx.make<Biquad> (Biquad::Type::lowpass, 4200)).connect (*echoBack).connect (*echo);
  echo->connect (*echoMix).connect (output);
  if (room) echoMix->connect (room->input);
}
void SynthEffects::makeRoom() {
  room = std::make_unique<fx::Rooms> (hand, true); roomMix = &gain (0);
  bus.connect (room->input);
  if (echoMix) echoMix->connect (room->input);
  room->output.connect (*roomMix).connect (output);
}

void SynthEffects::apply (const Settings& p, std::string_view id, const fx::Clock& clock) {
  const auto to = [&] (Param& x, double v) { hand.aim (x, v, .02); };
  if (id.empty() || id == "drive") {
    Wave curve;
    if (const double drive = p["drive"]; drive > 0) {
      const double k = 1 + drive * 14, less = std::pow (k, .55);
      curve = wave (fx::curve (1025, [&] (double x) { return std::tanh (k * x) / less; }));
    }
    hand.at ([this, curve] { shaper.setCurve (curve); });
  }
  if (p["chorus"] > 0 && ! chorus) makeChorus (clock);
  if (p["delay"] > 0 && ! echo) makeEcho();
  const bool fresh = p["reverb"] > 0 && ! room;
  if (fresh) makeRoom();
  if (chorus) to (chorus->gain, p["chorus"] * .8);
  if (echo) { to (echoMix->gain, p["delay"]); to (echoBack->gain, p["feedback"]); to (echo->time, p["delayTime"]); }
  if (room) to (roomMix->gain, p["reverb"] * 1.2);
  if (room && (id.empty() || fresh || id == "reverbSize"))
    if (const double now = std::floor (p["reverbSize"] * 10 + .5); now != size) { size = now; room->change (impulse (ctx.rate, p["reverbSize"])); }
}

Synth::Synth (Hand& h, const Schema& s) : Instrument (h, s), effects (h), sequencers (h) { effects.output.connect (output); }

const PatchPtr& Synth::current() { if (! patch) patch = std::make_shared<Patch> (Patch { p, "white", false, &sequencers }); return patch; }

void Synth::follow (const fx::Clock& c) { Instrument::follow (c); sequencers.beat = c.beat; }

void Synth::apply (std::string_view id) {
  Instrument::apply (id);
  if (id == "mono") panic();
  effects.apply (p, id, clock);
  patch.reset();
  for (auto& v : voices) static_cast<Tone&> (*v).tweak (current());
}

VoicePtr Synth::start (int note, double velocity, double t, const How&) {
  auto v = voice (current(), note, velocity, t, last);
  last = hzOf (note);
  return v;
}

void Synth::slide (const VoicePtr& v, int note, double t) {
  keys.assign (1, v);
  v->slot = std::to_string (note);
  static_cast<Tone&> (*v).glideTo (note, t);
  last = hzOf (note);
}
void Synth::on (int note, double velocity, double t, const How& how) {
  if (! single()) { Instrument::on (note, velocity, t, how); return; }
  auto held = stack;
  std::erase (held, note);
  held.push_back (note);
  if (! keys.empty()) { // the note that sounds slides, and no other one starts
    const auto v = keys.front();
    slide (v, note, t);
    lean (*v, t, how.wheels);
  } else Instrument::on (note, velocity, t, how);
  stack = std::move (held);
  curves[note] = { how.wheels, t };
}
void Synth::off (int note, double t, const How& how) {
  if (! single()) { Instrument::off (note, t, how); return; }
  std::erase (stack, note);
  const auto v = held (std::to_string (note));
  if (! v) return;
  if (stack.empty()) { Instrument::off (note, t, how); return; }
  const int back = stack.back();
  slide (v, back, t);
  Wheels rest;
  if (const auto it = curves.find (back); it != curves.end()) rest = { later (it->second.wheels.bend, t - it->second.t), later (it->second.wheels.mod, t - it->second.t) };
  lean (*v, t, rest);
}

namespace {
  class Subtractive final : public Synth {
  public:
    explicit Subtractive (Hand& h) : Synth (h, Schema::source ("synth")) {}
  protected:
    std::shared_ptr<Tone> voice (const PatchPtr& with, double note, double velocity, double t, std::optional<double> from) override { return born<SynthVoice> (hand, effects.input, with, note, velocity, t, from); }
  };
}
std::unique_ptr<Instrument> makeSubtractive (Hand& h) { return std::make_unique<Subtractive> (h); }

} // namespace daw::inst
