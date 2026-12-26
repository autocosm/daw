#pragma once
/* A graph of audio blocks, as the Web Audio API has it, and the rules by which sound goes through it: how many sides it has, how the sides
   are folded or spread, and when a block may rest because nothing comes in. Ported from Chromium. See LICENSE.chromium.

   Two sides use it. The builder makes blocks, wires them and writes their timelines, ahead of time and with all the memory it wants. The
   sound's thread only calls `render` and takes no memory, waits for nobody and frees nothing. What the builder does to blocks that play
   already goes over in batches, each of which takes effect at one exact quantum, so that playing gives the same sound as an export.

   The builder is ahead of the sound by a second or so. A knob that somebody turns has to be heard sooner, so what belongs to it can be changed at
   an earlier time than the rest, in a rush: see Context::rush. */
#include "Param.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <utility>

namespace daw::audio {

/* One quantum of sound. While `silent` everything in it is 0. */
struct Bus {
  explicit Bus (int sides = 2) : most (sides), data ((size_t) (sides * QUANTUM)) {}
  int most, count = 1;
  bool silent = true;
  std::vector<float> data;
  float* side (int i) { return data.data() + i * QUANTUM; }
  const float* side (int i) const { return data.data() + i * QUANTUM; }
  void zero() { if (! silent) { std::fill (data.begin(), data.end(), 0.f); silent = true; } }
  void add (const Bus&, bool discrete); // spreads or folds what comes in to the sides that are here
};

/* A cable from one block to an input, or to a setting, of another one. */
struct Link {
  Node* from; int output;
  Node* to; int input; Param* param; // one of the two
  Link *next = nullptr, *last = nullptr;
  bool in = false;
  void add (float* values, int n); // to a setting
  Link*& head();
};

class Context;

class Node {
public:
  Node (Context&, int inputs, int outputs, int sides = 2);
  virtual ~Node();
  Node (const Node&) = delete;
  Node& operator= (const Node&) = delete;

  // ----- for the builder
  Node& connect (Node& to, int output = 0, int input = 0); // returns `to`, so that they can be written in a row
  void connect (Param&, int output = 0);
  void disconnect();              // all that goes out
  void disconnect (const Node& to);
  void disconnect (const Param& to);
  enum class Sides { max, clamped, exact };
  void sides (int n, Sides how = Sides::exact) { wantedSides = n; rule = how; } // channelCount and channelCountMode
  bool discrete = false;          // channelInterpretation
  Context& context() const { return ctx; }

  // ----- for the sound's thread
  Bus& pull (int output = 0);
  virtual void clear();           // forgets all sound

protected:
  virtual void process() = 0;                    // from `in` to `out`
  virtual void rest() {}                         // nothing comes in or out: only moves the settings on
  virtual void reshape (int sides) { for (auto& b : out) b.count = sides; } // the first input has another number of sides now
  virtual double tail() const { return 0; }      // seconds that it sounds on
  virtual double latency() const { return 0; }
  virtual bool asleep() const;                   // whether silence in means silence out
  void own (Param& p) { p.owner = this; }

  struct Input { Link* links = nullptr; Bus sum; Bus* bus = nullptr; bool any() const { return links != nullptr; } };
  Context& ctx;
  std::vector<Input> in;
  std::vector<Bus> out;
  int wantedSides = 2;
  Sides rule = Sides::max;

private:
  friend class Context; friend class Param; friend struct Link;
  void gather (Input&);
  std::vector<std::unique_ptr<Link>> cables; // that go out. The builder's
  std::vector<Node*> comers;                 // whose cables come in here, one for each. The builder's
  template <class F> void pullOut (F&&);
  int shape = 1;
  bool live = false;            // the sound's thread knows it
  int64_t done = -1;            // the quantum that it has worked out
  double heard = 0;             // seconds: when something came in last
};

/* Some blocks that nothing outside of them changes, such as those of one effect, and the time that they have been changed up to, in samples. */
struct Zone { int64_t last = 0; };

/* Everything that belongs together, such as the voices of one note, and goes together. */
using Group = std::vector<std::unique_ptr<Node>>;

class Context {
public:
  explicit Context (double rate);
  ~Context();
  const double rate;

  // ----- for the builder
  /* The time from which on what is done now counts. */
  double now() const { return (double) at / rate; }
  void setNow (int64_t frame);  // never back
  template <class T, class... A> T& make (A&&... a) {
    auto x = std::make_unique<T> (*this, std::forward<A> (a)...);
    T& r = *x;
    fresh.push_back (&r);
    (group ? *group : nodes).push_back (std::move (x));
    return r;
  }
  Group* group = nullptr;       // where new blocks go, or nullptr for those that stay
  void retire (Group&&);        // unwires them and throws them away, once the sound's thread has let go of them
  void run (const Node&, std::function<void()>); // now, if nobody plays the block yet, and otherwise with the next batch
  Zone* zone = nullptr;         // whose blocks are changed now, if anybody asks
  /* Changes the blocks of a zone at a time that has been planned already. If they have been changed at a later one, this comes after it, in the
     usual order, and it is heard a little later. False then. */
  bool rush (Zone&, int64_t frame, const std::function<void()>&);
  bool rushing() const { return hurried; }
  void commit();                // hands over what has been done since the last time
  void sweep();                 // frees what has come back

  // ----- for the sound's thread
  int64_t frame() const { return current; }
  void begin();                 // a new quantum. What has to change does so now
  void end() { current += QUANTUM; }
  void clear();                 // forgets all sound
  Trash trash;

private:
  friend class Node;
  struct Batch { int64_t frame; std::vector<std::function<void()>> work; std::vector<Group> dead; Batch* next = nullptr; Event* trash = nullptr; };
  void push (std::function<void()>);
  int64_t at = 0;
  bool hurried = false;
  Group nodes;
  std::vector<Node*> fresh;
  std::unique_ptr<Batch> batch;
  // on the way over and back
  std::atomic<Batch*> coming { nullptr }, back { nullptr };
  Batch *waiting = nullptr, *newest = nullptr;
  int64_t current = 0;
};

/* While this is there, new blocks go to a group. */
class Gather {
public:
  Gather (Context& c, Group& g) : ctx (c), was (c.group) { ctx.group = &g; }
  ~Gather() { ctx.group = was; }
  Gather (const Gather&) = delete;
private:
  Context& ctx;
  Group* const was;
};

} // namespace daw::audio
