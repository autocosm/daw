#pragma once
/* The whole mix, ready to play: every track and bus with its blocks, gains and delays, in an order in which each comes after what plays
   into it. It is made from a project and a place in the song to play from, and is used once. When the project changes, or plays from
   somewhere else, another one is made and takes its place.

     blocks and notes → what holds it back → effects → pan → fader → what lines it up → mute → the next bus, or the master

   What is made of audio blocks, which are the instruments and effects, is in the racks (Rack.h). Everything else is here.

   Several threads can work on one block of sound. Each track adds up what comes in in the same order whoever is faster, so the result
   is the same to the last bit with one core or eight. */
#include "Automation.h"
#include "Crew.h"
#include "Rack.h"

#include <functional>
#include <map>

namespace daw {

using SoundMap = std::map<std::string, std::shared_ptr<Sound>>; // by the id that blocks name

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
  struct Way {
    int64_t held = 0, latency = 0, align = 0, arrive = 0; // samples. `latency` is that of the effects
    std::vector<int64_t> sends, ways;
    std::vector<std::map<std::string, int64_t>> waits; // for each effect, how long the sound of a track that it reacts to has to wait
  };
  std::vector<Way> channels;
  Way master;
  int64_t latency = 0; // of the whole mix
  Route (const Project&, double rate);
};

/* What can be heard, after everybody's mute and solo. */
struct Gates {
  struct Gate { bool open = true, wanted = true; std::vector<bool> sends, ways; }; // `wanted`: it comes through to the master
  std::vector<Gate> channels;
  explicit Gates (const Project&);
};

/* The sounds of a project for an instrument, each all in one piece. */
inst::Files filesOf (const SoundMap&);

class Graph : private Job {
public:
  /* It plays from the time `from`, which decides how some times are rounded. What automation does from `until` on is left out. */
  Graph (const Project&, const SoundMap&, double rate, int maxBlock, double from = 0, double until = FOREVER);
  ~Graph() override;

  const double rate;
  /* The most samples at a time. It is a single quantum when tracks react to each other, so that what comes late is late by as much whatever else happens. */
  int maxBlock;
  int64_t latency() const { return route.latency; }
  int64_t arrival (int channel) const { return route.channels[(size_t) channel].arrive; }

  /* What is made of audio blocks, for whoever plans ahead. */
  const std::vector<Rack*>& racks() const { return built; }

  /* Renders `n` samples in whole quanta, which are one or more stretches of the song. With `wait` it reads what is not in memory, and otherwise leaves it out. */
  void process (const Stretch* stretches, int count, int n, Crew* = nullptr, bool wait = false) noexcept;
  const Stereo& mix() const;

  /* Moves the levels of strips while it plays, which is heard at once. What a lane moves stays with the lane. False if it takes a new graph, as
     when something is to be heard that this one has left out. Not for the sound's thread, and one at a time. `now`: without a slope, before it plays. */
  bool steer (const Levels&, bool now = false);
  /* Turns the settings of an effect, for whoever plans ahead, at a time of the racks' clock. False if it takes a new graph. */
  bool turn (const Turned&, int64_t frame);
  /* Something more that goes into a strip before its effects, until all of that is taken away. For the thread that calls `process`. */
  void lend (std::string_view id, const Stereo&) noexcept;
  void take() noexcept;
  /* The loudest sample of each side that a strip has played since the last call, after its fader. `id` is empty for the master. */
  std::pair<float, float> peak (std::string_view id);
  /* How many seconds the processor has worked on a strip since the last call, its instruments and effects with it. */
  double worked (std::string_view id);
  /* A track or bus alone, as it plays into the next stage. */
  const Stereo& channel (int) const;
  /* Where to show what one effect does, or nullptr. For the thread that calls `process`, before it does. */
  Glass* glass = nullptr;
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
  const double begun;                       // where in the song it plays from
  Project bones;                            // the strips alone, to find out what can be heard
  Gates gates;
  std::vector<std::unique_ptr<Node>> nodes; // in the order of the project's channels, and the master last
  std::vector<Node*> order;                 // those that are heard, or that an effect reacts to
  std::vector<Node*> round;                 // those that an effect reacts to before they are done, so that it gets what they had a quantum ago
  std::vector<Rack*> built;
  std::vector<std::shared_ptr<Sound>> streamed;
  const Stretch* stretches = nullptr;
  int count = 0, size = 0;
  bool wait = false;
  std::atomic<int> next { 0 }, missed { 0 };
};

} // namespace daw
