#pragma once
/* What the Subtractive and the Additive synth share: chords or one key at a time, and effects of their own. src/synth.js. */
#include "Tone.h"
#include "../effects/Parts.h"

namespace daw::inst {

/* Drive → chorus, echo and reverb beside it. Those three are made when they are first turned up, since they work even in silence. */
class SynthEffects {
public:
  explicit SynthEffects (Hand&);
  void apply (const Settings&, std::string_view id, const fx::Clock&);
  Gain &input, &output;
private:
  void makeChorus (const fx::Clock&);
  void makeEcho();
  void makeRoom();
  Gain& gain (double v) { return ctx.make<Gain> (v); }
  Hand& hand;
  Context& ctx;
  Shaper& shaper;
  Gain& bus;
  Gain *chorus = nullptr, *echoMix = nullptr, *echoBack = nullptr, *roomMix = nullptr;
  DelayLine* echo = nullptr;
  std::unique_ptr<fx::Rooms> room;
  double size = -1;
};

class Synth : public Instrument {
public:
  Synth (Hand&, const Schema&);
  void apply (std::string_view id) override;
  void follow (const fx::Clock&) override;
  void on (int note, double velocity, double t, const How&) override;
  void off (int note, double t, const How&) override;
  VoicePtr start (int note, double velocity, double t, const How&) override;
protected:
  virtual std::shared_ptr<Tone> voice (const PatchPtr&, double note, double velocity, double t, std::optional<double> from) = 0;
  void panic() override { stack.clear(); Instrument::panic(); }
  SynthEffects effects;
private:
  const PatchPtr& current();
  bool single() const { return p.is ("mono", "true"); }
  void slide (const VoicePtr&, int note, double t);
  Sequencers sequencers;
  PatchPtr patch;
  std::optional<double> last;      // the pitch of the last note, from which the next one glides
  std::vector<int> stack;          // the keys that are held in one-at-a-time mode, the newest last,
  struct Held { Wheels wheels; double t; };
  std::map<int, Held> curves;      // and what the wheels do in their notes
};

} // namespace daw::inst
