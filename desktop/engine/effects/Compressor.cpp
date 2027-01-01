/* Compressor: turns the sound down when it, or another track, gets loud: src/compressor.js, where the five flavors are described. */
#include "Curves.h"
#include "Kinds.h"

#include <array>

namespace daw::fx {
namespace {

constexpr double TOP = 8; // the curves of `color` cover eight times full level

enum class Tone { none, tube, edge, iron };
struct Flavor { double slow; bool average; Tone tone; }; // `slow`: a second stage lets go so many times slower
Flavor flavorOf (const std::string& id) {
  if (id == "opto") return { 12, false, Tone::tube };
  if (id == "fet") return { 0, false, Tone::edge };
  if (id == "mu") return { 4, false, Tone::tube };
  if (id == "bus") return { 6, true, Tone::iron };
  return { 0, false, Tone::none };
}
/* `much` runs from 0 to 1. Each leaves quiet sound alone and adds more the louder it is. */
double bend (Tone tone, double x, double much) {
  const auto soft = [&] (double k) { const double y = k * much * x; return x / std::sqrt (1 + y * y); };
  if (tone == Tone::edge) return soft (1.4);
  if (tone == Tone::iron) return soft (.5);
  const double k = .12 * much, y = soft (.35);
  return y + k * y * y; // mostly an octave up
}

/* What its detectors do, one after the other. */
std::vector<Detect> stagesOf (const Settings& p) {
  const Detect one { p["threshold"], p["ratio"], p["knee"], p["attack"], p["release"] };
  const double slow = flavorOf (p.text ("flavor")).slow;
  if (slow == 0) return { one };
  Detect half = one, rest = one; // two stages each do half of the work, in decibels
  half.ratio = rest.ratio = 2 * one.ratio / (one.ratio + 1);
  rest.release = std::min (1., one.release * slow);
  return { half, rest };
}

class CompressorEffect final : public ParamEffect {
public:
  CompressorEffect (Hand& h, const daw::Effect& saved) : ParamEffect (h, saved),
    cut (filter (Biquad::Type::highpass, 350, -3)), makeup (gain (1)), through (gain (0)), turned { &gain(), &gain() } {
    makeup.connect (wet);
    body.connect (through).connect (wet);
    body.connect (cut);
  }
  bool active() const override { return on && p["mix"] > 0; }
  void show (Glass::Now& to) noexcept override {
    ear (to, cut);
    for (size_t i = 0; i < 2; i++) if (const float g = last (*turned[i]); g > 0) to.values[0] += (float) std::min (0., decibels (g));
  }
  double tail() const override { return .1 + 3 * p["release"]; } // the sound ends at once, but then it lets go

  void apply() override {
    if (! core || core->name != p.text ("flavor")) build();
    const auto all = stagesOf (p);
    for (size_t i = 0; i < all.size(); i++) core->follows[i]->set (all[i]);
    const double much = p["color"];
    if (core->flavor.tone != Tone::none && core->much != much) {
      core->much = much;
      hand.at ([c = core, much] { if (c->tone) c->tone->setCurve (curve (32769, [&] (double x) { return bend (c->flavor.tone, x, much); }, TOP)); });
    }
    aim (cut.frequency, p["lowCut"]);
    aim (makeup.gain, loud (p["makeup"]) * p["mix"]);
    aim (through.gain, 1 - p["mix"]);
  }

private:
  /* The part that depends on the flavor: what listens, what turns down, and the color after it. */
  struct Core {
    std::string name;
    Flavor flavor;
    Gain *start = nullptr, *fade = nullptr;
    Shaper* tone = nullptr;
    double much = -1;
    std::vector<std::unique_ptr<Follower>> follows;
    Group blocks;
  };
  /* Makes that part and fades over to it. */
  void build() {
    const double t = hand.now();
    const auto old = core;
    core = std::make_shared<Core>();
    if (old) for (size_t n = 0; n < old->follows.size(); n++) old->follows[n]->output.disconnect (*turned[n]);
    core->name = p.text ("flavor"); core->flavor = flavorOf (core->name);
    const auto& [slow, average, tone] = core->flavor;
    Group blocks;
    {
      const Gather gather (ctx, blocks);
      core->start = &gain(); core->fade = &gain();
      Node* last = core->start;
      for (int n = 0; n < (slow != 0 ? 2 : 1); n++) {
        auto& vca = gain (0); // its gain is the detector's output
        auto& f = *core->follows.emplace_back (std::make_unique<Follower> (hand, average));
        f.output.connect (vca.gain);
        f.output.connect (*turned[(size_t) n]);
        cut.connect (f.input);
        last = &last->connect (vca);
      }
      if (tone != Tone::none) {
        core->tone = &ctx.make<Shaper>();
        const auto shelf = [&] (double dB) -> Node& { return filter (Biquad::Type::lowshelf, 140, 1, dB); };
        if (tone == Tone::iron) last = &last->connect (shelf (8)); // iron gives way in the bass first
        last = &last->connect (gain (1 / TOP)).connect (*core->tone);
        if (tone == Tone::iron) last = &last->connect (shelf (-8));
        if (tone == Tone::tube) last = &last->connect (filter (Biquad::Type::highpass, 6)); // uneven shapes push the wave off center
      }
      last->connect (*core->fade).connect (makeup);
      if (old) { core->fade->gain.setAt (0, t); core->fade->gain.lineTo (1, t + .03); }
      body.connect (*core->start);
    }
    core->blocks = std::move (blocks);
    if (! old) return;
    old->fade->gain.cancel (t); old->fade->gain.setAt (1, t); old->fade->gain.lineTo (0, t + .03);
    hand.after (.09, [this, old] { ctx.retire (std::move (old->blocks)); old->tone = nullptr; });
  }
  /* Listens to the other track if there is one, or else to this one. */
  void keyed() override {
    if (keyNode && own) { body.disconnect (cut); keyIn.connect (cut); own = false; }
    else if (! keyNode && ! own) { keyIn.disconnect (cut); body.connect (cut); own = true; }
  }
  Biquad& cut;
  Gain &makeup, &through;
  const std::array<Gain*, 2> turned; // by each stage, for a picture
  std::shared_ptr<Core> core;
  bool own = true;
};

} // namespace
double compressed (const Settings& p, double level) { double out = level; for (const auto& s : stagesOf (p)) out += compression (s, level) - level; return out; }
std::unique_ptr<Effect> makeCompressor (Hand& h, const daw::Effect& e) { return std::make_unique<CompressorEffect> (h, e); }
} // namespace daw::fx
