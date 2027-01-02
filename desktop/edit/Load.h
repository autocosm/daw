#pragma once
/* What a song asks of this computer while it plays: how much of the processor each strip takes, when the sound dropped out, and why.
   See src/load.js in the Chrome version, which has to guess what the engine here can measure. */
#include <deque>
#include <map>
#include <string>

namespace daw::edit {

class Workload {
public:
  /* What the player and the sound card have counted so far. */
  struct Counts {
    int late = 0; // something from the disk was not there in time
    int slow = 0; // it took longer to make a piece of the sound than it lasts
    int lost = 0; // pieces that the sound card did not get in time, as far as it says so
  };
  /* Call this many times a second. `load` is the part of the time that there is which making the sound takes, from 0 to 1,
     and `longest` the same for the piece that took the longest since the last time. */
  void look (double now, bool playing, const Counts&, double load, double longest = 0);
  /* What a strip has worked since the last time, and how long that was, both in seconds. */
  void worked (const std::string& strip, double work, double time);
  void clear(); // for another song

  /* The part of one processor core that a strip takes, or took when the song played last. */
  const std::map<std::string, double, std::less<>>& costs() const { return cost; }
  bool measured() const { return ! cost.empty(); }
  double load() const { return share; }
  /* Of the pieces of the last seconds, the one that took the longest. It is what has to be ready in time, and not the average. */
  double busiest() const;
  /* How many dropouts there were in the last seconds, up to now. They are forgotten when the song is played again and has gone well for half a minute. */
  int recent (double now, double seconds) const;
  /* What stood in the way, in words. */
  std::string reason() const;
private:
  enum class Why { disk, processor, other };
  struct Drop { double at; Why why; };
  std::deque<Drop> drops;
  std::map<std::string, double, std::less<>> cost;
  Counts seen;
  bool played = false;
  double share = 0;
  std::deque<std::pair<double, double>> longest; // when, and how long
};

} // namespace daw::edit
