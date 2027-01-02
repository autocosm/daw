#pragma once
#include "Effect.h"

namespace daw::fx {

/* One for each type of effect, in the file with its name. */
std::unique_ptr<Effect> makeEq (Hand&, const daw::Effect&);
std::unique_ptr<Effect> makeCompressor (Hand&, const daw::Effect&);
std::unique_ptr<Effect> makeGate (Hand&, const daw::Effect&);
std::unique_ptr<Effect> makeDebleed (Hand&, const daw::Effect&);
std::unique_ptr<Effect> makeEnvelope (Hand&, const daw::Effect&);
std::unique_ptr<Effect> makeGain (Hand&, const daw::Effect&);
std::unique_ptr<Effect> makeGraphic (Hand&, const daw::Effect&);
std::unique_ptr<Effect> makeReverb (Hand&, const daw::Effect&);
std::unique_ptr<Effect> makeSaturation (Hand&, const daw::Effect&);
std::unique_ptr<Effect> makeDistortion (Hand&, const daw::Effect&);
std::unique_ptr<Effect> makePhaser (Hand&, const daw::Effect&);
std::unique_ptr<Effect> makeFlanger (Hand&, const daw::Effect&);
std::unique_ptr<Effect> makeChorus (Hand&, const daw::Effect&);
std::unique_ptr<Effect> makeDelay (Hand&, const daw::Effect&);
std::unique_ptr<Effect> makeRing (Hand&, const daw::Effect&);
std::unique_ptr<Effect> makeRotary (Hand&, const daw::Effect&);
std::unique_ptr<Effect> makeSpace (Hand&, const daw::Effect&);
std::unique_ptr<Effect> makePhase (Hand&, const daw::Effect&);
std::unique_ptr<Effect> makeWidth (Hand&, const daw::Effect&);
std::unique_ptr<Effect> makeMultiband (Hand&, const daw::Effect&);
std::unique_ptr<Effect> makeMaximizer (Hand&, const daw::Effect&);

} // namespace daw::fx
