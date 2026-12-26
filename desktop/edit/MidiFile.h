#pragma once
/* Reads standard MIDI files. Ported from src/midifile.js. */
#include "Steering.h"

namespace daw::edit {

/* One channel of one track. It has a voice for each instrument that it switches to. */
struct MidiPart {
  struct Voice { int program; double level; }; // `program` is 128 for drums. `level` is 1 for a file that never sets the volume
  struct Played { Note note; size_t voice; };  // in seconds from the start of the file
  std::string name;
  double pan = 0;
  std::vector<Voice> voices;
  std::vector<Played> notes;
  Steering steering; // the sustain pedal and the mod wheel. The pitch wheel and the volume are in the notes
  /* Until when a note is held, by its key or by the pedal. */
  double heldTo (const Note& n) const { return steering.held (n.t + n.d, n.t + n.d + 8); }
};
struct MidiSong {
  double bpm = 120; // the tempo that it begins with
  std::vector<Sign> meter;
  std::vector<MidiPart> parts;
};

/* Throws std::runtime_error with a sentence to show. A file that is cut short gives what can be read of it. */
MidiSong readMidi (const void* bytes, size_t size);

} // namespace daw::edit
