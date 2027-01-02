#pragma once
/* Automation as somebody draws and records it: what of a strip can move through the song, the points of its lanes, and a recording of a knob that
   goes into one. Ported from src/automation.js, which says how lanes are named and kept. Lanes belong to a track, a bus or the master, which is an
   empty id here. Those of a single drum are among the lanes of its track. What plays them is in engine/Lanes and engine/Automation. */
#include "Fields.h"

namespace daw::edit::moving {

using Point = std::pair<double, Json>; // a time in the song, and what the setting is then
using Points = std::vector<Point>;

/* A setting that can move: what it is called and what it can be. */
struct Spec {
  std::string id, group, label;
  Dial dial;
  std::vector<Option> options; // a list, in place of a knob
  bool slope = false;          // the gain of blocks, whose line has more room for small changes
  std::string part;            // what of an effect or an instrument it belongs to, such as one band, where those are many
  bool hold() const { return ! options.empty() || ! dial.names.empty() || dial.step > 0; } // it stays put from point to point
  bool middle() const { return options.empty() && (dial.bipolar || dial.curve == Dial::Curve::fader); } // it has a zero that counts
  std::string text() const { return group == "Mix" ? label : group + ": " + label; }
  double position (const Json& value) const; // from 0 to 1
  Json value (double position) const;
  std::string say (const Json& value) const;
};
/* Nothing for what does not exist there, or cannot move. */
std::optional<Spec> specOf (const Song&, const std::string& owner, const std::string& id);
/* All that could move now, in the order of the mixer and of the chain. */
struct Group { std::string name; std::vector<Spec> items; };
std::vector<Group> choices (const Song&, const std::string& owner);

/* The setting itself, as the project has it. */
Json read (const Song&, const std::string& owner, const std::string& id);
void write (Song&, const std::string& owner, const std::string& id, const Json& value);
/* A setting of a strip, which may be a single drum, as the lane of what owns the lanes: "fx.3.drive" of "4/7" is "snd.drums.7.fx.3.drive" of "4". Both halves
   of a split band of the EQ have one lane where they share a setting. */
std::pair<std::string, std::string> laneFor (const std::string& strip, const std::string& id);

// ---------- lanes
std::vector<std::string> idsOf (const Song&, const std::string& owner);
Points pointsOf (const Song&, const std::string& owner, const std::string& id);
/* Gives a lane other points, and takes it away if there are none. A setting with a lane is kept as its first value. */
void put (Song&, const std::string& owner, const std::string& id, const Points&);
/* What it is at a time. There has to be a point. */
Json at (const Spec&, const Points&, double time);
/* Where a lane stands now, or nothing if nothing moves it. */
std::optional<Json> now (const Song&, const std::string& owner, const std::string& id, double time);

/* Points with one at a time, in place of one that was there, and where that is among them. */
std::pair<Points, size_t> with (Points, double time, Json value);
/* Moves some of them by `by` seconds, as far as their neighbors and the edges let them, and up or down with the one at `lead`, which goes to `value`.
   With `gap`, two points never meet, and the first and the last stay at their times. */
Points shifted (const Spec&, const Points&, const std::vector<size_t>& which, size_t lead, double by, const Json& value, double from, double to, double gap = 0);
/* Copied points, which a lane of another setting can take as well: there they keep their height. */
struct Copied { bool options = false; struct One { double t; Json value; double place; }; std::vector<One> points; };
Copied copy (const Spec&, const Points&, const std::vector<size_t>& which);
/* With copied ones from a time on in place of what was there, and how many come before them and how many they are. */
struct Pasted { Points points; size_t first = 0, many = 0; };
Pasted paste (const Spec&, const Points&, const Copied&, double at, double until);

/* What was done to a knob, as it goes into a lane. `old` is what the lane had. After the recording it goes on as before, if anything comes there, or stays
   where it was left. `held`: it was held already when the recording began, as in the second round of a loop, so that it begins with a value of its own. */
Points recorded (const Spec&, const Points& old, const Points& played, double end, bool held);
Points thinned (const Spec&, const Points&, double most = .005);

} // namespace daw::edit::moving
