#pragma once
/* What turns the settings of blocks: DAW.now, aim, put, after and at in src/core.js.

   A setting turned by hand goes there softly, now. Automation is ahead of the sound: it hands over where a setting has to be at a time to
   come, and `ahead` is that time while it does so. Whatever an effect or instrument does must go through here, or it would be early. */
#include "../audio/Blocks.h"

namespace daw::fx {

class Hand {
public:
  explicit Hand (audio::Context& c) : ctx (c) {}
  Hand (const Hand&) = delete;

  audio::Context& ctx;
  std::optional<double> ahead; // seconds on the clock of `ctx`,
  double before = 0;           // and when the change before that was

  /* Where the song is at a time on the clock, or nothing while it stands still. */
  std::function<std::optional<double> (double)> songTime = [] (double) { return std::optional<double>(); };

  double now() const { return ahead ? *ahead : ctx.now(); }
  /* Moves a setting: at once and softly, or under automation in a straight line from the last change. */
  void aim (audio::Param&, double value, double soft = .012);
  /* Sets it without a slope. */
  void put (audio::Param&, double value);

  /* Work for later, for what cannot be planned as the way of a setting. */
  using Work = std::shared_ptr<std::function<void()>>;
  Work after (double seconds, std::function<void()>);
  void at (std::function<void()> f) { if (ahead) after (0, std::move (f)); else f(); }
  static void forget (Work& w) { if (w) *w = nullptr; w = nullptr; }
  /* Does all that is due before a time, each at its own. */
  void run (double until);
  /* What came of something in a rush, and is due by now, is done in a rush as well. With a zone, all that is left of that. */
  void hurry (double until, const audio::Zone* = nullptr);

private:
  struct Due { double time; int64_t turn; Work work; audio::Zone* zone; };
  std::vector<Due> dues, quick; // the soonest at the end
  int64_t turns = 0;
};

} // namespace daw::fx
