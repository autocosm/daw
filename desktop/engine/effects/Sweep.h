#pragma once
/* The slow wave that moves a phaser, flanger or chorus: src/modulation.js.

   Its place is worked out from the song's, never from when Play was pressed, so a bar sounds the same every time, an export matches what
   was heard, and the files for each bus still add up to the mix. */
#include "Effect.h"

#include <array>

namespace daw::fx {

struct Note { const char* name; double quarters; };
extern const std::array<Note, 13> SWEEP_NOTES;
/* A loop runs one quantum late, on top of the delay in it. */
inline constexpr int LOOP_LAG = QUANTUM;
inline double turnsOf (double x) { return std::fmod (x, 1.0); }

/* A sine and a cosine run side by side, and mixing them gives the wave at any phase without a jump. */
class Sweep {
public:
  /* `out` is a block that plays on in silence, such as an effect's output. Joined to it, unheard, the waves keep running in a pause. */
  Sweep (Hand&, double hz, Node& out);
  virtual ~Sweep() = default;

  /* The wave, `offset` turns ahead, from -1 to 1: connect `output` to what it should move. */
  struct Tap { double offset; Gain *output; std::array<Gain*, 2> mix; Gain *sine = nullptr, *triangle = nullptr; bool first = true; };
  Tap& tap (double offset = 0, bool onlySine = false);
  void set (Tap&);
  void setAll() { for (auto& t : taps) set (*t); }
  void drop (Tap& t) { std::erase_if (taps, [&] (auto& x) { return x.get() == &t; }); }

  void setSpeed (double hz);
  virtual double at (double t) const { return mark.phase + mark.hz * std::max (0., t - mark.t); }
  /* Moves the wave to where it belongs in the song. `turns` is how often it has gone round until then. */
  void align (const Clock&, double turns);
  double speed() const { return mark.hz; }
  bool straight = false; // a triangle
  /* Where the wave is, in turns from 0 to 1, and how fast it goes, for whoever draws it. Only on the sound's thread, and after `watch`. */
  struct Place { float turn = 0, hz = 0; };
  void watch() { eyes = { &tap (0, true), &tap (.25, true) }; }
  Place seen() const noexcept;

protected:
  struct { double t = 0, phase = 0, hz = 0; } mark; // where the waves were at a time, in turns, and their speed since
  Hand& hand;
  std::array<Oscillator*, 2> waves;
  std::array<Tap*, 2> eyes {}; // a sine and a cosine of it. They are worked out only while somebody asks
  double shift = 0;
private:
  std::vector<std::unique_ptr<Tap>> taps;
};

} // namespace daw::fx
