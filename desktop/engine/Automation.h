#pragma once
/* Turns the lanes of a strip into gains for every sample (src/automation.js). The Chrome version hands over a new value every GRID
   seconds of a slope and at every point, and goes in a straight line, as a gain, in between. So does this, to sound the same. */
#include "Curve.h"
#include "Project.h"

#include <limits>

namespace daw {

inline constexpr double GRID = .02, JUMP = .004; // seconds: between two changes on a slope, and how long a jump takes
inline constexpr double FOREVER = std::numeric_limits<double>::infinity();

/* All that moves on a strip, as gains. */
struct Moves {
  Curve ll, rl, lr, rr, fader, level; // `level` is that of the audio track's sound source
  std::vector<Curve> sends;           // in the order of Channel::sends
  std::vector<Curve> ways;            // of the drums that go their own way, in the order of Channel::ways
  std::vector<double> volumes;        // of those drums, for one that is frozen
};
/* Changes from `until` on are left out. `wide`: a mono strip that was folded before its effects, which may have made it stereo. */
Moves movesOf (const Channel&, double rate, double from = 0, double until = FOREVER, bool wide = false);
/* The master's volume. `volume` is the fader, which counts when no lane moves it. */
Curve volumeOf (const Chain& master, double volume, double rate, double from = 0, double until = FOREVER);

} // namespace daw
