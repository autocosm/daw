#pragma once
/* A project as the engine reads it: tracks with blocks of sound, buses, the master, and what moves through the song.
   It is made from the same JSON as in the Chrome version (Project.toJSON in src/project.js), and mends what is impossible in the same
   way. The JSON itself is kept, with everything the engine does not know yet, so that saving loses nothing. */
#include "Notes.h"
#include "Units.h"

#include <nlohmann/json.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace daw {

using Json = nlohmann::ordered_json; // keeps the order of a file

/* A setting that moves: `points` are times in seconds and values. */
struct Lane {
  struct Point { double time, value; };
  std::string id;
  std::vector<Point> points;
};

/* The same for a setting of an effect or an instrument, as it is in the file, since what it can be is for those to say. */
struct Motion { std::string id; Json points; };

/* The gain line of a block: times in its file, so that it stays with the sound, and decibels on top of the gain of the block. Between two points
   it is straight as it is drawn, on a scale with more room for small changes. */
using Slope = std::vector<std::pair<double, double>>;
Slope slopeOf (const Json&); // from a file, without anything impossible
inline double slopePlace (double dB) { return std::asinh (dB / 6); }
inline double slopeFrom (double place) { return 6 * std::sinh (place); }
/* Decibels at a time in the file, with the gain of the block. */
double slopeAt (const Slope&, double gain, double t);

/* A stretch of a sound on the timeline, see src/blocks.js. Times in seconds, `gain` in decibels. */
struct Block {
  std::string id, name, fileId;
  double start = 0, offset = 0, length = 0;
  double gain = 0, fadeIn = 0, fadeOut = 0, bendIn = 0, bendOut = 0;
  Slope curve;
  bool mute = false;
  bool frozen = false; // a recording of the track's notes, so the level of its instrument is in it already
  std::string pad;     // of a single drum, when it goes its own way

  double end() const { return start + length; }
  bool plain() const { return gain == 0 && curve.empty() && fadeIn == 0 && fadeOut == 0; }
  /* How loud it is `t` seconds after its start. */
  double level (double t) const;
  /* Whether `next` goes on exactly where this one ends, so that nothing should be heard of the cut. */
  bool joins (const Block& next) const;
  /* From a file, without anything impossible. */
  static Block from (const Json&, bool frozen = false);
};
Strip stripOf (const Json&); // the same

struct Send { std::string to; double level = -12; bool pre = false; };

/* A way that a drum goes by itself: the bus that it plays into, or one that it sends to. */
struct DrumWay { std::string pad, to; bool main = false, pre = false; double level = 0, volume = 0; };

struct Effect {
  std::string id, type, key;
  bool on = true;
  Json data;
  /* Samples that it holds the sound back, on or off. */
  int64_t latency (double rate) const;
  /* How much earlier than its own sound comes out it needs that of the track it reacts to. */
  int64_t sooner (double rate) const;
  /* Whether it leaves the sound as it is. */
  bool idle() const;
  /* The tracks that it reacts to, which must arrive in time. */
  std::vector<std::string> heeds() const;
  /* All that it is given the sound of. */
  std::vector<std::string> keys() const;
  static Effect from (const Json&);
};

/* What somebody has just turned: an effect of a strip, or of the master if that is empty, or the volume and the pan of a single drum. */
struct Turned { std::string strip; Effect effect; std::optional<std::pair<double, double>> place {}; };

/* Something with a chain of effects: a track, a bus or the master. */
struct Chain {
  std::string id, name;
  std::vector<Effect> effects;
  std::vector<Lane> lanes; // of the strip: its volume and places, its sends, and the level of an audio track
  std::vector<Motion> motions; // of its effects and its instrument
  const Lane* lane (std::string_view laneId) const;
};

/* A single drum of a machine, with the effects that it has for itself, between its sound and its pan. Its id is that of the track and that of
   the drum, "track/drum", so that effects elsewhere can react to it alone. Lanes that move its effects belong to the track, and `motions` has them by what is left of their names. */
struct Drum : Chain { std::string pad; };

struct Channel : Chain {
  enum class Kind { track, bus };
  Kind kind = Kind::track;
  std::string to, color, type; // `to` is a bus, or empty for the master. `type` is what plays a track: "audio", "midi", …
  Strip strip;
  std::vector<Send> sends;
  std::vector<Block> blocks;
  std::vector<NoteBlock> notes;
  Json source;             // the settings of what plays them, as they are in the file
  std::vector<DrumWay> ways;
  std::vector<std::string> away; // the drums that are not heard in the machine
  std::vector<Drum> drums;       // all of them, or none while it is frozen, since a recording does not have them one by one
  bool frozen = false;     // a recording plays in place of the notes
  std::vector<std::string> files() const; // the sounds that its instrument plays
  bool fx = false; // an effects bus: what is sent there is only heard while one of its effects works, see Bus in src/core.js
  double level = 1; // of an audio track's sound source
};

struct Bar { int bar = 0, beats = 4, unit = 4; };

/* What can be turned while a project plays, without making anything anew: the strips and how much they send, by id, and the master fader. */
struct Levels {
  struct One { std::string id; Strip strip; std::vector<std::pair<std::string, double>> sends; };
  std::vector<One> strips;
  double master = 1; // a gain
};

struct Project {
  static constexpr int VERSION = 24;

  std::string name = "Untitled";
  double volume = .8; // the master fader, as a gain
  double bpm = 120;
  std::vector<Bar> meter { {} };
  struct { double start = 0, end = 0; bool on = false; } loop;
  std::vector<Channel> channels; // tracks from top to bottom, then buses from left to right
  Chain master;
  Json json;

  /* Reads what Project.toJSON gave. Throws std::runtime_error where nothing can be made of it. */
  static Project from (const Json&);

  double end() const; // seconds, where the last block ends
  int find (std::string_view id) const; // the place in `channels`, or -1
  /* What an effect can react to: a strip, or with `drum` one of its drums. Of a frozen machine it is all of it. `channel` is -1 for nothing. */
  struct Place { int channel = -1, drum = -1; bool operator== (const Place&) const = default; };
  Place place (std::string_view id) const;
  /* What the engine leaves out for now, in sentences. */
  std::vector<std::string> missing() const;
};

/* Whether this version can play such an effect or such a sound source. */
bool knowsEffect (std::string_view type);
bool knowsSource (std::string_view type);

/* Knob positions from 0 to 1, for the settings that lanes move. */
struct Knob {
  double min, max;
  bool fader = false; // finer towards the top
  double position (double value) const;
  double value (double position) const;
  static const Knob volume, pan, trim, level;
};

/* A lane's value at a time: in a straight line of the knob's way from point to point. */
double valueAt (const Lane&, const Knob&, double time);

} // namespace daw
