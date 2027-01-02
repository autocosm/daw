#include "StringModel.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace daw::inst {

namespace {
  constexpr double TURN = std::numbers::pi * 2;
  constexpr double HARMONICS[] { 1, 2, 3, 4, 5 };
  double whole (double x) { return std::floor (x + .5); }
  double bouncing (const StringModel::Now& p) { return p[StringModel::bounce] > .4 ? p[StringModel::bounce] : 0; }
}

StringModel::StringModel (double r, const Start& s) : rate (r), o (s), count ((int) std::clamp (whole (s.strings), 1., 4.)), seed ((int64_t) (s.seed * 2147483645) + 1) {
  size_t size = 256;
  while ((double) size < rate / std::max (8., o.low) * 1.7 + 64) size *= 2;
  mask = size - 1;
  wires.resize ((size_t) count);
  for (size_t i = 0; i < wires.size(); i++) {
    wires[i].far.resize (size); wires[i].near.resize (size);
    offs[i] = count == 1 ? 0 : (double) i / (count - 1) * 2 - 1;
    const double a = (offs[i] * o.width + 1) * std::numbers::pi / 4;
    pans[i] = { std::cos (a) * std::numbers::sqrt2 / std::sqrt (count), std::sin (a) * std::numbers::sqrt2 / std::sqrt (count) };
  }
}

/* Works out the filters for the next block. */
void StringModel::tune (const Now& p, int n) {
  const double sec = (double) t / rate;
  const bool held = ! off;
  double cents = p[detune];
  if (o.kind == Kind::bowed && p[vibDepth] > 0) cents += p[vibDepth] * std::sin (TURN * p[vibRate] * sec) * std::clamp ((sec - p[vibDelay]) / .35 + (p[vibDelay] < .02 ? 1 : 0), 0., 1.);
  if (o.kind == Kind::sitar && p[slide] != 0) cents -= p[slide] * 100 * std::exp (-4 * sec / std::max (.01, p[slideTime]));
  const double bent = 1 + p[tension] * .05 * std::min (power, 1.5), muted = o.kind == Kind::fretted ? p[mute] : 0;
  const double dull = std::clamp (p[damp] + muted * .35 * (1 - p[damp]) + (held ? 0 : .12), 0., 1.);
  for (size_t i = 0; i < wires.size(); i++) {
    auto& w = wires[i];
    const double f = std::clamp (p[freq] * std::exp2 ((cents + offs[i] * p[spread] / 2) / 1200) * bent * (o.octave && i % 2 ? 2 : 1), 8., rate / 9), N = rate / f, w0 = TURN / N;
    // loss: as many decibels a second at 4 kHz as `damp` says, on top of what makes the lowest harmonic fade by 60 in `ring` seconds
    const double rings = std::max (.01, p[ring] * std::exp2 (-(p[freq] > 0 ? std::log2 (p[freq] / 261.63) : 0) * p[keyRing]) * std::pow (.025, muted)), secs = held ? rings : std::min (rings, std::max (.02, p[release] * 1.5));
    const double q = (std::pow (10., 3 * std::pow (1000., dull) * N / rate / 10) - 1) / 2 / (1 - std::cos (TURN * 4000 / rate)), a = q > 1e-9 ? (std::sqrt (4 * q + 1) - 2 * q - 1) / (2 * q) : 0;
    const double here = 1 / std::sqrt (1 + 2 * q * (1 - std::cos (w0)));
    w.a = a; w.g = std::min (.999995, std::pow (10., -3 / secs / f) / here) * (1 + a);
    double late = std::atan2 (-a * std::sin (w0), 1 + a * std::cos (w0)) / w0;
    // stiffness
    const double more = p[stiff] * p[stiff] * N * .55;
    if (more > .05) { const double r = 1 + more / LINE, c = w.c = (1 - r) / (1 + r); late += LINE * (1 - 2 * std::atan2 (c * std::sin (w0), 1 + c * std::cos (w0)) / w0); } else w.c = 0;
    // the bone under the string
    w.M = o.kind == Kind::sitar && p[buzz] > .001 ? (int) std::clamp (whole (N / 90), 1., 24.) : 0;
    if (w.M) late += w.M * w.bend;
    // where X is. The long side takes up all changes of pitch, as with a finger on a neck
    const double room = N - late, want = std::max (2., std::min (whole (N * (o.exciter == Exciter::magnet ? .2 + .6 * p[position] : std::clamp (p[position], .01, .5))), std::floor (room - 5)));
    const auto B = (double) w.B;
    if (w.size == 0) { w.B = (int64_t) want; w.mix = 1; } else if (w.mix >= 1 && std::abs (want - B) > (room - B < 4.5 ? 0 : std::max (1., N * .004))) { w.was = w.B; w.B = (int64_t) want; w.mix = 0; }
    const double D = std::max (3., room - (double) w.B);
    if (w.size == 0) { w.D = D; w.step = 0; } else w.step = (D - w.D) / n;
    w.size = N;
  }
}

/* Begins the note. */
void StringModel::begin (const Now& p) {
  const double v = o.velocity;
  on = true; t = 0;
  hard = std::clamp (o.hardness + (v - .75) * o.velTone, 0., 1.);
  hit = std::pow (v, 1.25) * (.35 + p[force]) / .85;
  for (size_t i = 0; i < wires.size(); i++) {
    auto& w = wires[i];
    w.begins = i && o.exciter != Exciter::bow ? (int64_t) whole (rate * (.0004 * (double) i + .0002 * (1 + rnd()))) : 0; // a pick does not reach them all at once
    w.level = i ? 1 + rnd() * .12 : 1;
    w.rise = std::max (1.5, std::min (.005 * std::pow (.012, hard) * rate, .4 * w.size));
    w.k = .0008 * std::pow (90., hard) * std::pow (std::min (4., 250 / p[freq] + .4), -.5); // the felt
    w.mass = .012 + .05 * std::min (1., p[freq] / 1500);
  }
  fadeOf = std::exp (-1 / (.25 * rate));
  dullOf = 1 - std::exp (-TURN * (250 * std::pow (60., hard)) / rate);
  scrapeOf = std::exp (-1 / (.004 * rate)); scraping = p[scrape] * v;
  if (o.kind == Kind::keys) { thud = p[knock] * v * .9; thudOf = std::exp (-1 / (.016 * rate)); }
  next = 0; bounces = 0;
}

/* The hammer sets off. */
void StringModel::strike (const Now& p) {
  const double v = hit * std::pow (.8, bounces);
  for (auto& w : wires) { w.hv = v * w.level; w.hx = 0; w.felt = true; }
  next = bouncing (p) > 0 ? (double) t + rate / bouncing (p) : 1e300;
  bounces = std::min (bounces + 1, 6);
}

void StringModel::run (float* l, float* r, int from, int n, const Now& p) {
  if (done) return;
  tune (p, n);
  if (! on) begin (p);
  const bool bowed = o.exciter == Exciter::bow, hammer = o.exciter == Exciter::hammer, magnet = o.exciter == Exciter::magnet, filled = o.exciter == Exciter::noise, fretted = o.kind == Kind::fretted;
  const double share = count > 1 ? p[couple] * p[couple] * std::min (.045, 3.2 / p[freq]) : 0, raw = o.kind == Kind::raw ? p[drum] * .5 : 0, sitar = o.kind == Kind::sitar ? p[buzz] * 1.35 : 0;
  const double fret = fretted && p[slap] > .001 ? 1.1 * std::pow (.1, p[slap]) : 0, touch = fretted && o.harmonic ? HARMONICS[o.harmonic] : 0, lasts = touch > 0 ? std::max (.09 * rate, 10 * wires[0].size) : 0;
  const double bowForce = 5 - 4 * std::clamp (p[force], 0., 1.), goal = hit * .75, bow = .03 + .2 * o.velocity, shake = o.kind == Kind::bowed ? p[tremolo] : 0, rising = 1 / std::max (.008, o.rise) / rate, dropping = 1 / .05 / rate;
  const double level = (o.exciter == Exciter::pluck ? 1.8 : hammer ? .5 : bowed ? .75 : magnet ? 1.3 : 1.4) / std::pow (.35 + p[force], bowed ? .1 : .6) * (o.pickup ? 1.5 : 1) * (bowed ? std::min (1.6, std::pow (260 / p[freq], .4)) : 1); // a real player leans on the low strings
  const auto in = [m = mask] (const std::vector<float>& line, int64_t i) -> double { return line[(size_t) i & m]; };
  double sumPower = 0;
  for (int i = 0; i < n; i++, t++) {
    if (hammer && (double) t >= next && ! off) strike (p);
    double vb = 0;
    if (bowed) {
      ramp = std::clamp (ramp + (off ? -dropping : rising), 0., 1.);
      vb = bow * ramp * (1 + rnd() * p[scrape] * .5);
      if (shake > .05) vb *= std::tanh (5 * std::cos (std::numbers::pi * shake * (double) t / rate));
    }
    // the waves that arrive at X
    const int64_t now = at;
    double sum = 0;
    for (size_t k = 0; k < wires.size(); k++) {
      const auto& w = wires[k];
      double b = in (w.near, now - w.B);
      if (w.mix < 1) b = in (w.near, now - w.was) * (1 - w.mix) + b * w.mix;
      y[k] = b; sum += b;
    }
    sum *= share / count;
    double L = 0, R = 0;
    for (size_t k = 0; k < wires.size(); k++) {
      auto& w = wires[k];
      auto &far = w.far, &near = w.near;
      // from the nut: read between two samples, with a curve through six
      w.D += w.step;
      const double floor = std::floor (w.D), d = w.D - floor + 2;
      const auto length = (int64_t) floor, from6 = now - length + 2;
      const double d1 = d - 1, d2 = d - 2, d3 = d - 3, d4 = d - 4, d5 = d - 5, p01 = d * d1, p23 = d2 * d3, p45 = d4 * d5;
      double a = in (far, from6) * d1 * p23 * p45 / -120 + in (far, from6 - 1) * d * p23 * p45 / 24 - in (far, from6 - 2) * p01 * d3 * p45 / 12 + in (far, from6 - 3) * p01 * d2 * p45 / 12 - in (far, from6 - 4) * p01 * p23 * d5 / 24 + in (far, from6 - 5) * p01 * p23 * d4 / 120;
      if ((double) t < lasts) { // a finger rests on the string: only what stands still there goes on
        const double x = floor + w.size / touch, j = std::floor (x), h = x - j, m = .5 * std::min (1., (lasts - (double) t) / (lasts * .3));
        a = a * (1 - m) + m * (in (far, now - (int64_t) j) * (1 - h) + in (far, now - (int64_t) j - 1) * h);
      }
      a = w.low = w.g * a - w.a * w.low;
      if (w.c != 0) for (size_t j = 0; j < LINE * 2; j += 2) { const double v = w.c * (a - w.ap[j + 1]) + w.ap[j]; w.ap[j] = a; w.ap[j + 1] = v; a = v; }
      if (w.M) {
        auto& bone = w.bone[(size_t) (now % w.M)];
        const double s = bone, turn = sitar * (s > 0 ? 1 : .15) * std::min (1., std::abs (s) * 7), sin = std::sin (turn), cos = std::sqrt (1 - std::min (1., sin * sin));
        bone = (float) (cos * a - sin * s);
        a = cos * s + sin * a;
        w.bend += ((1 - sin) / (1 + sin) - w.bend) * .0002;
      }
      if (fret > 0 && (a > fret || a < -fret)) { const double beyond = std::abs (a) - fret; a = std::copysign (fret + beyond * .25, a) + rnd() * beyond * .12; }
      if (raw > 0 && rnd() < raw * 2 - 1) a = -a;
      a = -a;
      const double b = sum - y[k];
      // what touches the string
      const double free = a + b;
      double push = 0;
      const auto s = (double) (t - w.begins);
      if (bowed) {
        const double slip = vb - free;
        if (ramp > 0) { double z = std::abs (bowForce * slip) + .75; z *= z; z = 1 / (z * z); push = slip * (z > 1 ? 1 : z) * std::min (1., ramp * 4); }
      } else if (hammer) {
        if (w.felt) {
          w.hx += w.hv - free;
          if (w.hx > 0) { const double f = std::min (w.k * std::pow (w.hx, 2.5) / std::pow (std::max (.05, hit), 1.5), std::max (0., w.hv - free)); push = f; w.hx -= f; w.hv -= f * w.mass; }
          else if (w.hv < 0 || w.hx < -40) w.felt = false;
        }
        if (s < 1500) push += rnd() * scraping * .12 * (scraping > 1e-4 ? 1 : 0);
      } else if (s >= 0) {
        if (filled) { if (s < w.size) { w.noise += dullOf * (rnd() - w.noise); push = w.noise * hit * .9 / std::sqrt (dullOf / (2 - dullOf)) * .7; } }
        else {
          const double part = magnet ? .12 : 1;
          w.after = s < w.rise ? .5 - .5 * std::cos (std::numbers::pi * s / w.rise) : w.after * fadeOf;
          push = w.after * hit * w.level * .5 * part + (scraping > 1e-4 ? rnd() * scraping * .22 : 0);
          if (magnet && ! off) {
            if (w.slow < 0) w.slow = std::min (.5, 4.4 * p[freq] / rate);
            w.smooth += w.slow * (free - w.smooth); w.loud = std::max (std::abs (w.smooth), w.loud * .9996); push += w.smooth * .12 * p[force] * std::clamp (1.2 - w.loud / goal * 1.6, 0., 1.);
          }
        }
      }
      far[(size_t) now & mask] = (float) (b + push); near[(size_t) now & mask] = (float) (a + push);
      // what is heard: the push on the bridge, or how fast the string moves over a pickup
      double heard;
      if (! o.pickup) heard = in (near, now - (w.B >> 1));
      else {
        const double x = p[pickup] * w.size / 2, half = (double) w.B / 2;
        if (x < half) heard = in (near, now - (int64_t) whole (half - x)) - in (near, now - (int64_t) whole (half + x));
        else heard = in (far, now - (int64_t) whole (x - half)) - in (far, now - (int64_t) whole (std::max (0., w.size - (double) w.B - x + half)));
      }
      sumPower += a * a;
      if (w.mix < 1) w.mix = std::min (1., w.mix + 1. / 96);
      L += heard * pans[k].first; R += heard * pans[k].second;
    }
    scraping *= scrapeOf;
    if (thud > 1e-5) { thudLow += .035 * (rnd() * thud * 3 - thudLow); thud *= thudOf; L += thudLow; R += thudLow; }
    at++;
    // what stands still is not sound
    dc[1] = L - dc[0] + .9985 * dc[1]; dc[0] = L; dc[3] = R - dc[2] + .9985 * dc[3]; dc[2] = R;
    l[from + i] = (float) (dc[1] * level); r[from + i] = (float) (dc[3] * level);
  }
  for (auto& w : wires) w.step = 0;
  const double now = std::sqrt (sumPower / n / count) * 2;
  power += (now - power) * (now > power ? .5 : .08);
  quiet = ! bowed && ! magnet && now < 2e-6 && (double) t > rate * .1 ? quiet + 1 : 0;
  if (quiet > 200) done = true;
  if (! (now < 1e3)) done = true; // never let NaN or a runaway out
}

void StringModel::end (const Now& p) {
  if (off) return;
  off = true;
  if (o.kind == Kind::keys && p[lift] > 0) { thud = p[lift] * .5; thudOf = std::exp (-1 / (.01 * rate)); }
}

double StringModel::place() const { const double size = wires[0].size; return size > 0 ? std::fmod ((double) at, size) / size : 0; }

void StringModel::shape (float* out) const {
  const auto& w = wires[0];
  const double N = w.size, half = (double) w.B / 2;
  const int64_t now = at - 1;
  const auto in = [&] (const std::vector<float>& line, double back) -> double { return line[(size_t) (now - (int64_t) whole (back)) & mask]; };
  double y_ = 0;
  for (int i = SHAPE - 1; i >= 0; i--) {
    const double x = (double) (SHAPE - 1 - i) / (SHAPE - 1) * N / 2, right = x < half ? in (w.near, half - x) : -in (w.far, std::max (0., N - (double) w.B - x + half)), left = x < half ? -in (w.near, half + x) : in (w.far, x - half);
    out[i] = (float) y_;
    y_ += (right - left) / SHAPE;
  }
  const double tilt = out[0]; // both ends are fixed
  for (int i = 0; i < SHAPE; i++) out[i] = (float) (out[i] - tilt * (1 - (double) i / (SHAPE - 1)));
}

// ---------- as an audio block

StringNode::StringNode (audio::Context& c, const StringModel::Start& s, std::shared_ptr<Lamp> l) : Node (c, 0, 1), model (c.rate, s), lamp (std::move (l)) {
  for (auto& x : set) { x = std::make_unique<audio::Param> (0.f); own (*x); }
  out[0].count = 2;
}

void StringNode::process() {
  auto& o = out[0];
  float held[audio::QUANTUM];
  auto& gate = *set[StringModel::gate];
  if (gate.moves()) gate.fill (held); else std::fill_n (held, audio::QUANTUM, gate.final());
  StringModel::Now p;
  for (size_t i = 1; i < set.size(); i++) p[i] = set[i]->final();
  p[StringModel::gate] = 0;
  if (held[0] <= .5f && ! model.begun() && std::ranges::all_of (held, [] (float x) { return x >= 0 && x <= .5f; })) { o.zero(); return; }
  o.silent = false;
  std::fill (o.data.begin(), o.data.end(), 0.f);
  for (int i = 0; i < audio::QUANTUM; ) {
    const float g = held[i];
    if (g < 0 || model.over()) { over = true; return; }
    int j = i + 1;
    while (j < audio::QUANTUM && (held[j] > .5f) == (g > .5f) && held[j] >= 0) j++;
    if (g > .5f || model.begun()) {
      if (lamp && g > .5f && ! model.begun()) { lamp->who = this; lamp->place = 0; lamp->next = 0; }
      if (g <= .5f) { model.end (p); if (lamp && lamp->who == this) lamp->who = nullptr; }
      model.run (o.side (0), o.side (1), i, j - i, p);
    }
    i = j;
  }
  if (! lamp || lamp->who != this || ctx.frame() < lamp->next) return;
  const double size = model.swing(), miss = std::fmod (model.place() - lamp->place + 1, 1.);
  if (miss * size >= audio::QUANTUM + size * .02) return;
  model.shape (lamp->shape.data());
  lamp->place = std::fmod (lamp->place + .031, 1.); lamp->next = ctx.frame() + (int64_t) (ctx.rate / 70); lamp->fresh = true;
}

double stretched (double stiff, double n) {
  const double N = 48000 / 261.63, more = stiff * stiff * N * .55;
  if (more <= .05) return n;
  const double r = 1 + more / 4, c = (1 - r) / (1 + r), w0 = TURN / N;
  const auto late = [c] (double w) { return 4 * (w - 2 * std::atan2 (c * std::sin (w), 1 + c * std::cos (w))); };
  const double room = N - late (w0) / w0;
  double lo = w0 * n * .9, hi = std::min (std::numbers::pi, w0 * n * 6);
  for (int i = 0; i < 40; i++) { const double w = (lo + hi) / 2; if (w * room + late (w) < TURN * n) lo = w; else hi = w; }
  return lo / w0;
}

} // namespace daw::inst
