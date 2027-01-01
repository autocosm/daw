/* EQ: eight kinds of bands on both sides or one part of the sound, which another track can turn down, and with linear phase if wanted:
   src/effects.js. */
#include "Curves.h"
#include "Kinds.h"

#include <map>

namespace daw::fx {

namespace {
  using Type = Band::Type;
  using Place = Band::Place;
  constexpr int HALF_BANDS = 6; // from one half of a split node to the other
  constexpr std::array<const char*, 6> TYPES { "lowcut", "lowshelf", "bell", "notch", "highshelf", "highcut" };
  constexpr std::array<const char*, 5> PLACES { "both", "left", "right", "mid", "side" };

  Biquad::Type nodeOf (Type t) {
    using B = Biquad::Type;
    constexpr std::array<B, 6> all { B::highpass, B::lowshelf, B::peaking, B::notch, B::highshelf, B::lowpass };
    return all[(size_t) t];
  }
  /* The filter stages of a band. Cuts stack stages for steepness, with Butterworth resonances; the band's own Q raises or lowers the
     sharpest of them. */
  std::vector<Stage> stages (const Band& b) {
    if (! b.cuts()) return { { nodeOf (b.type), b.freq, b.gain, b.q } };
    const int n = (int) whole (b.slope / 12);
    std::vector<Stage> out;
    for (int k = 0; k < n; k++) {
      const double q = 1 / (2 * std::cos ((2 * k + 1) * std::numbers::pi / (4 * n)));
      out.push_back ({ nodeOf (b.type), b.freq, 0, k == n - 1 ? q * b.q / .71 : q });
    }
    return out;
  }
}

const Bands& flatBands() {
  static const Bands all = [] {
    Bands out;
    const auto set = [&] (int i, Type t, double f, bool on = true) { auto& b = out[(size_t) i]; b.type = t; b.freq = f; b.q = t == Type::bell ? 1 : .71; b.on = on; };
    set (0, Type::lowcut, 30, false); set (1, Type::lowshelf, 90); set (6, Type::highshelf, 9000); set (7, Type::highcut, 18000, false);
    int i = 2;
    for (const double f : { 220., 550., 1400., 3500. }) { set (i, Type::bell, f); set (i + HALF_BANDS, Type::bell, f, false); i++; }
    return out;
  }();
  return all;
}

Band Band::read (const Json& d, const Band& standard) {
  Band b = standard;
  if (! d.is_object()) return b;
  const auto number = [&] (const char* k, double& to, double least, double most) { const auto it = d.find (k); if (it != d.end() && it->is_number()) to = it->get<double>(); to = std::clamp (to, least, most); };
  const auto word = [&] (const char* k) { const auto it = d.find (k); return it != d.end() && it->is_string() ? it->get<std::string>() : std::string(); };
  for (size_t i = 0; i < TYPES.size(); i++) if (word ("type") == TYPES[i]) b.type = (Type) i;
  for (size_t i = 0; i < PLACES.size(); i++) if (word ("place") == PLACES[i]) b.place = (Place) i;
  if (const auto it = d.find ("on"); it != d.end() && it->is_boolean()) b.on = it->get<bool>();
  number ("slope", b.slope, 0, 100);
  if (b.slope != 12 && b.slope != 24 && b.slope != 48) b.slope = 12;
  number ("freq", b.freq, 20, 20000); number ("gain", b.gain, -24, 24); number ("q", b.q, .1, 30); number ("duck", b.duck, 0, 24);
  number ("threshold", b.threshold, -60, 0); number ("attack", b.attack, .001, .2); number ("release", b.release, .02, 1);
  if (const auto it = d.find ("key"); it != d.end() && it->is_string()) b.key = it->get<std::string>();
  return b;
}

Bands readBands (const Json& eq) {
  Bands out = flatBands();
  const auto list = eq.find ("bands");
  if (list != eq.end() && list->is_array()) for (size_t i = 0; i < std::min (out.size(), list->size()); i++) {
    const bool numbered = i > 1 && i != 6 && i != 7;
    Band b = Band::read ((*list)[i], out[i]);
    if (numbered ? ! b.round() : b.type != out[i].type) b.type = out[i].type;
    out[i] = b;
  }
  for (size_t i = 2; i < 6; i++) { // the two halves of a node go together
    Band &a = out[i], &b = out[i + HALF_BANDS];
    a.place = a.place == Place::right ? Place::left : a.place == Place::side ? Place::mid : a.place;
    if (a.place == Place::both) { b = flatBands()[i + HALF_BANDS]; continue; }
    b.place = a.place == Place::left ? Place::right : Place::side;
    const bool first = ! a.key.empty() || b.key.empty();
    const Band& from = first ? a : b;
    Band& to = first ? b : a;
    to.key = from.key; to.threshold = from.threshold; to.attack = from.attack; to.release = from.release;
  }
  return out;
}

namespace {

class Eq final : public Effect {
public:
  Eq (Hand& h, const daw::Effect& saved) : Effect (h, saved), trim (gain()) {
    for (auto& g : ducked) g = &gain();
    if (latency() > 0) { auto& late = wide (1); late.time.set (latency()); input.disconnect (dry); input.connect (late).connect (dry); } // what goes past it has to come as late
    trim.connect (wet);
  }
  void show (Glass::Now& to) noexcept override { for (size_t i = 0; i < ducked.size(); i++) to.values[i] = last (*ducked[i]); }
  /* Only what is around one band. One part of the sound is played in the middle. */
  Node* solo() override {
    const int i = std::atoi (listening.c_str());
    if (i < 0 || i >= BANDS) return nullptr;
    if (! alone.out) {
      alone.around = &ctx.make<Biquad> (Biquad::Type::bandpass);
      auto& both_ = both();
      auto& split = ctx.make<Splitter>();
      auto& join = ctx.make<Merger>();
      body.connect (both_).connect (split);
      for (int k = 0; k < 4; k++) { auto& g = gain (k == 0 || k == 3); split.connect (g, k & 1); g.connect (join, 0, k >> 1); alone.cells[(size_t) k] = &g; }
      join.connect (*alone.around);
      alone.out = alone.around;
      if (latency() > 0) { auto& late = wide (1); late.time.set (latency()); alone.around->connect (late); alone.out = &late; }
    }
    const auto& b = bands[(size_t) i];
    const std::array<double, 2> part = b.place == Place::left ? std::array { 1., 0. } : b.place == Place::right ? std::array { 0., 1. } : b.place == Place::side ? std::array { .5, -.5 } : std::array { .5, .5 };
    for (size_t k = 0; k < 4; k++) aim (alone.cells[k]->gain, b.place == Place::both ? k == 0 || k == 3 : part[k & 1], .01);
    aim (alone.around->frequency, b.freq, .01); aim (alone.around->q, b.cuts() ? 1 : std::max (b.q, .7), .01);
    return alone.out;
  }
  bool active() const override {
    return on && (std::abs (level) > .01 || std::ranges::any_of (bands, [&] (auto& b) { return b.on && (b.cuts() || b.type == Type::notch || std::abs (b.gain) > .01 || ducks (b)); }));
  }
  bool widens() const override {
    if (! engaged()) return false;
    for (size_t i = 0; i < bands.size(); i++) if ((bands[i].on || moves ({ "b" + std::to_string (i) + ".on" })) && (bands[i].place == Place::left || bands[i].place == Place::right)) return true;
    return false;
  }
  /* A narrow band rings, and the lower it is the longer. */
  double tail() const override {
    double most = 0;
    for (const auto& b : bands) if (linear.empty() ? b.on : ducks (b)) most = std::max (most, 4 * std::max (b.q, b.cuts() ? 2 : .7) / b.freq);
    return .1 + most + latency() * 2;
  }

  ~Eq() override { if (! chain) return; if (chain->before) drop (*chain->before); drop (*chain); }
  void move (std::string_view k, Value v) override {
    if (k == "gain") { level = v.number; return; }
    const auto dot = k.find ('.');
    if (k[0] != 'b' || dot == k.npos) { Effect::move (k, v); return; }
    const int i = std::atoi (std::string (k.substr (1, dot - 1)).c_str());
    if (i < 0 || i >= BANDS) return;
    auto& b = bands[(size_t) i];
    const auto what = k.substr (dot + 1);
    if (what == "on") b.on = v.number != 0; else if (what == "freq") b.freq = v.number; else if (what == "gain") b.gain = v.number; else if (what == "q") b.q = v.number;
    else if (what == "slope") b.slope = v.text.empty() ? v.number : std::atof (v.text.c_str());
    else if (what == "duck") b.duck = v.number;
    else for (auto* one : halves (i)) if (what == "type") one->type = v.text == "notch" ? Band::Type::notch : Band::Type::bell; else if (what == "threshold") one->threshold = v.number; else if (what == "attack") one->attack = v.number; else if (what == "release") one->release = v.number;
  }

  void apply() override {
    if (! chain || chain->shape != shape()) build();
    else {
      if (chain->fir) bend (*chain);
      for (const auto& s : chain->nodes) steer (*s.n, stages (bands[s.i])[s.k], true);
      aimDucks (true);
    }
    aim (trim.gain, loud (level));
  }

  /* Joins every track that a band listens to. */
  void listen (const std::function<Node* (const std::string&)>& tap) override {
    for (const auto& b : bands) if (! b.key.empty() && ! keys.contains (b.key)) if (auto* n = tap (b.key)) {
      auto& into = delay (.01); // like `keyIn`
      n->connect (into);
      keys[b.key] = &into;
    }
    if (chain->shape != shape()) { apply(); settle(); }
  }

protected:
  void read (const Json& d) override {
    bands = readBands (d);
    if (const auto it = d.find ("gain"); it != d.end() && it->is_number()) level = it->get<double>();
    if (const auto it = d.find ("linear"); it != d.end() && it->is_string()) linear = it->get<std::string>();
    if (linear != "low" && linear != "medium" && linear != "high") linear.clear();
  }

private:
  struct Filter { Biquad* n; size_t i, k; };
  /* The other track -> this band's part of it -> how far to turn down, in decibels -> the band's gain. */
  struct Duck { size_t i; Biquad* hear; std::unique_ptr<Follower> follow; Shaper* db; double amount = -1; };
  struct Line {
    Gain *start = nullptr, *fade = nullptr;
    std::vector<Filter> nodes;
    std::vector<Duck> ducks;
    std::string shape, sought;
    double made = 0, at = 0;
    std::shared_ptr<Line> before; // the one that is heard until this one is
    std::unique_ptr<LongFilter> fir;
    Hand::Work timer;
    Group blocks;
  };

  std::vector<Band*> halves (int i) {
    const int first = i > 7 ? i - HALF_BANDS : i;
    if (first < 2 || first > 5 || bands[(size_t) first].place == Place::both) return { &bands[(size_t) i] };
    return { &bands[(size_t) first], &bands[(size_t) (first + HALF_BANDS)] };
  }
  /* Whether a band turns down when a track plays: that track may be gone. */
  bool ducks (const Band& b) const { return b.on && b.dips() && keys.contains (b.key); }
  std::string shape() const {
    std::string out = linear;
    for (const auto& b : bands) {
      if (b.on && (linear.empty() || ducks (b))) out += std::string (TYPES[(size_t) b.type]) + (b.cuts() ? std::to_string ((int) b.slope) : "") + (ducks (b) ? "d" + b.key : "") + PLACES[(size_t) b.place]; else out += '-';
      out += ',';
    }
    return out;
  }

  /* What the bands do to each frequency when nothing but its level is changed. A band that ducks changes all the time, so it stays a filter of its own. */
  LongFilter::Sounds sounds() const {
    const int taps = LongFilter::taps (linear, ctx.rate);
    const auto has = [&] (std::initializer_list<Place> places) { return std::ranges::any_of (bands, [&] (auto& b) { return b.on && ! ducks (b) && std::ranges::find (places, b.place) != places.end(); }); };
    const auto of = [&] (Place place, std::vector<float> out) {
      std::vector<Stage> all;
      for (const auto& b : bands) if (b.on && ! ducks (b) && b.place == place) for (const auto& s : stages (b)) all.push_back (s);
      louden (out, all, ctx.rate);
      return out;
    };
    const std::vector<float> ones ((size_t) taps + 1, 1.f);
    const auto all = of (Place::both, ones);
    if (! has ({ Place::left, Place::right, Place::mid, Place::side })) return answers (taps, { { all, {} } });
    const auto left = of (Place::left, all), right = of (Place::right, all);
    if (! has ({ Place::mid, Place::side })) return answers (taps, { { left, {} }, { right, {} } });
    const auto mid = of (Place::mid, ones), side = of (Place::side, ones);
    const auto mix = [&] (const std::vector<float>& a, double way) { Answer out; for (size_t k = 0; k < a.size(); k++) out.re.push_back ((float) (a[k] * (mid[k] + way * side[k]) / 2)); return out; };
    return answers (taps, { mix (left, 1), mix (left, -1), mix (right, -1), mix (right, 1) });
  }
  void bend (Line& c) {
    std::string sought;
    for (const auto& b : bands) if (b.on && ! ducks (b)) for (const double x : { (double) b.type, b.freq, b.gain, b.q, b.slope, (double) b.place }) sought += std::to_string (x) + ' ';
    if (c.sought == sought) return;
    c.sought = sought;
    c.fir->change ([this] { return sounds(); });
  }

  /* Builds the filter chain and fades over to it, so switching a band never clicks. A new follower starts out closed for a tenth of a
     second, so a chain with one waits that long before it is heard, while the one before it plays on. */
  void build() {
    const double t = hand.now();
    const auto old = chain;
    if (old) for (const auto& d : old->ducks) d.db->disconnect (*ducked[d.i]);
    chain = std::make_shared<Line>();
    auto& now = *chain;
    now.shape = shape(); now.made = now.at = t;
    Group blocks;
    {
      const Gather gather (ctx, blocks);
      now.start = &both(); now.fade = &gain();
      if (old) now.fade->gain.set (0); // before it is joined up: the sound does not wait for the rest of this
      Node* last = now.start;
      if (! linear.empty()) {
        now.fir = std::make_unique<LongFilter> (hand, LongFilter::taps (linear, ctx.rate));
        bend (now);
        now.start->connect (now.fir->input);
        last = &now.fir->output;
      }
      last = &run (*last, Place::both);
      for (const auto& [a, b] : { std::pair { Place::left, Place::right }, std::pair { Place::mid, Place::side } }) {
        if (std::ranges::none_of (bands, [&] (auto& x) { return works (x) && (x.place == a || x.place == b); })) continue;
        const bool ms = a == Place::mid;
        auto& split = ctx.make<Splitter>();
        auto& merge = ctx.make<Merger>();
        (ms ? turn (*last) : *last).connect (split);
        int k = 0;
        for (const auto place : { a, b }) { auto& g = gain(); split.connect (g, k); run (g, place).connect (merge, 0, k++); }
        last = ms ? &turn (merge) : &merge;
      }
      last->connect (*now.fade).connect (trim);
      body.connect (*now.start);
    }
    now.blocks = std::move (blocks);
    aimDucks (false);
    if (! old) return;
    const bool early = old->before && t < old->at;
    const auto heard = early ? old->before : old;
    if (early) { Hand::forget (old->timer); drop (*old); } // replaced before it was heard
    now.at = std::max (! now.ducks.empty() && t > heard->made + .2 ? t + .13 : t, now.fir && t > heard->made + .05 ? t + now.fir->full() + .02 : t);
    now.before = heard;
    auto &out = heard->fade->gain, &in = now.fade->gain;
    in.setAt (0, t); in.setAt (0, now.at); in.lineTo (1, now.at + .02);
    out.cancel (t); out.setAt (1, t); out.setAt (1, now.at); out.lineTo (0, now.at + .02);
    now.timer = hand.after (now.at - t + .08, [this, heard, c = std::weak_ptr (chain)] { drop (*heard); if (const auto x = c.lock()) x->before = nullptr; });
  }
  void drop (Line& c) { c.fir = nullptr; c.ducks.clear(); c.nodes.clear(); ctx.retire (std::move (c.blocks)); c.blocks.clear(); }
  bool works (const Band& b) const { return b.on && (linear.empty() || ducks (b)); }
  Node& run (Node& from, Place place) {
    Node* last = &from;
    for (size_t i = 0; i < bands.size(); i++) {
      const auto& b = bands[i];
      if (! works (b) || b.place != place) continue;
      size_t k = 0;
      for (const auto& s : stages (b)) {
        auto& n = ctx.make<Biquad> (s.type);
        steer (n, s, false);
        last = &last->connect (n);
        chain->nodes.push_back ({ &n, i, k++ });
        if (! ducks (b)) continue;
        auto& hear = ctx.make<Biquad> (b.type == Type::lowshelf ? Biquad::Type::lowpass : b.type == Type::highshelf ? Biquad::Type::highpass : Biquad::Type::bandpass);
        auto& db = ctx.make<Shaper>();
        Duck d { i, &hear, std::make_unique<Follower> (hand), &db };
        keys.at (b.key)->connect (hear).connect (d.follow->input);
        d.follow->output.connect (db).connect (n.gain);
        db.connect (*ducked[i]);
        chain->ducks.push_back (std::move (d));
      }
    }
    return *last;
  }
  /* Left and right to mid and side, which is also the way back. */
  Node& turn (Node& from) {
    auto& split = ctx.make<Splitter>();
    auto& merge = ctx.make<Merger>();
    from.connect (split);
    for (const auto& [a, b] : { std::pair { 0, 0 }, std::pair { 1, 0 }, std::pair { 0, 1 }, std::pair { 1, 1 } }) { auto& g = gain (a && b ? -HALF : HALF); split.connect (g, a); g.connect (merge, 0, b); }
    return merge;
  }
  void to (Param& p, double v, bool softly) { if (softly) aim (p, v); else { p.set (v); p.aimed = v; } }
  void aimDucks (bool softly) {
    for (auto& d : chain->ducks) {
      const auto& b = bands[d.i];
      to (d.hear->frequency, b.freq, softly);
      to (d.hear->q, b.type == Type::bell ? std::min (b.q, 4.) : -3, softly);
      d.follow->set ({ b.threshold, 20, 6, b.attack, b.release });
      if (d.amount == b.duck) continue;
      d.amount = b.duck; // from gain to decibels, no lower than the band's limit
      std::vector<float> steps (8193);
      for (int i = 4097; i < 8193; i++) steps[(size_t) i] = (float) std::max (-b.duck, 20 * std::log10 ((i - 4096) / 4096.));
      hand.at ([c = std::weak_ptr (chain), db = d.db, x = wave (std::move (steps))] { if (const auto line = c.lock(); line && ! line->ducks.empty()) db->setCurve (x); });
    }
  }
  void steer (Biquad& n, const Stage& s, bool softly) {
    const bool cut = s.type == Biquad::Type::highpass || s.type == Biquad::Type::lowpass;
    to (n.frequency, std::min (s.freq, ctx.rate / 2), softly);
    to (n.gain, s.gain, softly);
    to (n.q, cut ? 20 * std::log10 (s.q) : s.q, softly); // cuts want decibels here
  }

  Gain& trim;
  std::array<Gain*, BANDS> ducked {}; // how far each band is turned down, in decibels, for a picture
  struct { Biquad* around = nullptr; std::array<Gain*, 4> cells {}; Node* out = nullptr; } alone; // for `solo`
  Bands bands = flatBands();
  double level = 0;   // of the output, in decibels
  std::string linear; // or how exact it is with linear phase: low, medium or high
  std::map<std::string, DelayLine*> keys; // where the sound of each track arrives that bands listen to
  std::shared_ptr<Line> chain;
};

} // namespace
double bandDb (const Band& band, double rate, double f, double add) {
  Band b = band; b.gain += add;
  double dB = 0;
  for (const auto& s : stages (b)) dB += stageDb (s, rate, f);
  return dB;
}
double shareOf (Band::Place place, Band::Place part) {
  using P = Band::Place;
  return part == P::both ? (place == P::left || place == P::right ? .5 : place == P::side ? 0 : 1) : place == P::both || place == part ? 1 : 0;
}
double bandsDb (const Bands& all, double rate, double f, Band::Place part, const std::array<double, BANDS>* add) {
  double db = 0;
  for (int i = 0; i < BANDS; i++) if (const auto& b = all[(size_t) i]; b.on && bandThere (all, i)) if (const double s = shareOf (b.place, part); s > 0) db += s * bandDb (b, rate, f, add ? (*add)[(size_t) i] : 0);
  return db;
}
std::unique_ptr<Effect> makeEq (Hand& h, const daw::Effect& e) { return std::make_unique<Eq> (h, e); }
} // namespace daw::fx
