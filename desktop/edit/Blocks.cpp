#include "Blocks.h"

#include <algorithm>
#include <cmath>

namespace daw::edit::blocks {

void setFade (Clip& k, bool in, double v) {
  double &mine = in ? k.fadeIn : k.fadeOut, &bend = in ? k.bendIn : k.bendOut;
  v = std::min (v, k.length - (in ? k.fadeOut : k.fadeIn));
  if (v < LEAST) mine = bend = 0; else mine = v;
}
void setGain (Clip& k, double dB) { k.gain = whole (std::clamp (dB, -36., 24.) * 100) / 100; }
void fit (Clip& k) { if (k.fadeIn > 0) setFade (k, true, k.fadeIn); if (k.fadeOut > 0) setFade (k, false, k.fadeOut); }

std::vector<Crossing> crossed (const Track& t) {
  std::vector<Crossing> out;
  for (const auto& a : t.clips) for (const auto& b : t.clips) {
    const double over = a.end() - b.start;
    if (a.sound && b.sound && &a != &b && a.start < b.start && over > 0 && std::abs (a.fadeOut - over) < LEAST && std::abs (b.fadeIn - over) < LEAST) out.push_back ({ a.id, b.id, a.bendOut, b.bendIn });
  }
  return out;
}

void recross (Song& s, const std::vector<Crossing>& pairs) {
  for (const auto& pair : pairs) {
    const auto one = s.find (pair.earlier), two = s.find (pair.later);
    if (! one || ! two) continue;
    const bool together = one->track == two->track && one->clip->start < two->clip->start && two->clip->end() > one->clip->end();
    const double over = together ? one->clip->end() - two->clip->start : 0;
    const std::string first = one->track->id, second = two->track->id;
    auto& a = *s.edit (first)->clip (pair.earlier);
    setFade (a, false, 0); if (over >= LEAST) { setFade (a, false, over); a.bendOut = pair.bendOut; }
    auto& b = *s.edit (second)->clip (pair.later);
    setFade (b, true, 0); if (over >= LEAST) { setFade (b, true, over); b.bendIn = pair.bendIn; }
  }
}

} // namespace daw::edit::blocks
