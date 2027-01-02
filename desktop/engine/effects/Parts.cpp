#include "Parts.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <map>
#include <mutex>
#include <numbers>

namespace daw::fx {

namespace {
  constexpr double LONGEST = 1; // seconds that a strip can be held back
  constexpr double PI = std::numbers::pi;
}

// ---------- wires

void Wire::set (Node* source, double seconds) {
  if (seconds > 0 && ! delay) {
    if (from) from->disconnect (to);
    delay = &ctx.make<DelayLine> (LONGEST);
    delay->sides (2);
    delay->connect (to);
    if (from) from->connect (*delay);
  }
  if (delay && delay->time.aimed != seconds) { delay->time.set (seconds); delay->time.aimed = seconds; }
  if (source == from) return;
  if (from) from->disconnect (into());
  if (source) source->connect (into());
  from = source;
}

// ---------- rooms

Rooms::Rooms (Hand& h, bool n) : input (h.ctx.make<Gain>()), output (h.ctx.make<Gain>()), hand (h), normalize (n) {}

void Rooms::drop (std::shared_ptr<Room> x) {
  std::erase (old, x);
  hand.ctx.retire (std::move (x->blocks));
  x->blocks.clear();
}

void Rooms::change (SamplePtr sound) {
  auto& ctx = hand.ctx;
  const double t = hand.now();
  const auto was = now;
  Group blocks;
  {
    const Gather gather (ctx, blocks);
    now = std::make_shared<Room> (Room { &ctx.make<Gain>(), &ctx.make<Convolver> (std::move (sound), normalize), &ctx.make<Gain>() });
  }
  now->blocks = std::move (blocks);
  now->node->sides (2);
  if (was && t > 0) now->gate->gain.set (0);
  input.connect (*now->gate).connect (*now->node).connect (*now->fade).connect (output);
  if (! was) return;
  if (t <= 0) { drop (was); return; } // nothing has come through yet
  now->gate->gain.setAt (0, t); now->gate->gain.lineTo (1, t + .03);
  was->gate->gain.setAt (1, t); was->gate->gain.lineTo (0, t + .03);
  was->fade->gain.setAt (1, t); was->fade->gain.toward (0, t, .25);
  old.push_back (was);
  hand.after (1.4, [this, was] { drop (was); });
  if (old.size() > 4) hand.at ([this] { if (old.size() > 4) drop (old.front()); }); // each is a lot of work
}

// ---------- filters made of a recorded answer

namespace {
  struct Turns { std::vector<float> cos, sin; std::vector<uint32_t> swap; }; // the turns of a step of 2, 4, 8 … begin at that place
  const Turns& turnsOf (size_t n) {
    static std::mutex lock;
    static std::map<size_t, Turns> all;
    const std::scoped_lock hold (lock);
    auto& t = all[n];
    if (! t.swap.empty()) return t;
    t.cos.resize (n); t.sin.resize (n); t.swap.resize (n);
    for (size_t half = 2; half < n; half <<= 1) for (size_t k = 0; k < half; k++) { const double x = 2 * PI * (double) (k * (n / 2 / half)) / (double) n; t.cos[half + k] = (float) std::cos (x); t.sin[half + k] = (float) std::sin (x); }
    for (size_t i = 1, j = 0; i < n; i++) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; t.swap[i] = (uint32_t) j; }
    return t;
  }
}
void fft (std::vector<float>& re, std::vector<float>& im) {
  const size_t n = re.size();
  const auto& t = turnsOf (n);
  for (size_t i = 1; i < n; i++) if (const size_t j = t.swap[i]; i < j) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
  for (size_t i = 0; i < n; i += 2) { const float a = re[i + 1], b = im[i + 1]; re[i + 1] = re[i] - a; im[i + 1] = im[i] - b; re[i] += a; im[i] += b; }
  for (size_t half = 2; half < n; half <<= 1) for (size_t i = 0; i < n; i += half << 1) { // through the memory in order, which takes less than half the time of a long one
    const float* const c = t.cos.data() + half; const float* const s = t.sin.data() + half;
    float* const r = re.data() + i; float* const m = im.data() + i;
    for (size_t k = 0, j = half; k < half; k++, j++) {
      const double x = r[j], y = m[j], a = x * c[k] - y * s[k], b = x * s[k] + y * c[k];
      r[j] = (float) (r[k] - a); m[j] = (float) (m[k] - b); r[k] = (float) (r[k] + a); m[k] = (float) (m[k] + b);
    }
  }
}

LongFilter::LongFilter (Hand& h, int n) : input (h.ctx.make<Gain>()), output (h.ctx.make<Gain>()), hand (h), length (n), born (h.now()) { input.sides (2); }

LongFilter::~LongFilter() {
  Hand::forget (later);
  if (now) drop (now);
  while (! olds.empty()) drop (*olds.begin());
}

LongFilter::UnitPtr LongFilter::unit (const std::function<Sounds()>& make) {
  auto sound = std::make_shared<Sample>();
  sound->rate = hand.ctx.rate;
  sound->sides = make();
  length = sound->length();
  Group blocks;
  const Gather gather (hand.ctx, blocks);
  auto u = std::make_shared<Unit> (Unit { &hand.ctx.make<Convolver> (std::move (sound), false), &hand.ctx.make<Gain>() });
  u->blocks = std::move (blocks);
  u->node->sides (2);
  return u;
}
void LongFilter::drop (UnitPtr u) { hand.ctx.retire (std::move (u->blocks)); u->blocks.clear(); olds.erase (u); }

void LongFilter::change (std::function<Sounds()> make) {
  const double t = hand.now();
  const auto old = now;
  Hand::forget (later);
  const auto join = [this] (const UnitPtr& u) { input.connect (*u->node).connect (*u->fade).connect (output); };
  if (! old || t - born < .03) { // nobody has heard it yet
    if (old) drop (old);
    while (! olds.empty()) drop (*olds.begin());
    join (now = unit (make));
    free = 0;
    return;
  }
  if (t < free) { later = hand.after (free - t + .001, [this, make] { later = nullptr; change (make); }); return; }
  now = unit (make);
  now->fade->gain.set (0);
  join (now);
  const double at = std::max (t, hand.ctx.now() + full() + .01), end = free = at + .04;
  now->fade->gain.setAt (0, at); now->fade->gain.lineTo (1, end);
  old->fade->gain.setAt (1, at); old->fade->gain.lineTo (0, end);
  olds.insert (old);
  hand.after (end - t + .05, [this, old, here = std::weak_ptr (alive)] { if (! here.expired() && olds.contains (old)) drop (old); });
}

LongFilter::Sounds answers (int taps, const std::vector<Answer>& parts) {
  const size_t T = (size_t) taps, n = T * 2, half = T / 2;
  LongFilter::Sounds out;
  for (size_t c = 0; c < parts.size(); c += 2) { // the answers of two sides are the real and the imaginary part of one transform
    std::vector<float> re (n), im (n);
    const size_t count = std::min<size_t> (2, parts.size() - c);
    for (size_t second = 0; second < count; second++) {
      const auto& [a, b] = parts[c + second];
      for (size_t k = 0; k <= T; k++) {
        const double x = a[k], y = ! b.empty() && k && k < T ? (double) b[k] : 0;
        const size_t m = (n - k) % n;
        const auto add = [] (float& to, double v) { to = (float) (to + v); };
        if (! second) { add (re[k], x); add (im[k], y); if (m != k) { add (re[m], x); add (im[m], -y); } }
        else { add (re[k], -y); add (im[k], x); if (m != k) { add (re[m], y); add (im[m], x); } } // the same, a quarter turn on
      }
    }
    fft (re, im);
    for (size_t second = 0; second < count; second++) {
      const auto& from = second ? im : re;
      std::vector<float> d (T);
      for (size_t i = 1; i < T; i++) {
        const double x = ((double) i - (double) half) / (double) half, w = .42 + .5 * std::cos (PI * x) + .08 * std::cos (2 * PI * x);
        d[i] = (float) (from[(i + n - half) % n] / (double) n * w);
      }
      out.push_back (std::move (d));
    }
  }
  return out;
}

// ---------- level detection

double compression (const Detect& p, double db) {
  const auto lin = [] (double x) { return std::pow (10.0, x / 20); };
  const auto log = [] (double x) { return 20 * std::log10 (x); };
  const double T = lin (p.threshold), end = p.threshold + p.knee;
  const auto bend = [T] (double x, double k) { return x < T ? x : T + (1 - std::exp (-k * (x - T))) / k; };
  double lo = .1, hi = 10000, k = 5;
  for (int i = 0; i < 15; i++) {
    const double x = lin (end), slope = (log (bend (x * 1.001, k)) - log (bend (x, k))) / log (1.001);
    if (slope < 1 / p.ratio) hi = k; else lo = k;
    k = std::sqrt (lo * hi);
  }
  return db < end ? log (bend (lin (db), k)) : log (bend (lin (end), k)) + (db - end) / p.ratio;
}

Follower::Follower (Hand& h, bool average, Node* first, Node* last)
  : input (h.ctx.make<Gain>()), level (h.ctx.make<Gain>()), node (h.ctx.make<Compressor>()), output (h.ctx.make<Gain> (0)), hand (h), steady (h.ctx.make<Constant> (DC)) {
  auto& ctx = h.ctx;
  input.sides (2);
  // the louder side, max(|L|, |R|), is |(L+R)/2| + |(L-R)/2|
  auto& split = ctx.make<Splitter>();
  auto& join = ctx.make<Merger>();
  input.connect (split);
  static const Wave size = wave ({ 8, 0, 8 }); // eight times the usual range, so loud sounds are not cut short
  for (const int side : { 1, -1 }) {
    auto &sum = ctx.make<Gain>(), &l = ctx.make<Gain> (1. / 16), &r = ctx.make<Gain> (side / 16.);
    auto& abs = ctx.make<Shaper> (size);
    split.connect (l, 0); split.connect (r, 1);
    l.connect (sum); r.connect (sum);
    sum.connect (abs).connect (level);
  }
  Node& to = first ? *first : join;
  if (average) {
    auto& slow = ctx.make<Biquad> (Biquad::Type::lowpass, 25, -6);
    auto& up = ctx.make<Gain> (PI / 2); // so that a steady tone reads the same either way
    level.connect (slow).connect (up).connect (to);
  } else level.connect (to);
  if (last) last->connect (join);
  steady.start (0);
  steady.connect (join, 0, 1);
  auto& out = ctx.make<Splitter>();
  join.connect (node).connect (out);
  out.connect (output, 1);
}

void Follower::set (const Detect& p) {
  hand.put (node.threshold, p.threshold); hand.put (node.ratio, p.ratio); hand.put (node.knee, p.knee); hand.put (node.attack, p.attack); hand.put (node.release, p.release);
  const double boost = std::pow (10.0, -compression (p, 0) / 20 * .6); // the compressor adds this much make-up gain; take it off
  hand.put (output.gain, 1 / DC / boost);
}

// ---------- the maths of one filter stage

namespace {
  /* b0, b1, b2, a0, a1, a2, the same as the filter itself works out. */
  std::array<double, 6> coefs (const Stage& f, double rate) {
    using T = Biquad::Type;
    const double w0 = 2 * PI * std::min (f.freq, rate / 2) / rate, c = std::cos (w0), s = std::sin (w0), A = std::pow (10.0, f.gain / 40), k = s / (2 * f.q);
    switch (f.type) {
      case T::peaking: return { 1 + k * A, -2 * c, 1 - k * A, 1 + k / A, -2 * c, 1 - k / A };
      case T::notch: return { 1, -2 * c, 1, 1 + k, -2 * c, 1 - k };
      case T::bandpass: return { k, 0, -k, 1 + k, -2 * c, 1 - k };
      case T::highpass: { const double h = 1 + c; return { h / 2, -h, h / 2, 1 + k, -2 * c, 1 - k }; }
      case T::lowpass: { const double h = 1 - c; return { h / 2, h, h / 2, 1 + k, -2 * c, 1 - k }; }
      case T::allpass: return { 1 - k, -2 * c, 1 + k, 1 + k, -2 * c, 1 - k };
      default: break;
    }
    // shelves, with a fixed slope
    const double z = s / 2 * std::numbers::sqrt2 * std::sqrt (A) * 2, m = f.type == T::lowshelf ? 1 : -1;
    return { A * (A + 1 - m * (A - 1) * c + z), m * 2 * A * (A - 1 - m * (A + 1) * c), A * (A + 1 - m * (A - 1) * c - z),
      A + 1 + m * (A - 1) * c + z, -m * 2 * (A - 1 + m * (A + 1) * c), A + 1 + m * (A - 1) * c - z };
  }
}
double stageDb (const Stage& s, double rate, double f) {
  const auto [b0, b1, b2, a0, a1, a2] = coefs (s, rate);
  const double w = 2 * PI * f / rate, z1 = std::cos (w), y1 = std::sin (w), z2 = std::cos (2 * w), y2 = std::sin (2 * w);
  const auto sq = [] (double x) { return x * x; };
  const double num = sq (b0 + b1 * z1 + b2 * z2) + sq (b1 * y1 + b2 * y2), den = sq (a0 + a1 * z1 + a2 * z2) + sq (a1 * y1 + a2 * y2);
  return 10 * std::log10 (std::max (num / den, 1e-14));
}
void louden (std::vector<float>& out, const std::vector<Stage>& list, double rate) {
  if (list.empty()) return;
  std::vector<std::array<double, 6>> all;
  for (const auto& s : list) {
    const auto [b0, b1, b2, a0, a1, a2] = coefs (s, rate);
    all.push_back ({ (b0 + b1 + b2) * (b0 + b1 + b2), -4 * (b0 * b1 + 4 * b0 * b2 + b1 * b2), 16 * b0 * b2, (a0 + a1 + a2) * (a0 + a1 + a2), -4 * (a0 * a1 + 4 * a0 * a2 + a1 * a2), 16 * a0 * a2 });
  }
  const double n = (double) (out.size() - 1);
  for (size_t k = 0; k < out.size(); k++) {
    const double sine = std::sin (PI * (double) k / n / 2), p = sine * sine;
    double x = 1;
    for (const auto& [b0, b1, b2, a0, a1, a2] : all) x *= std::max (0., b0 + p * (b1 + p * b2)) / (a0 + p * (a1 + p * a2));
    out[k] = (float) (out[k] * std::sqrt (x));
  }
}

} // namespace daw::fx
