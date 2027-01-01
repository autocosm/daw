/* Multiband compressor: up to six bands, each with its own level detector and its own way to react: src/multiband.js.

   Two choices make four ways to react: whether a band makes the sound more even (compress) or less (expand), and whether it does so by
   turning down (Range below 0) or up (above 0). `Law` is that rule. The gain never goes past Range.

   A band turns its part of the sound up and down in one of two ways:
   - natural: a filter whose gain moves: a bell for narrow bands, two shelves for wide ones, one for a band with an open end. It takes no
     time, and at rest it changes nothing at all. The filters stand still, and only how much of each is added moves, since a filter that is
     turned fast thumps.
   - linear: a filter with linear phase takes the band out, and its louder or softer copy makes up the difference. */
#include "Curves.h"
#include "Kinds.h"

#include <array>

namespace daw::fx {
namespace {

using T = Biquad::Type;
using Ends = std::array<double, 2>; // hertz
using Four = std::array<double, 4>; // from left to left, from left to right, from right to left, from right to right
constexpr int COUNT = 6;
constexpr double LOW = 20, HIGH = 20000, FLOOR = -90; // decibels where detection ends
constexpr double WIDE = 3;  // octaves from which a band has two shelves instead of a bell
constexpr double SPAN = 60; // decibels for a full signal, see `raise`

/* The filters of a cut of 12, 24 or 48 decibels an octave, as their Q. */
std::vector<double> cuts (double steep) { return steep == 12 ? std::vector { .7071 } : steep == 48 ? std::vector { .5098, .6013, .9, 2.5629 } : std::vector { .5412, 1.3066 }; }
/* Turns a signal that stands for decibels, in parts of SPAN, into how much has to be added to a sound to make it that much louder. No change is exactly nothing. */
const Wave& raise() {
  static const Wave w = [] { std::vector<float> x (8193); for (int i = 0; i < 8193; i++) x[(size_t) i] = (float) (loud ((i / 4096. - 1) * SPAN) - 1); return wave (std::move (x)); }();
  return w;
}
/* Zero until just before 0, then a bend `k` wide, then straight up. */
double soft (double x, double k) { return x <= -k / 2 ? 0 : x >= k / 2 ? x : (x + k / 2) * (x + k / 2) / (2 * k); }
double most (double y, double m) { return m - soft (m - y, m / 2); }

/* What a filter does to a frequency: a real and an imaginary part. */
struct Part { std::optional<T> type; double q, share; };
std::array<double, 2> through (const Part& part, double at, double rate, double f) {
  if (! part.type) return { 1, 0 };
  const double w0 = 2 * std::numbers::pi * std::min (at, rate * .49) / rate, c = std::cos (w0), k = std::sin (w0) / (2 * part.q);
  const auto [b0, b1, b2] = *part.type == T::bandpass ? std::array { k, 0., -k } : *part.type == T::lowpass ? std::array { (1 - c) / 2, 1 - c, (1 - c) / 2 } : std::array { (1 + c) / 2, -1 - c, (1 + c) / 2 };
  const double w = 2 * std::numbers::pi * f / rate, x = std::cos (w), y = -std::sin (w), u = std::cos (2 * w), v = -std::sin (2 * w);
  const double a = b0 + b1 * x + b2 * u, b = b1 * y + b2 * v, d = 1 + k - 2 * c * x + (1 - k) * u, e = -2 * c * y + (1 - k) * v, m = d * d + e * e;
  return { (a * d + b * e) / m, (b * d - a * e) / m };
}

enum class Kind { all, low, high, bell, wide };
Kind kindOf (const Ends& e) { return e[0] <= LOW ? e[1] >= HIGH ? Kind::all : Kind::low : e[1] >= HIGH ? Kind::high : std::log2 (e[1] / e[0]) < WIDE ? Kind::bell : Kind::wide; }

/* A natural band as a row of stages. Each adds some of what its filters let through to the sound. With `highpass` for all of the gain and
   `bandpass` for half of it, in decibels, that is a shelf. */
struct Stages { double hz, share; std::vector<Part> parts; };
/* What such a row does to a frequency when the band is turned by `gain`, in decibels. */
double levelOf (const std::vector<Stages>& list, double gain, double rate, double f) {
  double dB = 0;
  for (const auto& s : list) {
    double re = 1, im = 0;
    for (const auto& part : s.parts) { const auto [a, b] = through (part, s.hz, rate, f); const double much = loud (gain * s.share * part.share) - 1; re += much * a; im += much * b; }
    dB += 10 * std::log10 (std::max (1e-9, re * re + im * im));
  }
  return dB;
}
/* `usual` is the gain it is laid out for. */
std::vector<Stages> layOut (const Ends& ends, double usual, double rate) {
  const auto [low, high] = ends;
  const double lean = loud (usual / 4);
  const auto shelf = [&] (T type, double at, double share) {
    const double way = (type == T::highpass ? 1 : -1) * (share > 0 ? 1 : share < 0 ? -1 : 0);
    return Stages { at * std::pow (lean, way), share, { { type, HALF, 1 }, { T::bandpass, HALF, .5 } } };
  };
  switch (kindOf (ends)) {
    case Kind::all: return { { 1000, 1, { { std::nullopt, 1, 1 } } } };
    case Kind::low: return { shelf (T::lowpass, high, 1) };
    case Kind::high: return { shelf (T::highpass, low, 1) };
    case Kind::bell: return { { std::sqrt (low * high), 1, { { T::bandpass, loud (usual / 2) / (2 * std::sinh (std::numbers::ln2 / 2 * std::max (.05, std::log2 (high / low)))), 1 } } } };
    case Kind::wide: break;
  }
  const auto pair = [&] (double k) { return std::vector<Stages> { shelf (T::highpass, low, k), shelf (T::highpass, high, -k) }; };
  const double G = std::abs (usual) < 1 ? 1 : usual;
  return pair (std::clamp (G / levelOf (pair (1), G, rate, std::sqrt (low * high)), 1., 1.6)); // so that its middle gets all of it
}
/* How much of a frequency belongs to a band with linear phase, from 0 to 1. */
double partOf (const Ends& e, double steep, double f) {
  const double m = steep / 6, up = e[0] <= LOW ? 1 : 1 / (1 + std::pow (e[0] / std::max (f, 1e-3), m)), down = e[1] >= HIGH ? 1 : 1 / (1 + std::pow (f / e[1], m));
  return up * down;
}

std::string named (const char* k, int n) { return k + std::to_string (n); }
Ends endsOf (const Settings& p, int n) { const double x = p[named ("low", n)], y = p[named ("high", n)]; return { std::min (x, y), std::max (x, y) }; }
/* Laid out for a gain a little past the middle of what the band may do. */
std::vector<Stages> stages (const Settings& p, int n, double rate) {
  return layOut (endsOf (p, n), std::clamp (p[named ("gain", n)] + (bandLaw (p, n) ? .6 * p[named ("range", n)] * p["amount"] : 0), -36., 36.), rate);
}

class Multiband final : public ParamEffect {
public:
  Multiband (Hand& h, const daw::Effect& saved) : ParamEffect (h, saved), past (ctx, dry), trim (gain()) {
    for (int n = 0; n < COUNT; n++) { auto& s = seen[(size_t) n]; s.level = &gain(); s.turned = &gain(); s.sense = &both(); }
    body.sides (2);
    input.disconnect (dry); past.set (&input, held); // what goes past it has to come as late
    trim.connect (wet);
  }
  ~Multiband() override { if (! core) return; if (core->before) drop (core->before); drop (core); }
  bool active() const override {
    if (! on) return false;
    if (std::abs (p["output"]) > .01) return true;
    for (int n = 1; n <= COUNT; n++) if (works (n)) return true;
    return false;
  }
  void show (Glass::Now& to) noexcept override {
    for (size_t n = 0; n < COUNT; n++) {
      to.values[2 * n] = (float) (last (*seen[n].turned) * SPAN);
      const auto& b = seen[n].level->pull();
      to.values[2 * n + 1] = b.silent ? 0 : *std::max_element (b.side (0), b.side (0) + QUANTUM);
    }
  }
  /* One band of what comes out, or with "3 key" what the third one reacts to. */
  Node* solo() override {
    const int n = heardBand();
    if (n < 1) return nullptr;
    if (listening.ends_with ("key")) return seen[(size_t) n - 1].sense;
    if (! alone.out) {
      Node* last = &trim;
      for (size_t i = 0; i < 4; i++) { auto& f = filter (i < 2 ? T::highpass : T::lowpass, 350, decibels (i % 2 == 0 ? .5412 : 1.3066)); if (! i) f.sides (2); last = &last->connect (f); alone.cuts[i] = &f; }
      auto& from = split (*last);
      alone.out = &ctx.make<Merger>();
      for (int i = 0; i < 4; i++) { auto& g = gain (i == 0 || i == 3); from.connect (g, i >> 1); g.connect (*alone.out, 0, i & 1); alone.cells[(size_t) i] = &g; }
    }
    const auto [low, high] = ends (n);
    for (size_t i = 0; i < 4; i++) aim (alone.cuts[i]->frequency, i < 2 ? low <= LOW ? 0 : low : high >= HIGH ? ctx.rate / 2 : std::min (high, ctx.rate * .49), .01);
    const Four cells = is ("place", n, "mid") ? Four { .5, .5, .5, .5 } : is ("place", n, "side") ? Four { .5, -.5, -.5, .5 } : Four { 1, 0, 0, 1 };
    for (size_t i = 0; i < 4; i++) aim (alone.cells[i]->gain, cells[i], .01);
    return alone.out;
  }
  double tail() const override {
    double most = 0;
    for (int n = 1; n <= COUNT; n++) if (there (n)) most = std::max (most, 3 * of ("release", n) + 4 / of ("low", n));
    return .2 + most + held * 2;
  }
  bool widens() const override {
    if (! engaged()) return false;
    for (int n = 1; n <= COUNT; n++) if (there (n) && is ("place", n, "apart")) return true;
    return false;
  }
  void keyed() override { if (core) apply(); }
  void settle() override { if (core && core->shape != shape()) apply(); else Effect::settle(); }
  void apply() override {
    if (! core || core->shape != shape() || leaps()) build(); else turn();
    aim (trim.gain, loud (p["output"]));
    Effect::settle();
  }

private:
  int heardBand() const { return listening.empty() || listening[0] < '1' || listening[0] > '0' + COUNT ? 0 : listening[0] - '0'; }
  double of (const char* k, int n) const { return p[named (k, n)]; }
  bool is (const char* k, int n, const char* choice) const { return p.is (named (k, n), choice); }
  bool there (int n) const { return ! is ("on", n, "none"); }
  bool works (int n) const { return is ("on", n, "on") && (std::abs (of ("gain", n)) > .01 || law (n)); }
  Ends span (const char* a, const char* b, int n) const { const double x = of (a, n), y = of (b, n); return { std::min (x, y), std::max (x, y) }; }
  Ends ends (int n) const { return span ("low", "high", n); }
  /* The frequencies that a band reacts to. */
  Ends heard (int n) const { return is ("hears", n, "band") ? ends (n) : span ("from", "to", n); }
  bool other (int n) const { return is ("hears", n, "track") && keyNode; } // whether it reacts to another track
  bool linear() const { return ! p.is ("phase", "natural"); }

  std::optional<Law> law (int n) const { return bandLaw (p, n); }
  std::vector<Stages> stagesOf (int n) const { return stages (p, n, ctx.rate); }
  /* Whether a band has to be there: it does something, or automation may make it. */
  bool runs (int n) const { return there (n) && (works (n) || heardBand() == n || moves ({ named ("on", n), named ("range", n), named ("ratio", n), named ("gain", n), "amount" })); }
  /* What the blocks depend on. */
  using Shape = std::vector<std::array<int, 6>>;
  Shape shape() const {
    Shape all;
    for (int n = 1; n <= COUNT; n++) {
      if (! runs (n)) { all.push_back ({ -1 }); continue; }
      const int place = is ("place", n, "both") ? 0 : is ("place", n, "apart") ? 1 : is ("place", n, "mid") ? 2 : 3;
      all.push_back ({ linear() ? -1 : (int) kindOf (ends (n)), place, is ("sense", n, "average"), (int) of ("steep", n), other (n), (int) kindOf (heard (n)) });
    }
    return all;
  }

  struct Lane { std::unique_ptr<Follower> follower; Gain *down, *up; Shaper* map; Gain *much, *all; };
  struct Fixed { Biquad* node; T type; size_t stage, part; Param* share; };
  struct Band {
    int n;
    std::vector<Lane> lanes;
    std::vector<Fixed> filters;
    std::vector<std::pair<Biquad*, size_t>> cuts; // with the end of the range that each stands at
    std::unique_ptr<LongFilter> fir;
    Gain* sense;
    Constant* base;                               // the band's own gain
    std::optional<Law> law;
    std::vector<int64_t> rule;
    std::vector<double> sought;
  };
  struct Core {
    Shape shape;
    Gain *start, *fade;
    DelayLine *late, *early, *key = nullptr;
    std::vector<Band> bands;
    double made, at;
    std::shared_ptr<Core> before;
    Hand::Work later;
    Group blocks;
  };
  using CorePtr = std::shared_ptr<Core>;

  void drop (const CorePtr& c) {
    for (auto& b : c->bands) b.fir.reset();
    ctx.retire (std::move (c->blocks));
    c->blocks.clear(); c->bands.clear();
  }
  Splitter& split (Node& node) { auto& s = ctx.make<Splitter>(); node.connect (s); return s; }
  /* The middle or the sides of a sound, on both of its sides. */
  Node& tap (Node& node, bool middle) {
    auto& from = split (node);
    auto& to = ctx.make<Merger>();
    const Four cells = middle ? Four { .5, .5, .5, .5 } : Four { .5, -.5, -.5, .5 };
    for (int i = 0; i < 4; i++) { auto& g = gain (cells[(size_t) i]); from.connect (g, i >> 1); g.connect (to, 0, i & 1); }
    return to;
  }
  /* Lets `node` through as loud as `raise` says for a share of the decibels in `lane`. */
  std::pair<Gain*, Param*> vca (Node& node, const Lane& lane, double share) {
    auto &g = gain (0), &part = gain (share);
    lane.all->connect (part).connect (ctx.make<Shaper> (raise())).connect (g.gain);
    node.connect (g);
    return { &g, &part.gain };
  }
  Node& run (Node& node, const Lane& lane, Band& b, const std::vector<Stages>& list) {
    Node* from = &node;
    for (size_t k = 0; k < list.size(); k++) {
      auto& to = gain();
      from->connect (to);
      for (size_t j = 0; j < list[k].parts.size(); j++) {
        const auto& part = list[k].parts[j];
        auto* f = part.type ? &filter (*part.type) : nullptr;
        const auto [g, share] = vca (f ? from->connect (*f) : *from, lane, list[k].share * part.share);
        g->connect (to);
        b.filters.push_back ({ f, part.type.value_or (T::lowpass), k, j, share });
      }
      from = &to;
    }
    return *from;
  }

  /* Builds all bands and fades over to them. A new detector is closed for a tenth of a second, and the bands before play on that long. */
  void build() {
    const double t = hand.now();
    const auto old = core;
    core = std::make_shared<Core>();
    auto& now = *core;
    now.shape = shape(); now.made = now.at = t;
    if (old) look (*old, false);
    Group blocks;
    {
      const Gather gather (ctx, blocks);
      now.start = &both(); now.fade = &gain(); now.late = &wide (1); now.early = &wide (1); // the sound itself, and what the detectors get
      if (old) now.fade->gain.set (0);
      now.start->connect (*now.late); now.start->connect (*now.early);
      Node* last = now.late;
      Gain* sum = linear() ? &both() : nullptr;
      if (sum) now.late->connect (*sum);
      for (int n = 1; n <= COUNT; n++) if (runs (n)) {
        auto& b = now.bands.emplace_back();
        b.n = n;
        const bool apart = is ("place", n, "apart"), middle = is ("place", n, "mid"), all = is ("place", n, "both");
        // what it reacts to
        Node* hear = now.early;
        if (other (n)) { if (! now.key) { now.key = &wide (1); keyIn.connect (*now.key); } hear = now.key; }
        if (! all && ! apart) hear = &tap (*hear, middle);
        const auto range = kindOf (heard (n));
        for (const size_t end : { 0, 1 }) if (range != Kind::all && range != (end ? Kind::high : Kind::low)) for (const double q : cuts (of ("steep", n))) {
          auto& f = filter (end ? T::lowpass : T::highpass, 350, decibels (q));
          hear = &hear->connect (f);
          b.cuts.push_back ({ &f, end });
        }
        auto& sense = both();
        hear->connect (sense);
        b.sense = &sense;
        b.base = &ctx.make<Constant> (0); b.base->offset.aimed = 0; b.base->start (t);
        auto* ears = apart ? &split (sense) : nullptr;
        for (int i = 0; i < (apart ? 2 : 1); i++) {
          auto& l = b.lanes.emplace_back();
          l.down = &gain(); l.up = &gain(); l.map = &ctx.make<Shaper>(); l.much = &gain(); l.all = &gain();
          l.down->connect (ctx.make<Shaper> (wave ({ -1, 0, 1 }))).connect (*l.up); // no louder than `hi`, or it would take long to come back from there
          l.follower = std::make_unique<Follower> (hand, is ("sense", n, "average"), l.down, l.up);
          if (ears) ears->connect (l.follower->input, i); else sense.connect (l.follower->input);
          l.follower->output.connect (*l.map).connect (*l.much).connect (*l.all);
          b.base->connect (*l.all);
        }
        // what it does
        if (sum) {
          b.fir = std::make_unique<LongFilter> (hand, LongFilter::taps (p.text ("phase"), ctx.rate));
          (all || apart ? static_cast<Node&> (*now.start) : tap (*now.start, middle)).connect (b.fir->input);
          if (apart) {
            auto& from = split (b.fir->output);
            auto& to = ctx.make<Merger>();
            for (int i = 0; i < 2; i++) { auto& side = gain(); from.connect (side, i); vca (side, b.lanes[(size_t) i], 1).first->connect (to, 0, i); }
            to.connect (*sum);
          } else vca (b.fir->output, b.lanes[0], 1).first->connect (*sum);
          continue;
        }
        const auto list = stagesOf (n);
        if (all) last = &run (*last, b.lanes[0], b, list);
        else if (apart) {
          auto& from = split (*last);
          auto& to = ctx.make<Merger>();
          for (int i = 0; i < 2; i++) { auto& side = gain(); from.connect (side, i); run (side, b.lanes[(size_t) i], b, list).connect (to, 0, i); }
          last = &to;
        } else {
          auto& part = tap (*last, middle);
          auto &to = both(), &minus = gain (-1);
          last->connect (to); run (part, b.lanes[0], b, list).connect (to); part.connect (minus).connect (to);
          last = &to;
        }
      }
      (sum ? *sum : *last).connect (*now.fade).connect (trim);
      turn (true);
      body.connect (*now.start);
    }
    look (now, true);
    now.blocks = std::move (blocks);
    if (! old) return;
    const bool early = old->before && t < old->at;
    const auto sounding = early ? old->before : old;
    if (t - born < .05) { // nothing has come through yet
      for (const auto& c : { old, old->before }) if (c) { Hand::forget (c->later); drop (c); }
      now.fade->gain.set (1);
      return;
    }
    if (early) { Hand::forget (old->later); drop (old); } // replaced before it was heard
    if (t > sounding->made + .05) {
      double wait = now.bands.empty() ? 0 : .13;
      for (const auto& b : now.bands) if (b.fir) wait = std::max (wait, b.fir->full() + .02);
      now.at = t + wait;
    }
    const double at = now.at;
    auto &out = sounding->fade->gain, &into = now.fade->gain;
    now.before = sounding;
    into.setAt (0, t); into.setAt (0, at); into.lineTo (1, at + .02);
    out.cancel (t); out.setAt (1, t); out.setAt (1, at); out.lineTo (0, at + .02);
    now.later = hand.after (at - t + .08, [this, sounding, here = std::weak_ptr (core)] { drop (sounding); if (const auto c = here.lock()) c->before = nullptr; });
  }

  /* Joins the blocks that `show` and `solo` ask to what there is now, or parts them. */
  void look (Core& c, bool joined) {
    for (auto& b : c.bands) {
      const auto& s = seen[(size_t) b.n - 1];
      const auto to = [&] (Node& from, Node& there) { if (joined) from.connect (there); else from.disconnect (there); };
      to (*b.sense, *s.sense);
      for (const auto& l : b.lanes) { to (*l.much, *s.turned); to (l.follower->level, *s.level); }
      if (joined) s.turned->gain.set (b.lanes.size() > 1 ? .5 : 1);
    }
  }
  /* Hands the settings to the bands there are. */
  void turn (bool first = false) {
    const double rate = ctx.rate, top = rate * .49, ahead = std::min (p["ahead"], held);
    const auto to = [&] (Param& x, double v) { if (first) { x.set (v); x.aimed = v; } else aimNew (x, v); };
    to (core->late->time, held); to (core->early->time, held - ahead);
    if (core->key) to (core->key->time, held - ahead);
    for (auto& b : core->bands) {
      const int n = b.n;
      const auto where = ends (n), hears = heard (n);
      const bool runs = is ("on", n, "on");
      const auto rule = runs ? law (n) : std::nullopt;
      for (const auto& [f, end] : b.cuts) to (f->frequency, std::clamp (hears[end], 10., top));
      // the detector's gain stands for a level between `lo` and `hi`, and `map` turns that into what the band is to do
      const double s = rule ? std::clamp (rule->slope, .05, .95) : .5, lo = rule ? rule->lo : 0, hi = std::max (lo + .5, rule ? rule->hi : 0);
      for (const auto& l : b.lanes) {
        to (l.down->gain, loud (-hi)); to (l.up->gain, loud (hi));
        to (l.much->gain, p["amount"]);
        l.follower->set ({ lo, 1 / (1 - s), 0, of ("attack", n), of ("release", n) });
      }
      to (b.base->offset, (runs ? of ("gain", n) : 0) / SPAN);
      b.law = rule;
      std::vector<int64_t> now { 0 };
      const double t = of ("threshold", n);
      if (rule) { now = { is ("mode", n, "compress") ? 1 : 2 }; for (const double v : { of ("range", n), of ("ratio", n), of ("knee", n), lo - t, hi - t }) now.push_back (std::llround (v * 1000)); }
      if (b.rule != now) {
        b.rule = std::move (now);
        const double least = loud (-s * (hi - lo)) * .9; // no detector goes under it but one that has just been made
        std::vector<float> table (8193);
        if (rule) for (int i = 0; i < 8193; i++) if (const double g = (i - 4096) / 4096.; g >= least) table[(size_t) i] = (float) (rule->out (std::min (hi, lo - 20 * std::log10 (g) / s)) / p["amount"] / SPAN);
        hand.at ([c = std::weak_ptr (core), n, w = wave (std::move (table))] {
          if (const auto x = c.lock()) for (auto& band : x->bands) if (band.n == n) for (const auto& l : band.lanes) l.map->setCurve (w);
        });
      }
      if (b.fir) {
        std::vector<double> sought { where[0], where[1], of ("steep", n) };
        if (b.sought == sought) continue;
        b.sought = std::move (sought);
        const int taps = LongFilter::taps (p.text ("phase"), rate);
        b.fir->change ([where, taps, rate, steep = of ("steep", n)] {
          std::vector<float> all ((size_t) taps + 1);
          for (int k = 0; k <= taps; k++) all[(size_t) k] = (float) partOf (where, steep, k * rate / 2 / taps);
          return answers (taps, { { std::move (all), {} } });
        });
      } else {
        const auto list = stagesOf (n);
        for (const auto& f : b.filters) {
          const auto& stage = list[f.stage];
          const auto& part = stage.parts[f.part];
          to (*f.share, stage.share * part.share);
          if (f.node) { to (f.node->frequency, std::clamp (stage.hz, 10., top)); to (f.node->q, f.type == T::bandpass ? part.q : decibels (part.q)); }
        }
      }
    }
  }
  /* Whether a rule is about to change so much at once that it would click, unless the bands are built anew and faded over to. */
  bool leaps() const {
    for (const auto& b : core->bands) {
      const auto now = is ("on", b.n, "on") ? law (b.n) : std::nullopt;
      for (double level = FLOOR; level <= 0; level += 6) if (std::abs ((now ? now->out (level) : 0) - (b.law ? b.law->out (level) : 0)) > 3) return true;
    }
    return false;
  }

  Wire past;
  Gain& trim;
  struct Seen { Gain *level, *turned, *sense; };
  std::array<Seen, COUNT> seen {};  // of each band, for a picture
  struct { std::array<Biquad*, 4> cuts {}; std::array<Gain*, 4> cells {}; Merger* out = nullptr; } alone; // one band of what comes out, for `solo`
  CorePtr core;
};

} // namespace
double Law::out (double level) const { return sign * most (slope * soft (way * (level - threshold), knee), size); }
std::optional<Law> bandLaw (const Settings& p, int n) {
  const double R = p[named ("range", n)], t = p[named ("threshold", n)], k = p[named ("knee", n)], r = p[named ("ratio", n)], size = std::abs (R);
  const bool compress = p.is (named ("mode", n), "compress");
  const double s = compress ? 1 - 1 / r : r - 1;
  if (size < .05 || s < .002 || p["amount"] == 0) return {};
  const double way = compress == (R < 0) ? 1 : -1, far = std::max (k / 2, 1.25 * size / s);
  return Law { way, s, std::max (FLOOR, std::min (0., way > 0 ? t - k / 2 : t - far)), std::min (20., way > 0 ? t + far : t + k / 2), t, k, size, (R > 0 ? 1 : -1) * p["amount"] };
}
std::function<double (const std::array<double, 7>&, size_t)> bandsCurve (const Settings& p, double rate, const std::vector<double>& list) {
  struct Term { double share; std::vector<std::array<double, 2>> at; };
  struct One { int n; std::vector<double> part; std::vector<std::vector<Term>> stages; };
  auto all = std::make_shared<std::vector<One>>();
  const bool linear = ! p.is ("phase", "natural");
  for (int n = 1; n <= COUNT; n++) if (! p.is (named ("on", n), "none")) {
    One one { n, {}, {} };
    if (linear) for (const double f : list) one.part.push_back (partOf (endsOf (p, n), p[named ("steep", n)], f));
    else for (const auto& s : stages (p, n, rate)) {
      auto& terms = one.stages.emplace_back();
      for (const auto& part : s.parts) { auto& t = terms.emplace_back (Term { s.share * part.share, {} }); for (const double f : list) t.at.push_back (through (part, s.hz, rate, f)); }
    }
    all->push_back (std::move (one));
  }
  return [all, linear] (const std::array<double, 7>& gains, size_t i) {
    double sum = 1;
    for (const auto& one : *all) {
      const double g = gains[(size_t) one.n];
      if (g == 0) continue;
      if (linear) { sum += (loud (g) - 1) * one.part[i]; continue; }
      for (const auto& terms : one.stages) { double re = 1, im = 0; for (const auto& t : terms) { const double much = loud (g * t.share) - 1; re += much * t.at[i][0]; im += much * t.at[i][1]; } sum *= re * re + im * im; }
    }
    return linear ? 20 * std::log10 (std::max (1e-4, sum)) : 10 * std::log10 (std::max (1e-9, sum));
  };
}
std::unique_ptr<Effect> makeMultiband (Hand& h, const daw::Effect& e) { return std::make_unique<Multiband> (h, e); }
} // namespace daw::fx
