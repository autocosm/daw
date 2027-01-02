#pragma once
/* The changes that can be made to a song. Each takes the song as it is and leaves it changed; the undo step comes from who calls them (History.h). */
#include "Song.h"

namespace daw::edit {

// ---------- tracks
/* What can play a track, in the order in which it is offered, and what each is called. */
inline constexpr const char* KINDS[] { "audio", "midi", "drums", "waveform", "synth", "additive", "strings", "sampler" };
std::string kindName (std::string_view type);

/* Adds a track with the next color and a flat EQ, and gives back its id. Without a name it is "Channel n". `at` is its place, or -1 for the last one. */
std::string addTrack (Song&, const std::string& type, const std::string& name = {}, int at = -1);
/* Adds a copy of a track, which may come from another project, with an id, a name and a color of its own. */
std::string addCopy (Song&, const Track&, int at = -1);
void removeTracks (Song&, const std::vector<std::string>& ids);
/* Moves tracks, which stay in their order, so that the first of them comes before the track that is now at `to`. */
void moveTracks (Song&, const std::vector<std::string>& ids, int to);
/* A free name for a copy: "Bass" makes "Bass 2", and "Bass 2" makes "Bass 3". */
std::string nameAfter (const Song&, const std::string& name);
/* Chooses what plays a track. The settings of what played it before are kept. */
void setKind (Track&, const std::string& type);
/* The settings of a source, or of an effect, as it is when it is new. */
Json freshSource (const std::string& type);
Fx freshEffect (const std::string& type);
/* Whether an effect is on and set to change the sound. */
bool works (const Fx&);

// ---------- strips
enum class Mode { mono, stereo, split }; // `split` is stereo with a fader and a pan for each side
Mode modeOf (const Strip&);
/* Switches, and keeps the sound where it is: the middle of the two sides is the pan of a mono track. */
void setMode (Track&, Mode);
/* The level of one side of a split strip, in decibels. The louder side is always at `volume`, so turning that moves both. */
double sideLevel (const Strip&, bool right);
void setSideLevel (Strip&, bool right, double dB);

// ---------- time
/* What is on the timeline keeps its bar and beat, and sound keeps its speed. */
void setBpm (Song&, double bpm);
/* Sets the time signature that begins at a bar, and gives back its id. */
std::string setSign (Song&, int bar, int beats, int unit);
/* Moves a change to a bar, past those that have one already in the direction `by`. */
void moveSign (Song&, const std::string& id, int bar, int by = 1);
void removeSign (Song&, const std::string& id);

} // namespace daw::edit
