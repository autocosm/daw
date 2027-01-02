#pragma once
/* Freezing: a recording of what a track's notes sound like plays in place of its instruments, which then rest. It is made before the effects, so those,
   the pan and the volume can still be changed. The notes stay, but cannot be edited until the track plays them again. Accepting a freeze turns
   the recording into ordinary blocks and lets go of the notes. See src/freeze.js in the Chrome version, which writes the same into a project. */
#include "Desk.h"

#include <atomic>

namespace daw::edit {

/* Whether a track has notes that could be recorded. */
bool canFreeze (const Track&);

/* How many bytes the recordings of a frozen track take on the disk, and such a number in words. */
int64_t weightOf (const Track&, const Pool&);
std::string sizeText (int64_t bytes);

/* What a track's notes sound like, as files. Bars without sound are left out, and there is one side where both are the same. Drums that go a way of
   their own are recorded one by one, so that they still go there. It has all that it takes, so that it can go on in another thread. */
class Recording {
public:
  /* Of all of a track, or of a single drum. */
  Recording (const Song&, const std::string& strip, const Pool&, double rate, const juce::File& folder);
  struct Done { Json clips = Json::array(); std::vector<std::pair<Entry, double>> sounds; int64_t bytes = 0; }; // `clips` is what a frozen track has; each sound with its seconds
  /* Takes time. `progress` gets a share from 0 to 1, and returning false ends it. Throws std::runtime_error with a sentence, and leaves no files then. */
  Done run (const std::function<bool (double)>& progress) const;
  /* Whether the track would sound the same now. */
  bool holds (const Song&) const;
  bool beside = false; // leaves most of the computer to what plays
private:
  Song song; // the track alone, with a bus for everything that is recorded by itself
  Shared<Track> was;
  std::vector<std::pair<std::string, std::string>> apart; // those drums, by id and name
  std::map<std::string, Pool::Opener> openers;
  std::string problem;
  std::string single; // the drum, if it is only one
  const double rate;
  const juce::File folder;
};

/* Turns the recording of a frozen track into blocks, and the track into one for audio. A drum that goes its own way gets a track by itself. Gives back
   the tracks that there are then. */
std::vector<std::string> acceptFreeze (Song&, const std::string& track);

/* Freezes tracks in the background, one after the other, and says how it goes. */
/* Moves a drum to a track of its own right below, which sounds the same: its notes and a machine with this drum alone, or what was recorded of it. A drum that
   goes its own way takes that along. One that plays in the machine gets a copy of the machine's effects, pan, volume and sends. Gives back the track. */
std::string splitDrum (Song&, const std::string& strip, const Json* recording = nullptr);

class Freezer {
public:
  explicit Freezer (Desk& d) : desk (d) {}
  ~Freezer() { stop(); worker.finish(); }
  /* Freezes a track, or has it play its notes again. If it is one of several that are marked, all of them follow. While it records, it stops that. */
  void press (const std::string& track);
  void accept (const std::string& track);
  /* Moves a drum to a track of its own, as notes, or as sound, which has to be recorded first. */
  void split (const std::string& drum, bool sound);
  void stop();
  /* Call this many times a second. */
  void tick();
  bool busy() const { return run != nullptr; }
  /* How much of a track has been recorded, from 0 to 1, if it is being frozen. */
  std::optional<double> making (std::string_view track) const;
  std::function<void()> changed; // another track is being recorded, or none any more
private:
  struct One { std::string id, name; std::shared_ptr<Recording> how; std::optional<Recording::Done> done; };
  struct Run { std::string song; std::vector<One> list; std::string drum {}; size_t at = 0; std::vector<std::string> problems; std::atomic<bool> ends { false }; std::atomic<double> part { 0 }; int told = -1; bool reading = false; };
  void next();
  void finish();
  void moved (const std::string& drum, const Json* recording);
  Desk& desk;
  std::shared_ptr<Run> run;
  Worker worker { "DAW freezing" };
};

} // namespace daw::edit
