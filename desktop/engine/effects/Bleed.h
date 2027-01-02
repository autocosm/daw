#pragma once
/* What De-Bleed learns before it can work: how the other microphone's sound arrives in this one: src/debleed-learn.js, and the filter that is made of it. */
#include "../Project.h"
#include "Ducker.h"
#include "Parts.h"

#include <functional>

namespace daw::fx {

inline constexpr double BLEED_EARLY = .02; // seconds that the bleed may come before the other sound

struct Bleed {
  double rate = 0;
  int refs = 1, sides = 1;     // sides of the other sound, and of this one
  BleedLevels first {}, left {}; // as it comes in, and after it was canceled in full
  double fall = 0, clean = 0;  // by how many decibels that makes it quieter, and seconds in which only the bleed was heard
  double arrive = 0, high = 0; // seconds after the other sound, and the largest value of the filter, or 0 if no filter helps
  std::vector<int16_t> data;
  bool operator== (const Bleed&) const = default;
  /* As a project keeps it, or nothing when something is missing. */
  static std::optional<Bleed> from (const Json&);
  /* The same of an effect, which has to react to a track. */
  static std::optional<Bleed> of (const Json& effect);
};

/* The filters of what was learned at a sample rate: for each side of this sound one for each side of the other. They begin `pre` samples before the other sound. */
struct BleedFilter { int pre = 0; std::vector<std::vector<std::vector<float>>> sides; double reach = 1; }; // `reach` is how much of it is left
BleedFilter bleedFilter (const Bleed&, double rate);
/* As Length and the range leave it. */
BleedFilter bleedCut (const BleedFilter&, const Bleed&, const Settings&, double rate);

/* Sensitivity and the points at a frequency, in decibels. */
double bleedShape (const Settings&, double f);
/* How loud the bleed is beside the other track at a frequency, in decibels: as it comes in, and with what Cancel leaves of it and the above on top. The second is nothing outside the range. */
struct BleedAt { double first; std::optional<double> now; };
BleedAt bleedAt (const Bleed&, const Settings&, double reach, double f);

/* Learns from two sounds of the same length. Nothing when the other one is silent. `progress` goes from 0 to 1, and returning false ends it with an exception. */
struct TwoSides { std::vector<float> l, r; };
std::optional<Json> learnBleed (const TwoSides& own, const TwoSides& other, double rate, const std::function<bool (double)>& progress = {});

} // namespace daw::fx
