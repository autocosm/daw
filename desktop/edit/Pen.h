#pragma once
/* Records knobs, faders and points into automation while the song plays, from when somebody turns one until they let go: `Automation` in
   src/automation.js. It needs nobody to tell it what was turned, since it compares the song before and after an edit. A setting that has a lane already
   is taken out of its lane as long as somebody has hold of it, so that it is heard as it is turned; `may` does that, and has to be asked first. */
#include "Desk.h"
#include "Moving.h"

namespace daw::edit {

class Pen {
public:
  explicit Pen (Desk&);
  ~Pen();

  /* As in a Take. */
  std::function<std::optional<double> (int64_t ticks)> when;
  std::function<int64_t()> ticks;
  std::function<juce::uint32()> clock; // milliseconds
  double late = 0;

  bool writing() const { return on; }
  void write (bool);
  /* Whether somebody can turn a setting of a strip now. What follows its automation cannot be turned, unless it is recorded, or is the same all the time: then
     the lane goes along. */
  bool could (const std::string& strip, const std::string& id) const;
  /* The same, just before it is turned. */
  bool may (const std::string& strip, const std::string& id);

  /* Call this many times a second, with whether a mouse button is down. Without one, a knob that nobody has turned for a moment counts as let go. */
  void tick (bool button);
  /* Lets go of everything. */
  void finish();

  struct Hold {
    std::string owner, id;
    moving::Spec spec;
    bool write = true, held = false; // `held`: since before this round of a loop
    moving::Points played, old;      // what the lane had
    juce::uint32 at = 0;
    int number = 0;
  };
  const std::vector<Hold>& holds() const { return all; }
  const Hold* hold (const std::string& owner, const std::string& id) const { for (const auto& h : all) if (h.owner == owner && h.id == id) return &h; return nullptr; }
  /* What was turned last, as a lane. */
  const std::optional<std::pair<std::string, std::string>>& last() const { return turned; }
  /* Where the song is that is heard now. */
  double time() const;

private:
  void edited (const Song& before, bool step);
  void release (Hold, double end);
  bool running() const { return desk.player.playing() && ! desk.player.counting(); }
  Desk& desk;
  bool on = false, deaf = false, down = false;
  std::vector<Hold> all;
  std::optional<std::pair<std::string, std::string>> turned;
  std::optional<double> far; // how far it has come in this round
  int pass = 0, count = 0;   // what is recorded from Play to Stop is one step, and has one number
};

/* The settings that are not the same in two versions of a song, by the lanes that would move them, with what each was. What came with a preset does not count. */
struct Changed { std::string owner, id; Json was; };
std::vector<Changed> changedIn (const Song& before, const Song& now);

} // namespace daw::edit
