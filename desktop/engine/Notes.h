#pragma once
/* Blocks of notes, with what the sustain pedal and the wheels did in them: DAW.Ctl in src/automation.js, and the notes of src/transport.js.
   Times are in seconds. In a block they are counted from the beginning of its notes, and `offset` is where it starts to play them. */
#include <nlohmann/json.hpp>

#include <optional>
#include <string>
#include <vector>

namespace daw {

/* A way from value to value, in straight lines unless something else is said. Two points at one time are a jump. */
using Bend = std::vector<std::pair<double, double>>;
/* Its value at a time, and the rest of it from some seconds in. */
double along (const Bend&, double t);
Bend later (const Bend&, double by);

/* What the wheels do during a note, counted from where it begins to play. */
struct Wheels { Bend bend, mod; bool none() const { return bend.empty() && mod.empty(); } };

struct Note {
  double t = 0, d = 0;
  int note = 60;
  double vel = 100;
  std::string part;  // of a MIDI track with several instruments
  Bend bend, vol;    // steps in semitones, and in gain, from a file that had them
};

struct NoteBlock {
  double start = 0, offset = 0, length = 0;
  bool mute = false;
  std::vector<Note> notes;
  Bend sustain, bend, mod; // the pedal and the wheels
  static NoteBlock from (const nlohmann::ordered_json&);

  /* When a note that is let go of at a time falls silent: when the pedal comes up, or at the latest at `most`. */
  double held (double t, double most) const;
  /* What the wheels do from a time on, for as long as a note of this length sounds. */
  Wheels wheels (double from, double length) const;
};

/* A note at its place in the song. */
struct Hit { double start, end; const Note* note; const NoteBlock* block; };
/* All that a track plays, the first ones first. */
std::vector<Hit> hits (const std::vector<NoteBlock>&);

} // namespace daw
