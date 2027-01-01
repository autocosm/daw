#pragma once
/* The part of a strip that is made of audio blocks: its instrument and its effects. The rest of it, which is only gains and delays, is in Graph.

     what comes in, and the instrument → what holds it back → effects → tap → pan and fader, in Graph

   A rack has a clock of its own, which begins LEAD seconds before the song does, so that gains and filters have settled by then. It is used
   from two sides (see audio/Node.h): whoever plans ahead hands over what changes, and the sound's thread makes the sound. */
#include "Kit.h"
#include "Sounds.h"

#include <deque>

namespace daw {

/* Two sides of sound. While `silent`, what is in them means nothing. */
struct Stereo {
  std::vector<float> l, r;
  bool silent = true;
  void size (int n) { l.resize ((size_t) n); r.resize ((size_t) n); }
  void add (const Stereo&, int n);
};

/* A stretch of the song that is played without a jump: Transport.pass. It begins at `song`, when the clock of the racks is at `clock`, and
   goes on until `end`, where it jumps back to `again`. All in samples. */
struct Pass {
  int64_t clock = 0, song = 0, end = INT64_MAX, again = 0, round = 0;
  double until = FOREVER; // the end in seconds, as the project has it
};

/* When sound arrives at a strip, and how long everything in it has to wait, in samples. See Route in Graph.h. */
struct Timing {
  int64_t held = 0, latency = 0, align = 0, arrive = 0; // `held` is what holds it back before its effects, and `latency` that of those
  std::vector<int64_t> sends, ways;
  using Waits = std::map<std::string, int64_t>;
  std::vector<Waits> waits;  // for each effect, how long the sound of a strip or drum that it reacts to has to wait
  int64_t lag = 0;           // what the effects on its single drums take
  struct Drum : Kit::Timing { std::vector<Waits> waits; };
  std::vector<Drum> drums;
};

class Rack {
public:
  /* `channel` is a place in the project, or -1 for the master. */
  Rack (const Project&, int channel, double rate, const Timing&, const fx::Clock&, const inst::Files&);

  bool idle = false;    // there is nothing for it to do but to be late
  bool wide = false;    // a mono strip whose effects make stereo. It is folded before them, and not after, see Strip.sense
  bool works() const;   // whether an effects bus does anything with what is sent to it
  struct Ear { Project::Place place; audio::Inlet* inlet; };
  std::vector<Ear> ears; // the other strips and their drums that its effects react to
  std::vector<audio::Node*> ways; // where drums come out by themselves, for each of Channel::ways, and then those that somebody else reacts to,
  audio::Node* tap (size_t drum) const { return kit ? kit->tap (drum) : nullptr; } // which add this
  /* The loudest sample of each side that a drum has played since the last call, after its volume. */
  std::pair<float, float> peak (size_t drum);

  // ----- for whoever plans ahead. Times are those in the song
  void begin (double from);        // before anything else
  void enter (const Pass&);        // what follows is in this pass
  void plan (double from, double to);
  void leave (double at);          // the pass ends there
  /* Goes on to a time of the clock, in samples, and does what has to be done until then. */
  void advance (int64_t frame);
  void commit() { ctx.commit(); }
  /* Turns the settings of an effect at a time of the clock which may be planned already, so that it is heard at once. False if that takes a new rack. */
  bool turn (const Effect& to, int64_t frame);
  /* The same for the volume and the pan of a drum. What a lane moves stays with the lane. */
  void turn (const std::string& drum, double volume, double pan, int64_t frame);
  /* What such a turn has left to do until a time. Whoever turns has to call this over and over. */
  void hurry (int64_t frame) { hand.hurry ((double) frame / ctx.rate); }

  // ----- for the sound's thread
  /* Whole quanta. `sent` is what comes by way of sends, and may be missing. `heard` are the sounds for `ears`. The result is in `sound`, and `apart`
     gets what comes out at `ways`. */
  void run (Stereo& sound, const Stereo* sent, const Stereo* const* heard, Stereo* const* apart, int n, Glass* glass = nullptr) noexcept;
  bool has (Glass::Name effect) const { return std::ranges::find (links, effect, &Link::name) != links.end(); }

private:
  void place (double t, std::optional<double> onClock);
  struct Told { std::string group; std::vector<std::string> keys; };
  void move (const Line&, const Value&);
  void apply (const Told&);
  void on (const Hit&, double start);
  void sendOffs (double t);
  void sense();
  double when (double t) const;
  Link* link (std::string_view group);
  bool widens() const;

  audio::Context ctx;
  fx::Hand hand;
  const fx::Clock clock;
  audio::Inlet &main, *aux = nullptr;
  audio::Gain *gate = nullptr, &input, &end;
  audio::Zone doors;
  bool mono = false;
  Links links;                     // all effects: first those of single drums,
  size_t first = 0;                // and from here on those of the strip
  Glass::Name own = 0;             // for a glass, what comes into the first of these: the instrument, the keys, recordings
  bool fx = false, shut = false;   // an effects bus, and whether nothing gets in
  std::vector<Line> lines;
  std::map<std::string, Value> now; // where automation has put each setting, by the id of its lane
  std::map<std::string, double> sent;
  double entered = 0;
  std::vector<Pass> passes;

  std::string type;                // of the instrument
  std::unique_ptr<inst::Instrument> player;
  std::unique_ptr<Kit> kit;        // of a drum machine
  struct Meter { audio::Node* node; std::atomic<float> peaks[2] { 0, 0 }; };
  std::deque<Meter> meters;        // one for each of its drums
  std::vector<NoteBlock> blocks;
  std::vector<Hit> notes;          // all of them, the first ones first
  struct Off { double at; int note; inst::How how; std::string slot; };
  std::vector<Off> offs;           // the ends of those that are held now
};

} // namespace daw
