#pragma once
/* The whole mix, ready to play: every track and bus with its blocks, gains and delays, in an order in which each comes after what plays
   into it. It is made from a project and does not change after that; when the project does, another one is made and takes its place.

     blocks → what holds it back → effects → pan → fader → what lines it up → mute → the next bus, or the master

   Several threads can work on one block of sound. Each track adds up what comes in in the same order whoever is faster, so the result
   is the same to the last bit with one core or eight. */
#include "Automation.h"
#include "Crew.h"
#include "Sounds.h"

#include <functional>
#include <map>

namespace daw {

using SoundMap = std::map<std::string, std::shared_ptr<Sound>>; // by the id that blocks name

/* Two sides of sound. While `silent`, what is in them means nothing. */
struct Stereo {
  std::vector<float> l, r;
  bool silent = true;
  void size (int n) { l.resize ((size_t) n); r.resize ((size_t) n); }
  void add (const Stereo&, int n);
};

/* Holds sound back by whole samples. */
class Delay {
public:
  explicit Delay (int64_t samples = 0) : ring ((size_t) samples * 2), length ((int) samples), quiet (samples) {}
  void run (Stereo&, int n);
  void clear() { std::fill (ring.begin(), ring.end(), 0.f); quiet = length; }
  int samples() const { return length; }
private:
  std::vector<float> ring;
  int length, at = 0;
  int64_t quiet; // for how many samples nothing has come in
};

/* When sound arrives everywhere, so that what is late because of its effects lines up with the rest: Engine.route in src/core.js. */
struct Route {
  struct Way { int64_t held = 0, latency = 0, align = 0, arrive = 0; std::vector<int64_t> sends; }; // samples. `latency` is that of the effects
  std::vector<Way> channels;
  Way master;
  int64_t latency = 0; // of the whole mix
  Route (const Project&, double rate);
};

/* What can be heard, after everybody's mute and solo. */
struct Gates {
  struct Gate { bool open = true, wanted = true; std::vector<bool> sends; }; // `wanted`: it comes through to the master
  std::vector<Gate> channels;
  explicit Gates (const Project&);
};

class Graph : private Job {
public:
  /* `from` is where in the song an export begins, which decides how some times are rounded. */
  Graph (const Project&, const SoundMap&, double rate, int maxBlock, double from = 0, double until = FOREVER);
  ~Graph() override;

  const double rate;
  const int maxBlock;
  int64_t latency() const { return route.latency; }
  int64_t arrival (int channel) const { return route.channels[(size_t) channel].arrive; }

  /* Renders `n` samples, which are one or more stretches of the song. With `wait` it reads what is not in memory, and otherwise leaves it out. */
  void process (const Stretch* stretches, int count, int n, Crew* = nullptr, bool wait = false) noexcept;
  const Stereo& mix() const;
  /* A track or bus alone, as it plays into the next stage. */
  const Stereo& channel (int) const;
  /* For playing from somewhere else: nothing of what came before is heard any more. */
  void clear();
  /* How often a piece of a long sound was not there in time. */
  int gaps() const { return missed; }

  /* Calls `fn` for every piece of a long sound that is played between two times in the song. */
  void pieces (double from, double to, const std::function<void (Sound&, int)>& fn) const;
  const std::vector<std::shared_ptr<Sound>>& streams() const { return streamed; }

private:
  struct Node;
  void work() noexcept override;
  void render (Node&) noexcept;
  void play (Node&, const Stretch&) noexcept;

  const Route route;
  std::vector<std::unique_ptr<Node>> nodes; // in the order of the project's channels, and the master last
  std::vector<Node*> order;                 // those that are heard
  std::vector<std::shared_ptr<Sound>> streamed;
  const Stretch* stretches = nullptr;
  int count = 0, size = 0;
  bool wait = false;
  std::atomic<int> next { 0 }, missed { 0 };
};

} // namespace daw
