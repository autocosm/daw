#pragma once
/* What a block can have besides its place in the song, and what keeps it possible. Ported from src/blocks.js. */
#include "Song.h"

namespace daw::edit::blocks {

inline constexpr double LEAST = .002, SAME = 1e-4; // seconds: no fade is shorter; two times this close are one

/* The fades never meet, and one that does nothing is taken out, with its bend. */
void setFade (Clip&, bool in, double seconds);
void setGain (Clip&, double dB);
/* Shortens fades that no longer fit into a block. */
void fit (Clip&);

/* The blocks of a track that fade into each other: the earlier and the later, with the bends that they have. A crossfade is two blocks that
   overlap, where the fades of both are as long as the overlap. */
struct Crossing { std::string earlier, later; double bendOut = 0, bendIn = 0; };
std::vector<Crossing> crossed (const Track&);
/* Call after blocks were moved or trimmed, with those that were crossed before: their fades stay as long as they overlap. */
void recross (Song&, const std::vector<Crossing>&);

} // namespace daw::edit::blocks
