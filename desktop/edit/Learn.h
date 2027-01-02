#pragma once
/* De-Bleed listens to two tracks, faster than they play and without a sound, and learns how the one arrives in the other. See Debleed.learn in src/debleed.js and
   learn() in src/debleed-view.js of the Chrome version. */
#include "Desk.h"

#include <atomic>

namespace daw::edit {

/* The two tracks of a De-Bleed, with what their effects listen to, or the whole song if more belongs to it. It has all that it takes, so that it can go on in another thread. */
class Lesson {
public:
  Lesson (const Song&, const std::string& strip, const std::string& effect, const Pool&, double rate);
  /* What was learned, as a project keeps it. Nothing if there was too little to hear. `progress` gets a share from 0 to 1, and returning false ends it with an exception. */
  std::optional<Json> run (const std::function<bool (double)>& progress) const;
  bool beside = false;              // leaves most of the computer to what plays
  double from = 0, to = 0;          // what it listens to: the loop, or the first two minutes in which the track plays
private:
  Song song;
  const std::string effect;
  std::map<std::string, Pool::Opener> openers;
  const double rate;
};

/* Whether a De-Bleed knows how the other track arrives. */
bool hasLearned (const Fx&);

class Learner {
public:
  explicit Learner (Desk& d) : desk (d) {}
  ~Learner() { stop(); worker.finish(); }
  void begin (const std::string& strip, const std::string& effect);
  /* Begins with an effect of a strip, or stops if that one is being done. */
  void press (const std::string& strip, const std::string& effect);
  void stop();
  /* Call this many times a second. */
  void tick();
  bool busy() const { return run != nullptr; }
  /* How far it is, from 0 to 1, if this effect learns now. */
  std::optional<double> making (std::string_view effect) const;
  std::function<void()> changed; // it has begun, or is done
private:
  struct Run { std::string song, strip, id, key; bool loop = false; std::atomic<bool> ends { false }; std::atomic<double> part { 0 }; };
  bool holds() const; // the effect is still there, and has to do with the same track
  Desk& desk;
  std::shared_ptr<Run> run;
  Worker worker { "DAW learning" };
};

} // namespace daw::edit
