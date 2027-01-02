#pragma once
/* Records what somebody plays on a track into a new block of notes, with the pedal and the wheels: the recording part of src/transport.js in the
   Chrome version. In a loop every round adds to it, and each is heard from the next one on. */
#include "Roll.h"
#include "Steering.h"

namespace daw::edit {

class Take {
public:
  explicit Take (Desk&);
  ~Take();

  /* When the song is heard that was played at a moment, in high resolution ticks. It is the player that knows, but a test has its own clock. */
  std::function<std::optional<double> (int64_t ticks)> when;
  std::function<int64_t()> ticks;
  double late = 0; // seconds from when sound is made until it comes out of the speakers

  bool on() const { return ! id.empty(); }
  bool recording() const { return on() && ! only; } // notes, too
  const std::string& track() const { return id; }
  /* What the pedal or a wheel has done in this round, in the time of the song. */
  const Bend* steered (Steering::Kind k) const { return played.empty() || played.back().lists[(size_t) k].empty() ? nullptr : &played.back().lists[(size_t) k]; }
  /* Begins, and plays if that is not so yet. */
  void start (const std::string& track, bool steering = false); // with `steering` only the pedal and the wheels, into the blocks that are there
  void note (bool down, int pitch, double velocity, int64_t at);
  void turn (Steering::Kind, double value, int64_t at);
  /* Call this many times a second. It ends by itself when the song stops. */
  void tick();
  void finish();

  /* What there is so far, for the timeline. Notes that are still held reach up to `far`. */
  struct Shown { double start, far; Notes notes; };
  std::optional<Shown> shown() const;

private:
  struct Spot { double t; int round; };
  std::optional<Spot> spot (int64_t at);
  void close (int pitch, Spot);
  void rounds (Spot);
  std::optional<Clip> made (double end) const; // all that has ended, as a block
  Steering over() const;
  void hear();
  bool lay (Song&) const; // the pedal and the wheels alone, over the blocks that are there
  void point (Steering::Kind, double t, double value);
  double loopLength() const;

  Desk& desk;
  std::string id, block;
  bool only = false; // the pedal and the wheels
  double begun = 0, far = 0;
  int round = 0;
  Notes notes;                            // in the time of the song. Those that are held have no length yet
  std::map<int, std::pair<size_t, int>> open; // the place of a held note, and the round that it began in, by its pitch
  struct Round { int number; std::array<Bend, 3> lists; };
  std::vector<Round> played;
  std::array<double, 3> now {};           // where the pedal and the wheels are
  size_t closed = 0, known = 0;           // notes that have ended, and how many of those can be heard already
};

} // namespace daw::edit
