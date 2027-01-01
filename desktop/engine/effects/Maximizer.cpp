/* Maximizer: turns a whole song up and keeps its peaks under a ceiling: src/maximizer.js. The limiting itself is in Limiter.

   What comes in is turned up so far that the ceiling is at 1, where the limiter works, and is turned back down to the ceiling after it. The
   settings go along with the sound, as four more channels, so they can be automated like any other. Whatever Look-ahead says, the sound comes
   out about 10 ms late, so that turning it moves nothing. */
#include "../Limiter.h"
#include "Kinds.h"

#include <array>

namespace daw::fx {
namespace {

/* Sides in: left, right, release, look-ahead, link, character. Sides out: left and right. */
class LimiterNode final : public Node {
public:
  explicit LimiterNode (Context& c) : Node (c, 1, 1, 6), core (c.rate) { sides (6); discrete = true; out[0].count = 2; }
  void clear() override { Node::clear(); core.clear(); }
  /* The most that was taken off in the last quantum, and the highest peak that came in, both from 0. Only known once somebody has asked. */
  std::array<float, 2> now() noexcept { asked = ctx.frame(); return { top[0], top[1] }; }
protected:
  void process() override {
    const auto& from = *in[0].bus;
    auto& to = out[0];
    if (! from.silent) core.set ({ from.side (2)[0] != 0 ? from.side (2)[0] : .09, from.side (3)[0], from.side (4)[0], from.side (5)[0] });
    const bool tell = ctx.frame() - asked < 2 * QUANTUM;
    std::array<float, QUANTUM> taken, peak;
    core.run (from.side (0), from.side (1), to.side (0), to.side (1), tell ? taken.data() : nullptr, tell ? peak.data() : nullptr, QUANTUM);
    if (tell) top = { *std::ranges::max_element (taken), *std::ranges::max_element (peak) }; else top = {};
    to.silent = false;
  }
  void reshape (int) override {}
  bool asleep() const override { return false; }
private:
  Limiter core;
  int64_t asked = -4 * QUANTUM;
  std::array<float, 2> top {};
};

class Maximizer final : public ParamEffect {
public:
  Maximizer (Hand& h, const daw::Effect& saved) : ParamEffect (h, saved), past (ctx, dry), drive (gain()), level (gain()), node (ctx.make<LimiterNode>()) {
    body.sides (2);
    input.disconnect (dry); past.set (&input, held); // what goes past it has to come as late
    auto& split = ctx.make<Splitter>();
    auto& join = ctx.make<Merger> (6);
    body.connect (drive).connect (split);
    for (int c = 0; c < 2; c++) split.connect (join, c, c);
    constexpr std::array<double, 4> START { .09, .004, 1, 1 };
    for (int i = 0; i < 4; i++) {
      auto& s = ctx.make<Constant> (START[(size_t) i]);
      s.offset.aimed = START[(size_t) i];
      s.start (hand.now());
      s.connect (join, 0, i + 2);
      set[(size_t) i] = &s.offset;
    }
    join.connect (node).connect (level).connect (wet);
  }
  double tail() const override { return .2 + held * 2; }
  void show (Glass::Now& to) noexcept override { const auto now = node.now(); to.values[0] = now[0]; to.values[1] = now[1]; }
  void apply() override {
    aim (drive.gain, loud (p["gain"] - p["ceiling"]));
    aim (level.gain, loud (p["ceiling"] - (listening == "same" ? p["gain"] : 0))); // turned back down, to hear what the limiting does
    aim (*set[0], p["release"]); aim (*set[1], p["ahead"]); aim (*set[2], p["link"]);
    hand.put (*set[3], p.is ("kind", "clean") ? 0 : p.is ("kind", "balanced") ? 1 : 2);
  }

private:
  Wire past;
  Gain &drive, &level;
  LimiterNode& node;
  std::array<Param*, 4> set {};
};

} // namespace
std::unique_ptr<Effect> makeMaximizer (Hand& h, const daw::Effect& e) { return std::make_unique<Maximizer> (h, e); }
} // namespace daw::fx
