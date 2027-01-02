/* De-Bleed: takes the sound of another microphone out of this one: src/debleed.js. It works in two steps, and both must have learned first how the other microphone's
   sound arrives here (see Bleed.h).

   1. Cancel makes the bleed out of the other track's sound, as late, as colored and with the same reflections as it is in here, and takes that away. What this
      microphone picked up by itself stays as it is.
   2. Duck turns down, frequency by frequency, what is left: sound that comes from everywhere at once never arrives the same way twice, so no filter can make it. See
      Ducker.h.

       in ── wait ──────────── + ── [Duck] ── Output ── out
                               │      │
       other track ── filter ── −     │
                 └─ wait ─────────────┘

   The other track is heard before its volume and its mute, and as early as this one comes in, which is long before it goes out (Effect::sooner). */
#include "Bleed.h"
#include "Kinds.h"

namespace daw::fx {
namespace {

class Debleed final : public ParamEffect {
public:
  Debleed (Hand& h, const daw::Effect& saved) : ParamEffect (h, saved),
    pre (std::floor (BLEED_EARLY * ctx.rate + .5) / ctx.rate), raw (both()), past (ctx, raw), meet (both()), less (gain (0)), level (both()), ducked (both()), taken (gain()),
    other (wide (1)), fir (h, 8192 * (ctx.rate > 64000 ? 2 : 1)) {
    body.sides (2);
    input.disconnect (dry); past.set (&input, held); raw.connect (dry); // as it came in, and as late as it goes out
    auto& waits = wide (.1);
    waits.time.set (pre);
    body.connect (waits).connect (meet);
    keyIn.connect (fir.input); fir.output.connect (less).connect (meet);
    other.time.set (pre);
    keyIn.connect (other);
    ducked.connect (level).connect (wet);
    // what is taken away, for listening
    raw.connect (taken); ducked.connect (gain (-1)).connect (taken);
    for (auto*& f : near) f = &filter (Biquad::Type::bandpass);
    taken.connect (*near[0]).connect (*near[1]);
  }
  bool active() const override { return on && ready() && keyNode && (p["cancel"] > 0 || p["duck"] > 0 || p["output"] != 0); }
  double tail() const override { return .1 + held * 2; }
  bool widens() const override { return ready() && engaged(); }
  void show (Glass::Now& to) noexcept override { ear (to, keyIn); }
  /* "aside": the sound goes past it, to compare. "taken": what is taken away, all of it, or around one point with "point1" to "point3". */
  Node* solo() override { if (listening == "aside") return &raw; if (listening == "taken") return &taken; return near[1]; }

  void apply() override {
    const auto profile = shape();
    if (! unit || unit->fast != p.is ("detail", "fast")) build (profile);
    else if (profile != told) hand.at ([u = std::weak_ptr (unit), profile] { if (const auto here = u.lock(); here && ! here->blocks.empty()) here->node->tell (profile); });
    told = profile;
    const bool filtered = ready() && learned->high > 0;
    if (filtered && bent != cut) {
      bent = cut;
      fir.change ([c = cut] {
        const auto &a = c->sides.front(), &b = c->sides.back();
        LongFilter::Sounds all;
        if (a.size() > 1) all = { a[0], b[0], a[1], b[1] }; else if (c->sides.size() == 1) all = { a[0] }; else all = { a[0], b[0] };
        return all;
      });
    }
    aim (less.gain, filtered ? -p["cancel"] : 0);
    hand.put (other.time, std::floor ((pre + (ready() ? learned->arrive : 0)) * ctx.rate + .5) / ctx.rate);
    const auto now = steady();
    for (size_t i = 0; i < now.size(); i++) aimNew (unit->node->setting (i), now[i]);
    aim (level.gain, loud (p["output"]));
    if (listening.starts_with ("point")) for (auto* f : near) { aim (f->frequency, p["freq" + listening.substr (5)]); aim (f->q, 1.2 / p["width" + listening.substr (5)]); }
  }

private:
  struct Unit { bool fast; Ducker* node; Gain* fade; Group blocks; };
  using Profile = std::optional<Ducker::Profile>;
  /* Whether it knows how the track it listens to arrives here. */
  bool ready() const { return learned.has_value(); }
  bool wanted() const override { return still() ? active() : on && ready() && keyNode; }
  void read (const Json& data) override {
    ParamEffect::read (data);
    const auto it = data.find ("learned");
    const Json& had = it == data.end() || key.empty() ? none : *it;
    if (had == source) return;
    source = had;
    learned = Bleed::from (source);
    if (learned) whole = bleedFilter (*learned, ctx.rate);
    cut = nullptr;
  }
  void keyed() override { apply(); settle(); }
  /* The settings that go along with the sound, in the order that the Ducker wants them. */
  std::array<double, Ducker::SETTINGS> steady() const {
    return { p["duck"], p["sense"], p["smooth"], p["release"], p["tail"], p["cancel"], std::min (p["low"], p["high"]), std::max (p["low"], p["high"]),
      p["freq1"], p["amount1"], p["width1"], p["freq2"], p["amount2"], p["width2"], p["freq3"], p["amount3"], p["width3"] };
  }
  /* Brings the filter up to date with Length and the range. */
  Profile shape() {
    if (! ready()) return {};
    const std::array<double, 3> now { p["length"], p["low"], p["high"] };
    if (learned->high > 0 && (! cut || now != sought)) { cut = std::make_shared<const BleedFilter> (bleedCut (whole, *learned, p, ctx.rate)); sought = now; }
    return Ducker::Profile { learned->first, learned->left, learned->high > 0 ? cut->reach : 0 };
  }
  /* Makes the second step. Again when Detail changes, since that is another way of working. */
  void build (const Profile& profile) {
    const auto old = unit;
    unit = std::make_shared<Unit>();
    Group blocks;
    {
      const Gather gather (ctx, blocks);
      unit->fast = p.is ("detail", "fast");
      unit->node = &ctx.make<Ducker> (unit->fast);
      unit->fade = &gain();
      unit->node->tell (profile);
      const auto now = steady();
      for (size_t i = 0; i < now.size(); i++) { auto& x = unit->node->setting (i); x.set (now[i]); x.aimed = now[i]; }
      meet.connect (*unit->node); other.connect (*unit->node, 0, 1);
      unit->node->connect (*unit->fade).connect (ducked);
    }
    unit->blocks = std::move (blocks);
    if (! old) return;
    const double t = hand.now(), at = t + held + .05;
    auto &g = unit->fade->gain, &o = old->fade->gain;
    g.set (0); g.setAt (0, at); g.lineTo (1, at + .03);
    o.setAt (1, at); o.lineTo (0, at + .03);
    hand.after (held + .2, [this, old] { ctx.retire (std::move (old->blocks)); old->blocks.clear(); });
  }

  const double pre;
  Gain& raw;
  Wire past;
  Gain &meet, &less, &level, &ducked, &taken;
  std::array<Biquad*, 2> near {};
  DelayLine& other;
  LongFilter fir;
  std::shared_ptr<Unit> unit;
  Profile told;
  inline static const Json none {};
  Json source;
  std::optional<Bleed> learned;
  BleedFilter whole;
  std::shared_ptr<const BleedFilter> cut, bent;
  std::array<double, 3> sought {};
};

} // namespace
std::unique_ptr<Effect> makeDebleed (Hand& h, const daw::Effect& e) { return std::make_unique<Debleed> (h, e); }
} // namespace daw::fx
