#pragma once
/* A project at one place in the song, where it stands still: the same strips, effects and instruments, with nothing on the timeline, and with
   everything that lanes move where it is there. It is what notes that are played by hand go through while the song does not play. */
#include "Project.h"

namespace daw {

Project still (const Project&, double time);
/* Whether it is another one at another place. */
bool moves (const Project&);

} // namespace daw
