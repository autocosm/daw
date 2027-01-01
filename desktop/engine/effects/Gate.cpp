/* Noise Gate: opens for what is loud enough and closes again behind it: src/gate.js. Three ways to work:
   - gate: a switch. It opens when a peak goes over Threshold, stays open as long as peaks keep coming over the lower level it closes at, and Hold longer, and then closes.
   - expand: no switch. The further a sound is below Threshold, the more it is turned down, by Ratio.
   - duck: the gate the other way round. It turns the sound down while something else is loud.

   `over` is 1 for every sample whose peak is over the threshold. `held` counts those within the last moments, as long as Hold. What comes out goes
   back, 128 samples late, and turns the level up by as much as the closing level is below the threshold. A Follower makes the fade out of the
   switch. An attack that is too short for it comes from the switch itself (`quick`), which fades what the detector says to nothing until that has
   opened too. The sound itself goes through no filter: what is added to it is a copy that is turned to minus the part to be taken away, so that an
   open gate changes no sample. */
#include "Kinds.h"

#include <array>

namespace daw::fx {
namespace {

// decibels: a Range that means silence; where detection ends; the threshold and the reduction that stand for an open gate
constexpr double SILENT = 80, FLOOR = -90, OPEN = 100, FULL = OPEN * .95;
constexpr double LOW = 20, HIGH = 20000; // these leave an end open
constexpr double ZOOM = 256;             // how much the smallest gains are enlarged, since a table is too coarse for them
constexpr double QUICK = .002;           // seconds: the shortest attack of the detector
constexpr int SIZE = 8193, MID = 4096;

template <class F> Wave table (F&& f) { std::vector<float> x ((size_t) SIZE); for (int i = 0; i < SIZE; i++) x[(size_t) i] = (float) f ((i - MID) / (double) MID); return wave (std::move (x)); }

/* From the detector's gain, by way of how far the switch is open, to how much is taken away: 0 for nothing and -1 for all of Range. */
double at (double g, bool duck) { const double open = g <= 0 ? 1 : std::clamp ((-decibels (g) / FULL - .015) / .965, 0., 1.); return -(duck ? open : 1 - open); }
struct Tables { Wave step, some, raise, clip; std::array<Wave, 2> far, near; };
const Tables& tables() {
  static const Tables all = [] {
    Tables t;
    t.step = table ([] (double x) { return std::abs (x) >= .5 ? 1 : 0; });
    t.some = table ([] (double x) { return x >= .4 ? 1 : 0; });
    t.raise = table ([] (double x) { return x < -.996 ? -1 : x >= 0 ? 0 : loud (x * SILENT) - 1; }); // how much of a sound has to be added to it for so many decibels. The end is silence
    t.clip = wave ({ -1, 0, 1 });
    for (const bool duck : { false, true }) { // together they are the whole way
      t.far[duck] = table ([&] (double x) { return at (std::max (1 / ZOOM, x), duck); });
      t.near[duck] = table ([&] (double x) { return at (x / ZOOM, duck) - at (1 / ZOOM, duck); });
    }
    return t;
  }();
  return all;
}

} // namespace

/* Zero until just before 0, then a bend `k` wide, then straight up; and the same for coming close to a most. */
static double soft (double x, double k) { return x <= -k / 2 ? 0 : x >= k / 2 ? x : (x + k / 2) * (x + k / 2) / (2 * k); }
double GateLaw::out (double level) const { const double y = slope * soft (threshold - level, knee); return -(range - soft (range - y, range / 2)); }
std::optional<GateLaw> gateLaw (const Settings& p) {
  const double s = p["ratio"] - 1, k = p["knee"], T = p["threshold"], R = p["range"], far = std::max (k / 2, 1.25 * R / s);
  if (R < .05) return {};
  return GateLaw { s, std::max (FLOOR, T - far), std::min (20., T + k / 2), T, k, R };
}

namespace {

class Gate final : public ParamEffect {
public:
  Gate (Hand& h, const daw::Effect& saved) : ParamEffect (h, saved), past (ctx, dry), trim (gain()), hear (both()), taken (gain (-1)) {
    body.sides (2);
    input.disconnect (dry); past.set (&input, held); // what goes past it has to come as late
    // the sound, and what is taken away from it, side by side
    auto& late = delay (.1, held);
    auto& split = ctx.make<Splitter>();
    auto& join = ctx.make<Merger>();
    body.connect (late).connect (trim).connect (wet);
    late.connect (split);
    for (int i = 0; i < 2; i++) {
      auto& g = ctx.make<Gain> (0);
      (down[(size_t) i] = &gain())->connect (ctx.make<Shaper> (tables().raise)).connect (g.gain);
      split.connect (g, i);
      g.connect (join, 0, i);
    }
    join.connect (trim); join.connect (taken);
    // what it reacts to
    Node* last = nullptr;
    for (size_t i = 0; i < 4; i++) {
      auto& f = filter (i < 2 ? Biquad::Type::highpass : Biquad::Type::lowpass, 350, decibels (i % 2 == 0 ? .5412 : 1.3066)); // 24 decibels an octave
      f.sides (2);
      cuts[i] = &f;
      if (last) last->connect (f);
      last = &f;
    }
    last->connect (hear);
    body.connect (*cuts[0]);
  }
  bool active() const override { return on && (p["range"] > .05 || std::abs (p["output"]) > .01); }
  void show (Glass::Now& to) noexcept override {
    ear (to, hear);
    for (size_t i = 0; i < 2; i++) to.values[i] = (float) (std::clamp (last (*down[i]), -1.f, 0.f) * SILENT);
  }
  Node* solo() override { return listening == "key" ? &hear : &taken; }
  double tail() const override { return .1 + held; }
  bool widens() const override { return p.is ("link", "apart"); }

  void apply() override {
    const double low = std::min (p["low"], p["high"]), high = std::max (p["low"], p["high"]);
    for (size_t i = 0; i < 2; i++) aim (cuts[i]->frequency, low <= LOW ? 0 : low); // at the very ends a filter lets everything through as it is
    for (size_t i = 2; i < 4; i++) aim (cuts[i]->frequency, high >= HIGH ? ctx.rate / 2 : std::min (high, ctx.rate * .49));
    if (! lane || lane->shape != shape() || leaps()) build(); else turn();
    aim (trim.gain, loud (p["output"]));
  }

private:
  /* What works out how far to turn down, for both sides together or for one. */
  struct Part {
    Gain *cut, *depth, *fade;
    Shaper* map;
    std::unique_ptr<Follower> det;
    Gain *level = nullptr, *count = nullptr, *held = nullptr, *lift = nullptr, *skip = nullptr; // of the switch
    Biquad* quick = nullptr;
    Gain *low = nullptr, *high = nullptr; // of the expander
    Group ones; double built = 0; Hand::Work next;
  };
  struct Lane {
    std::string shape, rule;
    std::optional<GateLaw> law;
    Gain* start;
    std::vector<std::unique_ptr<Part>> parts;
    Group blocks;
  };
  bool switches() const { return ! p.is ("mode", "expand"); }
  std::string shape() const { return p.text ("mode") + ',' + p.text ("link"); }

  /* The one before plays on until this one has found its level. */
  void build() {
    const double t = hand.now();
    const auto old = lane;
    const bool apart = p.is ("link", "apart"), duck = p.is ("mode", "duck");
    const auto& T = tables();
    lane = std::make_shared<Lane>();
    lane->shape = shape();
    Group blocks;
    {
      const Gather gather (ctx, blocks);
      lane->start = &both();
      auto& ears = ctx.make<Splitter>();
      lane->start->connect (ears);
      for (int i = 0; i < (apart ? 2 : 1); i++) {
        auto& x = *lane->parts.emplace_back (std::make_unique<Part>());
        x.map = &ctx.make<Shaper>(); x.cut = &gain(); x.depth = &gain(); x.fade = &gain();
        if (switches()) {
          x.level = &gain (0); x.count = &gain (apart ? 1 : 2); x.held = &gain(); x.lift = &gain (0); x.skip = &gain (0);
          auto& open = ctx.make<Shaper> (T.some);
          if (apart) ears.connect (*x.level, i); else lane->start->connect (*x.level); // both sides come down to one, at half of each
          x.count->sides (1);
          x.level->connect (ctx.make<Shaper> (T.step)).connect (*x.count);
          x.held->connect (open);
          open.connect (delay (.1, QUANTUM / ctx.rate)).connect (*x.lift).connect (x.level->gain);
          x.det = std::make_unique<Follower> (hand);
          open.connect (x.det->input);
          x.map->setCurve (T.far[duck]);
          x.det->output.connect (gain (ZOOM)).connect (ctx.make<Shaper> (T.near[duck])).connect (*x.cut);
          x.quick = &filter (Biquad::Type::lowpass, 350, decibels (.5));
          open.connect (*x.quick).connect (*x.skip).connect (x.cut->gain);
        } else {
          x.low = &gain(); x.high = &gain(); // no louder than `hi`, or it would take long to come back from there
          x.low->connect (ctx.make<Shaper> (T.clip)).connect (*x.high);
          x.det = std::make_unique<Follower> (hand, false, x.low, x.high);
          if (apart) ears.connect (x.det->input, i); else lane->start->connect (x.det->input);
        }
        x.det->output.connect (*x.map).connect (*x.cut).connect (*x.depth).connect (*x.fade);
        for (int k = 0; k < 2; k++) if (! apart || k == i) x.fade->connect (*down[(size_t) k]);
      }
      hear.connect (*lane->start);
      turn (true);
    }
    lane->blocks = std::move (blocks);
    if (! old) return;
    if (t - born < .05) { drop (*old); return; } // nothing has come through yet
    const double when = t + .13;
    for (const auto* l : { lane.get(), old.get() }) {
      const double to = l == lane.get() ? 1 : 0;
      for (const auto& x : l->parts) { auto& g = x->fade->gain; g.cancel (t); g.setAt (1 - to, t); g.setAt (1 - to, when); g.lineTo (to, when + .03); }
    }
    hand.after (.25, [this, old] { drop (*old); });
  }
  void drop (Lane& l) {
    for (auto& x : l.parts) { Hand::forget (x->next); ctx.retire (std::move (x->ones)); }
    l.parts.clear();
    ctx.retire (std::move (l.blocks));
  }
  /* How long the gate stays open. The filter before goes on until the new one has heard as much, and only then comes the next. */
  void hold (Part& x, bool first) {
    if (x.next) return;
    const double seconds = x.built = p["hold"];
    Group made;
    {
      const Gather gather (ctx, made);
      auto all = std::make_shared<Sample>();
      all->rate = ctx.rate;
      all->sides.emplace_back ((size_t) std::max (1., std::floor (seconds * ctx.rate + .5)), 1.f);
      auto& node = ctx.make<Convolver> (std::move (all), false);
      node.sides (1);
      x.count->connect (node).connect (*x.held);
    }
    auto old = std::make_shared<Group> (std::exchange (x.ones, std::move (made)));
    if (first) return;
    x.next = hand.after (seconds + .01, [this, &x, old] { x.next = nullptr; ctx.retire (std::move (*old)); if (x.built != p["hold"]) hold (x, false); });
  }

  /* Hands the settings to what is there. */
  void turn (bool first = false) {
    const auto to = [&] (Param& x, double v) { if (first) { x.set (v); x.aimed = v; } else aimNew (x, v); };
    if (switches()) {
      const double T = .5 / loud (p["threshold"]);
      for (auto& x : lane->parts) {
        to (x->depth->gain, p["range"] / SILENT); to (x->level->gain, T); to (x->lift->gain, T * (loud (p["close"]) - 1));
        x->det->set ({ -OPEN, 20, 0, std::max (QUICK, p["attack"]) / 2, std::min (1., p["release"] / 1.75) }); // the release to ask for, measured
        to (x->quick->frequency, .93 / std::min (QUICK, p["attack"])); to (x->skip->gain, ! p.is ("mode", "duck") && p["attack"] < QUICK ? -1 : 0);
        if (first) hold (*x, true);
        else if (x->built != p["hold"]) hand.at ([this, l = std::weak_ptr (lane), y = x.get()] { if (const auto here = l.lock(); here && ! here->parts.empty() && y->built != p["hold"]) hold (*y, false); });
      }
      return;
    }
    const auto law = lane->law = gateLaw (p);
    const double s = law ? std::clamp (law->slope, .05, .95) : .5, lo = law ? law->lo : 0, hi = std::max (lo + .5, law ? law->hi : 0);
    std::string rule;
    for (const double v : { p["range"], p["ratio"], p["knee"], lo - p["threshold"], hi - p["threshold"] }) rule += std::to_string (std::round (v * 1000)) + ' ';
    Wave curve;
    if (rule != lane->rule) {
      const double least = loud (-s * (hi - lo)) * .9;
      curve = table ([&] (double g) { return ! law || g < least ? 0 : law->out (std::min (hi, lo - decibels (g) / s)) / SILENT; });
      lane->rule = rule;
    }
    for (auto& x : lane->parts) {
      to (x->low->gain, loud (-hi)); to (x->high->gain, loud (hi));
      x->det->set ({ lo, 1 / (1 - s), 0, p["attack"], p["release"] });
      if (! curve) continue;
      if (first) x->map->setCurve (curve);
      else hand.at ([l = std::weak_ptr (lane), y = x.get(), curve] { if (const auto here = l.lock(); here && ! here->parts.empty()) y->map->setCurve (curve); });
    }
  }
  /* Whether the expander's rule is about to change so much at once that it would click, unless it is built anew and faded over to. */
  bool leaps() const {
    if (switches()) return false;
    const auto law = gateLaw (p);
    for (double L = FLOOR; L <= 0; L += 6) if (std::abs ((law ? law->out (L) : 0) - (lane->law ? lane->law->out (L) : 0)) > 3) return true;
    return false;
  }
  /* Listens to the other track if there is one, or else to this one. */
  void keyed() override {
    if (keyNode && own) { body.disconnect (*cuts[0]); keyIn.connect (*cuts[0]); own = false; }
    else if (! keyNode && ! own) { keyIn.disconnect (*cuts[0]); body.connect (*cuts[0]); own = true; }
  }

  Wire past;
  Gain &trim, &hear, &taken; // `taken` is what is taken away, for somebody who wants to hear that
  std::array<Gain*, 2> down {};     // what goes in here is how far each side is turned down, in decibels and parts of SILENT
  std::array<Biquad*, 4> cuts {};
  std::shared_ptr<Lane> lane;
  bool own = true;
};

} // namespace
std::unique_ptr<Effect> makeGate (Hand& h, const daw::Effect& e) { return std::make_unique<Gate> (h, e); }
} // namespace daw::fx
