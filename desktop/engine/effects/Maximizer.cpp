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
protected:
  void process() override {
    const auto& from = *in[0].bus;
    auto& to = out[0];
    if (! from.silent) core.set ({ from.side (2)[0] != 0 ? from.side (2)[0] : .09, from.side (3)[0], from.side (4)[0], from.side (5)[0] });
    core.run (from.side (0), from.side (1), to.side (0), to.side (1), nullptr, nullptr, QUANTUM);
    to.silent = false;
  }
  void reshape (int) override {}
  bool asleep() const override { return false; }
private:
  Limiter core;
};

class Maximizer final : public ParamEffect {
public:
  Maximizer (Hand& h, const daw::Effect& saved) : ParamEffect (h, saved), past (ctx, dry), drive (gain()), level (gain()) {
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
    join.connect (ctx.make<LimiterNode>()).connect (level).connect (wet);
  }
  double tail() const override { return .2 + held * 2; }
  void apply() override {
    aim (drive.gain, loud (p["gain"] - p["ceiling"]));
    aim (level.gain, loud (p["ceiling"]));
    aim (*set[0], p["release"]); aim (*set[1], p["ahead"]); aim (*set[2], p["link"]);
    hand.put (*set[3], p.is ("kind", "clean") ? 0 : p.is ("kind", "balanced") ? 1 : 2);
  }

private:
  Wire past;
  Gain &drive, &level;
  std::array<Param*, 4> set {};
};

} // namespace
std::unique_ptr<Effect> makeMaximizer (Hand& h, const daw::Effect& e) { return std::make_unique<Maximizer> (h, e); }
} // namespace daw::fx
