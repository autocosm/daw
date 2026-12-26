/* Waveform: one oscillator, or noise, and one volume envelope. */
#include "Tone.h"

namespace daw::inst {
namespace {

class Waveform final : public Instrument {
public:
  explicit Waveform (Hand& h) : Instrument (h, Schema::source ("waveform")) {}

  void apply (std::string_view id) override {
    Instrument::apply (id);
    if (id == "shape") panic(); // noise and waves are made by other blocks
    patch.reset();
    for (auto& v : voices) static_cast<SynthVoice&> (*v).tweak (current());
  }
  VoicePtr start (int note, double velocity, double t, const How&) override {
    const double shift = noisy() ? p["octave"] * 12 + p["semi"] + p["fine"] / 100 : 0;
    return born<SynthVoice> (hand, output, current(), note + shift, velocity, t);
  }

private:
  bool noisy() const { return p.is ("shape", "white") || p.is ("shape", "pink"); }
  const PatchPtr& current() {
    if (patch) return patch;
    Settings s (Schema::source ("synth"));
    const auto text = [&] (std::string_view id, std::string v) { s.set (id, Value { 0, std::move (v) }); };
    const bool noise = noisy();
    text ("filterType", "off");
    text ("oscAShape", noise ? "sine" : p.text ("shape"));
    s.set ("oscALevel", noise ? 0 : 1); s.set ("oscAWidth", p["width"]);
    s.set ("oscAOct", p["octave"]); s.set ("oscASemi", p["semi"]); s.set ("oscAFine", p["fine"]);
    s.set ("noise", noise ? .7 : 0);
    for (const auto* id : { "attack", "decay", "sustain", "release" }) s.set (id, p[id]);
    return patch = std::make_shared<Patch> (Patch { std::move (s), p.text ("shape"), true });
  }
  PatchPtr patch;
};

}
std::unique_ptr<Instrument> makeWaveform (Hand& h) { return std::make_unique<Waveform> (h); }
} // namespace daw::inst
