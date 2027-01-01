/* Reverb: convolution with a room made from noise: src/reverb.js. */
#include "Curves.h"
#include "Kinds.h"

#include <array>

namespace daw::fx {
namespace {

/* A stereo impulse that falls 60 dB in `decay` seconds and loses its highs as it goes. */
SamplePtr room (double rate, const std::string& kind, double decay, double bright) {
  const int n = (int) std::ceil (rate * (decay * 1.1 + .05));
  auto out = std::make_shared<Sample>();
  out->rate = rate;
  out->sides.assign (2, std::vector<float> ((size_t) n));
  int64_t seed = 7;
  const auto noise = [&] { seed = seed * 16807 % 2147483647; return (double) seed / 1073741823.5 - 1; };
  const bool small = kind == "room", plate = kind == "plate";
  const double rise = small ? .004 : plate ? .001 : .035, fall = std::log (1000.) / decay / rate;
  double power = 0;
  for (int c = 0; c < 2; c++) {
    auto& d = out->sides[(size_t) c];
    double a = 0, b = 0, k = 0;
    for (int i = 0; i < n; i++) {
      if (i % 64 == 0) k = 1 - std::exp (-2 * std::numbers::pi * std::max (400., bright * (1 - .7 * i / n)) / rate);
      a += k * (noise() - a); b += k * (a - b);
      d[(size_t) i] = (float) (b * std::exp (-fall * i) * std::min (1., i / (rise * rate)));
    }
    // the first echoes off the walls, at different times on each side
    if (! plate) {
      const double far = small ? 1 : 2.6, level = std::sqrt (k) * (small ? 1.6 : .9);
      int j = 0;
      for (const double ms : { 3.1, 5.3, 7.9, 11.7, 14.9, 19.3, 24.1 }) {
        const int at = (int) whole ((ms + c * (1.3 + j * .37)) * far / 1000 * rate);
        if (at < n) d[(size_t) at] = (float) (d[(size_t) at] + level * std::pow (.8, j) * (j % 2 ? -1 : 1));
        j++;
      }
    }
    for (int i = (int) std::floor (n * .9), e = n - i, j = i; j < n; j++) d[(size_t) j] = (float) (d[(size_t) j] * ((double) (n - j) / e));
    for (const double x : d) power += x * x / 2;
  }
  const double g = 1 / std::sqrt (power); // as loud as what goes in, whatever the size
  for (auto& d : out->sides) for (auto& x : d) x = (float) (x * g);
  return out;
}

class Reverb final : public ParamEffect {
public:
  Reverb (Hand& h, const daw::Effect& saved) : ParamEffect (h, saved),
    through (gain (1)), send (gain (0)), wait (wide (.25)), cut (filter (Biquad::Type::highpass, 350, -3)), rooms (h, false) {
    body.connect (through).connect (wet);
    body.connect (wait).connect (cut).connect (rooms.input);
    // width: how much each side of the room is mixed into the other
    auto& split = ctx.make<Splitter>();
    auto& join = ctx.make<Merger>();
    rooms.output.sides (2);
    rooms.output.connect (split);
    for (int i = 0; i < 2; i++) {
      same[(size_t) i] = &gain (1); cross[(size_t) i] = &gain (0);
      split.connect (*same[(size_t) i], i); same[(size_t) i]->connect (join, 0, i);
      split.connect (*cross[(size_t) i], i); cross[(size_t) i]->connect (join, 0, 1 - i);
    }
    join.connect (send).connect (wet);
  }
  bool active() const override { return on && p["mix"] > 0; }
  bool widens() const override { return engaged(); }
  double tail() const override { return p["predelay"] + p["decay"] * 1.1 + .1; }

  void apply() override {
    const double m = p["mix"], x = (1 - p["width"]) / 2;
    aim (through.gain, std::min (1., 2 - 2 * m)); // dry stays full up to half way
    aim (send.gain, std::min (1., 2 * m));
    aim (wait.time, p["predelay"]);
    aim (cut.frequency, p["lowCut"]);
    for (size_t i = 0; i < 2; i++) { aim (same[i]->gain, 1 - x); aim (cross[i]->gain, x); }
    const Shape now { p.text ("kind"), p["decay"], p["bright"] };
    if (now == shape) return;
    shape = now;
    rooms.change (room (ctx.rate, now.kind, now.decay, now.bright));
  }

private:
  struct Shape { std::string kind; double decay = 0, bright = 0; bool operator== (const Shape&) const = default; } shape;
  Gain &through, &send;
  DelayLine& wait;
  Biquad& cut;
  Rooms rooms;
  std::array<Gain*, 2> same, cross;
};

} // namespace
SamplePtr roomOf (const Settings& p, double rate) { return room (rate, p.text ("kind"), p["decay"], p["bright"]); }
std::unique_ptr<Effect> makeReverb (Hand& h, const daw::Effect& e) { return std::make_unique<Reverb> (h, e); }
} // namespace daw::fx
