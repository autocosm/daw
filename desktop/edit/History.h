#pragma once
/* Undo and redo. A step is a copy of the song from before a change, which only costs what differs.

   As in the Chrome version, turning a knob is not a step, so going back leaves the volume, pan, mute, solo and send levels of a strip, and the
   settings of what plays it, as they are now. A step says where one of those is what it changed. */
#include "Song.h"

namespace daw::edit {

struct Step {
  Song song;
  std::vector<std::string> levels, placed, sounds; // strips of which all levels, or only the pan, or the settings of their sounds go back too. Of a drum machine these are its drums and what they play
  enum class Flag { none, mute, solo } flag = Flag::none; // what goes back on every strip
  bool master = false; // the master fader
  int gathered = 0;    // what was done in one go has the same number, see Desk::gather
  /* What came before it. An empty song has none. */
  explicit Step (Song s) : song (std::move (s)) {}
};

class History {
public:
  static constexpr size_t MOST = 100;
  /* Call before a change, with the song as it is. */
  Step& mark (const Song& now);
  Step* last() { return past.empty() ? nullptr : &past.back(); }
  /* Forgets the last step, when nothing came of it. */
  void forget() { if (! past.empty()) past.pop_back(); }
  Step* beforeLast() { return past.size() < 2 ? nullptr : &past[past.size() - 2]; }
  bool undo (Song& s) { return step (s, past, future); }
  bool redo (Song& s) { return step (s, future, past); }
  bool canUndo() const { return ! past.empty(); }
  bool canRedo() const { return ! future.empty(); }
  void clear() { past.clear(); future.clear(); }
private:
  static bool step (Song&, std::vector<Step>& from, std::vector<Step>& to);
  std::vector<Step> past, future;
};

} // namespace daw::edit
