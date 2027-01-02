#pragma once
/* The string of the String Model: src/string-core.js, and what src/strings.js and strings-view.js know of it. No recording and no oscillator is in it.

   A string carries two waves, one towards the bridge and one away from it, that turn over at the ends. Each is a delay line here (a "digital waveguide", what
   Karplus-Strong grew into). They meet where the string is touched, so where that is colors the sound by itself:

     nut |<---------- long side ----------- X --- short side --->| bridge -> body
                                      pick, hammer, bow

   What happens on the way round:
   - loss: every turn takes a little off, more from the highs. The filter for it is worked out from how many seconds the note rings, so all keys agree
   - stiffness: four all-pass filters let highs travel faster, which pulls the harmonics apart as in a piano wire or a bar
   - buzz: near the bridge of a sitar the string lies on a curved piece of bone. A delay that turns with the sound itself does the same without adding energy
   - frets: a string that swings too far hits them
   - tension: a string that swings far is stretched, and sharp until it calms down
   At X, one of five things: a pick lets go of it, a felt hammer bounces off it, a bow sticks to it and slips, a magnet keeps it going, or it is filled with
   noise, as Karplus and Strong did it in 1983. Up to four strings a note share a bridge, over which they take energy from each other. */
#include "../audio/Blocks.h"

#include <array>
#include <string>

namespace daw::inst {

class StringModel {
public:
  enum class Exciter { pluck, hammer, bow, magnet, noise };
  enum class Kind { fretted, bowed, keys, sitar, raw };
  /* What is settled when a note begins. `low` is the lowest pitch that it may get to, and `velocity` goes from 0 to 1. */
  struct Start { Exciter exciter; Kind kind; double strings; bool octave; double width, hardness, velTone; int harmonic; bool pickup; double velocity, seed, low, rise; };
  /* What can change while it sounds. `gate` is for whoever plays it. */
  enum { gate, freq, detune, position, force, scrape, ring, keyRing, damp, stiff, tension, spread, couple, release, pickup, mute, slap, vibDepth, vibRate, vibDelay, tremolo, knock, bounce, lift, buzz, slide, slideTime, drum, COUNT };
  static constexpr std::array<const char*, COUNT> NAMES { "gate", "freq", "detune", "position", "force", "scrape", "ring", "keyRing", "damp", "stiff", "tension", "spread", "couple", "release", "pickup", "mute", "slap",
    "vibDepth", "vibRate", "vibDelay", "tremolo", "knock", "bounce", "lift", "buzz", "slide", "slideTime", "drum" };
  using Now = std::array<double, COUNT>;

  StringModel (double rate, const Start&);
  /* Puts `n` samples of the note to l and r, from place `from`. */
  void run (float* l, float* r, int from, int n, const Now&);
  void end (const Now&);
  bool begun() const { return on; }
  bool over() const { return done; }
  /* How many samples a swing of the first string takes, and how far it is into this one, from 0 to 1. */
  double swing() const { return wires[0].size; }
  double place() const;
  /* The string as it stands now, from the nut to the bridge: how far each place is off its line. */
  static constexpr int SHAPE = 97;
  void shape (float* out) const;

private:
  static constexpr int LINE = 4;
  struct Wire {
    std::vector<float> far, near; // the way to the nut and back, and to the bridge and back
    std::array<double, LINE * 2> ap {};
    std::array<float, 64> bone {};
    double low = 0, bend = 1, D = 0, step = 0, mix = 1, size = 0, hv = 0, hx = 0, after = 0, noise = 0, smooth = 0, slow = -1, loud = 0;
    double a = 0, g = 0, c = 0, level = 1, rise = 1, k = 0, mass = 0;
    int64_t B = 8, was = 0; // `was` is where the short side ended before X moved
    int64_t begins = 0;
    int M = 0;
    bool felt = false;
  };
  double rnd() { seed = seed * 16807 % 2147483647; return (double) seed / 1073741823.5 - 1; }
  void tune (const Now&, int n);
  void begin (const Now&);
  void strike (const Now&);
  const double rate;
  const Start o;
  const int count;
  size_t mask = 0;
  int64_t t = 0, at = 0, seed;
  bool on = false, off = false, done = false;
  double power = 0, ramp = 0, thud = 0, thudOf = 0, thudLow = 0, hit = 0, hard = 0, fadeOf = 0, dullOf = 0, scrapeOf = 0, scraping = 0, next = 0;
  int quiet = 0, bounces = 0;
  std::array<double, 4> dc {}, y {}, offs {};
  std::array<std::pair<double, double>, 4> pans {};
  std::vector<Wire> wires;
};

/* Shows the string of the newest note, slowed down like under a flashing lamp. Only the sound's thread touches it. */
struct Lamp {
  const void* who = nullptr;    // the note
  double place = 0;             // where in its swing it is looked at next, a little later each time
  int64_t next = 0;
  bool fresh = false;           // there is a new one
  std::array<float, audio::QUANTUM> shape {};
};

/* A string as an audio block. Its gate is above 0 while the key is held, 0 before that and after it, and -1 when the note is over. */
class StringNode final : public audio::Node {
public:
  StringNode (audio::Context&, const StringModel::Start&, std::shared_ptr<Lamp> = nullptr);
  audio::Param& operator[] (size_t i) { return *set[i]; }
  void clear() override { for (auto& b : out) b.zero(); }
protected:
  void process() override;
  bool asleep() const override { return over; }
private:
  std::array<std::unique_ptr<audio::Param>, StringModel::COUNT> set;
  StringModel model;
  const std::shared_ptr<Lamp> lamp;
  bool over = false;
};

/* How much a body lifts each of some frequencies, in decibels, and where harmonic `n` of middle C is on a string of some stiffness, as a multiple of the lowest. For the pictures. */
std::vector<double> bodyCurve (const std::string& body, double size, double ring, const std::vector<double>& hz);
double stretched (double stiff, double n);

} // namespace daw::inst
