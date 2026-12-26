/* Delay: echoes in five arrangements: src/delay.js.

   - echo: every repeat in the middle, or as wide as the sound is
   - pingpong: the repeats change sides
   - dual: the left and the right side have a time each
   - slap: one short repeat
   - steps: up to 16 steps in a row, each with its own level and pan. Feedback repeats the whole pattern

   Every repeat passes the filters and the warmth once more, so the third echo is three times as filtered as the first.

   A loop runs LOOP_LAG samples late, so the delay in a loop is that much shorter. What is heard is taken from a second delay outside the
   loop, which keeps every echo on the sample it belongs to.

   Changes that need other blocks, or that would bend the pitch of every echo at once, such as another note length, start a new part. The
   old one gets no more sound and rings out. */
#include "Kinds.h"
#include "Sweep.h"

namespace daw::fx {
namespace {

constexpr int STEPS = 16;
constexpr double WOW = .7; // Hz
constexpr std::array<double, 14> QUARTERS { .125, 1. / 6, .25, 1. / 3, .375, .5, 2. / 3, .75, 1, 4. / 3, 1.5, 2, 3, 4 }; // the note lengths, from 1/32 to 1/1

class DelayEffect final : public ParamEffect {
public:
  DelayEffect (Hand& h, const daw::Effect& saved) : ParamEffect (h, saved), through (gain (1)), send (gain (0)), back (gain (1)) {
    body.sides (2); // a mono sound fills both sides
    body.connect (through).connect (wet);
    back.connect (send).connect (wet); // `back` turns down for Duck
  }
  bool active() const override { return on && p["mix"] > 0; }
  bool widens() const override {
    if (! engaged()) return false;
    bool wide = moves ({ "mode", "width" });
    if (p.is ("mode", "pingpong") || p.is ("mode", "dual")) wide = wide || std::abs (p["width"]) > .01;
    for (int i = 1; i <= STEPS; i++) {
      const auto n = std::to_string (i);
      wide = wide || moves ({ "pan" + n }) || (p.is ("mode", "steps") && i <= count() && p["level" + n] > 0 && std::abs (p["pan" + n]) > .01);
    }
    return wide;
  }
  double tail() const override {
    const double g = feedback(), t = times()[0], round = p.is ("mode", "steps") ? t * count() : std::max (t, times()[1]);
    return round * (1 + (g > .001 ? std::ceil (std::log (1e-4) / std::log (g)) : 0)) + .1 + 2 / p["lowCut"];
  }
  void follow (const Clock& c) override { clock = c; for (auto* x : { part.get() }) if (x->sweep) x->sweep->align (c, x->sweep->speed() * c.pos); for (auto& x : old) if (x->sweep) x->sweep->align (c, x->sweep->speed() * c.pos); }

  void apply() override {
    const double m = p["mix"];
    const bool steps = p.is ("mode", "steps"), tempo = p.is ("sync", "tempo") && ! p.is ("mode", "slap");
    const auto t = times();
    const double most = std::pow (2., std::ceil (std::log2 (std::max (t[0], t[1]) * (steps ? count() : 1) + .02))); // the longest delay it has room for
    std::string plan = p.text ("mode") + (steps ? std::to_string (count()) : "") + ' ' + std::to_string (most) + (p["wobble"] > 0 ? " wobble" : "") + (p["warmth"] > 0 ? " warmth" : "");
    if (tempo) plan += steps ? ' ' + std::to_string (p["step"]) : ' ' + std::to_string (p["note"]) + (p.is ("mode", "dual") ? ' ' + std::to_string (p["noteR"]) : ""); else plan += " free";
    aim (through.gain, std::min (1., 2 - 2 * m)); aim (send.gain, std::min (1., 2 * m)); // dry stays full up to half way
    duck();
    if (plan != planned) {
      const auto was = part;
      const double now = hand.now();
      planned = plan;
      Group blocks;
      {
        const Gather gather (ctx, blocks);
        part = std::make_shared<Part>();
        part->input = &gain (was ? 0 : 1); part->output = &gain();
        if (steps) pattern (count(), most); else pair (most);
        body.connect (*part->input);
        part->output->connect (back);
      }
      part->blocks = std::move (blocks);
      if (was) { part->input->gain.toward (1, now, .004); leave (was, rings); }
      if (part->sweep) part->sweep->align (clock, WOW * clock.pos);
    }
    part->set();
    part->done = true;
    rings = std::min (20., tail());
  }

private:
  struct Stage { Biquad *low, *high; Gain *drive = nullptr, *level = nullptr; double k = 0; Node *input = nullptr, *output = nullptr; };
  struct Part {
    Gain *input = nullptr, *output = nullptr;
    std::unique_ptr<Sweep> sweep;
    std::vector<Gain*> depths;
    std::vector<std::unique_ptr<Stage>> stages;
    std::function<void()> set;
    bool done = false, cut = false;
    Hand::Work timer;
    Group blocks;
  };
  using PartPtr = std::shared_ptr<Part>;

  int count() const { return (int) whole (p["steps"]); }
  double feedback() const { return p.is ("mode", "slap") ? 0 : p["feedback"]; }
  /* Seconds between repeats: left and right, or the length of a step twice. */
  std::array<double, 2> times() const {
    const auto of = [&] (const char* note, const char* time) { return p.is ("sync", "tempo") ? QUARTERS[(size_t) whole (p[note])] * clock.beat : p[time]; };
    if (p.is ("mode", "slap")) return { p["slap"], p["slap"] };
    if (p.is ("mode", "steps")) { const double t = of ("step", "stepTime"); return { t, t }; }
    const double t = of ("note", "time");
    return { t, p.is ("mode", "dual") ? of ("noteR", "timeR") : t };
  }
  double rounded (double t) const { return whole (t * ctx.rate) / ctx.rate; } // between samples, treble would be lost at every repeat
  /* A sound sent to one side: what reaches that side and the other, for a width from -1 to 1. */
  std::array<double, 2> sides() const { const double a = (1 + p["width"]) * std::numbers::pi / 4; return { std::sin (a), std::max (0., std::cos (a)) }; }
  /* How far Wobble moves the echoes, in seconds: up to about 30 hundredths of a semitone out of tune. */
  double wow() const { const auto t = times(); return std::min (std::pow (p["wobble"], 1.5) * .004, std::min (t[0], t[1]) / 2); }

  void to (Param& x, double v, bool slow = false) { if (part->done) aim (x, v, slow ? .06 : .012); else { x.set (v); x.aimed = v; } }

  /* The old part hears nothing more and rings out. More than two at once are cut short. */
  void leave (const PartPtr& x, double tail) {
    const double now = hand.now();
    x->input->gain.cancel (now); x->input->gain.toward (0, now, .004);
    old.push_back (x);
    x->timer = hand.after (tail, [this, x] { scrap (x); });
    for (size_t i = 0; i + 2 < old.size(); i++) if (const auto o = old[i]; ! o->cut) {
      o->cut = true;
      o->output->gain.toward (0, now, .03);
      Hand::forget (o->timer);
      o->timer = hand.after (.25, [this, o] { scrap (o); });
    }
  }
  void scrap (PartPtr x) { std::erase (old, x); x->stages.clear(); x->sweep = nullptr; ctx.retire (std::move (x->blocks)); x->blocks.clear(); }

  /* Turns the echoes down by how loud the sound going in is. */
  void duck() {
    if (! ear) {
      if (p["duck"] <= 0 && ! moves ({ "duck" })) return;
      ear = std::make_unique<Follower> (hand);
      ear->set ({ -36, 6, 12, .01, .3 });
      body.connect (ear->input);
      ducked = &gain (0);
      ear->output.connect (*ducked).connect (back.gain);
    }
    aim (back.gain, 1 - p["duck"]); aim (ducked->gain, p["duck"]);
  }

  /* The filters and the warmth, for one side or both. */
  Stage& stage() {
    auto& s = *part->stages.emplace_back (std::make_unique<Stage>());
    s.low = &filter (Biquad::Type::highpass, 350, FLAT); s.high = &filter (Biquad::Type::lowpass, 350, FLAT);
    s.low->connect (*s.high);
    s.input = s.low; s.output = s.high;
    if (p["warmth"] <= 0) return s;
    static const Wave bend = wave (curve (8193, [] (double x) { return std::tanh (8 * x); }));
    s.drive = &gain (0); s.level = &gain (1);
    s.high->connect (*s.drive).connect (ctx.make<Shaper> (bend)).connect (*s.level);
    s.output = s.level;
    return s;
  }
  void tune() {
    const double k = .15 * std::pow (16., p["warmth"]); // the curve is tanh(k x) / k
    const auto jump = [&] (Param& x, double v) { if (part->done) hand.put (x, v); else { x.set (v); x.aimed = v; } }; // these two undo each other, so they have to change on the same sample
    for (auto& s : part->stages) { to (s->low->frequency, p["lowCut"]); to (s->high->frequency, p["highCut"]); if (s->drive && s->k != k) { s->k = k; jump (s->drive->gain, k / 8); jump (s->level->gain, 1 / k); } }
  }
  /* Sound that comes to `sum` returns there some time later, once more through the filters. */
  struct Loop { Gain* sum; DelayLine* late; Gain* again; };
  Loop loop (double most) {
    const Loop x { &gain (1), &delay (most), &gain (0) };
    auto& s = stage();
    x.sum->connect (*x.late).connect (*s.input);
    s.output->connect (*x.again).connect (*x.sum);
    return x;
  }
  void wobble() {
    if (p["wobble"] <= 0) return;
    part->sweep = std::make_unique<Sweep> (hand, WOW, output);
    for (const double offset : { 0., .15 }) { auto& g = gain (0); part->sweep->tap (offset).output->connect (g); part->depths.push_back (&g); }
  }
  /* Two loops side by side. They carry left and right, or for ping-pong the sum and the difference of the sides: turning the difference
     over at each pass makes the sides change places, without a loop that runs through both. */
  void pair (double most) {
    struct Way { Gain* g; int i, j; };
    struct Side { Loop loop; DelayLine* heard; };
    auto& split = ctx.make<Splitter>();
    auto& merge = ctx.make<Merger>();
    std::vector<Way> into, out;
    std::array<Side, 2> both;
    wobble();
    part->input->connect (split); merge.connect (*part->output);
    for (int i = 0; i < 2; i++) {
      auto& first = stage();
      auto& s = both[(size_t) i];
      s.loop = loop (most); s.heard = &delay (most);
      auto& start = gain (1);
      for (int j = 0; j < 2; j++) { auto& g = gain (0); split.connect (g, j); g.connect (start); into.push_back ({ &g, i, j }); }
      start.connect (*first.input); first.output->connect (*s.loop.sum);
      s.loop.sum->connect (*s.heard);
      if (! part->depths.empty()) part->depths[(size_t) i]->connect (s.heard->time);
      for (int j = 0; j < 2; j++) { auto& g = gain (0); s.heard->connect (g); g.connect (merge, 0, j); out.push_back ({ &g, i, j }); }
    }
    part->set = [this, into, out, both] {
      const auto t = times();
      const bool turn = p.is ("mode", "pingpong");
      const auto wide = sides();
      const double near = p.is ("mode", "dual") ? wide[0] : 1, far = p.is ("mode", "dual") ? wide[1] : 0, g = feedback(), a = wide[0] * std::numbers::sqrt2, b = wide[1] * std::numbers::sqrt2;
      tune();
      for (const auto& [x, i, j] : into) to (x->gain, turn ? .25 : i == j ? 1 : 0);
      for (const auto& [x, i, j] : out) to (x->gain, turn ? (i ? (a - b) * (j ? -1 : 1) : a + b) : i == j ? near : far);
      for (size_t i = 0; i < 2; i++) {
        const auto& s = both[i];
        const double time = rounded (t[i]);
        to (s.heard->time, time, true); to (s.loop.late->time, time - LOOP_LAG / ctx.rate, true);
        to (s.loop.again->gain, turn && i ? -g : g);
      }
      for (auto* d : part->depths) to (d->gain, wow());
    };
  }
  /* A row of delays with a tap after each. The whole row repeats. */
  void pattern (int n, double most) {
    struct Step { DelayLine* late; Gain* level; Panner* pan; };
    auto& mono = gain (1);
    auto& first = stage();
    const auto round = loop (most);
    const double each = most / n + .02;
    std::vector<Step> steps;
    wobble();
    mono.sides (1);
    part->input->connect (mono).connect (*first.input); first.output->connect (*round.sum);
    Node* from = round.sum;
    for (int i = 0; i < n; i++) {
      const Step s { &delay (each), &gain (0), &ctx.make<Panner>() };
      from->connect (*s.late).connect (*s.level).connect (*s.pan).connect (*part->output);
      if (! i && ! part->depths.empty()) part->depths[0]->connect (s.late->time); // one is enough, since the others come after it
      steps.push_back (s);
      from = s.late;
    }
    part->set = [this, steps, round, n] {
      const double t = rounded (times()[0]);
      tune();
      to (round.late->time, t * n - LOOP_LAG / ctx.rate, true); to (round.again->gain, feedback());
      for (int i = 0; i < count(); i++) {
        const auto& s = steps[(size_t) i];
        const auto number = std::to_string (i + 1);
        to (s.late->time, t, true); to (s.level->gain, p["level" + number] * std::numbers::sqrt2); to (s.pan->pan, p["pan" + number]);
      }
      for (auto* d : part->depths) to (d->gain, wow());
    };
  }

  Gain &through, &send, &back;
  PartPtr part;
  std::vector<PartPtr> old;
  std::string planned;
  double rings = 0; // seconds that the part sounds on
  std::unique_ptr<Follower> ear;
  Gain* ducked = nullptr;
};

} // namespace
std::unique_ptr<Effect> makeDelay (Hand& h, const daw::Effect& e) { return std::make_unique<DelayEffect> (h, e); }
} // namespace daw::fx
