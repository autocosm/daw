#pragma once
/* What effects do to a sound, as numbers to draw: the curves that the pictures of the app show. They come from the same places as the sound. */
#include "../audio/Node.h"
#include "../audio/Blocks.h"
#include "Eq.h"
#include "Parts.h"

#include <array>
#include <functional>

namespace daw::fx {

using Curve = std::function<double (double)>;

/* What a band of the EQ does to a frequency, in decibels, with `add` on top of its gain. */
double bandDb (const Band&, double rate, double f, double add = 0);
/* What the sliders of the Graphic EQ do together, and by how much all of it is turned to stay as loud. */
struct GraphicCurve { Curve dB; double evened = 0; };
GraphicCurve graphicCurve (const Settings&, double rate);
/* The level that comes out of a compressor, in decibels. */
double compressed (const Settings&, double level);
/* Saturation, from one sample to another. */
Curve saturated (const Settings&);
/* The room of the simple reverb. */
audio::SamplePtr roomOf (const Settings&, double rate);
/* What a Gain Stage sends from left to left, left to right, right to left and right to right. */
std::array<double, 4> sidesOf (const Settings&);

/* What a band of the Multiband does to a level, in decibels. Between `lo` and `hi` its gain changes. */
struct Law {
  double way, slope, lo, hi, threshold, knee, size, sign; // `way`: 1 if it works above the threshold, -1 below it
  double out (double level) const;
};
std::optional<Law> bandLaw (const Settings&, int n); // nothing if the band never does anything
/* The level of a list of frequencies while band n is turned by `gains[n]` decibels. */
std::function<double (const std::array<double, 7>& gains, size_t i)> bandsCurve (const Settings&, double rate, const std::vector<double>& frequencies);

} // namespace daw::fx
