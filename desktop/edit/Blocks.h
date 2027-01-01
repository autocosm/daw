#pragma once
/* What a block can have besides its place in the song, and what keeps it possible. Ported from src/blocks.js. */
#include "Pool.h"

#include <functional>

namespace daw::edit::blocks {

inline constexpr double LEAST = .002, SAME = 1e-4; // seconds: no fade is shorter; two times this close are one
inline constexpr double EVEN = .5;                 // the bend at which the power of two sounds that fade into each other stays level
inline constexpr double QUIETEST = -36, LOUDEST = 24; // decibels

using Ids = std::vector<std::string>;
/* How long a sound is, in seconds, or 0 if nobody knows. */
using Length = std::function<double (const std::string& fileId)>;

/* The fades never meet, and one that does nothing is taken out, with its bend. */
void setFade (Clip&, bool in, double seconds);
void setBend (Clip&, bool in, double bend); // on a fade only
void setGain (Clip&, double dB);
/* Shortens fades that no longer fit into a block. */
void fit (Clip&);

// ---------- the gain line
/* Decibels, `t` seconds after the start of a block. */
double dbAt (const Clip&, double t);
/* The block as the engine has it, for how loud it is with its line and its fades. */
Block shapeOf (const Clip&);
/* What can be taken hold of on the line: `t` in the file and decibels. There is always one at each edge, a point or not. */
struct Corner { double t, dB; enum class Edge { none, left, right } edge = Edge::none; };
std::vector<Corner> corners (const Clip&);
/* The points of the line, those outside of the block too, with their whole gain. */
Slope points (const Clip&);
/* Gives the line other points. A flat line needs none, unless there are points between its ends. */
void setLine (Clip&, Slope);
/* The points with one at `t` in the file, and its place among them. The first one on a flat line comes with one at each edge. */
std::pair<Slope, size_t> withPoint (const Clip&, double t);
/* "+3.0", or how far the line goes: "−6.0 to +3.0". */
std::string sayGain (const Clip&);
std::string sayDb (double);

/* The blocks of a track that fade into each other: the earlier and the later, with the bends that they have. A crossfade is two blocks that
   overlap, where the fades of both are as long as the overlap. */
struct Crossing { std::string earlier, later; double bendOut = 0, bendIn = 0; };
std::vector<Crossing> crossed (const Track&);
/* Call after blocks were moved or trimmed, with those that were crossed before: their fades stay as long as they overlap. */
void recross (Song&, const std::vector<Crossing>&);
/* Has one block of sound fade into the next, from one time to another. Each is made longer as far as its sound goes. Gives back the seconds that
   it takes, or 0 where the sounds have nothing more to play. */
double crossfade (Track&, const std::string& earlier, const std::string& later, double from, double to, const Length&);
/* The pairs among some blocks of sound that follow each other closely enough to fade into each other. */
std::vector<std::pair<std::string, std::string>> meeting (const Track&, const Ids&);

// ---------- cutting
/* A copy of the part of a block between two times in the song, with an id of its own. */
std::optional<Clip> slice (const Clip&, double from, double to);
/* Cuts a block and gives back the id of the right half, or nothing if that would leave a sliver. Sound is cut on a whole sample, so that
   nothing is heard of it. */
std::string split (Song&, const std::string& id, double time, double rate);
/* Cuts the blocks of some tracks at both ends of a stretch of time, and gives back those inside. Frozen tracks are left alone. */
Ids isolate (Song&, const Ids& tracks, double from, double to, double rate);
void remove (Song&, const Ids&);
/* Moves what comes on a track from a time on. */
void shift (Track&, double from, double by);
/* Deletes blocks and has the rest of their tracks move up. */
void removeAndClose (Song&, const Ids&);

// ---------- somewhere else
/* Whether a track can have a block: sound needs an Audio track, notes play on any. */
bool takes (const Track&, const Clip&);
/* A block of notes that came from another track brings the instruments along that its notes play. False if there was no room for all of them,
   and then some play the first one. */
bool adopt (Clip&, const Track& from, Track& to);
/* Puts a copy of a block that came from track `from` on a track, at a time, and gives back its id. */
std::string place (Track&, const Clip&, const Track& from, double start);

// ---------- several as one
/* Why blocks cannot be made one, or nothing. */
std::string apart (const Song&, const Ids&, const std::function<bool (const std::string& fileId)>& there);
/* The block that joins some of one track. Pieces of one recording that follow each other are only put back together, and notes are copied into
   one block. Other sound has to be written to a new one with `mix`, from the blocks in `heard`. What was muted is left out. */
struct Joined { Clip block; std::vector<Clip> heard; };
Joined fuse (std::vector<Clip>);
/* Writes blocks into one sound that begins at `start`, with their gains and fades in it. Throws std::runtime_error. */
void mix (const std::vector<Clip>&, double start, double length, double rate, const std::function<std::unique_ptr<Source> (const std::string& fileId)>&, const juce::File& to);

// ---------- what a block plays
/* The least and the greatest `offset` that a block can have. */
std::pair<double, double> slack (const Clip&, const Length&);
/* The highest sample that a block of sound plays, before its gain, or with its gain line. */
double peak (const Clip&, const Peaks*, bool shaped = false);
/* Brings that to 0 dB with its gain. False if the block is silent. */
bool normalize (Clip&, const Peaks*);
/* Plays a block backward, `fileId` being its sound backward. What it plays stays the same part. */
void reverse (Clip&, const std::string& fileId, double length);

} // namespace daw::edit::blocks
