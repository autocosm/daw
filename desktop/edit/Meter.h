#pragma once
/* Time signatures: where bars and beats fall in the song. Ported from src/meter.js. Bars, beats and `bar` are counted from 0, and the tempo
   counts quarter notes. Changes are kept by bar and blocks by time, so a new signature moves the bar lines and leaves the music where it is. */
#include <string>
#include <vector>

namespace daw::edit {

/* A time signature from the start of a bar until the next one. */
struct Sign {
  std::string id;
  int bar = 0, beats = 4, unit = 4;
  bool operator== (const Sign& x) const { return bar == x.bar && beats == x.beats && unit == x.unit; }
  std::string text() const { return std::to_string (beats) + "/" + std::to_string (unit); }
};

class Meter {
public:
  static constexpr int MOST = 32; // beats in a bar
  static constexpr int UNITS[] { 2, 4, 8, 16 };
  /* A list without anything impossible, in order, that begins at bar 0. */
  static std::vector<Sign> clean (std::vector<Sign>);

  Meter (const std::vector<Sign>&, double bpm);

  struct Span : Sign { double beat = 0, len = 0, t = 0, end = 0; }; // seconds: of a beat and of a bar, and from where to where it counts
  std::vector<Span> spans;
  const Span& at (double t) const;

  struct Where { int bar, beat; double part, start; const Span* span; }; // `part`: how far through the beat; `start`: of the bar
  Where where (double t) const;
  std::string say (double t) const; // "Bar 5, beat 2.25"
  double timeOf (int bar) const;
  int barNear (double t) const;
  double barAfter (double t) const; // the first bar line at or after it

  /* The smallest musical step of at least `least` seconds: a part of a bar, or a number of whole bars. */
  double step (const Span&, double least) const;
  struct Line { double t; int bar, beat, level; }; // level 2 on a bar line, 1 on a beat, 0 between
  std::vector<Line> lines (double from, double to, double least) const;
  /* The nearest line of the grid, or with `down` the last one. */
  double snap (double t, double least, bool down = false) const;

private:
  double quarter;
};

} // namespace daw::edit
