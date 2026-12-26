#pragma once
/* Files that become tracks and blocks: `findSides` and `pour` in src/project.js, and `importFiles` in src/app.js of the Chrome version. */
#include "MidiFile.h"
#include "Pool.h"

namespace daw::edit {

/* Finds files that are the left and right of one recording by their names, such as "Piano L.wav" and "Piano R.wav". `left` and `right` are places
   in `names`, and `name` is what is left of theirs. */
struct Sides { size_t left, right; std::string name; };
std::vector<Sides> findSides (const std::vector<std::string>& names);

/* A name without the end of a file's. */
std::string stemOf (const std::string& name);

/* Something that was read. */
struct Arrival {
  std::string name;
  std::string sound;            // the id of a sound in the pool, and
  double seconds = 0;           // how long that is
  std::optional<MidiSong> midi; // or this
};
/* Reads files, which takes time. `sounds` is what the pool has to be told, and `problems` are sentences about those that could not be read. `cache`
   is the pool's folder for sounds that have to be unpacked. */
struct Read { std::vector<Arrival> list; std::vector<Entry> sounds; std::vector<std::string> problems; };
Read readFiles (const std::vector<juce::File>&, const juce::File& cache);

struct Landing {
  double time = 0;
  std::string row, shown;  // the track that they were dropped on, and the one that is chosen
  bool one = true;         // every part of a MIDI file on one track,
  bool chain = false;      // and several files one after another
};
/* Puts them on the timeline: on the row aimed at, then on an empty track of the same kind, then on a new one. The first MIDI file sets the tempo and
   the time signatures of a song that has no blocks yet. Gives back the tracks, and how many were added because one takes 16 instruments. */
struct Landed { std::vector<std::string> tracks; int spilled = 0; };
Landed land (Song&, const std::vector<Arrival>&, const Landing&);

/* An instrument with its notes. `block` says which block each belongs to. */
struct Voice { Json part; struct Of { Note note; size_t block; }; std::vector<Of> notes; };
/* Puts instruments and their notes on a MIDI track, in new blocks that have everything but their notes. `fresh` replaces the instruments that are
   there. Those that sound the same share one only when 16 would not be enough. Gives back those that there was still no room for. */
std::vector<Voice> pour (Track&, std::vector<Voice>, const std::vector<Clip>& blocks, bool fresh);

} // namespace daw::edit
