#pragma once
/* What several effects are made of: src/effects.js, and DAW.Wire in src/core.js. */
#include "../Catalog.h"
#include "Hand.h"

#include <cmath>
#include <numbers>
#include <set>
#include <string_view>

namespace daw::fx {

using namespace audio;

inline double loud (double dB) { return std::pow (10.0, dB / 20); }
inline double decibels (double gain) { return 20 * std::log10 (gain); }
inline constexpr double HALF = 0.7071067811865476; // half as loud
inline const double FLAT = 20 * std::log10 (HALF); // the resonance, in decibels, of a cut that is flat up to its frequency

/* A curve for a Shaper: `f` at `n` places from -reach to reach. */
template <class F> std::vector<float> curve (int n, F&& f, double reach = 1) {
  std::vector<float> out ((size_t) n);
  const int mid = (n - 1) / 2;
  for (int i = 0; i < n; i++) out[(size_t) i] = (float) f (((double) i / mid - 1) * reach);
  return out;
}
inline Node& stereo (Node& n) { n.sides (2); return n; }

/* A cable that can hold the sound back. The delay is only made when it is first needed. */
class Wire {
public:
  Wire (Context& c, Node& where) : ctx (c), to (where) {}
  void set (Node* from, double seconds = 0);
private:
  Node& into() { return delay ? *delay : to; }
  Context& ctx;
  Node& to;
  Node* from = nullptr;
  DelayLine* delay = nullptr;
};

/* A room for reverbs that can change while it sounds: from then on the new one gets what comes in, and the old one rings out. */
class Rooms {
public:
  Rooms (Hand&, bool normalize);
  void change (SamplePtr);
  Gain &input, &output;
private:
  struct Room { Gain* gate; Node* node; Gain* fade; Group blocks {}; };
  void drop (std::shared_ptr<Room>);
  Hand& hand;
  const bool normalize;
  std::shared_ptr<Room> now;
  std::vector<std::shared_ptr<Room>> old;
};

/* A Fourier transform in place, without scaling: from frequencies to a sound. The other way it gives the mirror image, with `im` the other way round. */
void fft (std::vector<float>& re, std::vector<float>& im);

/* A filter with any level and any phase at every frequency. It is worked out as a sound (see `answers`), and its middle is what stands
   for now, so everything comes out half its length late. When it changes, a new one runs beside the old until it is full, and then
   they cross over, up to about ten times a second. */
class LongFilter {
public:
  /* One sound for both sides, two for left and right, or four for left to left, left to right, right to left and right to right. */
  using Sounds = std::vector<std::vector<float>>;
  LongFilter (Hand&, int taps);
  ~LongFilter();
  static int taps (std::string_view quality, double rate) { return (quality == "low" ? 4096 : quality == "medium" ? 8192 : 16384) * (rate > 64000 ? 2 : 1); }
  void change (std::function<Sounds()> make);
  double full() const { return length / hand.ctx.rate; } // seconds until a new one sounds as it should
  Gain &input, &output;
private:
  struct Unit { Node* node; Gain* fade; Group blocks {}; };
  using UnitPtr = std::shared_ptr<Unit>;
  UnitPtr unit (const std::function<Sounds()>&);
  void drop (UnitPtr);
  Hand& hand;
  int length;
  const double born;
  double free = 0;
  UnitPtr now;
  std::set<UnitPtr> olds;
  Hand::Work later;
  const std::shared_ptr<int> alive = std::make_shared<int> (0);
};
/* What a filter does to every frequency from 0 to half the sample rate. `im` may be empty. */
struct Answer { std::vector<float> re, im; };
/* The sounds of filters with these answers, which are all `taps` + 1 long. */
LongFilter::Sounds answers (int taps, const std::vector<Answer>& parts);

struct Detect { double threshold, ratio, knee, attack, release; };
/* The compressor's level curve, in decibels: straight up to the threshold, a bend `knee` wide, then the ratio. */
double compression (const Detect&, double db);

/* Turns a sound into the gain a compressor would apply to it, as a signal that can drive any gain. The browser's compressor does the
   work: it turns both of its sides down by whatever the louder one needs, so a very quiet constant beside the sound comes out as the gain. */
class Follower {
public:
  /* `average` reacts to how loud the sound is on the whole, not to its single peaks. `first` and `last` are the ends of some blocks that
     the level goes through on its way to the detector. */
  explicit Follower (Hand&, bool average = false, Node* first = nullptr, Node* last = nullptr);
  void set (const Detect&);
  float reduction() const { return node.reduction(); } // decibels, 0 or less
  Gain& input;
  Gain& level;
  Compressor& node;
  Gain& output;
private:
  static constexpr double DC = 1e-5;
  Hand& hand;
  Constant& steady;
};

/* The Noise Gate's rule as an expander: by how many decibels it turns down at a level. It works between `lo` and `hi`. */
struct GateLaw { double slope, lo, hi, threshold, knee, range; double out (double level) const; };
std::optional<GateLaw> gateLaw (const Settings&); // nothing if it does nothing

/* One stage of a filter, with `q` as it is, not in decibels. */
struct Stage { Biquad::Type type; double freq, gain, q; };
/* How loud stages let through each of the frequencies from 0 to half the sample rate, times what is in `out`. */
void louden (std::vector<float>& out, const std::vector<Stage>&, double rate);
/* The same for one of them and one frequency, in decibels. */
double stageDb (const Stage&, double rate, double f);

} // namespace daw::fx
