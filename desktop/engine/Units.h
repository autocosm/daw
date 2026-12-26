#pragma once
/* Decibels, places between left and right, and times, as the Chrome version counts them (src/core.js). */
#include <cmath>
#include <cstdint>
#include <numbers>

namespace daw {

inline constexpr double OFF = -60; // decibels: a fader at its lowest place is off

inline double gainOf (double dB) { return dB <= OFF ? 0.0 : std::pow (10.0, dB / 20); }
inline double levelOf (double gain) { return gain > .001 ? 20 * std::log10 (gain) : OFF; }

/* To the nearest whole number, and halves up, also below zero: JavaScript's Math.round. */
inline double whole (double x) { const double f = std::floor (x); return x - f >= .5 ? f + 1 : f; }

/* Songs are timed in seconds, and sound starts on whole samples. The Chrome version renders a song LEAD seconds into its clock and
   rounds there, so a time that falls right between two samples goes to the same side only if the sum is done the same way. `from` is
   where in the song playing began. */
inline constexpr double LEAD = .3;
inline int64_t frameOf (double seconds, double rate, double from = 0) { return (int64_t) whole ((LEAD + seconds - from) * rate) - (int64_t) whole (LEAD * rate) + (int64_t) whole (from * rate); }

struct Matrix { double ll = 1, rl = 0, lr = 0, rr = 1; };

/* What a strip has besides its effects. `left` and `right` are where the two sides of a stereo strip go, from -1 to 1. With `split`
   each side has a level of its own, `trimL` and `trimR` decibels below `volume`, and `base` keeps the loudness of when it was split. */
struct Strip {
  double volume = 0, pan = 0, left = -1, right = 1, trimL = 0, trimR = 0, base = 1;
  bool stereo = true, split = false, mute = false, solo = false;
  bool operator== (const Strip&) const = default;

  /* A mono strip with stereo in it: the sound itself stays where `pan` puts it, and the sides spread out evenly around that. */
  Strip widened() const { Strip s = *this; const double room = 1 - std::abs (pan); s.stereo = true; s.split = false; s.left = pan - room; s.right = pan + room; return s; }

  /* L' = ll L + rl R and R' = lr L + rr R. What both sides have in common stays equally loud wherever they are put. */
  Matrix matrix() const {
    struct Place { double l, r; };
    const auto place = [] (double p) { const double at = (p + 1) * std::numbers::pi / 4; return Place { std::cos (at), std::sin (at) }; };
    const Place a = place (stereo ? left : pan), b = place (stereo ? right : pan);
    const bool apart = stereo && split;
    const double k = apart ? base : std::numbers::sqrt2 / std::hypot (a.l + b.l, a.r + b.r);
    const double l = apart ? k * std::pow (10.0, trimL / 20) : k, r = apart ? k * std::pow (10.0, trimR / 20) : k;
    return { a.l * l, b.l * r, a.r * l, b.r * r };
  }
};

} // namespace daw
