#pragma once
/* What the pedal and the wheels of a keyboard did in a block of notes, which is kept in it as `ctl`: DAW.Ctl in src/automation.js. Each is a list
   of times in the block, counted like those of its notes, and values: the pedal is 0 or 1, the pitch wheel counts semitones and the mod wheel
   goes from 0 to 1. All are at 0 before their first point. */
#include "../engine/Notes.h"
#include "Song.h"

#include <array>

namespace daw::edit {

struct Steering {
  enum Kind { sustain, bend, mod };
  static constexpr const char* NAMES[] { "sustain", "bend", "mod" };
  std::array<Bend, 3> lists;

  static Steering of (const Clip&);
  void put (Clip&) const; // and takes `ctl` out if there is nothing
  bool none() const { return lists[0].empty() && lists[1].empty() && lists[2].empty(); }

  static double value (Kind, const Bend&, double t);
  /* When a note that is let go of at a time falls silent: when the pedal comes up, or at the latest at `most`. */
  double held (double t, double most) const;
  /* The part between two times, timed from the first. */
  Steering cut (double from, double to) const;
  /* A list with what was played in place of what it had from the first of those points to the last. */
  static Bend lay (Kind, const Bend& list, const Bend& played);
};

/* Leaves out the points of a curve that are hardly missed. */
Bend thin (const Bend&, double most);

} // namespace daw::edit
