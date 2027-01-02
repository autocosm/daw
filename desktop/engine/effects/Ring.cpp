/* Ring modulator: multiplies the sound with a second wave, the carrier: src/ring.js. Every frequency in the sound turns into two, one
   higher and one lower by the carrier's.

   - ring: only those two are heard
   - am: the sound itself stays as well. With a slow carrier that is a tremolo
   - up, down: only the higher or only the lower one, so everything moves by the same number of hertz
   - split: lower on the left, higher on the right

   The carrier can also be another track. The place of both waves is worked out from the song's. They can run at thousands of turns a
   second, so they are not moved but made anew with the right phase in them, and the old ones fade out as the new come in. */
#include "Curves.h"
#include "Kinds.h"
#include "Sweep.h"

namespace daw::fx {
namespace {

constexpr double TURN = 2 * std::numbers::pi, FADE = .006;
bool shifts (const Settings& p) { return p.is ("kind", "up") || p.is ("kind", "down") || p.is ("kind", "split"); }

/* The overtones of each shape, all equally loud, so that the result is about as loud as what goes in. */
std::vector<double> overtones (const std::string& shape) {
  const double pi = std::numbers::pi, three = std::sqrt (3.);
  std::vector<double> out;
  if (shape == "sine") return { std::numbers::sqrt2 };
  if (shape == "triangle") for (int i = 0; i < 63; i++) out.push_back (i % 2 ? 0 : (i % 4 ? -1 : 1) * 8 / (pi * pi) * three / ((i + 1.) * (i + 1.)));
  else if (shape == "square") for (int i = 0; i < 127; i++) out.push_back (i % 2 ? 0 : 4 / pi / (i + 1));
  else for (int i = 0; i < 127; i++) out.push_back ((i % 2 ? -1 : 1) * 2 / pi * three / (i + 1));
  return out;
}
/* Two rows of filters that let every frequency through at the same level, but a quarter turn apart (after Olli Niemitalo). */
constexpr double QUARTER[2][4] { { .6923878, .9360654322959, .9882295226860, .9987488452737 }, { .4021921162426, .8561710882420, .9722909545651, .9952884791278 } };

/* The carrier on each side, and the wave that sweeps it. Hertz. */
struct Pace { double left = 0, right = 0, rate = 0, swing = 0; };
struct Turns { double left = 0, right = 0, rate = 0; Pace pace; };

class Ring final : public ParamEffect {
public:
  Ring (Hand& h, const daw::Effect& saved) : ParamEffect (h, saved),
    through (gain (1)), send (gain (0)), idle (gain (0)), sight (gain (1)), low (filter (Biquad::Type::highpass, 350, FLAT)), high (filter (Biquad::Type::lowpass, 350, FLAT)), join (ctx.make<Merger>()) {
    body.sides (2); // a mono sound fills both sides
    idle.connect (output); // the waves lead here too, or they would stand still in a pause
    body.connect (through).connect (wet);
    join.connect (low).connect (high).connect (send).connect (wet);
  }
  bool active() const override { return on && p["mix"] > 0; }
  void show (Glass::Now& to) noexcept override { // how far the sweep has gone round, from where it is and where it goes
    const auto& x = sight.pull();
    if (x.silent) return;
    const float a = x.side (0)[0], b = std::clamp (x.side (0)[QUANTUM - 1], -1.f, 1.f), turn = std::atan2 (b, std::copysign (std::sqrt (1 - b * b), b - a)) / (float) TURN;
    to.values[0] = turn < 0 ? turn + 1 : turn;
  }
  bool widens() const override { return engaged() && (p["spread"] > 0 || p.is ("kind", "split") || moves ({ "spread", "kind" })); }
  double tail() const override { return .15 + 2 / p["lowCut"]; }
  void follow (const Clock& c) override { if (unit && c == clock && hand.now() <= 0) return; clock = c; restart(); }

  void apply() override {
    const char* plan = shifts (p) ? "shift" : keyNode ? "track" : "own";
    const double m = p["mix"];
    aim (through.gain, std::min (1., 2 - 2 * m)); // dry stays full up to half way
    aim (send.gain, std::min (1., 2 * m));
    aim (low.frequency, p["lowCut"]); aim (high.frequency, p["highCut"]);
    if (planned != plan) {
      const auto old = part;
      const double t = hand.now();
      planned = plan;
      Group blocks;
      {
        const Gather gather (ctx, blocks);
        part = std::make_shared<Part>();
        part->output = &both (old ? 0 : 1);
        auto& split = ctx.make<Splitter>();
        part->output->connect (split);
        for (int i = 0; i < 2; i++) split.connect (join, i, i);
        if (planned == "shift") shifter(); else product (planned == "track");
        body.connect (*part->input);
      }
      part->blocks = std::move (blocks);
      if (old) {
        part->output->gain.toward (1, t, .01); old->output->gain.cancel (t); old->output->gain.toward (0, t, .01);
        hand.after (.12, [this, old] { ctx.retire (std::move (old->blocks)); });
      }
      restart();
    } else if (unit->look != look()) restart(); // another shape
    part->set();
    part->done = true;
    const auto now = paceOf (p);
    for (auto& [o, right] : unit->sides) aimNew (o->frequency, right ? now.right : now.left);
    aimNew (unit->sweep->frequency, now.rate);
    aimNew (unit->swing->gain, now.swing);
  }

protected:
  void keyed() override { apply(); }

private:
  struct Side { Oscillator* o; bool right; };
  struct Unit { std::string look; Oscillator* sweep; Gain *swing, *sight; std::vector<Side> sides; std::vector<Gain*> fades; Group blocks; };
  struct Goal { Node* node; Param* param; };
  struct Part {
    Node* input = nullptr;
    Gain* output = nullptr;
    std::array<std::vector<Goal>, 2> carriers; // where the waves go, on each side
    std::function<void()> set;
    bool done = false;
    Group blocks;
  };
  std::string look() const { return shifts (p) ? "shift" : p.text ("shape"); }

  Pace paceOf (const Settings& s) const {
    const auto single = [] (double x) { return (double) (float) x; };
    const double f = s.is ("tune", "note") ? 440 * std::pow (2., (s["pitch"] - 69) / 12) : s["freq"], half = std::min (s["spread"], f) / 2;
    return { single (f - half), single (f + half), single (s.is ("sync", "tempo") ? 1 / (SWEEP_NOTES[(size_t) whole (s["note"])].quarters * clock.beat) : s["rate"]), single (f * s["depth"]) };
  }
  /* All three, `dt` seconds after they were at `s`. The sweep speeds the carrier up and slows it down, which leaves it a little ahead or behind. */
  Turns after (const Turns& s, const Pace& pace, double dt) const {
    const double turn = s.rate + pace.rate * dt, a = TURN * turnsOf (s.rate), b = TURN * turnsOf (turn);
    const double bend = pace.swing / (TURN * pace.rate) * (std::cos (a) - std::cos (b)) - pace.swing * (std::sin (b) - std::sin (a)) / 2 / ctx.rate; // the last part because the oscillator adds it up from sample to sample
    return { s.left + pace.left * dt + bend, s.right + pace.right * dt + bend, turn, pace };
  }
  /* How often each has gone round by a time in the song. */
  Turns turned (double pos) const {
    const auto start = paceOf (p);
    if (! walk) return after ({ 0, 0, 0, start }, start, pos);
    Turns s;
    std::optional<Pace> was, first;
    double last = 0;
    walk (pos, [&] (const Settings& x, double dt) { // in between they move in a straight line
      const auto now = paceOf (x);
      if (! first) first = now;
      if (was) s = after (s, { (was->left + now.left) / 2, (was->right + now.right) / 2, (was->rate + now.rate) / 2, (was->swing + now.swing) / 2 }, last);
      was = now; last = dt;
    });
    s.left -= (was->left - first->left) / 2 / ctx.rate; s.right -= (was->right - first->right) / 2 / ctx.rate;
    s.pace = *was;
    return s;
  }
  Oscillator& wave (const std::vector<double>& tones, double phase, double hz) {
    std::vector<float> re (tones.size() + 1), im (tones.size() + 1);
    const double a = turnsOf (phase) * TURN;
    for (size_t i = 0; i < tones.size(); i++) { re[i + 1] = (float) (tones[i] * std::sin ((double) (i + 1) * a)); im[i + 1] = (float) (tones[i] * std::cos ((double) (i + 1) * a)); }
    auto& o = ctx.make<Oscillator> (std::make_shared<const Periodic> (ctx.rate, re, im, false), hz);
    o.frequency.aimed = hz;
    o.connect (idle);
    return o;
  }
  void restart() {
    if (! part) return;
    const double now = hand.now(), t = whole (now * ctx.rate) / ctx.rate;
    const bool soon = clock.t0 > now; // the song starts there a moment from now
    const auto song = hand.songTime (now);
    const auto old = unit;
    const double pos = soon || ! song ? clock.pos : *song;
    auto turns = turned (pos);
    turns = after (turns, turns.pace, soon || ! song ? t - clock.t0 : t - now);
    const auto& pace = turns.pace;
    const bool first = ! old || now <= 0, quarter = shifts (p);
    const double from = std::max (0., t - .01 / ctx.rate); // a hair before the sample, or rounding decides whether it starts there or on the next
    unit = std::make_shared<Unit>();
    Group blocks;
    {
      const Gather gather (ctx, blocks);
      unit->look = look();
      unit->sweep = &wave ({ 1 }, turns.rate, pace.rate); unit->sweep->start (from);
      unit->swing = &gain (pace.swing);
      unit->sweep->connect (*unit->swing);
      unit->sight = &gain (1);
      unit->sweep->connect (*unit->sight).connect (sight);
      for (size_t i = 0; i < 2; i++) {
        const double hz = i ? pace.right : pace.left, turn = i ? turns.right : turns.left;
        const auto tones = quarter ? std::vector<double> { 1 } : overtones (p.text ("shape"));
        std::vector<Oscillator*> list;
        if (quarter) list.push_back (&wave (tones, turn + .25, hz)); // a cosine and a sine, to shift with
        list.push_back (&wave (tones, turn, hz));
        for (size_t k = 0; k < list.size(); k++) {
          auto& o = *list[k];
          auto& fade = gain (first ? 1 : 0);
          unit->swing->connect (o.frequency);
          o.connect (fade);
          if (k < part->carriers[i].size()) { const auto& [node, param] = part->carriers[i][k]; if (node) fade.connect (*node); else fade.connect (*param); }
          o.start (from);
          if (! first) { fade.gain.setAt (0, t); fade.gain.lineTo (1, t + FADE); }
          unit->fades.push_back (&fade);
          unit->sides.push_back ({ &o, i == 1 });
        }
      }
    }
    unit->blocks = std::move (blocks);
    if (! old) return;
    if (first) { ctx.retire (std::move (old->blocks)); return; }
    old->sight->gain.setAt (0, t);
    for (auto* f : old->fades) { f->gain.setAt (1, t); f->gain.lineTo (0, t + FADE); }
    hand.after (t - now + .05, [this, old] { ctx.retire (std::move (old->blocks)); });
  }

  void to (Param& x, double v) { if (part->done) aim (x, v); else { x.set (v); x.aimed = v; } }
  /* Sound times carrier, one for each side. */
  void product (bool track) {
    auto& in = ctx.make<Splitter>();
    auto& merge = ctx.make<Merger>();
    std::array<Gain*, 2> rings { &gain (0), &gain (0) }, levels { &gain (1), &gain (1) };
    for (int i = 0; i < 2; i++) { auto& g = *rings[(size_t) i]; in.connect (g, i); g.connect (merge, 0, i); levels[(size_t) i]->connect (g.gain); }
    merge.connect (*part->output);
    if (track) { // evened out a little, since a track is much quieter than a wave
      auto& split = ctx.make<Splitter>();
      keyIn.connect (both()).connect (ctx.make<Shaper> (audio::wave (curve (2049, [] (double x) { return 1.4 * std::tanh (5 * x); })))).connect (split);
      for (int i = 0; i < 2; i++) split.connect (*levels[(size_t) i], i);
    } else for (size_t i = 0; i < 2; i++) part->carriers[i] = { { levels[i], nullptr } };
    part->input = &in;
    part->set = [this, rings, levels] {
      const bool am = p.is ("kind", "am");
      const double k = am ? 1 / std::sqrt (1.5) : 1; // half way between nothing and double, and as loud on the whole
      for (auto* g : rings) to (g->gain, am ? k : 0);
      for (auto* g : levels) to (g->gain, am ? k / std::numbers::sqrt2 : 1);
    };
  }
  /* Everything higher or lower by the same number of hertz: the sound and itself a quarter turn later, times a cosine and a sine. */
  void shifter() {
    auto& in = gain();
    auto& merge = ctx.make<Merger>();
    std::array<Gain*, 2> signs;
    for (size_t k = 0; k < 2; k++) {
      Node* from = &in;
      for (const double a : QUARTER[k]) from = &from->connect (ctx.make<IIR> (std::vector<double> { a * a, 0, -1 }, std::vector<double> { 1, 0, -a * a }));
      if (! k) from = &from->connect (ctx.make<IIR> (std::vector<double> { 0, 1 }, std::vector<double> { 1, 0 }));
      auto& split = ctx.make<Splitter>();
      from->connect (split);
      for (int i = 0; i < 2; i++) {
        auto &times = gain (0), &sign = gain (1);
        split.connect (times, i); times.connect (sign).connect (merge, 0, i);
        part->carriers[(size_t) i].push_back ({ nullptr, &times.gain });
        if (k) signs[(size_t) i] = &sign;
      }
    }
    merge.connect (*part->output);
    part->input = &in;
    part->set = [this, signs] { for (size_t i = 0; i < 2; i++) to (signs[i]->gain, p.is ("kind", "up") || (p.is ("kind", "split") && i) ? 1 : -1); };
  }

  Gain &through, &send, &idle, &sight;
  Biquad &low, &high;
  Merger& join;
  std::string planned;
  std::shared_ptr<Part> part;
  std::shared_ptr<Unit> unit;
};

} // namespace
RingPace ringPace (const Settings& p, double beat) {
  const double f = p.is ("tune", "note") ? 440 * std::pow (2., (p["pitch"] - 69) / 12) : p["freq"], half = std::min (p["spread"], f) / 2;
  return { f - half, f + half, sweepHz (p, beat), f * p["depth"] };
}
std::vector<double> ringTurns (const Settings& p, double f, double carrier, bool right) {
  const double down = std::abs (f - carrier), up = f + carrier;
  return p.is ("kind", "up") || (p.is ("kind", "split") && right) ? std::vector { up } : shifts (p) ? std::vector { down } : std::vector { down, up };
}
std::unique_ptr<Effect> makeRing (Hand& h, const daw::Effect& e) { return std::make_unique<Ring> (h, e); }
} // namespace daw::fx
