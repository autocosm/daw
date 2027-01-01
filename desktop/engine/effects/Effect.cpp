#include "Kinds.h"

#include <map>

namespace daw::fx {

Effect::Effect (Hand& h, const daw::Effect& saved)
  : hand (h), ctx (h.ctx), id (saved.id), input (ctx.make<Gain>()), output (ctx.make<Gain>()),
    dry (ctx.make<Gain> (0)), body (ctx.make<Gain>()), wet (ctx.make<Gain>()), ends { &wet },
    held ((double) saved.latency (ctx.rate) / ctx.rate), born (h.now()), keyIn (ctx.make<DelayLine> (.01)) {
  input.connect (dry).connect (output);
  input.connect (body);
  wet.connect (output);
}

void Effect::start (const daw::Effect& saved, Moved m, const Clock& c, Walk w) {
  moved = std::move (m); walk = std::move (w); clock = c;
  key = saved.key;
  on = saved.on;
  read (saved.data);
  apply();
  settle();
  follow (c);
}

void Effect::move (std::string_view k, Value v) { if (k == "on") on = v.number != 0; }

void Effect::settle() {
  const bool use = wanted(), want = use || moves ({ "on" }), fresh = hand.now() - born < .05;
  if (want != plugged) {
    plugged = want;
    if (want) { input.connect (body); for (auto* n : ends) n->connect (*meets); }
    else { input.disconnect (body); for (auto* n : ends) n->disconnect (*meets); }
  }
  if (use == through) return;
  through = use;
  for (auto* g : { &dry, &wet }) {
    const double v = (g == &wet) == use ? 1 : 0;
    if (fresh) g->gain.setAt (v, hand.now()); else g->gain.toward (v, hand.now(), .008);
  }
}

void Effect::listen (const std::function<Node* (const std::string&)>& tap) {
  auto* n = key.empty() ? nullptr : tap (key);
  if (n == keyNode) return;
  if (keyNode) keyNode->disconnect (keyIn);
  if (n) n->connect (keyIn);
  keyNode = n;
  keyed();
}

std::vector<std::string_view> paceOf (std::string_view type) {
  if (type == "phaser" || type == "flanger" || type == "chorus") return { "rate", "note", "sync" };
  if (type == "ring") return { "tune", "freq", "pitch", "spread", "sync", "rate", "note", "depth" };
  if (type == "rotary") return { "speed", "slow", "fast", "drum", "rise" };
  return {};
}

std::unique_ptr<Effect> make (Hand& hand, const daw::Effect& saved, const Clock& clock, Moved moved, Walk walk) {
  using Maker = std::unique_ptr<Effect> (*) (Hand&, const daw::Effect&);
  static const std::map<std::string, Maker, std::less<>> kinds {
    { "eq", makeEq }, { "compressor", makeCompressor }, { "gate", makeGate }, { "gain", makeGain }, { "graphic", makeGraphic }, { "reverb", makeReverb }, { "saturation", makeSaturation },
    { "distortion", makeDistortion }, { "phaser", makePhaser }, { "flanger", makeFlanger }, { "chorus", makeChorus }, { "delay", makeDelay }, { "ring", makeRing }, { "rotary", makeRotary },
    { "space", makeSpace }, { "phase", makePhase }, { "width", makeWidth }, { "multiband", makeMultiband }, { "maximizer", makeMaximizer } };
  const auto kind = kinds.find (saved.type);
  if (kind == kinds.end()) return nullptr;
  auto e = kind->second (hand, saved);
  e->start (saved, std::move (moved), clock, std::move (walk));
  return e;
}

} // namespace daw::fx
