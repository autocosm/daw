#pragma once
/* The rows of automation as somebody sees them, from `Line` and `GainLine` in src/automation-view.js. Most lanes have points for the whole song. What the
   pedal and the wheels did belongs to the blocks of notes, and the gain to the blocks of sound, so that those rows have a stretch for each block. */
#include "Blocks.h"
#include "Moving.h"
#include "Steering.h"

namespace daw::edit::moving {

inline const std::string GAIN = "block.gain", HAND = "ctl.";
inline constexpr double GAP = .005; // seconds between two points of a gain line, as points on one spot would be a jump
/* Which of the pedal and the wheels a row is for, if it is. */
std::optional<Steering::Kind> handOf (const std::string& id);
inline bool isGain (const std::string& id) { return id == GAIN; }
/* Whether a track has used it in any block. */
bool used (const Track&, Steering::Kind);
/* The rows that a strip has: the gain if it has blocks of sound, what was used of the pedal and the wheels, and its lanes. One for an instrument that the
   track does not play from now is kept, but not shown. */
std::vector<std::string> rowsOf (const Song&, const std::string& owner);

/* As `specOf`, for these rows as well. `wheel` is how far the pitch wheel goes, in semitones. */
std::optional<Spec> rowSpec (const Song&, const std::string& owner, const std::string& id, double wheel = 2);

struct Stretch {
  std::string clip;            // or empty, for the whole song
  double from = 0, to = 1e12;
  double first = 0;            // what the pedal or a wheel is where a block begins
  Points points;               // in the time of the song
  bool has (double t) const { return t >= from && t < to; }
};
std::vector<Stretch> stretchesOf (const Song&, const std::string& owner, const std::string& id);
/* What it is at a time in a stretch. Nothing for a lane without points. */
std::optional<Json> at (const Song&, const std::string& owner, const std::string& id, const Spec&, const Stretch&, double time);
/* Gives a stretch other points. */
void put (Song&, const std::string& owner, const std::string& id, const std::string& clip, const Points&);
/* Takes all of a row away. The gain stays. */
void clear (Song&, const std::string& owner, const std::string& id);

} // namespace daw::edit::moving
