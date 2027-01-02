#pragma once
/* What the notes of the synths have in common: src/voice.js and src/routing.js.

     whatever makes the sound → volume envelope → tremolo → out

   and the patch cables, which take a source, such as a slow wave, an envelope or a step sequencer, to something that they move. Every note
   has its own set. */
#include "Instrument.h"

namespace daw::inst {

/* The step sequencers of one synth, as sound that loops: every note plays the same loop from its own place in it. */
class Sequencers {
public:
  explicit Sequencers (Hand& h) : hand (h) {}
  double beat = .5; // seconds in a quarter note
  struct Loop { SamplePtr sound; double speed = 1, length = 1; int each = 1, steps = 1; std::string key; };
  /* The one in module `m` ("m1" to "m4"), or nullptr when it has no steps. */
  const Loop* loop (const std::string& m, const Settings&);
  /* Which step it is at, counted with a fraction, at a time for a note that began at `start`. */
  double place (const Loop&, const Settings&, const std::string& m, double t, double start) const;
  static constexpr double RATE = 8000;
private:
  Hand& hand;
  std::map<std::string, Loop> made;
};

/* The settings that a note is made with: those of a synth, and what only other instruments ask of its voice. */
struct Patch {
  Settings p;
  std::string noise = "white"; // or "pink"
  bool tracked = false;        // the noise goes up and down with the keys
  Sequencers* sequencers = nullptr;
};
using PatchPtr = std::shared_ptr<const Patch>;

/* Attack is linear; decay and release are exponential. */
class Env {
public:
  struct Shape { double a, d, s, peak = 1, base = 0; };
  Env (Param&, const Shape&, double t);
  double at (double time) const;
  void end (double time, double tau);
  double base, peak;
private:
  Param& param;
  double a, tau, s, t;
  struct { double t, v, tau; } off { FOREVER, 0, 1 };
};

/* A random number, 0 to 1, for a note that starts at a time of the clock. It follows from the note and its place in the song, so that parts
   recorded at different times join in the middle of a note: DAW.chance. */
double chance (const Hand&, double t, double note = 0);
/* Three seconds of noise, the same every time. */
SamplePtr noiseOf (double rate, bool pink = false);

/* A patch cable, as the settings say: DAW.Routing.list. `own` are connections that have a knob, which say themselves how far they go. */
struct Cable { std::string slot, from, to; double amount = 0; std::optional<double> own; };
std::vector<Cable> cablesOf (const Settings&);
/* Whether one arrives at one of these, or leaves one of them, as in "from oscB". */
bool uses (const Settings&, std::initializer_list<std::string_view> ends);

class Tone;
class Cables {
public:
  Cables (Tone&, double note, double velocity, double t, std::optional<double> slid = {});
  void set (const PatchPtr&, bool first = false);
  void brace (const PatchPtr&);                              // before anything moves to other settings
  void recalm (double t, std::optional<double> from = {}, double end = 0); // while the note slides from another pitch, or bends
  void glide (double note, double t, std::optional<double> from = {});
  void end (double t, double r);
  /* The least and the most that all but oscillator B do to something. */
  using Reaches = std::function<std::array<double, 2> (std::string_view to)>;
private:
  struct Plug { Cable cable; double v; Node* node; Gain* gain; };
  struct Module { Gain* out; Source* node = nullptr; Constant* knob = nullptr; std::string key {}; };
  Node* source (const std::string& id);
  void setWave (const Settings&, bool first);
  void setModule (const std::string& id, const Patch&);
  std::vector<Cable> all (const Settings&) const;
  double reach (const Cable&) const;
  double calm (const Settings& p, const std::vector<Cable>& now, const Settings& was, std::optional<double> from = {});
  void jump (Plug&, double v, double t);
  Gain& gain (double v) { return ctx.make<Gain> (v); }

  Tone& tone;
  Hand& hand;
  Context& ctx;
  double note, velocity, t, luck;
  std::map<std::string, Node*> nodes;
  std::vector<Plug> plugs;
  std::map<std::string, Module> modules;
  const std::shared_ptr<int> alive = std::make_shared<int> (0);
  std::unique_ptr<Env> env1, env2;
  Constant* key = nullptr;
  Gain* wave = nullptr;            // what the second slow wave plays into
  Oscillator* lfo2 = nullptr;
  Tape* steps = nullptr;           // the same when it is random steps
  std::string shape;
  double calmed = 1;
  PatchPtr was;
  struct { double from = 0, end = -FOREVER; } slide;
};

class Tone : public Voice {
public:
  Tone (Hand&, Node& dest, PatchPtr, double note, double velocity, double t);
  void release (double t) override { finish (t, patch->p["release"]); }
  void kill (double t) override { finish (t, .015); }
  /* Other settings for a note that sounds already. */
  virtual void tweak (const PatchPtr&) = 0;
  /* Slides to another note. */
  virtual void glideTo (double note, double t) = 0;

  // ----- for the cables
  virtual std::optional<double> span (std::string_view to) const; // what an amount of 1 comes to, if there is such a thing
  struct End { // what it moves, and by how much
    End (Param* p, double f) : param (p), factor (f) {}
    End (Node* n, double f) : node (n), factor (f) {}
    Param* param = nullptr; Node* node = nullptr; double factor;
  };
  using Ends = std::vector<End>;
  virtual Ends reached (std::string_view to);
  virtual Node* jack (std::string_view) { return nullptr; } // sources that only one kind of synth has
  virtual std::vector<Cable> links (const Settings&) const { return {}; } // cables of its own that have a knob each
  /* How much of what oscillator B does to the filter is safe. */
  virtual double calm (const Settings&, const Settings&, double, double, const Cables::Reaches&, std::optional<double>) { return 1; }
  template <class S, class... T> void begin (S& s, double t, T... where) { s.start (t, where...); sources.push_back (&s); if (ends < FOREVER) s.stop (ends); }

  PatchPtr patch;
  double pitch, freq;              // of the note, which may have parts of a semitone
  double velocity, t0;             // as it began
  std::optional<double> slid;      // the pitch it slides from as it begins
  Oscillator& lfo;
protected:
  void turn (Param& x, double v, bool first) { if (first) { x.set (v); x.aimed = v; } else hand.aim (x, v, .015); }
  void at (std::function<void()>); // at its time, unless the note has gone by then
  void finish (double t, double r);
  void rest (double t) { for (auto* s : sources) s->stop (t); } // there is nothing left to hear of it from then on
  Gain& vca;
  Gain& trem;                      // after the envelope, so that the two do not fight over one setting
  std::unique_ptr<Env> amp, fenv, fenv2;
  std::unique_ptr<Cables> cables;
private:
  template <class N> N& extra (N*& which);
  Node& dest;
  Node* last;
  Gain *swell = nullptr, *push = nullptr;
  Panner* panner = nullptr;
  std::vector<Source*> sources;
  const std::shared_ptr<int> alive = std::make_shared<int> (0);
};

/* Oscillators and noise → filter → volume envelope. The Waveform, Subtractive and stand-in MIDI instruments play it, and the drums. */
class SynthVoice final : public Tone {
public:
  SynthVoice (Hand&, Node& dest, PatchPtr, double note, double velocity, double t, std::optional<double> fromFreq = {});
  void tweak (const PatchPtr& p) override { set (p, false); }
  void bend (double most, double t) override;
  void glideTo (double note, double t) override;
  std::optional<double> span (std::string_view) const override;
  Ends reached (std::string_view) override;
  Node* jack (std::string_view id) override { return id == "oscB" ? oscB : nullptr; }
  double calm (const Settings& p, const Settings& was, double cents, double lift, const Cables::Reaches&, std::optional<double> from) override;
private:
  struct Osc { Oscillator* o; char kind; double pos = 0; std::string shape {}; double width = 0; };
  void set (const PatchPtr&, bool first);
  Osc& addOsc (char kind, double freq, double t);
  double ratio (char kind) const;
  std::vector<std::unique_ptr<Osc>> oscs;
  std::vector<Osc*> uni;           // the copies of oscillator A
  Biquad *filter = nullptr, *steep = nullptr; // `steep` makes it twice as steep. There may be none at all
  Gain &mix, &lfoPitch, &lfoFilter, &lfoAmp, &gainA;
  Gain *gainB = nullptr, *fm = nullptr, *gainS = nullptr, *gainN = nullptr;
  Oscillator* oscB = nullptr;
  std::vector<DelayLine*> lates;   // for a pulse whose width moves
  std::vector<Gain*> wides;
  std::string wave;
  double bent = 0;
};

/* An oscillator that swings a filter, and how much of the swing the filter can take, from 0 to 1. See Calm.cpp. `key` says all that the list
   follows from, so that it is only worked out once. */
struct Swing { double rate, hz; std::string_view shape; double cutoff, cents, q, lift; bool band, high; };
double calmShare (const std::string& key, const std::function<std::vector<Swing>()>& list, double cents, double lift, double q, bool band, bool sweeps);

/* The wave of an oscillator by its name: also "pulse", which has a width, and "ramp", a falling saw. */
PeriodicPtr waveOf (double rate, std::string_view shape, double width = .5);

} // namespace daw::inst
