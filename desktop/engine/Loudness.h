#pragma once
/* How loud something is, as streaming services measure it (ITU-R BS.1770, in LUFS), and a finished mix brought to a chosen loudness with a limiter
   that keeps the peaks, also those between two samples, under a ceiling: src/loudness.js. */
#include <cmath>
#include <functional>
#include <limits>
#include <span>
#include <vector>

namespace daw {

/* A finished sound in memory. */
struct Mix { std::vector<float> l, r; double rate = 44100; };

/* How loud a sound is while it plays: put it through this, and the mean of the squares of both sides is what `lufs` is for. */
class Ear {
public:
  explicit Ear (double rate);
  double add (double l, double r); // the square of one sample, both sides together
  static double lufs (double power) { return power > 0 ? -.691 + 10 * std::log10 (power) : -std::numeric_limits<double>::infinity(); }
private:
  double b[3], a[2], c[2], x[2][2] {}, y[2][2] {}, z[2][2] {};
};

/* Of all of it, without the quiet parts. Minus infinity for silence. `gain` is an optional curve to put on it first, and `k` a fixed gain. */
double loudness (const Mix&, double k = 1, std::span<const float> gain = {});
/* The highest peak, counting what lies between the samples. */
double truePeak (const Mix&);

struct Mastered { double lufs = 0, peak = 0, limited = 0; bool isShort = false; }; // `limited`: decibels that the limiter took off at most; `isShort`: the goal would have taken more
/* Makes a mix as loud as `lufs`, with no peak over `ceiling` decibels. `progress` goes from 0 to 1, and returning false ends it, with a runtime_error. */
Mastered master (Mix&, double lufs, double ceiling = -1, const std::function<bool (double)>& progress = {});

} // namespace daw
