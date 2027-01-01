#include "Placement.h"
#include "../engine/audio/Fft.h"
#include "../engine/effects/Curves.h"

#include <algorithm>
#include <chrono>
#include <numbers>

namespace daw::edit {

namespace {
  constexpr int ROWS = Placement::ROWS;
  constexpr double QUIET = 1e-10, TAIL = 1e-5; // mean square of what counts as silence, and of an ending that is as good as over
  constexpr double TILT = 1, SPREAD = 1.7;     // decibels: lift an octave, so that treble is not lost, and fall a row to either side of a peak, as in hearing
  double db (double x) { return 10 * std::log10 (x + 1e-20); }
  double tenth (double x) { return std::pow (10., x / 10); }

  void smooth (Placement::Row& x, int times) { for (int n = 0; n < times; n++) { const auto s = x; for (int i = 0; i < ROWS; i++) x[(size_t) i] = (s[(size_t) std::max (0, i - 1)] + 2 * s[(size_t) i] + s[(size_t) std::min (ROWS - 1, i + 1)]) / 4; } }

  /* Which bins make up a row, from `a` to `b`, or a point between two where rows are finer. */
  struct Layout { double a = 0, b = 0; int from = 0, to = 0; int point = 0; double share = 0, wide = 0; };
  const std::array<Layout, ROWS>& layout (double rate, int size) {
    static std::map<double, std::array<Layout, ROWS>> all;
    const auto it = all.find (rate);
    if (it != all.end()) return it->second;
    auto& out = all[rate];
    const double hz = rate / size;
    for (int i = 0; i < ROWS; i++) {
      auto& r = out[(size_t) i];
      const double a = Placement::freqOf (i - .5) / hz + .5, b = Placement::freqOf (i + .5) / hz + .5; // bin k covers k to k + 1 here
      if (b - a >= 1) { r.a = a; r.b = b; r.from = (int) a; r.to = std::min (size / 2 - 1, (int) b); continue; }
      const double mid = std::max (1., (a + b) / 2 - .5);
      r.point = (int) mid; r.share = mid - r.point; r.wide = b - a;
    }
    return out;
  }
  double rowSum (const std::vector<float>& x, const Layout& r) {
    if (r.wide > 0) return (x[(size_t) r.point] * (1 - r.share) + x[(size_t) r.point + 1] * r.share) * r.wide;
    double sum = -x[(size_t) r.from] * (r.a - r.from) - x[(size_t) r.to] * std::max (0., r.to + 1 - r.b);
    for (int k = r.from; k <= r.to; k++) sum += x[(size_t) k];
    return sum;
  }

  /* Sends a trio through the pan and the fader of a strip. */
  void throughStrip (Placement::Trio& t, const Strip& s) {
    const auto m = s.matrix();
    const double v = s.volume <= OFF ? 0 : tenth (s.volume);
    for (size_t i = 0; i < (size_t) ROWS; i++) {
      const double l = t.l[i], r = t.r[i], x = t.both[i];
      t.l[i] = (float) (std::max (0., m.ll * m.ll * l + 2 * m.ll * m.rl * x + m.rl * m.rl * r) * v);
      t.r[i] = (float) (std::max (0., m.lr * m.lr * l + 2 * m.lr * m.rr * x + m.rr * m.rr * r) * v);
      t.both[i] = (float) ((m.ll * m.lr * l + (m.ll * m.rr + m.rl * m.lr) * x + m.rl * m.rr * r) * v);
    }
  }
}

Placement::Ear* Placement::find (const std::string& id) { const auto it = ears.find (id); return it == ears.end() ? nullptr : it->second.get(); }

void Placement::set (std::vector<Strip_> all, double r) {
  if (r != rate) { rate = r; ears.clear(); }
  std::vector<std::string> ids;
  for (const auto& s : all) ids.push_back (s.id);
  bool tell = ids != order;
  if (tell) std::erase_if (ears, [&] (const auto& x) { return std::ranges::find (ids, x.first) == ids.end(); });
  order = std::move (ids);
  for (auto& s : all) {
    auto& e = ears[s.id];
    const bool fresh = ! e;
    if (fresh) e = std::make_unique<Ear>();
    const bool eq = fresh || e->now.eqs != s.eqs;
    tell = tell || eq || e->now.presses != s.presses;
    e->now = std::move (s);
    if (eq) shapeEq (*e);
  }
  if (! tell) return;
  std::vector<Glass::Name> strips, effects;
  for (const auto& id : order) {
    strips.push_back (Glass::of (id));
    const auto& n = find (id)->now;
    for (const auto& e : n.eqs) if (std::ranges::any_of (e.bands, [] (const auto& b) { return b.on && b.dips(); })) effects.push_back (Glass::of (e.id));
    for (const auto& p : n.presses) effects.push_back (Glass::of (p.id));
  }
  glass.ears.listen (strips, effects);
}

void Placement::shapeEq (Ear& e) {
  using P = fx::Band::Place;
  ++e.turns;
  const auto sum = [&] (P part) { Row out {}; for (int i = 0; i < ROWS; i++) { double db_ = 0; for (const auto& q : e.now.eqs) db_ += q.gain + fx::bandsDb (q.bands, rate, freqOf (i), part); out[(size_t) i] = (float) db_; } return out; };
  e.parts.reset();
  if (e.now.eqs.empty()) { e.eq = {}; return; }
  e.eq = sum (P::both);
  const bool split = std::ranges::any_of (e.now.eqs, [] (const auto& q) { for (int i = 0; i < fx::BANDS; i++) if (const auto& b = q.bands[(size_t) i]; fx::bandThere (q.bands, i) && b.on && b.place != P::both) return true; return false; });
  if (! split) return;
  e.parts.emplace();
  size_t n = 0;
  for (const auto p : { P::left, P::right, P::mid, P::side }) { auto x = sum (p); for (size_t i = 0; i < x.size(); i++) x[i] = (float) std::pow (10., (x[i] - e.eq[i]) / 20); (*e.parts)[n++] = x; }
}
const Placement::Row& Placement::curve (const std::string& id) const { static const Row none {}; const auto* e = find (id); return e ? e->eq : none; }

/* Sends a trio through the EQ bands that work on one side, the mid or the side, or takes them back out. */
void Placement::through (const Ear& e, Trio& t, bool back) const {
  if (! e.parts) return;
  const auto& [l, r, m, s] = *e.parts;
  const auto gain = [&] (float x) { return back ? 1 / std::max ((double) x, .05) : (double) x; };
  for (size_t i = 0; i < (size_t) ROWS; i++) {
    double a = t.l[i], b = t.r[i], x = t.both[i];
    const auto sides = [&] { const double p = gain (l[i]), q = gain (r[i]); a *= p * p; b *= q * q; x *= p * q; };
    const auto middle_ = [&] { const double p = gain (m[i]), q = gain (s[i]), M = (a + b) / 2 + x, S = (a + b) / 2 - x, X = (a - b) / 2, MM = M * p * p, SS = S * q * q, MS = X * p * q; a = (MM + SS) / 2 + MS; b = (MM + SS) / 2 - MS; x = (MM - SS) / 2; };
    if (back) { middle_(); sides(); } else { sides(); middle_(); }
    t.l[i] = (float) std::max (0., a); t.r[i] = (float) std::max (0., b); t.both[i] = (float) x;
  }
}

/* What others take off: EQ bands that duck, and compressors that listen to another track. */
void Placement::ducking (Ear& e, double dt) {
  double flat = 0;
  struct Down { const fx::Band* band; double by; };
  std::vector<Down> bands;
  for (const auto& q : e.now.eqs) if (const auto* t = glass.ears.tale (Glass::of (q.id))) for (size_t i = 0; i < q.bands.size(); i++) if (const auto& b = q.bands[i]; b.on && b.dips() && fx::bandThere (q.bands, (int) i)) if (const float by = t->values[i].load (std::memory_order_relaxed); by < -.05f) bands.push_back ({ &b, by });
  for (const auto& p : e.now.presses) if (const auto* t = glass.ears.tale (Glass::of (p.id))) flat += 20 * std::log10 (std::max (1e-6, 1 - p.mix + p.mix * std::pow (10., t->values[0].load (std::memory_order_relaxed) / 20)));
  const double k = 1 - std::exp (-dt / .035);
  for (int i = 0; i < ROWS; i++) {
    double by = flat;
    for (const auto& [b, d] : bands) by += (fx::bandDb (*b, rate, freqOf (i), d) - fx::bandDb (*b, rate, freqOf (i))) * (b->place == fx::Band::Place::both ? 1 : .5); // about half of it is heard when only one part ducks
    e.duck[(size_t) i] += (float) ((by - e.duck[(size_t) i]) * k);
  }
}

/* Takes in what is new, without what lies below 20 Hz: some sounds are a little off zero, which cannot be heard but would show up as deep bass. False while it
   is not worth another look. */
bool Placement::pull (Ear& e, double clock) {
  const auto* from = glass.ears.ear (Glass::of (e.now.id));
  const int64_t to = from ? from->written.load (std::memory_order_acquire) : 0;
  if (to != e.moved) { e.moved = to; e.movedAt = clock; }
  const bool asleep = clock - e.movedAt > .12;
  if (from) {
    constexpr int64_t MOST = SIZE + 2048;
    if (e.at < 0 || to < e.at || to - e.at > MOST) { const auto since = to - std::min<int64_t> (to, MOST); if (to - e.at > MOST || to < e.at) for (auto& s : e.state) std::ranges::fill (s, 0.); e.at = since; }
    if (const auto n = to - e.at; n > 0) {
      const double w = 2 * std::numbers::pi * LOW / rate, c = std::cos (w), alpha = std::sin (w) / 2, a0 = 1 + alpha, b0 = (1 + c) / 2 / a0, b1 = -(1 + c) / a0, a1 = -2 * c / a0, a2 = (1 - alpha) / a0;
      for (size_t side = 0; side < 2; side++) {
        auto& ring = side ? from->r : from->l;
        auto* s = e.state[side];
        for (int64_t i = 0; i < n; i++) {
          const double x = ring[(size_t) ((e.at + i) & (Ears::LONG - 1))].load (std::memory_order_relaxed), y = b0 * x + b1 * s[0] + b0 * s[1] - a1 * s[2] - a2 * s[3];
          s[1] = s[0]; s[0] = x; s[3] = s[2]; s[2] = std::abs (y) < 1e-15 ? 0 : y;
          e.wave[side][(e.head + (size_t) i) % SIZE] = (float) y;
        }
      }
      e.head = (e.head + (size_t) n) % SIZE; e.at = to; e.fresh += n;
    }
  }
  if (asleep) { if (e.fresh || e.power > 0) { for (auto& x : e.wave) std::ranges::fill (x, 0.f); e.fresh = 0; } return true; }
  if (e.fresh < 1000) return false;
  e.fresh = 0;
  return true;
}

void Placement::hear (Ear& e, double clock) {
  const double dt = std::clamp (clock - e.clock, .001, .5);
  e.clock = clock;
  double power = 0;
  for (const auto& w : e.wave) for (const float x : w) power += x * x;
  e.power = power /= SIZE;
  ducking (e, dt);
  const bool sound = power > QUIET;
  Trio now;
  if (sound) {
    static const auto window = [] { std::array<float, SIZE> w {}; for (size_t i = 0; i < w.size(); i++) w[i] = (float) (.5 - .5 * std::cos (2 * std::numbers::pi * (double) i / SIZE)); return w; }();
    static const double level = [] { double s = 0; for (const float w : window) s += w * w; return 2 / (SIZE * s); }(); // so that the bins add up to the mean square
    static std::vector<float> in (SIZE), work (SIZE * 2);
    static audio::Bins a (SIZE), b (SIZE);
    static std::array<std::vector<float>, 3> bins { std::vector<float> (SIZE / 2 + 1), std::vector<float> (SIZE / 2 + 1), std::vector<float> (SIZE / 2 + 1) };
    for (size_t side = 0; side < 2; side++) { for (size_t i = 0; i < (size_t) SIZE; i++) in[i] = e.wave[side][(e.head + i) % SIZE] * window[i]; audio::Fft::of (SIZE).forward (in.data(), side ? b : a, work); }
    for (size_t k = 1; k < (size_t) SIZE / 2; k++) {
      bins[0][k] = (float) ((a.re[k] * a.re[k] + a.im[k] * a.im[k]) * level); bins[1][k] = (float) ((b.re[k] * b.re[k] + b.im[k] * b.im[k]) * level);
      bins[2][k] = (float) ((a.re[k] * b.re[k] + a.im[k] * b.im[k]) * level);
    }
    const auto& rows = layout (rate, SIZE);
    for (size_t i = 0; i < (size_t) ROWS; i++) { now.l[i] = (float) std::max (0., rowSum (bins[0], rows[i])); now.r[i] = (float) std::max (0., rowSum (bins[1], rows[i])); now.both[i] = (float) rowSum (bins[2], rows[i]); }
  }
  const double up = 1 - std::exp (-dt / .018), down = 1 - std::exp (-dt / .075);
  for (size_t i = 0; i < (size_t) ROWS; i++) {
    const float k = (float) (sound && now.l[i] + now.r[i] > e.live.l[i] + e.live.r[i] ? up : down);
    for (auto [x, to] : { std::pair { &e.live.l, &now.l }, { &e.live.r, &now.r }, { &e.live.both, &now.both } }) (*x)[i] += ((*to)[i] - (*x)[i]) * k;
  }
  if (! sound) return;
  through (e, now, true);
  const double k = std::max (1 - std::exp (-dt / 2.5), 1. / ++e.heard);
  for (size_t i = 0; i < (size_t) ROWS; i++) {
    const double g = std::max (tenth (e.eq[i] + e.duck[i]), 1e-3); // deep cuts leave too little to work back from
    for (auto [x, to] : { std::pair { &e.held.l, &now.l }, { &e.held.r, &now.r }, { &e.held.both, &now.both } }) (*x)[i] += (float) (((*to)[i] / g - (*x)[i]) * k);
  }
}

void Placement::listen (double clock, bool full, bool playing) {
  if (order.empty()) { rest_ = 1; return; }
  const auto began = std::chrono::steady_clock::now();
  if (full) {
    for (size_t n = order.size(); n > 0; n--) { // with very many strips, some wait for the next picture
      next = (next + 1) % order.size();
      auto& e = *ears[order[next]];
      if (pull (e, clock)) hear (e, clock);
      if (std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - began).count() > 6) break;
    }
  } else { // it goes from one strip to the next, and listens to each for a moment
    auto& e = *ears[order[next % order.size()]];
    if (pull (e, clock)) hear (e, clock);
    if (--left <= 0) { left = 8; next = (next + 1) % order.size(); }
  }
  if (playing || std::ranges::any_of (ears, [] (const auto& x) { return x.second->power > TAIL; })) sounded = clock;
  const bool still = clock - sounded > .35;
  rest_ = std::clamp (rest_ + (still ? .08 : -.2), 0., 1.);
  if (frozen || clock - scaled <= .05) return;
  scaled = clock;
  std::vector<std::string> loud; for (const auto& id : order) if (const auto& n = ears[id]->now; n.audible) loud.push_back (id);
  scale.follow (*this, loud, clock);
}

// ---------- from energies to a shape
/* Decibels a row, with peaks joined into one body. `from` says which peak a row belongs to. */
Placement::Row Placement::body (const std::function<double (int)>& energy, std::array<uint8_t, ROWS>* from) const {
  Row level {};
  std::array<uint8_t, ROWS> f {};
  for (int i = 0; i < ROWS; i++) { level[(size_t) i] = (float) (db (energy (i)) + TILT * ((double) i / ROWS * octaves() - 5.6)); f[(size_t) i] = (uint8_t) i; }
  for (size_t i = 1; i < (size_t) ROWS; i++) if (level[i - 1] - SPREAD > level[i]) { level[i] = (float) (level[i - 1] - SPREAD); f[i] = f[i - 1]; }
  for (size_t i = (size_t) ROWS - 1; i-- > 0;) if (level[i + 1] - SPREAD > level[i]) { level[i] = (float) (level[i + 1] - SPREAD); f[i] = f[i + 1]; }
  smooth (level, 3);
  if (from) *from = f;
  return level;
}

Placement::Shape Placement::shape (const std::string& id, double rest) const {
  Shape out;
  const auto* e = find (id);
  if (! e) { out.level.fill (-200); return out; }
  Trio held = e->held, sound;
  through (*e, held);
  out.duck = e->duck; out.audible = e->now.audible;
  for (size_t i = 0; i < (size_t) ROWS; i++) {
    const double g = rest * tenth (e->eq[i]);
    sound.l[i] = (float) (e->live.l[i] * (1 - rest) + held.l[i] * g); sound.r[i] = (float) (e->live.r[i] * (1 - rest) + held.r[i] * g); sound.both[i] = (float) (e->live.both[i] * (1 - rest) + held.both[i] * g);
  }
  throughStrip (sound, e->now.strip);
  for (const auto& b : e->now.buses) { // then through each bus
    const auto* on = find (b);
    if (! on) continue;
    through (*on, sound);
    for (size_t i = 0; i < (size_t) ROWS; i++) { const float g = (float) tenth (on->eq[i] + on->duck[i] * (1 - rest)); sound.l[i] *= g; sound.r[i] *= g; sound.both[i] *= g; out.duck[i] += on->duck[i]; }
    throughStrip (sound, on->now.strip);
  }
  std::array<uint8_t, ROWS> from {};
  out.level = body ([&] (int i) { return (double) sound.l[(size_t) i] + sound.r[(size_t) i]; }, &from);
  for (size_t i = 0; i < (size_t) ROWS; i++) {
    const size_t j = from[i];
    const double l = sound.l[j], r = sound.r[j], x = sound.both[j], sum = l + r;
    out.peak = std::max (out.peak, (double) out.level[i]);
    if (sum < 1e-18) continue;
    out.pan[i] = (float) (std::atan2 (std::sqrt (r), std::sqrt (l)) / (std::numbers::pi / 4) - 1);
    // what lies along the direction that the sound comes from, and what lies across it, which is what makes it wide
    const double cross = 2 * std::sqrt (l * r) * x / sum, along = (l * l + r * r) / sum + cross, across = std::max (0., 2 * l * r / sum - cross);
    out.wide[i] = (float) (across < along * 1e-3 ? 0 : std::min (1., std::atan2 (std::sqrt (across), std::sqrt (std::max (0., along))) / (std::numbers::pi / 4)));
  }
  smooth (out.pan, 3); smooth (out.wide, 3);
  return out;
}

/* What the EQs of the buses that a strip goes through add to its curve, in decibels a row. */
Placement::Row Placement::later (const Ear& e) const { Row sum {}; for (const auto& b : e.now.buses) if (const auto* on = find (b)) for (size_t i = 0; i < sum.size(); i++) sum[i] += on->eq[i]; return sum; }

std::optional<double> Placement::middle (const std::string& id, const Row& curve_) const {
  const auto* e = find (id);
  if (! e || ! e->heard) return {};
  Trio held = e->held; through (*e, held);
  const auto more = later (*e);
  const auto lv = body ([&] (int i) { const auto k = (size_t) i; return ((double) held.l[k] + held.r[k]) * tenth (curve_[k] + more[k]); });
  const double top = *std::ranges::max_element (lv);
  double sum = 0, at = 0;
  for (int i = 0; i < ROWS; i++) { const double w = std::pow (std::max (0., lv[(size_t) i] - top + RANGE), 2); sum += w; at += w * i; }
  return sum > 0 ? std::optional (at / sum) : std::nullopt;
}
double Placement::below (const std::string& id, double share) const {
  const auto* e = find (id);
  if (! e) return 0;
  Trio held = e->held; through (*e, held);
  const auto more = later (*e);
  const auto lv = body ([&] (int i) { const auto k = (size_t) i; return ((double) held.l[k] + held.r[k]) * tenth (e->eq[k] + more[k]); });
  const double top = *std::ranges::max_element (lv);
  double all = 0, sum = 0;
  const auto weight = [&] (float x) { return std::pow (std::max (0., x - top + RANGE), 2); };
  for (const float x : lv) all += weight (x);
  for (int i = 0; i < ROWS; i++) if ((sum += weight (lv[(size_t) i])) >= all * share) return i;
  return ROWS - 1;
}
bool Placement::same (const std::string& id) const {
  const auto* e = find (id);
  if (! e) return false;
  double l = 0, r = 0, x = 0; for (size_t i = 0; i < (size_t) ROWS; i++) { l += e->held.l[i]; r += e->held.r[i]; x += e->held.both[i]; }
  return std::max (0., l + r - 2 * x) < (l + r) * 1e-3;
}

void Placement::Scale::follow (const Placement& p, const std::vector<std::string>& strips, double clock) {
  const double dt = std::clamp (clock - at, 0., .5), rest = p.rest();
  double live = -200, held = -200;
  for (const auto& id : strips) if (p.heard (id)) { held = std::max (held, p.shape (id, 1).peak); if (rest < 1) live = std::max (live, p.shape (id, 0).peak); }
  at = clock;
  if (held < -120) return;
  const double to = rest > .5 ? held : std::max (held, live), by = to - top;
  top = ! set ? to : by > 0 ? top + by * (1 - std::exp (-dt / .06)) : top + std::max (by, -dt * (rest > .5 ? 20 : 1.5));
  set = true;
}

} // namespace daw::edit
