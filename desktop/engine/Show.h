#pragma once
/* A project played from one place in the song on: the graph, the clock, and the plan. Exports, and what comes out of the speakers, are both made here,
   in the same steps, and so they are the same sound.

   Everything that begins or changes at a time is handed over a little ahead, in steps of STEP seconds, as the Chrome version does when it exports.
   Whoever plans calls `plan` until enough is ready, and whoever makes the sound calls `process` and never gets past what is planned. The two may be
   different threads. */
#include "Graph.h"

#include <array>

namespace daw {

struct ShowOptions {
  double until = FOREVER;        // where in the song it ends, for an export
  double silence = FOREVER;      // what automation does from here on is left out
  bool loop = false;             // goes round the loop of the project, or `range`, if it is before its end
  std::optional<std::pair<double, double>> range = {}; // seconds
};

class Show {
public:
  Show (const Project&, const SoundMap&, double rate, int maxBlock, double from = 0, const ShowOptions& = {});

  static constexpr double SHORTEST = .1; // seconds: a loop is no shorter
  Graph graph;

  // ----- for whoever plans
  void plan();
  /* The samples of sound that are ready to be made, counted from the first. */
  int64_t ready() const { return std::max<int64_t> (0, planned.load (std::memory_order_acquire) - lead); }

  /* Turns the settings of an effect so many samples after what has been made, however much is planned. False if that takes another show. */
  bool turn (const Turned&, int64_t after = 0);
  /* What is left of that. Call it before every `plan`, and many times a second. */
  void hurry (int64_t after = 0) { for (auto* rack : graph.racks()) rack->hurry (clock.load (std::memory_order_relaxed) + after); }

  // ----- for whoever makes the sound
  /* Whole quanta, and at most `graph.maxBlock` samples. Afterwards the graph has them. */
  void process (int n, Crew* = nullptr, bool wait = false) noexcept;
  /* The samples of sound that have been made. */
  int64_t made() const { return clock.load (std::memory_order_relaxed) - lead; }
  /* Where the song is, in samples, at one of them. */
  int64_t song (int64_t sample) const;
  /* The loop that it goes round, in seconds. Without one, its end is FOREVER. */
  std::pair<double, double> loop() const { return { loopStart, loopEnd }; }
  /* How many of the first samples come before the song: the quanta do not begin exactly with it. */
  int early() const { return begins; }

private:
  void warm();
  void schedule (double to);
  void add (const Pass&);

  const double rate;
  const ShowOptions options;
  const double loopStart, loopEnd;
  const int64_t lead;     // samples of the clock that go by in silence while everything settles, in whole quanta,
  const int begins;       // and those of the first quantum
  int64_t step = 0;       // how many have been planned
  double edge = 0;        // where in the song the plan ends
  std::atomic<int64_t> planned { 0 }, clock { 0 }; // both in samples of the clock
  std::array<Pass, 64> passes; // those that are being planned and played, over and over
  std::atomic<int64_t> count { 0 };
  int64_t at = 0;         // the pass that is playing
};

} // namespace daw
