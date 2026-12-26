#include "Hand.h"

#include <algorithm>
#include <cmath>

namespace daw::fx {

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
  Due d { now() + seconds, turns++, std::make_shared<std::function<void()>> (std::move (f)) };
  const auto later = [] (const Due& a, const Due& b) { return a.time != b.time ? a.time > b.time : a.turn > b.turn; };
  dues.insert (std::upper_bound (dues.begin(), dues.end(), d, later), d);
  return d.work;
}

void Hand::run (double until) {
  while (! dues.empty() && dues.back().time < until) {
    const Due d = std::move (dues.back());
    dues.pop_back();
    if (! *d.work) continue;
    ctx.setNow (std::max ((int64_t) std::ceil (d.time * ctx.rate - 1e-6), (int64_t) 0));
    (*d.work)();
  }
}

} // namespace daw::fx
