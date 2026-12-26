#pragma once
/* Settings of effects and instruments that move through the song: src/automation.js. The Chrome version hands over a new value every so
   often on a slope, and at every point, and so does this, to sound the same. */
#include "Automation.h"
#include "Catalog.h"

#include <functional>
#include <map>
#include <set>

namespace daw {

/* One such setting. What has steps or names stays put from point to point. */
struct Line {
  std::string id, group, key; // `group`: what is told of its changes together, such as "fx.<effect>"; `key`: the rest of the id, as "b3.freq"
  Setting setting;
  std::vector<std::pair<double, Value>> points; // at least one
  bool hold = false;
  double every = GRID; // seconds between two changes on a slope
  Value at (double time) const;
};

/* What a lane can move in an effect, or nothing. */
std::optional<Setting> settingOf (const Effect&, std::string_view key);
/* A lane without anything impossible, or nothing. `type` is that of the effect or instrument it belongs to. */
std::optional<Line> lineOf (const Motion&, std::string group, std::string key, const Setting&, std::string_view type);

/* An effect as it is at the very start of its lines, whatever its own settings say: Lanes.steady in src/automation.js. */
Effect steady (Effect, const std::vector<Line>&);

/* A change of some settings of one group. `near`: how long before that they begin to move. */
struct Change { double time; std::string group; std::vector<std::pair<const Line*, Value>> moves; double near; };
/* Every change between two times in the song, in order. */
std::vector<Change> changes (const std::vector<Line>&, double from, double to);

/* Goes through the song up to a time in small steps, with the settings at each and how long it lasts. The last is where it arrives and lasts no time. */
void walk (Settings, const std::vector<Line>&, double until, const std::function<void (const Settings&, double)>& step);

} // namespace daw
