#pragma once
/* Effects: src/effects.js. Each is a small graph of audio blocks between `input` and `output`.

   Sound goes by way of `body` and `wet` through the effect, and by way of `dry` past it. One that changes nothing is not joined up, so
   that it costs nothing. An effect with automation is always joined up: `moved` are the settings that move somewhere in the song.
   Automation sets the same settings as a person does and then calls `apply`, a moment ahead of time. So whatever `apply` leads to asks
   `hand` what time it is.

   An effect can react to another track: `keys` are the ids of those, and `listen` gives their sound, in time with what comes out here. */
#include "../Catalog.h"
#include "../Glass.h"
#include "../Project.h"
#include "Parts.h"

#include <algorithm>
#include <set>

namespace daw::fx {

using Moved = std::optional<std::set<std::string, std::less<>>>;

/* Where the song is, for what goes with it: at the time `t0` of the clock it is at `pos` seconds. `beat` is a quarter note in seconds. */
struct Clock { double beat = .5, t0 = 0, pos = 0; bool operator== (const Clock&) const = default; };

/* Goes through the song up to a time in small steps: calls back with the settings at each, and the seconds that it lasts. The last is where
   it arrives and lasts no time. For what depends on all that came before, such as how often a wave has gone round (Lanes.walk). */
using Walk = std::function<void (double until, const std::function<void (const Settings&, double)>& step)>;

class Effect {
public:
  Effect (Hand&, const daw::Effect& saved);
  virtual ~Effect() = default;

  /* Reads its settings from the project and begins. The rest comes with it, since it decides what has to be there: what moves, and where
     the song is. `walk` is only there when automation moves something of `paceOf`. */
  void start (const daw::Effect& saved, Moved moved, const Clock& clock, Walk walk);
  /* Somebody turns it: it takes all of its settings anew. Only for what `like` allows. */
  void turn (const daw::Effect& now) { on = now.on; attend (now.data); read (now.data); apply(); hear(); settle(); }
  bool still() const { return ! moved; }             // no automation moves it
  /* Moves a setting, as a lane does. `apply` and `settle` come after the last one. */
  virtual void move (std::string_view key, Value v);
  virtual void apply() {}
  virtual void settle();
  /* Gives it the sound of another track by its id, or nullptr. */
  virtual void listen (const std::function<Node* (const std::string&)>& tap);
  /* Playing begins somewhere else. */
  virtual void follow (const Clock& c) { clock = c; }

  /* Tells what it does right now, after each quantum. For the sound's thread, which may only ask blocks that are always there. */
  virtual void show (Glass::Now&) noexcept {}

  virtual bool active() const { return on; }        // whether it changes the sound at all
  virtual double tail() const { return .05; }       // seconds that it sounds on after its input ends
  virtual bool widens() const { return false; }     // whether it makes the two sides differ when they come in the same
  double latency() const { return held; }           // seconds the sound takes to pass through, on or off
  bool engaged() const { return ! listening.empty() || (moved ? on || moved->contains ("on") : active()); } // whether it changes anything somewhere in the song
  bool used() const { return through; }

  Hand& hand;
  Context& ctx;
  const std::string id;
  bool on = true;
  Gain &input, &output;

protected:
  virtual void read (const Json& data) = 0;
  virtual bool wanted() const { return moved ? on : active(); } // whether sound has to go through it
  /* What is played instead of what comes out, for somebody who wants to hear only one part of what it works on: see `listening`. It has to be a block
     that is always there. */
  virtual Node* solo() { return nullptr; }
  /* Whether that takes the place of what comes out. An effect that says no changes what it does itself. */
  virtual bool instead() const { return ! listening.empty(); }
  virtual void keyed() {}                            // the track listened to has changed
  bool moves (std::initializer_list<std::string_view> ids) const { return moved && std::ranges::any_of (ids, [&] (auto k) { return moved->contains (k); }); }
  void aim (Param& p, double v, double soft = .012) { hand.aim (p, v, soft); }
  void aimNew (Param& p, double v, double soft = .012) { if (p.aimed != v) hand.aim (p, v, soft); } // only if it is new
  Gain& gain (double v = 1) { auto& g = ctx.make<Gain> (v); g.gain.aimed = v; return g; }
  /* A gain of no effect on a sound with exactly two sides. */
  Gain& both (double v = 1) { auto& g = gain (v); g.sides (2); return g; }
  DelayLine& delay (double most, double seconds = 0) { auto& d = ctx.make<DelayLine> (most); if (seconds != 0) d.time.set (seconds); return d; }
  DelayLine& wide (double most) { auto& d = delay (most); d.sides (2); return d; } // for what holds sound, see DAW.stereo
  Biquad& filter (Biquad::Type type, double hz = 350, double q = 1, double dB = 0) { auto& f = ctx.make<Biquad> (type, hz, q, dB); f.frequency.aimed = hz; f.q.aimed = q; f.gain.aimed = dB; return f; }
  static Node& row (std::initializer_list<Node*> list) { Node* last = nullptr; for (auto* n : list) { if (last) last->connect (*n); last = n; } return *last; }

  /* Reads the sound of a block for `show`. */
  static void ear (Glass::Now& to, Node& from) { const auto& b = from.pull(); if (b.silent) return; to.ear[0] = b.side (0); to.ear[1] = b.side (b.count > 1 ? 1 : 0); }
  static float last (Node& from) { const auto& b = from.pull(); return b.silent ? 0 : b.side (0)[QUANTUM - 1]; }

  Gain &dry, &body, &wet;
  std::string listening;   // what somebody listens to by itself, or empty. It is not part of the project, see "listen" in `attend`
  std::vector<Node*> ends; // what plays into `meets` besides `dry`
  Node* meets = &output;
  Moved moved;
  Clock clock;
  Walk walk;
  const double held;
  const double born;
  std::string key;
  DelayLine& keyIn;        // no delay, but lets two tracks react to each other
  Node* keyNode = nullptr;

private:
  void attend (const Json& data) { const auto it = data.find ("listen"); listening = it != data.end() && it->is_string() ? it->get<std::string>() : std::string(); }
  void hear();
  Gain* alone = nullptr;   // where that comes out
  Node* sensed = nullptr;
  Hand::Work quiet;
  std::array<double, 2> shares { 0, 1 }; // the levels of `dry` and `wet`
  bool through = true;     // sound goes through it, not past it
  bool plugged = true;
};

/* An effect whose settings are knobs and choices. */
class ParamEffect : public Effect {
public:
  ParamEffect (Hand& h, const daw::Effect& saved) : Effect (h, saved), p (Schema::effect (saved.type)) {}
  void move (std::string_view k, Value v) override { if (k == "on") Effect::move (k, v); else p.set (k, std::move (v)); }
  Settings p;
protected:
  void read (const Json& data) override { const auto it = data.find ("params"); if (it != data.end()) p.read (*it); }
};

/* The settings that decide how fast the waves of a kind of effect go. */
std::vector<std::string_view> paceOf (std::string_view type);
/* A new effect of the project, or nullptr if there is none of its type. */
std::unique_ptr<Effect> make (Hand&, const daw::Effect& saved, const Clock& = {}, Moved moved = {}, Walk walk = {});

} // namespace daw::fx
