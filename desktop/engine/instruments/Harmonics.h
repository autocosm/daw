#pragma once
/* The harmonics of the Additive synth, for whoever draws them as well. */
#include "../Catalog.h"

#include <array>

namespace daw::inst {

constexpr int HARMONICS = 32;
using Levels = std::array<double, HARMONICS>; // from harmonic 1 on

/* A tone as a project keeps it: levels from 0 to 1 with spaces between. */
Levels levelsOf (const std::string& tone);
/* What a note plays, all of it at rest: morphed, tilted and cut off. */
Levels harmonics (const Settings&, double velocity = 127);

} // namespace daw::inst
