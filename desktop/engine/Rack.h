#pragma once
/* The part of a strip that is made of audio blocks: its instrument and its effects. The rest of it, which is only gains and delays, is in Graph.

     what comes in, and the instrument → what holds it back → effects → tap → pan and fader, in Graph

   A rack has a clock of its own, which begins LEAD seconds before the song does, so that gains and filters have settled by then. It is used
   from two sides (see audio/Node.h): whoever plans ahead hands over what changes, and the sound's thread makes the sound. */
#include "Lanes.h"
#include "Sounds.h"
#include "effects/Effect.h"
#include "instruments/Instrument.h"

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

class Rack {
public:
  /* `channel` is a place in the project, or -1 for the master. `held` is what holds it back, in samples, and `waits` says how much longer the
     sound of another track has to wait to be in time for an effect of this one. */
  using Waits = std::function<int64_t (size_t effect, const std::string& id)>;
  Rack (const Project&, int channel, double rate, int64_t held, const fx::Clock&, const Waits&, const inst::Files&);

  bool idle = false;    // there is nothing for it to do but to be late
  bool wide = false;    // a mono strip whose effects make stereo. It is folded before them, and not after, see Strip.sense
  bool works() const;   // whether an effects bus does anything with what is sent to it
  struct Ear { std::string id; audio::Inlet* inlet; };
  std::vector<Ear> ears; // the tracks that its effects react to
  std::vector<audio::Node*> ways; // where drums come out by themselves, for each of Channel::ways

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
  /* What such a turn has left to do until a time. Whoever turns has to call this over and over. */
  void hurry (int64_t frame) { hand.hurry ((double) frame / ctx.rate); }

  // ----- for the sound's thread
  /* Whole quanta. `sent` is what comes by way of sends, and may be missing. `heard` are the sounds for `ears`. The result is in `sound`, and `apart`
     gets what comes out at `ways`. */
  void run (Stereo& sound, const Stereo* sent, const Stereo* const* heard, Stereo* const* apart, int n, Glass* glass = nullptr) noexcept;
  bool has (Glass::Name effect) const { return std::ranges::find (names, effect) != names.end(); }

private:
  void place (double t, std::optional<double> onClock);
  struct Told { std::string group; std::vector<std::string> keys; };
  void move (const Line&, const Value&);
  void apply (const Told&);
  void on (const Hit&, double start);
  void sendOffs (double t);
  void sense();
  double when (double t) const;
  fx::Effect* effect (std::string_view group);
  bool widens() const;

  audio::Context ctx;
  fx::Hand hand;
  const fx::Clock clock;
  audio::Inlet &main, *aux = nullptr;
  audio::Gain *gate = nullptr, &input, &tap;
  struct Part { Effect saved; audio::Zone zone {}; }; // what each has been made from, and how far it is planned
  std::deque<Part> parts;
  audio::Zone doors;
  bool mono = false;
  std::vector<std::unique_ptr<fx::Effect>> effects;
  std::vector<Glass::Name> names;  // of each, for a glass
  Glass::Name own = 0;             // and of what comes into the first: the instrument, the keys, recordings
  std::vector<bool> adding;        // which of them bring something of their own, such as a reverb
  bool fx = false, shut = false;   // an effects bus, and whether nothing gets in
  std::vector<Line> lines;
  std::map<std::string, Value> now; // where automation has put each setting, by the id of its lane
  std::map<std::string, double> sent;
  double entered = 0;
  std::vector<Pass> passes;

  std::string type;                // of the instrument
  std::unique_ptr<inst::Instrument> player;
  std::vector<NoteBlock> blocks;
  std::vector<Hit> notes;          // all of them, the first ones first
  struct Off { double at; int note; inst::How how; std::string slot; };
  std::vector<Off> offs;           // the ends of those that are held now
};

} // namespace daw
