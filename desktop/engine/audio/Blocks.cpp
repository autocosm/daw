#include "Blocks.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <limits>
#include <map>
#include <mutex>
#include <numbers>

namespace daw::audio {

namespace {
  constexpr double PI = std::numbers::pi, FOR_EVER = std::numeric_limits<double>::infinity();

  int64_t frameOf (double time, double rate, bool up) {
    const double f = std::round (time * rate * 1024) / 1024;
    return (int64_t) (up ? std::ceil (f) : std::round (f));
  }
  float toLinear (float db) { return std::pow (10.f, .05f * db); }
  float toDb (float x) { return 20 * std::log10 (x); }
  float finite (float x, float other) { return std::isfinite (x) ? x : other; }
  double flush (double x) { return std::abs (x) < (double) std::numeric_limits<float>::min() ? 0 : x; }
}

// ---------- gain, splitter, merger, panner

void Gain::process() {
  const Bus& b = *in[0].bus;
  Bus& o = out[0];
  if (! in[0].any()) { o.zero(); return; }
  if (gain.moves()) {
    float g[QUANTUM];
    gain.fill (g);
    o.silent = false;
    for (int s = 0; s < o.count; s++) { const float* const x = b.side (s); float* const y = o.side (s); for (int i = 0; i < QUANTUM; i++) y[i] = x[i] * g[i]; }
    return;
  }
  const float g = gain.final();
  if (g == 0 || b.silent) { o.zero(); return; }
  o.silent = false;
  for (int s = 0; s < o.count; s++) { const float* const x = b.side (s); float* const y = o.side (s); for (int i = 0; i < QUANTUM; i++) y[i] = x[i] * g; }
}
void Gain::rest() { float g[QUANTUM]; gain.fill (g); }

void Splitter::process() {
  const Bus& b = *in[0].bus;
  for (int i = 0; i < (int) out.size(); i++) {
    if (i >= b.count || b.silent) { out[(size_t) i].zero(); continue; }
    std::copy_n (b.side (i), QUANTUM, out[(size_t) i].side (0));
    out[(size_t) i].silent = false;
  }
}
void Merger::process() {
  Bus& o = out[0];
  o.silent = false;
  for (int i = 0; i < o.count; i++) {
    const auto& x = in[(size_t) i];
    if (x.any()) std::copy_n (x.bus->side (0), QUANTUM, o.side (i)); else std::fill_n (o.side (i), QUANTUM, 0.f);
  }
}

void Panner::process() {
  const Bus& b = *in[0].bus;
  Bus& o = out[0];
  if (! in[0].any()) { o.zero(); return; }
  o.silent = false;
  float p[QUANTUM];
  const bool moving = pan.moves();
  if (moving) pan.fill (p); else p[0] = pan.final();
  const float *const l = b.side (0), *const r = b.count > 1 ? b.side (1) : l;
  float *const x = o.side (0), *const y = o.side (1);
  double gl = 0, gr = 0, at = 0;
  for (int i = 0; i < QUANTUM; i++) {
    if (moving || i == 0) {
      at = std::clamp ((double) p[i], -1.0, 1.0);
      const double turn = (b.count == 1 ? at * .5 + .5 : at <= 0 ? at + 1 : at) * PI / 2;
      gl = std::cos (turn); gr = std::sin (turn);
    }
    const float a = l[i], c = r[i];
    if (b.count == 1) { x[i] = (float) (a * gl); y[i] = (float) (a * gr); }
    else if (at <= 0) { x[i] = (float) (a + c * gl); y[i] = (float) (c * gr); }
    else { x[i] = (float) (a * gl); y[i] = (float) (c + a * gr); }
  }
}
void Panner::rest() { float p[QUANTUM]; pan.fill (p); }

// ---------- delay

DelayLine::DelayLine (Context& c, double most) : Node (c, 1, 1), time (0, 0, (float) most), longest (most) {
  own (time);
  for (auto& r : ring) r.resize ((size_t) (QUANTUM + frameOf (most, c.rate, true)));
}
void DelayLine::clear() { Node::clear(); for (auto& r : ring) std::ranges::fill (r, 0.f); }
void DelayLine::reshape (int n) { n = std::min (n, 2); Node::reshape (n); clear(); at[0] = at[1] = 0; }
void DelayLine::rest() { float t[QUANTUM]; time.fill (t); }

void DelayLine::process() {
  const Bus& b = *in[0].bus;
  Bus& o = out[0];
  o.silent = false;
  const int size = (int) ring[0].size();
  const float length = (float) size, rate = (float) ctx.rate;
  for (int s = 0; s < o.count; s++) {
    float t[QUANTUM];
    float *const past = ring[s].data(), *const y = o.side (s);
    int w = at[s];
    time.fill (t);
    const int one = std::min (QUANTUM, size - w);
    std::copy_n (b.side (s), one, past + w); std::copy_n (b.side (s) + one, QUANTUM - one, past);
    for (int i = 0; i < QUANTUM; i++) {
      float from = (float) w + (length - std::max (t[i], 0.f) * rate);
      if (from >= length) from -= length;
      int a = (int) from;
      if (a >= size) a -= size;
      const int c = a + 1 >= size ? a + 1 - size : a + 1;
      y[i] = past[a] + (from - (float) a) * (past[c] - past[a]);
      if (++w >= size) w = 0;
    }
    at[s] = w;
  }
}

// ---------- filters

namespace {
  double pow10 (double x) { return std::exp ((float) (x * 2.30258509299404568402)); }

  double repeated (double n, double c1, double c2, double r, double eps) { return (n - 2) * std::log (r) + std::log (std::abs (c1 * (n + 1) * r * r + c2)) - eps; }
  double root (double low, double high, double eps, double c1, double c2, double r) {
    int side = 0;
    double x = 0, a = repeated (low, c1, c2, r, eps), b = repeated (high, c1, c2, r, eps);
    for (int i = 0; i < 10; i++) {
      x = (a * high - b * low) / (a - b);
      if (std::abs (high - low) < .5 * std::abs (high + low)) break;
      const double f = repeated (x, c1, c2, r, eps);
      if (f * b > 0) { high = x; b = f; side = -1; }
      else if (a * f > 0) { low = x; a = f; if (side == 1) b /= 2; side = 1; }
      else break;
    }
    return x;
  }
  /* How many samples a filter rings on until it is below what 16 bits can hold. */
  double ringing (const Biquad::Coefs& c, double most) {
    const double eps = 1 / 32768.0, d = c.a1 * c.a1 - 4 * c.a2;
    if (d > 0) {
      const double p = (-c.a1 + std::sqrt (d)) / 2, m = (-c.a1 - std::sqrt (d)) / 2, r1 = std::abs (p) >= std::abs (m) ? p : m, r2 = c.a2 / r1;
      const double c1 = (c.b0 * r1 * r1 + c.b1 * r1 + c.b2) / (r2 - r1), c2 = (c.b0 * r2 * r2 + c.b1 * r2 + c.b2) / (r2 - r1);
      return std::max (0.0, 1 + std::log (eps / (std::abs (c1) + std::abs (c2))) / std::log (std::abs (r1)));
    }
    if (d < 0) {
      const std::complex<double> r1 (-c.a1 / 2, std::sqrt (-d) / 2), r2 = std::conj (r1);
      const double r = std::abs (r1);
      if (r == 1) return most;
      const double c1 = std::abs ((c.b0 * r1 * r1 + c.b1 * r1 + c.b2) / (r2 - r1)), c2 = std::abs ((c.b0 * r2 * r2 + c.b1 * r2 + c.b2) / (r2 - r1));
      return c1 == 0 && c2 == 0 ? 0 : 1 + std::log (eps / (c1 + c2)) / std::log (r);
    }
    const double r = -c.a1 / 2;
    if (r == 0) return 2;
    if (std::abs (r) >= 1) return FOR_EVER;
    const double c1 = (c.b0 * r * r + c.b1 * r + c.b2) / (r * r), c2 = c.b1 * r + 2 * c.b2;
    if (c1 == 0 && c2 == 0) return 0;
    return root (std::clamp (-(1 + std::log (r)) / std::log (r), 1.0, most - 1), most, std::log (eps), c1, c2, r);
  }
}

Biquad::Coefs Biquad::coefs (Type type, double f, double q, double gain) {
  const auto make = [] (double b0, double b1, double b2, double a0, double a1, double a2) { const double i = 1 / a0; return Coefs { b0 * i, b1 * i, b2 * i, a1 * i, a2 * i }; };
  const auto flat = [] (double g) { return Coefs { g, 0, 0, 0, 0 }; };
  f = type == Type::bandpass ? std::max (0.0, f) : std::clamp (f, 0.0, 1.0);
  const double w = PI * f, a = pow10 (gain / 40);
  switch (type) {
    case Type::lowpass: case Type::highpass: {
      const bool low = type == Type::lowpass;
      if (f == 1) return flat (low ? 1 : 0);
      if (f <= 0) return flat (low ? 0 : 1);
      const double alpha = std::sin (w) / (2 * pow10 (q / 20)), k = std::cos (w), b = low ? (1 - k) / 2 : (1 + k) / 2;
      return make (b, low ? 2 * b : -2 * b, b, 1 + alpha, -2 * k, 1 - alpha);
    }
    case Type::lowshelf: case Type::highshelf: {
      const bool low = type == Type::lowshelf;
      if (f == 1) return flat (low ? a * a : 1);
      if (f <= 0) return flat (low ? 1 : a * a);
      const double alpha = .5 * std::sin (w) * std::sqrt (2.0), k = std::cos (w), k2 = 2 * std::sqrt (a) * alpha, p = a + 1, m = a - 1;
      if (low) return make (a * (p - m * k + k2), 2 * a * (m - p * k), a * (p - m * k - k2), p + m * k + k2, -2 * (m + p * k), p + m * k - k2);
      return make (a * (p + m * k + k2), -2 * a * (m + p * k), a * (p + m * k - k2), p - m * k + k2, 2 * (m - p * k), p - m * k - k2);
    }
    default: break;
  }
  q = std::max (0.0, q);
  if (f <= 0 || f >= 1) return flat (type == Type::bandpass ? 0 : 1);
  if (q <= 0) return flat (type == Type::peaking ? a * a : type == Type::allpass ? -1 : type == Type::notch ? 0 : 1);
  const double alpha = std::sin (w) / (2 * q), k = std::cos (w);
  if (type == Type::peaking) return make (1 + alpha * a, -2 * k, 1 - alpha * a, 1 + alpha / a, -2 * k, 1 - alpha / a);
  if (type == Type::allpass) return make (1 - alpha, -2 * k, 1 + alpha, 1 + alpha, -2 * k, 1 - alpha);
  if (type == Type::notch) return make (1, -2 * k, 1, 1 + alpha, -2 * k, 1 - alpha);
  return make (alpha, 0, -alpha, 1 + alpha, -2 * k, 1 - alpha);
}

double Biquad::response (Type type, double hz, double cut, double q, double gain, double rate) {
  const auto c = coefs (type, cut / (rate / 2), q, gain);
  const std::complex<double> z = std::polar (1.0, -2 * PI * hz / rate);
  return std::abs ((c.b0 + (c.b1 + c.b2 * z) * z) / (1.0 + (c.a1 + c.a2 * z) * z));
}

Biquad::Biquad (Context& x, Type t, double hz, double qq, double g) : Node (x, 1, 1), frequency (350, 0, (float) (x.rate / 2)), gain (0, -Param::LIMIT, 1541.27f), type (t) {
  own (frequency); own (detune); own (q); own (gain);
  if (hz != 350) frequency.set (hz);
  if (qq != 1) q.set (qq);
  if (g != 0) gain.set (g);
}
void Biquad::setType (Type t) { ctx.run (*this, [this, t] { type = t; known = false; }); }
void Biquad::clear() { Node::clear(); for (auto& s : state) s = {}; }
void Biquad::reshape (int n) { n = std::min (n, 2); Node::reshape (n); for (auto& s : state) s = {}; known = false; }
void Biquad::rest() { float x[QUANTUM]; for (auto* p : { &frequency, &q, &gain, &detune }) p->fill (x); }

void Biquad::update() {
  const double nyquist = .5 * ctx.rate;
  const auto one = [&] (int i, float f, float qq, float g, float d) {
    double n = f / nyquist;
    if (d != 0) n *= std::exp2 (d / 1200);
    c[i] = coefs (type, n, qq, g);
  };
  int last = 0;
  if (frequency.moves() || q.moves() || gain.moves() || detune.moves()) {
    float f[QUANTUM], qq[QUANTUM], g[QUANTUM], d[QUANTUM];
    frequency.fill (f); q.fill (qq); gain.fill (g); detune.fill (d);
    const auto still = [] (const float* x) { return std::all_of (x, x + QUANTUM, [v = x[0]] (float y) { return y == v; }); };
    each = ! (still (f) && still (qq) && still (g) && still (d));
    if (each) { last = QUANTUM - 1; for (int i = 0; i < QUANTUM; i++) one (i, f[i], qq[i], g[i], d[i]); }
    else one (0, f[0], qq[0], g[0], d[0]);
    known = false;
  } else {
    const float x[4] = { frequency.final(), q.final(), gain.final(), detune.final() };
    if (known && std::equal (x, x + 4, seen)) return;
    std::copy_n (x, 4, seen);
    known = true; each = false;
    one (0, x[0], x[1], x[2], x[3]);
  }
  ring = std::clamp (ringing (c[last], 30 * ctx.rate) / ctx.rate, 0.0, 30.0);
}

void Biquad::process() {
  const Bus& b = *in[0].bus;
  Bus& o = out[0];
  o.silent = false;
  update();
  for (int n = 0; n < o.count; n++) {
    const float* const x = b.side (n);
    float* const y = o.side (n);
    auto [x1, x2, y1, y2] = state[n];
    if (each) for (int i = 0; i < QUANTUM; i++) {
      const auto& k = c[i];
      const float v = (float) (k.b0 * x[i] + k.b1 * x1 + k.b2 * x2 - k.a1 * y1 - k.a2 * y2);
      x2 = x1; x1 = x[i]; y2 = y1; y1 = y[i] = v;
    } else {
      const auto k = c[0];
      for (int i = 0; i < QUANTUM; i++) {
        const float v = (float) (k.b0 * x[i] + k.b1 * x1 + k.b2 * x2 - k.a1 * y1 - k.a2 * y2);
        x2 = x1; x1 = x[i]; y2 = y1; y1 = y[i] = v;
      }
    }
    state[n] = { flush (x1), flush (x2), flush (y1), flush (y2) };
  }
}

IIR::IIR (Context& x, std::vector<double> forward, std::vector<double> back) : Node (x, 1, 1), b (std::move (forward)), a (std::move (back)) {
  const double first = a[0];
  for (auto& v : a) v /= first;
  for (auto& v : b) v /= first;
  // what it does with a click tells how long it sounds on
  const int blocks = (int) std::ceil (ctx.rate * 10 / QUANTUM);
  State s;
  float from[QUANTUM] = { 1 }, to[QUANTUM];
  int last = blocks - 1;
  bool found = false;
  for (int k = 0; k < blocks; k++) { run (s, from, to); from[0] = 0; if (std::any_of (to, to + QUANTUM, [] (float v) { return std::abs (v) > 1 / 32768.f; })) { last = k; found = true; } }
  if (! found) last = blocks - 1;
  ring = (last + 1) * QUANTUM / ctx.rate;
}
void IIR::clear() { Node::clear(); for (auto& s : state) s = {}; }
void IIR::reshape (int n) { n = std::min (n, 2); Node::reshape (n); for (auto& s : state) s = {}; }
void IIR::run (State& s, const float* from, float* to) const {
  const int n = (int) a.size(), m = (int) b.size(), both = std::min (n, m);
  for (int i = 0; i < QUANTUM; i++) {
    double y = b[0] * from[i];
    for (int k = 1; k < both; k++) { const int j = (s.at - k) & 31; y += b[(size_t) k] * s.x[j]; y -= a[(size_t) k] * s.y[j]; }
    for (int k = both; k < m; k++) y += b[(size_t) k] * s.x[(s.at - k) & 31];
    for (int k = both; k < n; k++) y -= a[(size_t) k] * s.y[(s.at - k) & 31];
    s.x[s.at] = from[i]; s.y[s.at] = y;
    s.at = (s.at + 1) & 31;
    to[i] = (float) y;
  }
}
void IIR::process() { out[0].silent = false; for (int n = 0; n < out[0].count; n++) run (state[n], in[0].bus->side (n), out[0].side (n)); }

void Fir::run (const float* from, float* to, int n) {
  const int size = (int) kernel.size();
  std::copy_n (from, n, past.data() + size);
  const float* const k = kernel.data();
  constexpr int MANY = 16;
  for (int i = 0; i < n; i += MANY) {
    float sum[MANY] = {};
    const float* const x = past.data() + i + 1; // the oldest that counts for the first of them
    for (int j = 0; j < size; j++) { const float f = k[size - 1 - j]; for (int m = 0; m < MANY; m++) sum[m] += x[j + m] * f; }
    std::copy_n (sum, MANY, to + i);
  }
  std::copy_n (past.data() + n, size, past.data());
}

// ---------- wave shaper

namespace {
  constexpr int UP = 128, DOWN = 256; // length of the filters
  double sinc (double s) { return s == 0 ? 1 : std::sin (s) / s; }
  double window (double x) { return .42 - .5 * std::cos (2 * PI * x) + .08 * std::cos (4 * PI * x); }
  std::vector<float> upKernel() {
    std::vector<float> k (UP);
    for (int i = 0; i < UP; i++) k[(size_t) i] = (float) (sinc (PI * (i - UP / 2 + .5)) * window ((i + .5) / UP));
    return k;
  }
  std::vector<float> downKernel() {
    std::vector<float> k (DOWN / 2);
    for (int i = 1; i < DOWN; i += 2) k[(size_t) (i / 2)] = (float) (sinc (.5 * PI * (i - DOWN / 2)) * .5 * window ((double) i / DOWN));
    return k;
  }
  /* Twice as many samples, and half as many. `n` is how many go in. */
  struct Up {
    Fir fir; std::vector<float> past, odd;
    explicit Up (int n) : fir (upKernel(), n), past ((size_t) (UP / 2 + n)), odd ((size_t) n) {}
    void run (const float* from, float* to, int n) {
      std::copy_n (from, n, past.data() + UP / 2);
      fir.run (from, odd.data(), n);
      for (int i = 0; i < n; i++) { to[2 * i] = past[(size_t) i]; to[2 * i + 1] = odd[(size_t) i]; }
      std::copy_n (past.data() + n, UP / 2, past.data());
    }
    void clear() { fir.clear(); std::ranges::fill (past, 0.f); }
  };
  struct Down {
    Fir fir; std::vector<float> past, odd;
    explicit Down (int n) : fir (downKernel(), n / 2), past ((size_t) (DOWN / 2 + n)), odd ((size_t) n / 2) {}
    void run (const float* from, float* to, int n) {
      float* const now = past.data() + DOWN / 2;
      std::copy_n (from, n, now);
      for (int i = 0; i < n / 2; i++) odd[(size_t) i] = now[2 * i - 1];
      fir.run (odd.data(), to, n / 2);
      for (int i = 0; i < n / 2; i++) to[i] = (float) (to[i] + .5 * past[(size_t) (2 * i)]);
      std::copy_n (past.data() + n, DOWN / 2, past.data());
    }
    void clear() { fir.clear(); std::ranges::fill (past, 0.f); }
  };
}

struct Shaper::Over {
  Up up { QUANTUM }, up2 { QUANTUM * 2 };
  Down down { QUANTUM * 2 }, down2 { QUANTUM * 4 };
  float two[QUANTUM * 2] = {}, four[QUANTUM * 4] = {};
  void clear() { up.clear(); up2.clear(); down.clear(); down2.clear(); }
};

Shaper::Shaper (Context& c, Wave w, int times) : Node (c, 1, 1), over (1) { adopt (std::move (w)); if (times > 1) setOver (times); }
Shaper::~Shaper() = default;
void Shaper::adopt (Wave w) {
  curve = std::move (w);
  if (! curve || curve->empty()) { curve = nullptr; ring = 0; return; }
  const auto& k = *curve;
  const double at = .5 * ((double) k.size() - 1);
  const size_t i = (size_t) at;
  const double middle = i + 1 < k.size() ? (1 - (at - (double) i)) * k[i] + (at - (double) i) * k[i + 1] : k[k.size() - 1];
  ring = middle == 0 ? 0 : FOR_EVER;
}
void Shaper::setCurve (Wave w) { ctx.run (*this, [this, w = std::move (w)] () mutable { auto old = curve; adopt (w); std::swap (w, old); }); }
void Shaper::setOver (int n) {
  auto fresh = std::make_shared<std::array<std::unique_ptr<Over>, 2>>();
  for (auto& x : *fresh) x = std::make_unique<Over>();
  ctx.run (*this, [this, n, fresh] {
    if (! state[0]) for (int i = 0; i < 2; i++) std::swap (state[i], (*fresh)[(size_t) i]);
    if (n == 1) for (auto& s : state) s->clear();
    if (n == 2) for (auto& s : state) { s->up2.clear(); s->down2.clear(); }
    over = n;
    late = n == 1 ? 0 : n == 2 ? UP / 2 + DOWN / 4 : UP / 2 + DOWN / 4 + (UP / 2 + DOWN / 4) / 2;
  });
}
void Shaper::clear() { Node::clear(); for (auto& s : state) if (s) s->clear(); }
void Shaper::reshape (int n) { n = std::min (n, 2); Node::reshape (n); for (auto& s : state) if (s) s->clear(); }

void Shaper::shape (float* to, const float* from, int n) const {
  const float* const c = curve->data();
  const int last = (int) curve->size() - 1;
  const float half = (float) (.5 * last), most = (float) last;
  for (int i = 0; i < n; i++) {
    const float x = std::min (std::max ((from[i] + 1.f) * half, 0.f), most);
    const int a = std::clamp ((int) x, 0, last), b = std::min (a + 1, last);
    to[i] = (x - (float) a) * (c[b] - c[a]) + c[a];
  }
}
void Shaper::process() {
  const Bus& b = *in[0].bus;
  Bus& o = out[0];
  o.silent = false;
  for (int n = 0; n < o.count; n++) {
    const float* const x = b.side (n);
    float* const y = o.side (n);
    if (! curve) { std::copy_n (x, QUANTUM, y); continue; }
    if (over == 1) { shape (y, x, QUANTUM); continue; }
    auto& s = *state[n];
    s.up.run (x, s.two, QUANTUM);
    if (over == 2) shape (s.two, s.two, QUANTUM * 2);
    else {
      s.up2.run (s.two, s.four, QUANTUM * 2);
      shape (s.four, s.four, QUANTUM * 4);
      s.down2.run (s.four, s.two, QUANTUM * 4);
    }
    s.down.run (s.two, y, QUANTUM * 2);
  }
}

// ---------- compressor

Compressor::Compressor (Context& c) : Node (c, 1, 1) {
  for (auto* p : { &threshold, &knee, &ratio, &attack, &release }) own (*p);
  sides (2, Sides::clamped);
  out[0].count = 2;
  hold = write = (int) (.006f * (float) c.rate);
  meterK = (float) (1 - std::exp (-1 / (c.rate * .325)));
  for (auto& p : past) p.resize (RING);
}
void Compressor::clear() {
  Node::clear();
  for (auto& p : past) std::ranges::fill (p, 0.f);
  detector = 0; gain_ = metering = 1; most = -1; read = 0; write = hold;
}
void Compressor::rest() { float x[QUANTUM]; for (auto* p : { &threshold, &knee, &ratio, &attack, &release }) p->fill (x); }

float Compressor::bend (float x, float k) const { return x < linear ? x : linear + (1 - (float) std::exp ((double) (-k * (x - linear)))) / k; }
float Compressor::saturate (float x, float k) const { return x < kneeLinear ? bend (x, k) : toLinear (kneeOut + slope * (toDb (x) - kneeDb)); }

void Compressor::statics (float db, float kn, float ra) {
  if (db == dbThreshold && kn == dbKnee && ra == ratio_) return;
  dbThreshold = db; linear = toLinear (db); dbKnee = kn; ratio_ = ra; slope = 1 / ra;
  // the bend of the knee that has the slope of the ratio where it ends
  const float x = toLinear (db + kn);
  const bool above = ! (x < linear);
  const float x2 = above ? (float) (x * 1.001) : 1, gap = above ? toDb (x2) - toDb (x) : 0;
  float low = .1f, high = 10000, k = 5, s = 1;
  for (int i = 0; i < 15; i++) {
    if (above) s = (toDb (bend (x2, k)) - toDb (bend (x, k))) / gap;
    (s < slope ? high : low) = k;
    k = std::sqrt (low * high);
  }
  kneeDb = db + kn; kneeLinear = toLinear (kneeDb); kneeOut = toDb (bend (kneeLinear, k));
  k_ = k;
}

void Compressor::process() {
  constexpr float HALF = (float) (PI / 2);
  const Bus& b = *in[0].bus;
  Bus& o = out[0];
  o.silent = false;
  const float rate = (float) ctx.rate;
  const float th = threshold.final(), kn = knee.final(), ra = ratio.final(), at = attack.final(), re = release.final();
  statics (th, kn, ra);
  const float k = k_, post = std::pow (1 / saturate (1, k), .6f);
  const float attackFrames = std::max (.001f, at) * rate, releaseFrames = rate * re, satFrames = .0025f * rate;
  constexpr float Z1 = .09f, Z2 = .16f, Z3 = .42f, Z4 = .98f;
  constexpr float A = .9999999999999998f * Z1 + 1.8432219684323923e-16f * Z2 - 1.9373394351676423e-16f * Z3 + 8.824516011816245e-18f * Z4;
  constexpr float B = -1.5788320352845888f * Z1 + 2.3305837032074286f * Z2 - .9141194204840429f * Z3 + .1623677525612032f * Z4;
  constexpr float C = .5334142869106424f * Z1 - 1.272736789213631f * Z2 + .9258856042207512f * Z3 - .18656310191776226f * Z4;
  constexpr float D = .08783463138207234f * Z1 - .1694162967925622f * Z2 + .08588057951595272f * Z3 - .00429891410546283f * Z4;
  constexpr float E = -.042416883008123074f * Z1 + .1115693827987602f * Z2 - .09764676325265872f * Z3 + .028494263462021576f * Z4;
  const float a = releaseFrames * A, bb = releaseFrames * B, c = releaseFrames * C, d = releaseFrames * D, e = releaseFrames * E;
  const float* const x[2] = { b.side (0), b.side (b.count > 1 ? 1 : 0) };
  for (int i = 0; i < QUANTUM; ) {
    detector = finite (detector, 1);
    const float wanted = std::asin (detector) / HALF;
    const bool releasing = wanted > gain_;
    float diff = wanted == 0 ? (releasing ? -1.f : 1.f) : toDb (gain_ / wanted), envelope;
    if (releasing) {
      most = -1;
      const float v = .25f * (std::clamp (finite (diff, -1), -12.f, 0.f) + 12), v2 = v * v, v3 = v2 * v, v4 = v2 * v2;
      envelope = toLinear (5 / (a + bb * v + c * v2 + d * v3 + e * v4));
    } else {
      diff = finite (diff, 1);
      if (most == -1 || most < diff) most = diff;
      envelope = 1 - std::pow (.25f / std::max (.5f, most), 1 / attackFrames);
    }
    for (const int end = i + 32; i < end; i++) {
      float level = 0;
      for (int s = 0; s < 2; s++) { const float v = x[s][i]; past[s][(size_t) write] = v; level = std::max (level, std::abs (v)); }
      const float cut = level <= .0001f ? 1 : saturate (level, k) / level;
      if (cut > detector) {
        const float db = std::max (2.f, -toDb (cut));
        detector += (cut - detector) * (toLinear (db / satFrames) - 1);
      } else detector += cut - detector;
      detector = finite (std::min (1.f, detector), 1);
      if (envelope < 1) gain_ += (wanted - gain_) * envelope;
      else gain_ = std::min (1.f, gain_ * envelope);
      const float warped = (float) std::sin ((double) (HALF * gain_)), total = post * warped, db = toDb (warped);
      if (db < metering) metering = db; else metering += (db - metering) * meterK;
      for (int s = 0; s < 2; s++) o.side (s)[i] = past[s][(size_t) read] * total;
      read = (read + 1) & (RING - 1); write = (write + 1) & (RING - 1);
    }
    detector = (float) flush (detector); gain_ = (float) flush (gain_);
  }
  meter.store (metering, std::memory_order_relaxed);
}

// ---------- sources

void Source::start (double when) {
  started = true;
  ctx.run (*this, [this, t = std::max (when, ctx.now())] { from = t; state = State::waiting; });
}
void Source::stop (double when) { ctx.run (*this, [this, t = std::max (0.0, when)] { until = t; }); }

Source::Span Source::span() {
  const int64_t a = ctx.frame(), b = a + QUANTUM, first = frameOf (from, ctx.rate, true), end = until < 0 ? 0 : frameOf (until, ctx.rate, true);
  if (until >= 0 && end <= a) state = State::over;
  if (state == State::off || state == State::over || first >= b) return {};
  Span s;
  if (state == State::waiting) { state = State::playing; s.part = from * ctx.rate - (double) first; }
  s.first = (int) (first > a ? first - a : 0);
  s.count = QUANTUM - s.first;
  if (until >= 0 && end >= a && end < b) { s.count = std::max (0, s.count - (int) (b - end)); state = State::over; }
  return s;
}

void Constant::process() {
  Bus& o = out[0];
  const auto s = span();
  if (! s.count) { o.zero(); return; }
  float x[QUANTUM];
  if (offset.moves()) offset.fill (x);
  else {
    const float v = offset.final();
    if (v == 0) { o.zero(); return; }
    std::fill_n (x, QUANTUM, v);
  }
  o.silent = false;
  float* const y = o.side (0);
  std::fill_n (y, QUANTUM, 0.f);
  std::copy_n (x + s.first, s.count, y + s.first);
}

Periodic::Periodic (double rate, const std::vector<float>& re, const std::vector<float>& im, bool normalize)
  : size (rate <= 24000 ? 2048 : rate <= 88200 ? 4096 : 16384), scale ((float) size / (float) rate), ranges ((int) (.5 + 3 * std::log2 ((float) size))), partials (size / 2), lowest ((float) (.5 * rate) / (float) partials) {
  const int given = std::min ((int) std::min (re.size(), im.size()), partials);
  const auto& fft = Fft::of (size);
  Bins bins (size);
  std::vector<float> work ((size_t) size * 2);
  float level = .5f;
  for (int r = 0; r < ranges; r++) {
    std::ranges::fill (bins.re, 0.f); std::ranges::fill (bins.im, 0.f);
    const int here = std::min (given, (int) ((float) std::pow (2, -(float) r * 400.f / 1200) * (float) partials) + 1);
    for (int i = 1; i < here; i++) { bins.re[(size_t) i] = re[(size_t) i] * (float) size; bins.im[(size_t) i] = im[(size_t) i] * -(float) size; }
    std::vector<float> t ((size_t) size);
    fft.back (bins, t.data(), work);
    if (normalize && r == 0) { float top = 0; for (float v : t) top = std::max (top, std::abs (v)); if (top > 0) level = 1 / top; }
    for (auto& v : t) v *= level;
    tables.push_back (std::move (t));
  }
}
PeriodicPtr Periodic::of (Shape shape, double rate) {
  static std::mutex lock;
  static std::map<std::pair<Shape, double>, PeriodicPtr> all;
  const std::scoped_lock hold (lock);
  auto& x = all[{ shape, rate }];
  if (x) return x;
  const int half = (rate <= 24000 ? 2048 : rate <= 88200 ? 4096 : 16384) / 2;
  std::vector<float> re ((size_t) half), im ((size_t) half);
  for (int n = 1; n < half; n++) {
    const float f = 2 / ((float) n * (float) PI);
    float b = 0;
    if (shape == Shape::sine) b = n == 1 ? 1 : 0;
    if (shape == Shape::square) b = n & 1 ? 2 * f : 0;
    if (shape == Shape::sawtooth) b = f * (n & 1 ? 1.f : -1.f);
    if (shape == Shape::triangle && n & 1) b = 2 * (f * f) * (((n - 1) >> 1) & 1 ? -1.f : 1.f);
    im[(size_t) n] = b;
  }
  return x = std::make_shared<const Periodic> (rate, re, im);
}
Periodic::Pick Periodic::pick (float hz) const {
  hz = std::abs (hz);
  const float ratio = hz > 0 ? hz / lowest : .5f;
  const float at = std::min (std::max (1 + std::log2 (ratio) * 1200 / 400.f, 0.f), (float) (ranges - 1));
  const int a = (int) at, b = a < ranges - 1 ? a + 1 : a;
  return { tables[(size_t) b].data(), tables[(size_t) a].data(), at - (float) a };
}

Oscillator::Oscillator (Context& c, PeriodicPtr p, double hz) : Source (c, 0, 1), frequency (440, -(float) (c.rate / 2), (float) (c.rate / 2)), table (std::move (p)) {
  own (frequency); own (detune);
  if (hz != 440) frequency.set (hz);
}
void Oscillator::setWave (PeriodicPtr p) { ctx.run (*this, [this, p = std::move (p)] () mutable { std::swap (table, p); }); }

namespace {
  constexpr float TWO = .3f, THREE = .16f; // steps through the table from which on fewer of its points do
  float between (double at, float step, int mask, const Periodic::Pick& w) {
    const auto i = (unsigned) at;
    const auto m = (unsigned) mask;
    double low = 0, high = 0;
    if (step >= TWO) {
      const unsigned a = i & m, b = (i + 1) & m;
      const double f = (double) ((float) at - (float) a);
      high = (1 - f) * w.high[a] + f * w.high[b]; low = (1 - f) * w.low[a] + f * w.low[b];
    } else if (step >= THREE) {
      const double t = at - i, k[3] = { .5 * t * (t - 1), 1 - t * t, .5 * t * (t + 1) };
      for (unsigned j = 0; j < 3; j++) { const unsigned n = (i + j - 1) & m; low += k[j] * w.low[n]; high += k[j] * w.high[n]; }
    } else {
      const double t = at - i, t2 = t * t, k[5] = { t * (t2 - 1) * (t - 2) / 24, -t * (t - 1) * (t2 - 4) / 6, (t2 - 1) * (t2 - 4) / 4, -t * (t + 1) * (t2 - 4) / 6, t * (t2 - 1) * (t + 2) / 24 };
      for (unsigned j = 0; j < 5; j++) { const unsigned n = (i + j - 2) & m; low += k[j] * w.low[n]; high += k[j] * w.high[n]; }
    }
    return (float) ((1 - w.mix) * high + w.mix * low);
  }
}

void Oscillator::process() {
  Bus& o = out[0];
  const auto s = span();
  if (! s.count) { o.zero(); return; }
  o.silent = false;
  float* y = o.side (0);
  std::fill_n (y, QUANTUM, 0.f);
  y += s.first;
  int n = s.count;
  const int size = table->size, mask = size - 1;
  const double inv = 1.0 / size;
  const float scale = table->scale, nyquist = (float) (ctx.rate / 2);
  const auto wrap = [&] (double x) { return x - std::floor (x * inv) * size; };

  const bool bends = frequency.moves(), tunes = detune.moves();
  if (bends || tunes) {
    float step[QUANTUM], cents[QUANTUM], all = scale;
    if (bends) frequency.fill (step); else all *= frequency.final();
    if (tunes) {
      detune.fill (cents);
      constexpr float k = (float) (1.0 / 1200);
      for (auto& c : cents) c = std::exp2 (c * k);
      if (bends) for (int i = 0; i < QUANTUM; i++) step[i] *= cents[i]; else std::copy_n (cents, QUANTUM, step);
    } else all *= std::exp2 (detune.final() / 1200);
    for (auto& f : step) { f = std::isnan (f) ? nyquist : std::clamp (f, -nyquist, nyquist); f *= all; }
    if (s.part > 0) { y++; n--; } else if (s.part < 0) at = 0;
    const float back = 1 / scale;
    int i = 0;
    for (; i + 4 <= n; i += 4) {
      bool big = true;
      for (int m = 0; m < 4; m++) big &= std::abs (step[i + m]) >= TWO;
      double sum = 0;
      for (int m = 0; m < 4; m++) {
        const auto w = table->pick (back * step[i + m]);
        if (big) {
          const double x = wrap (at + sum);
          const int a = (int) x & mask, b = (a + 1) & mask;
          const float f = (float) x - (float) a, high = w.high[a] + f * (w.high[b] - w.high[a]), low = w.low[a] + f * (w.low[b] - w.low[a]);
          y[i + m] = high + w.mix * (low - high);
          sum += step[i + m];
        } else { y[i + m] = between (at, std::abs (step[i + m]), mask, w); at = wrap (at + step[i + m]); }
      }
      if (big) at = wrap (at + sum);
    }
    for (; i < n; i++) { y[i] = between (at, std::abs (step[i]), mask, table->pick (back * step[i])); at = wrap (at + step[i]); }
    return;
  }

  float hz = frequency.final() * std::exp2 (detune.final() / 1200);
  hz = std::isnan (hz) ? nyquist : std::clamp (hz, -nyquist, nyquist);
  if (s.part > 0) { y++; n--; at += (1 - s.part) * hz * scale; }
  else if (s.part < 0) at = -s.part * hz * scale;
  const auto w = table->pick (hz);
  const float step = hz * scale;
  if (step >= TWO) {
    const float width = (float) size, narrow = 1.f / width, four = 4 * step;
    const auto turn = [&] (float x) { return x - std::floor (x * narrow) * width; };
    float lane[4];
    for (int m = 0; m < 4; m++) lane[m] = turn ((float) (at + (double) ((float) m * step)));
    const auto read = [&] (float x) {
      const int a = (int) x & mask, b = (a + 1) & mask;
      const float f = x - (float) a, high = w.high[a] + f * (w.high[b] - w.high[a]), low = w.low[a] + f * (w.low[b] - w.low[a]);
      return high + w.mix * (low - high);
    };
    int i = 0;
    for (; i + 4 <= n; i += 4) for (int m = 0; m < 4; m++) { y[i + m] = read (lane[m]); lane[m] = turn (lane[m] + four); }
    double x = wrap (at + (double) ((float) i * step));
    for (; i < n; i++) { y[i] = read ((float) x); x = wrap (x + step); }
    at = wrap (at + (double) ((float) n * step));
  } else for (int i = 0; i < n; i++) { y[i] = between (at, std::abs (step), mask, w); at = wrap (at + step); }
}

Tape::Tape (Context& c, SamplePtr s) : Source (c, 0, 1, 2) { own (rate); own (detune); if (s) setBuffer (std::move (s)); }
void Tape::setBuffer (SamplePtr s) {
  ctx.run (*this, [this, s = std::move (s)] () mutable {
    std::swap (sample, s);
    out[0].count = sample ? std::min ((int) sample->sides.size(), 2) : 1;
  });
}
void Tape::setLoop (bool on, double a, double b) { ctx.run (*this, [this, on, a, b] { loop = on; loopStart = a; loopEnd = b; }); }
void Tape::start (double when, double from_, std::optional<double> duration) {
  started = true;
  ctx.run (*this, [this, t = std::max (when, ctx.now()), from_, duration] {
    from = t; state = State::waiting;
    if (! sample) return;
    grain = true;
    const double all = sample->duration();
    offset = std::clamp (from_, 0.0, all);
    if (duration && loop) { length = std::max (0.0, *duration); until = from + length; }
    else length = duration ? std::clamp (*duration, 0.0, all - offset) : all - offset;
    at = offset * sample->rate;
  });
}
bool Tape::finish (int i) {
  if (loop) return false;
  for (int s = 0; s < out[0].count; s++) std::fill (out[0].side (s) + i, out[0].side (s) + QUANTUM, 0.f);
  state = State::over;
  return true;
}

void Tape::process() {
  Bus& o = out[0];
  if (! sample) { o.zero(); return; }
  const auto s = span();
  if (! s.count) { o.zero(); return; }
  const auto size = (int64_t) sample->length();
  double end = std::min ((double) size, grain ? (offset + length) * sample->rate : (double) size), turn = end;
  if (loop && (loopStart != 0 || loopEnd != 0) && loopStart >= 0 && loopEnd > 0 && loopStart < loopEnd) { end = std::min (loopEnd * sample->rate, end); turn = end - loopStart * sample->rate; }
  if (loop && at >= end) at = std::min (loopStart < 0 ? 0 : loopStart * sample->rate, (double) size - 1);
  const double turned = rate.final() * std::pow (2, detune.final() / 1200), step = std::clamp (sample->rate / ctx.rate * turned, 0.0, 1024.0);
  if (step > turn) { o.zero(); return; }
  if (! begun && turned == 1) at = (double) frameOf (at, 1, false); // from a whole sample, so that the sound stays as it is, and the same one as in Chrome
  begun = true;
  if (s.part < 0) at += std::abs (s.part * step);
  o.silent = false;
  for (int c = 0; c < o.count; c++) std::fill_n (o.side (c), QUANTUM, 0.f);
  int i = s.first, left = s.count;
  if (step == 1 && at == std::floor (at) && turn == std::floor (turn) && end == std::floor (end)) {
    auto from_ = (int64_t) at;
    while (left > 0) {
      const int n = (int) std::max<int64_t> (0, std::min<int64_t> (left, (int64_t) end - from_));
      for (int c = 0; c < o.count; c++) std::copy_n (sample->sides[(size_t) c].data() + from_, n, o.side (c) + i);
      i += n; from_ += n; left -= n;
      if (from_ >= (int64_t) end) { from_ -= (int64_t) turn; if (finish (i)) break; }
    }
    at = (double) from_;
  } else while (left--) {
    const auto a = (int64_t) at;
    const double f = at - (double) a;
    int64_t b = a + 1;
    if (loop ? (double) b >= end : b >= size) b = loop ? (int64_t) (at + 1 - turn) : a;
    if (a >= size || b >= size) break;
    for (int c = 0; c < o.count; c++) {
      const float* const x = sample->sides[(size_t) c].data();
      o.side (c)[i] = (float) (a == b && a >= 1 ? x[a] + ((double) x[a] - (double) x[a - 1]) * f : (1 - f) * x[a] + f * x[b]);
    }
    i++; at += step;
    if (at >= end) { at -= turn; if (finish (i)) break; }
  }
}

// ---------- convolver

namespace {
  /* The first part of a room's answer is worked out as it is written down. What comes later goes through long transforms, which are cheap, but have to wait
     until they have enough to do. No quantum may have much more to do than the others, as the sound card waits for each. So a long stretch is heard only
     after twice its length, and its work is spread over the quanta between. */

  /* A stretch that is heard at once when it is full. It is short, so that this takes no time to speak of. */
  struct Near {
    Near (const float* answer, size_t n, size_t half_, size_t at_) : fft (Fft::of ((int) half_ * 2)), half (half_), at (at_ % half_), kernel ((int) half_ * 2), bins ((int) half_ * 2), in (half_ * 2), out (half_ * 2), over (half_), work (half_ * 4) {
      std::vector<float> k (half * 2);
      std::copy_n (answer, n, k.data());
      fft.forward (k.data(), kernel, work);
    }
    void run (const float* x, float* y) {
      for (size_t done = 0; done < QUANTUM; ) {
        const size_t n = std::min (half - at, (size_t) QUANTUM - done);
        std::copy_n (x + done, n, in.data() + at);
        for (size_t i = 0; i < n; i++) y[done + i] += out[at + i];
        at += n; done += n;
        if (at < half) continue;
        fft.forward (in.data(), bins, work);
        bins.times (kernel);
        fft.back (bins, out.data(), work);
        for (size_t i = 0; i < half; i++) { out[i] += over[i]; over[i] = out[half + i]; }
        at = 0;
      }
    }
    void clear() { for (auto* v : { &in, &out, &over }) std::ranges::fill (*v, 0.f); }
    const Fft& fft;
    const size_t half;
    size_t at;
    Bins kernel, bins;
    std::vector<float> in, out, over, work;
  };

  /* Many stretches of `half` samples each, the first of which begins 2 * half after the sound. They share their transforms: what came in lately is kept
     as bins, and each stretch takes those that it needs. */
  struct Far {
    Far (const float* answer, size_t n, size_t half_, size_t at_) : fft (Fft::of ((int) half_ * 2)), half (half_), steps (half_ / QUANTUM), at (at_ % half_), sum ((int) half_ * 2), in (half_ * 2), out (half_), made (half_ * 2), over (half_), work (half_ * 4) {
      std::vector<float> k (half * 2);
      for (size_t from = 0; from < n; from += half) {
        std::ranges::fill (k, 0.f);
        std::copy_n (answer + from, std::min (half, n - from), k.data());
        fft.forward (k.data(), kernels.emplace_back ((int) half * 2), work);
      }
      past.resize (kernels.size(), Bins ((int) half * 2));
    }
    void run (const float* x, float* y) {
      std::copy_n (x, QUANTUM, in.data() + at);
      for (size_t i = 0; i < QUANTUM; i++) y[i] += out[at + i];
      at += QUANTUM;
      const size_t step = at / QUANTUM, many = kernels.size();
      if (step == steps) {
        std::copy_n (made.data(), half, out.data());
        now = now ? now - 1 : many - 1;
        fft.forward (in.data(), past[now], work);
        sum.zero(); done = 0;
        at = 0;
        return;
      }
      for (const size_t to = std::min (many, (step * many + steps - 3) / (steps - 2)); done < to; done++) sum.add (past[(now + done) % many], kernels[done]);
      if (step + 1 == steps) {
        fft.back (sum, made.data(), work);
        for (size_t i = 0; i < half; i++) { made[i] += over[i]; over[i] = made[half + i]; }
      }
    }
    void clear() {
      for (auto* v : { &in, &out, &made, &over }) std::ranges::fill (*v, 0.f);
      for (auto& b : past) b.zero();
      sum.zero();
    }
    const Fft& fft;
    const size_t half, steps; // `steps`: the quanta that it has for everything
    size_t at, now = 0, done = 0;
    std::vector<Bins> kernels, past; // `past` goes round backwards: the latest is at `now`, the one before after it
    Bins sum;
    std::vector<float> in, out, made, over, work;
  };

  struct Line { // one side of the room
    std::optional<Fir> direct;
    std::vector<Near> near;
    std::vector<Far> far;
    /* `number`: which of the sides it is. Each has its transforms at other times. */
    Line (std::vector<float> answer, size_t number, float scale) {
      for (auto& x : answer) x *= scale;
      const size_t all = answer.size(), first = QUANTUM / 2;
      std::vector<float> k (first);
      std::copy_n (answer.data(), std::min (all, first), k.data());
      direct.emplace (std::move (k), QUANTUM);
      size_t from = first;
      for (size_t half = first; from < all && half <= 4 * QUANTUM; half *= 2) { const size_t n = std::min (half, all - from); near.emplace_back (answer.data() + from, n, half, half > QUANTUM ? (number + 1) * QUANTUM : 0); from += n; }
      for (const size_t half : { (size_t) 4 * QUANTUM, (size_t) 32 * QUANTUM }) if (from < all) {
        const size_t n = half > 4 * QUANTUM ? all - from : std::min (all, (size_t) 64 * QUANTUM) - from;
        far.emplace_back (answer.data() + from, n, half, (half > 4 * QUANTUM ? 2 + 8 * number : 2 + number) * QUANTUM); from += n;
      }
    }
    void run (const float* x, float* y) { direct->run (x, y, QUANTUM); for (auto& s : near) s.run (x, y); for (auto& s : far) s.run (x, y); }
    void clear() { direct->clear(); for (auto& s : near) s.clear(); for (auto& s : far) s.clear(); }
  };
}

struct Convolver::Room { std::vector<Line> lines; int sides = 1; double length = 0; };

std::shared_ptr<Convolver::Room> Convolver::build (const Sample& s, bool normal) {
  auto r = std::make_shared<Room>();
  r->sides = (int) s.sides.size(); r->length = s.length();
  float scale = 1;
  if (normal) {
    float power = 0;
    for (const auto& x : s.sides) { float p = 0; for (float v : x) p += v * v; power += p; }
    power = std::sqrt (power / (float) (s.sides.size() * (size_t) s.length()));
    if (! std::isfinite (power) || power < .000125f) power = .000125f;
    scale = 1 / power * std::pow (10.f, -58 * .05f) * (44100.f / (float) s.rate);
    if (r->sides == 4) scale *= .5f;
  }
  const int n = std::max (r->sides, 2);
  for (int i = 0; i < n; i++) r->lines.emplace_back (s.sides[(size_t) std::min (i, r->sides - 1)], (size_t) i, scale);
  return r;
}

Convolver::Convolver (Context& c, SamplePtr s, bool n) : Node (c, 1, 1), normalize (n) { sides (2, Sides::clamped); if (s) setBuffer (std::move (s)); }
Convolver::~Convolver() = default;
void Convolver::setBuffer (SamplePtr s) {
  auto r = s ? build (*s, normalize) : nullptr;
  ctx.run (*this, [this, r] () mutable { std::swap (room, r); reshape (in[0].bus ? in[0].bus->count : 1); });
}
double Convolver::tail() const { return room ? room->length / ctx.rate : 0; }
void Convolver::clear() { Node::clear(); if (room) for (auto& l : room->lines) l.clear(); }
void Convolver::reshape (int n) { out[0].count = std::clamp (std::max (n, room ? room->sides : 1), 1, 2); }

void Convolver::process() {
  const Bus& b = *in[0].bus;
  Bus& o = out[0];
  if (! room) { o.zero(); return; }
  o.silent = false;
  auto& l = room->lines;
  if (room->sides == 4) {
    float x[QUANTUM];
    const float *const a = b.side (0), *const c = b.count > 1 ? b.side (1) : a;
    l[0].run (a, o.side (0)); l[1].run (a, o.side (1));
    l[2].run (c, x); for (int i = 0; i < QUANTUM; i++) o.side (0)[i] += x[i];
    l[3].run (c, x); for (int i = 0; i < QUANTUM; i++) o.side (1)[i] += x[i];
  } else for (int i = 0; i < o.count; i++) l[(size_t) i].run (b.side (std::min (i, b.count - 1)), o.side (i));
}

} // namespace daw::audio
