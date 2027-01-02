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
/* About how much of a band is heard in a part of the sound. */
double shareOf (Band::Place band, Band::Place part);
/* What all bands that are on do together in a part of the sound, in decibels. `add` is what comes on top of the gain of each now. */
double bandsDb (const Bands&, double rate, double f, Band::Place part = Band::Place::both, const std::array<double, BANDS>* add = nullptr);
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


/* Phaser, flanger and chorus: how often their wave goes round in a second, and where it is. */
double sweepHz (const Settings&, double beat);
double sweepWave (const Settings&, double turns);
/* Where a phaser (hertz) or a flanger (seconds) is then, and what that does to a frequency, in decibels. */
double sweptTo (const Settings&, double turns);
double sweptDb (const Settings&, double f, double at);

/* The Envelope Filter: one filter or some side by side, each with a `q` and a place in `times` for every stage, as its blocks want them. How far a level opens
   it, from 0 to 1. And what it does to a frequency when it is `place` of the way open and `octaves` off to one side, in decibels, without Drive. */
struct WahFilter { audio::Biquad::Type type; double rest, open; std::vector<double> q; double gain, boost = 0; std::array<double, 2> times { 1, 1 }; };
std::vector<WahFilter> wahFilters (const Settings&);
double wahReach (const Settings&, double level);
double wahDb (const Settings&, const std::vector<WahFilter>&, double f, double place, double octaves, double rate);

/* Seconds between the repeats of a delay, left and right, or how long a step is. A sound sent to one side: what reaches that side and the other. */
extern const std::array<double, 14> DELAY_NOTES; // quarter notes
std::array<double, 2> delayTimes (const Settings&, double beat);
std::array<double, 2> delaySides (const Settings&);

/* The carrier of a ring modulator on each side, and the wave that sweeps it. Hertz. And what a tone turns into. */
struct RingPace { double left, right, rate, swing; };
RingPace ringPace (const Settings&, double beat);
std::vector<double> ringTurns (const Settings&, double f, double carrier, bool right);

/* Distortion: the filters before the bends and after them in decibels, one sample through the bends, a whole wave through them, and the gain before the first. */
struct Crunch { Curve before, after, still; std::function<std::vector<double> (std::vector<double>)> bent; double push; };
Crunch crunch (const Settings&, double rate);

/* The Advanced Reverb: the wait and the length of a room that is cut off, how long a frequency rings (seconds), how much of that is by its six points, its
   equalizer (decibels), and the room itself. */
extern const std::array<double, 13> SPACE_NOTES; // quarter notes
struct SpaceTimes { double wait, hold; };
SpaceTimes spaceTimes (const Settings&, double beat);
Curve spaceDecay (const Settings&);
Curve spaceBands (const Settings&);
Curve spaceEq (const Settings&, bool side, double rate);
audio::SamplePtr spaceRoom (const Settings&, double beat, double rate);

/* By how many degrees Phase Control turns a frequency. */
double phaseTurn (const Settings&, double f);

/* A band of Width: its lowest and highest frequency, and what it does with All in it. */
struct WideBand { double low, high, width, spread, pan; };
WideBand wideBand (const Settings&, int n);

} // namespace daw::fx
