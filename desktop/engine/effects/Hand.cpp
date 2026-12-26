#include "Hand.h"

#include <algorithm>
#include <cmath>

namespace daw::fx {

namespace { int64_t frameOf (double time, double rate) { return std::max ((int64_t) std::ceil (time * rate - 1e-6), (int64_t) 0); } }

void Hand::aim (audio::Param& p, double v, double soft) {
  if (! ahead) p.toward (v, ctx.now(), soft);
  else if (p.aimed == v) return;
  else if (! p.aimed) p.toward (v, *ahead, soft);
  else {
    if (p.reached != before) p.setAt (*p.aimed, before);
    p.lineTo (v, *ahead);
    p.reached = *ahead;
  }
  p.aimed = v;
}

void Hand::put (audio::Param& p, double v) {
  if (p.aimed == v) return;
  if (ahead) p.setAt (v, *ahead); else p.set (v);
  p.aimed = v;
}

Hand::Work Hand::after (double seconds, std::function<void()> f) {
  Due d { now() + seconds, turns++, std::make_shared<std::function<void()>> (std::move (f)), ctx.zone };
  const auto later = [] (const Due& a, const Due& b) { return a.time != b.time ? a.time > b.time : a.turn > b.turn; };
  auto& list = ctx.rushing() ? quick : dues;
  list.insert (std::upper_bound (list.begin(), list.end(), d, later), d);
  return d.work;
}

void Hand::run (double until) {
  while (! dues.empty() && dues.back().time < until) {
    const Due d = std::move (dues.back());
    dues.pop_back();
    if (! *d.work) continue;
    if (d.zone) hurry (until, d.zone); // what is older comes first
    ctx.setNow (frameOf (d.time, ctx.rate));
    auto* const was = std::exchange (ctx.zone, d.zone);
    (*d.work)();
    if (d.zone) d.zone->last = std::max (d.zone->last, frameOf (d.time, ctx.rate));
    ctx.zone = was;
  }
}

void Hand::hurry (double until, const audio::Zone* zone) {
  for (size_t i = quick.size(); i-- > 0; ) {
    if (i >= quick.size()) continue;
    if (zone ? quick[i].zone != zone : quick[i].time >= until) continue;
    const Due d = std::move (quick[i]);
    quick.erase (quick.begin() + (long) i);
    if (*d.work) ctx.rush (*d.zone, frameOf (d.time, ctx.rate), *d.work);
  }
}

} // namespace daw::fx
