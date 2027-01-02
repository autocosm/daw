#pragma once
/* Instruments: the sound sources of src/core.js. Each plays the notes of a track into `output`.

   A note is a small graph of audio blocks of its own. It is made a moment before it is heard, with all that it will do, and is thrown away
   once it has died away. What a person sets, or automation moves, goes to the notes that sound by way of `apply`. */
#include "../Catalog.h"
#include "../Lanes.h"
#include "../Notes.h"
#include "../Sounds.h"
#include "../effects/Effect.h"

#include <list>

namespace daw::inst {

using namespace audio;
using fx::Hand;
using audio::Source; // and not that of a file

inline double hzOf (double note) { return 440 * std::exp2 ((note - 69) / 12); }

/* What a note on the timeline says beyond its pitch. `into`: how far into it the song begins to play. */
struct How { std::string part; const Bend *bend = nullptr, *vol = nullptr; double into = 0; Wheels wheels {}; };

/* A note that sounds. */
class Voice {
public:
  explicit Voice (Hand& h) : hand (h), ctx (h.ctx) {}
  virtual ~Voice() = default;
  Voice (const Voice&) = delete;
  virtual void release (double t) = 0;
  virtual void kill (double t) = 0;               // at once
  virtual void bend (double, double) {}           // the wheel goes up to so many semitones away, from a time on
  virtual double over() const { return ends; }    // when it has died away
  virtual void retire() { ctx.retire (std::move (blocks)); }
  Hand& hand;
  Context& ctx;
  Group blocks;                    // all that belongs to it, and goes with it
  std::vector<Param*> pitches;     // what bends it, in hundredths of a semitone
  Node* wheel = nullptr;           // what the mod wheel moves, if there is something. Otherwise it is a vibrato
  double strength = 0;             // the velocity of its note
  std::string slot;                // notes that share one cut each other off
  int note = 0;
protected:
  Gain& gain (double v = 1) { return ctx.make<Gain> (v); }
  double ends = FOREVER;
private:
  friend class Instrument;
  size_t mark = 0;                 // its number in its instrument
  struct Lean { Node* into = nullptr; Param* curve = nullptr; } leans[2]; // of the bend and the mod wheel
};
using VoicePtr = std::shared_ptr<Voice>;

/* A new note, with all its blocks in a group of their own. */
template <class V, class... A> std::shared_ptr<V> born (Hand& hand, A&&... a) {
  Group all;
  std::shared_ptr<V> v;
  { const Gather gather (hand.ctx, all); v = std::make_shared<V> (hand, std::forward<A> (a)...); }
  std::ranges::move (v->blocks, std::back_inserter (all));
  v->blocks = std::move (all);
  return v;
}

class Instrument {
public:
  Instrument (Hand&, const Schema&);
  virtual ~Instrument() = default;
  Instrument (const Instrument&) = delete;

  Hand& hand;
  Context& ctx;
  Gain& output;
  Settings p;

  /* Its settings from the project. What is missing there is as in its first preset. */
  virtual void load (const Json& source);
  /* Moves a setting, as a lane does. `apply` comes after the last one. */
  virtual void move (std::string_view key, const Value& v) { p.set (key, v); }
  /* Sends the settings to the sound. `id` is empty when everything may have changed. */
  virtual void apply (std::string_view id = {});
  /* After a change by automation: of a group, and the settings in it that moved. */
  virtual void moved (std::string_view group, const std::vector<std::string>& keys); // `group`: one of several parts or drums
  /* Where the song is. */
  virtual void follow (const fx::Clock& c) { clock = c; }

  virtual void on (int note, double velocity, double t, const How&);
  virtual void off (int note, double t, const How&);
  virtual std::string slot (int note, const How&) const { return std::to_string (note); }
  /* Whether a note is a hit that rings by itself, so that nothing is heard when the song begins halfway through it. */
  virtual bool struck (const How&) const { return false; }
  /* A new note, or nullptr if it makes no sound. */
  virtual VoicePtr start (int note, double velocity, double t, const How&) = 0;
  /* A wheel that somebody moves by hand: the bend in semitones, or the mod wheel from 0 to 1. It counts for all notes, from now on. */
  void steer (bool mod, double v);
  void hush() { panic(); }
  /* Throws away what has died away. */
  void sweep();
  size_t sounding() const { return voices.size(); }
  /* For whoever looks at it, from the sound's thread: the seconds since its newest note began, or -1, and from NOTES on the notes that sound, as
     note * 128 + velocity, the newest first. */
  static constexpr size_t NOTES = 2;
  virtual void show (Glass::Now& now) noexcept;
  /* Two of them as one: what the song plays, and what is played by hand. */
  static void join (Glass::Now& now, const Glass::Now& other) noexcept;

protected:
  virtual void panic();            // all of it goes silent at once
  VoicePtr held (const std::string& slot) const;
  void track (const VoicePtr&, double t);
  void lean (Voice&, double t, const Wheels&);     // has it follow the wheels from a time on
  void aim (Param& x, double v, double soft = .01) { hand.aim (x, v, soft); }

  fx::Clock clock;
  Constant* hands[2] {};           // the bend and the mod wheel, once they were moved by hand
  double bent = 0;
  size_t most = 24;                // voices at once
  std::list<VoicePtr> voices;      // that sound, with those that have been let go of. The oldest first
  std::list<VoicePtr> dying;       // that had to make room
  std::vector<VoicePtr> keys;      // that are held down
private:
  /* The last notes: when they begin, and 1 more, and when they have died away. Some are still to come. */
  struct Mark { std::atomic<int64_t> from { 0 }, to { 0 }; std::atomic<int> what { 0 }; };
  void tell (const Voice&);
  std::array<Mark, 64> begun;
  size_t count = 0;
};

/* What a sound on the timeline is made of, for an instrument that plays files. */
using Files = std::function<SamplePtr (const std::string& id)>;

/* The instrument of a track as the project has it, or nullptr if there is none of its type. */
std::unique_ptr<Instrument> make (Hand&, std::string_view type, const Json& source, const fx::Clock&, const Files&);
/* What a lane can move in it, or nothing. `key` is the rest of the lane's id after "snd.<type>.". */
std::optional<Setting> settingOf (std::string_view type, const Json& source, std::string_view key);
/* The part or drum that it belongs to, or nothing. */
std::string_view groupOf (std::string_view type, std::string_view key);
/* A source's data as it is at the very start of its lines. */
Json steady (std::string_view type, Json source, const std::vector<Line>&);

// one for each type, in the file with its name
std::unique_ptr<Instrument> makeWaveform (Hand&);
std::unique_ptr<Instrument> makeSubtractive (Hand&);
std::unique_ptr<Instrument> makeAdditive (Hand&);
std::unique_ptr<Instrument> makeStrings (Hand&);
std::unique_ptr<Instrument> makeSampler (Hand&);
std::unique_ptr<Instrument> makeMidi (Hand&);
std::unique_ptr<Instrument> makeKeys (Hand&, const Files&);
std::unique_ptr<Instrument> makeDrums (Hand&, const Files&);

/* Goes along a way from a time on. */
void trace (Param&, const Bend&, double t);

} // namespace daw::inst
