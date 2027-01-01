#pragma once
/* How well two sounds go together, and what would bring one in line with the other: DAW.Compare in src/phase.js. */
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace daw::fx {

/* For each frequency: how strong both sounds are, and how they go together. The angle of `c` and `s` is how far the first is ahead. */
struct Sums {
  explicit Sums (size_t n = 0) : a (n / 2), b (n / 2), c (n / 2), s (n / 2) {}
  std::vector<float> a, b, c, s;
  void fade (float keep) { for (auto* x : { &a, &b, &c, &s }) for (auto& v : *x) v *= keep; }
};
/* Adds one look at `n` samples of two sounds. */
void compare (const float* a, const float* b, size_t n, Sums&);

struct Together { double f, a = 0, b = 0, c = 0, s = 0; };
constexpr int SIXTHS = 58; // of an octave, from 25 Hz to 20 kHz
std::vector<Together> togetherness (const Sums&, double rate);

/* What brings the first in line with the second: milliseconds, and whether it has to be turned over. `match` is how much of it goes along with the other
   then, and `alike` how much could if every frequency were turned to fit, both 0 to 1. `fit` finds those turns, as settings of Phase Control. */
struct Fitting { double delay = 0; bool flip = false; double alike = 0, match = 0; std::function<std::map<std::string, double>()> fit; };
std::optional<Fitting> solve (const Sums&, double rate); // nothing if there is no sound

} // namespace daw::fx
