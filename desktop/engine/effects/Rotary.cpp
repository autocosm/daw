/* Rotary: a speaker cabinet with a horn that turns for the high notes and a drum that turns for the low ones: src/rotary.js.

   Two microphones stand around it. As the horn comes round it gets closer to one of them: the pitch rises a little, the sound gets louder
   and brighter, and then the same happens on the other side. The drum mostly changes how loud it is.

   Horn and drum have a motor each. The light horn is up to speed in a moment, the heavy drum takes several times as long. How far they
   have turned is worked out from the song's place, like the wave of a phaser, also where Speed is automated. */
#include "Kinds.h"
#include "Sweep.h"

namespace daw::fx {
namespace {

constexpr double HEAVY = 4.2, COAST = 1.25; // how much longer the drum takes, and slowing down
constexpr double HORN = .00055, DRUM = .0002; // seconds of sound from the middle to the mouth of the horn, and of the drum

/* A wave whose speed runs up and down like a motor's: `goal` is reached little by little, `tau` seconds for the first 63%. */
class Rotor final : public Sweep {
public:
  struct State { double turns, hz, goal, tau; };
  Rotor (Hand& h, double hz, Node& out) : Sweep (h, hz, out), goal (hz) {}
  double at (double t) const override { const double d = std::max (0., t - mark.t); return mark.phase + goal * d + (mark.hz - goal) * tau * (1 - std::exp (-d / tau)); }
  double speedAt (double t) const { return goal + (mark.hz - goal) * std::exp (-std::max (0., t - mark.t) / tau); }
  double begun() const { return mark.t; }
  /* At once with `slow` 0. */
  void head (double to, double slow) {
    if (to == goal && (slow != 0 || mark.hz == to)) return;
    const double t = std::max (hand.now(), mark.t), hz = slow != 0 ? speedAt (t) : to;
    run (t, at (t), { 0, hz, to, slow != 0 ? slow : 1 });
  }
  /* `state` is how far it has turned and how fast it goes when the song is there; without it, it has gone at its speed all along. */
  void place (const Clock& c, const State* state) {
    const double from = std::max (c.t0, mark.t), to = state ? state->goal : goal;
    if (state && (state->goal != goal || std::abs (state->hz - speedAt (from)) > 1e-3)) run (from, at (from), *state);
    shift = (state ? state->turns : to * c.pos) + to * (from - c.t0) - at (from);
    setAll();
  }
private:
  void run (double t, double phase, const State& s) {
    mark = { t, phase, s.hz }; goal = s.goal; tau = s.tau;
    for (auto* w : waves) { if (! hand.ahead) w->frequency.cancel (t); w->frequency.setAt (s.hz, t); if (goal != s.hz) w->frequency.toward (goal, t, tau); }
  }
  double goal, tau = 1;
};

class Rotary final : public ParamEffect {
public:
  Rotary (Hand& h, const daw::Effect& saved) : ParamEffect (h, saved),
    through (gain (1)), send (gain (0)), mono (gain (1)), amp (gain (1)),
    lows { &cut (Biquad::Type::lowpass, 800), &cut (Biquad::Type::lowpass, 800) }, highs { &cut (Biquad::Type::highpass, 800), &cut (Biquad::Type::highpass, 800) }, top (cut (Biquad::Type::lowpass, 7500)),
    horn (h, goals (p)[0], output), drum (h, goals (p)[1], output), hornLevel (gain (1)), drumLevel (gain (1)) {
    horn.watch(); drum.watch();
    body.connect (through).connect (wet);
    mono.sides (1); // it has one input, like the real one
    body.connect (mono);
        amp.connect (*lows[0]).connect (*lows[1]); amp.connect (*highs[0]).connect (*highs[1]).connect (top);
    // the horn: side 0 is the sound in front of it, side 1 what still comes round from behind
    auto &both = ctx.make<Merger>(), &join = ctx.make<Merger>();
    top.connect (both, 0, 0); top.connect (filter (Biquad::Type::lowpass, 1500, -3)).connect (both, 0, 1);
    hornLevel.sides (2); hornLevel.discrete = true;
    both.connect (hornLevel); lows[1]->connect (drumLevel);
    for (int side = 0; side < 2; side++) {
      auto& m = mics[(size_t) side];
      m.horn = &horn.tap (0, true); m.drum = &drum.tap (0, true);
      auto& out = gain (1);
      auto &near = ctx.make<Splitter>(), &wall = ctx.make<Splitter>();
      line (hornLevel, *m.horn, .0015, m.hornBend).connect (near);
      facing (near, 0, *m.horn, m.front, out); facing (near, 1, *m.horn, m.back, out);
      line (hornLevel, *m.horn, side ? .0083 : .0061, m.wallBend).connect (wall); // thrown back by the other end of the room
      facing (wall, 1, *m.horn, m.echo, out);
      facing (line (drumLevel, *m.drum, .0015, m.drumBend), 0, *m.drum, m.low, out);
      out.connect (join, 0, side);
    }
    join.connect (send).connect (wet);
  }
  bool active() const override { return on && p["mix"] > 0; }
  void show (Glass::Now& to) noexcept override { // how far horn and drum have turned, how fast they go, and what is played into them
    const auto h = horn.seen(), d = drum.seen();
    to.values[0] = h.turn; to.values[1] = h.hz; to.values[2] = d.turn; to.values[3] = d.hz;
    ear (to, amp);
  }
  bool widens() const override { return engaged() && (p["angle"] > .5 || moves ({ "angle" })); }
  double tail() const override { return .2; }
  void follow (const Clock& c) override { clock = c; place(); }

  void apply() override {
    const double m = p["mix"], now = hand.now(), d = p["distance"];
    const auto to = goals (p);
    const bool fresh = ! hand.ahead && now <= horn.begun(); // nothing has been heard yet
    horn.head (to[0], fresh ? 0 : lag (p, horn.speedAt (now), to[0])); drum.head (to[1], fresh ? 0 : lag (p, drum.speedAt (now), to[1]) * HEAVY);
    aim (through.gain, std::min (1., 2 - 2 * m)); // dry stays full up to half way
    aim (send.gain, std::min (1., 2 * m));
    for (auto* f : { lows[0], lows[1], highs[0], highs[1] }) aim (f->frequency, p["split"]);
    aim (top.frequency, p["highCut"]);
    aim (hornLevel.gain, std::min (1., 1 + p["balance"])); aim (drumLevel.gain, std::min (1., 1 - p["balance"]));
    heat();
    const double front = .92 - .55 * d, back = .5 - .3 * d, wall = .16 + .3 * d, low = .62 - .4 * d; // how much each part changes as it turns, by how close the microphones stand
    const auto even = [] (double v) { return 1 / std::sqrt (1 + v * v / 2); }; // as loud on the whole, however much it changes
    const double f = even (front) * .88, l = even (low) * .97;
    for (size_t i = 0; i < 2; i++) {
      auto& x = mics[i];
      const double turn = (i ? 1 : -1) * p["angle"] / 720 - .25; // each stands half the angle away from the middle. The wave is at its top when the horn points here, at half a turn
      if (x.horn->offset != turn) { x.horn->offset = turn; horn.set (*x.horn); }
      if (x.drum->offset != turn) { x.drum->offset = turn; drum.set (*x.drum); }
      put (x.front, f, f * front); put (x.back, f * .55, -f * .55 * back); put (x.echo, wall, -wall * .8); put (x.low, l, l * low);
      aim (x.hornBend->gain, -HORN * p["depth"]); aim (x.wallBend->gain, HORN * p["depth"]); aim (x.drumBend->gain, -DRUM * p["depth"]);
    }
  }

private:
  struct Face { Gain *level = nullptr, *move = nullptr; }; // how loud it is, and by how much that changes as it turns
  struct Mic { Sweep::Tap *horn, *drum; Gain *hornBend, *wallBend, *drumBend; Face front, back, echo, low; };

  Biquad& cut (Biquad::Type type, double hz) { return filter (type, hz, FLAT); }
  Node& line (Node& from, Sweep::Tap& tap, double base, Gain*& bend) {
    auto& d = delay (.02, base);
    d.discrete = true;
    bend = &gain (0);
    tap.output->connect (*bend); bend->connect (d.time);
    return from.connect (d);
  }
  void facing (Node& from, int side, Sweep::Tap& tap, Face& f, Node& out) {
    f = { &gain (1), &gain (0) };
    from.connect (*f.level, side);
    tap.output->connect (*f.move); f.move->connect (f.level->gain);
    f.level->connect (out);
  }
  void put (const Face& f, double level, double move) { aim (f.level->gain, level); aim (f.move->gain, move); }

  /* The speeds that horn and drum are heading for. Hertz. */
  static std::array<double, 2> goals (const Settings& s) { const double h = (float) (s.is ("speed", "stop") ? 0 : s[s.text ("speed")]); return { h, (double) (float) (h * s["drum"]) }; }
  /* How long the horn takes for the first 63% of the way: Speed-up is the time for 95% of it. */
  static double lag (const Settings& s, double from, double to) { return s["rise"] / 3 * (to < from ? COAST : 1); }
  void place() {
    if (! walk) { horn.place (clock, nullptr); drum.place (clock, nullptr); return; }
    std::array<std::optional<Rotor::State>, 2> all;
    walk (clock.pos, [&] (const Settings& s, double dt) {
      const auto to = goals (s);
      for (size_t k = 0; k < 2; k++) {
        if (! all[k]) all[k] = { 0, to[k], to[k], 1 };
        auto& x = *all[k];
        if (x.goal != to[k]) { x.tau = lag (s, x.hz, to[k]) * (k ? HEAVY : 1); x.goal = to[k]; }
        const double fade = std::exp (-dt / x.tau);
        x.turns += x.goal * dt + (x.hz - x.goal) * x.tau * (1 - fade); x.hz = x.goal + (x.hz - x.goal) * fade;
      }
    });
    horn.place (clock, &*all[0]); drum.place (clock, &*all[1]);
  }
  /* The valve amplifier. It is there without any drive too, as in the Chrome version, where Drive is never at nothing at first. */
  void heat() {
    const double drive = p["drive"];
    if (! into) {
      static const Wave bend = wave (curve (4097, [] (double x) { return std::tanh (x + .18) - std::tanh (.18); }, 6)); // a little rounder on one side
      into = &gain (0); undo = &gain (1);
      mono.connect (*into).connect (ctx.make<Shaper> (bend)).connect (*undo).connect (cut (Biquad::Type::highpass, 22)).connect (amp); // the valve is not even on both sides, which shifts the middle
    }
    const double t = std::tanh (.18), k = .12 * std::pow (60., drive), up = std::sqrt (1 + k * .5) / (1 - t * t); // louder sounds are held back, so it is turned up a little less than it is driven
    if (heated == k) return;
    const auto jump = [&] (Param& x, double v) { if (heated > 0) hand.put (x, v); else { x.set (v); x.aimed = v; } }; // these two undo each other
    jump (into->gain, k / 6); jump (undo->gain, up / k);
    heated = k;
  }

  Gain &through, &send, &mono, &amp;
  std::array<Biquad*, 2> lows, highs;
  Biquad& top;
  Rotor horn, drum;
  Gain &hornLevel, &drumLevel;
  std::array<Mic, 2> mics;
  Gain *into = nullptr, *undo = nullptr;
  double heated = 0;
};

} // namespace
std::unique_ptr<Effect> makeRotary (Hand& h, const daw::Effect& e) { return std::make_unique<Rotary> (h, e); }
} // namespace daw::fx
