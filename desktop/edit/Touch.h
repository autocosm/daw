#pragma once
/* All that somebody plays by hand goes through here, wherever it comes from: the computer's keyboard, the keys on screen, or a MIDI keyboard. It is
   heard at once, whichever thread it comes from; `tick`, on the thread of the desk, then records it and tells the window. */
#include "Take.h"

#include <mutex>

namespace daw::edit {

class Touch {
public:
  Touch (Desk&, Take&);

  // ----- from any thread. `source` tells keys apart, so that each lets go of what it pressed
  void press (const std::string& source, int note, double velocity);
  void release (const std::string& source);
  void turn (Steering::Kind, double value);
  void releaseNotes();
  /* Lets go of the pedal and the wheels. */
  void letGo();
  /* A MIDI message of three bytes, with the name of its keyboard and when it came, in high resolution ticks. */
  void midi (const std::string& device, int status, int a, int b, int64_t at);

  // ----- on the thread of the desk
  /* Whom it plays has changed, perhaps. */
  void sync();
  void tick();
  /* Everything falls silent. */
  void silence();
  /* Moves the pitch wheel in a moment, as a hand does. Call `glide` often until it says that it is there. */
  void bendTo (double value);
  bool glide();
  double value (Steering::Kind) const;
  std::set<int> down() const;            // the notes that are held
  std::optional<double> since (const std::string& track) const; // seconds since the last one was pressed
  /* The fader and the pan of the track, as a controller has them, from 0 to 1 and from -1 to 1. */
  std::function<void (bool pan, double value)> strip;
  std::function<void()> changed;         // other notes, or wheels
  std::function<bool()> writing;         // whether the pedal and the wheels are to be recorded, also while no notes are
  double range = 2;                      // semitones that the pitch wheel goes
  bool resting = false;                  // nothing can be played now
  std::function<juce::uint32()> clock = [] { return juce::Time::getMillisecondCounter(); }; // for the wheel that moves by itself

private:
  struct Event { enum Kind { on, off, turn, strip, refused } kind; std::string track; int note; double value; int64_t at; };
  void press (const std::string& source, int note, double velocity, int64_t at);
  void release (const std::string& source, int64_t at);
  void turn (Steering::Kind, double value, int64_t at);
  void letGo (int64_t at);
  void drop (const std::string& source, int64_t at);
  Desk& desk;
  Take& take;
  mutable std::recursive_mutex lock;   // for all of these
  std::string track, part, refusal;    // whom it plays, or why nobody
  std::string steered;                 // whose wheels were moved
  std::array<double, 3> wheels {};
  struct Held { std::string track, part; int note; };
  std::map<std::string, Held> held;
  std::map<std::string, int64_t> struck; // when the last note of each track was pressed
  std::vector<Event> events;
  struct { double from = 0, to = 0; juce::uint32 since = 0; bool on = false; } going;
};

} // namespace daw::edit
