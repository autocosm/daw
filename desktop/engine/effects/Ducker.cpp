#include "Ducker.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace daw::fx {

using audio::QUANTUM;
namespace { constexpr double TINY = 1e-20; double power (double dB) { return std::pow (10., dB / 10); } }

Ducker::Ducker (audio::Context& c, bool quick) : Node (c, 2, 1), most (late (c.rate)), n (quick ? most / 4 : most), hop (n / 4), mask (most * 2 - 1), fast (quick) {
  const auto N = (size_t) n, half = N / 2;
  sides (2);
  out[0].count = 2;
  for (auto& x : set) { x = std::make_unique<audio::Param> (0.f); own (*x); }
  for (auto* list : { &past[0], &past[1], &past[2], &past[3], &made[0], &made[1] }) list->assign ((size_t) most * 2, 0.f);
  cosine.resize (half); sine.resize (half); swap.assign (N, 0); window.resize (N);
  for (size_t i = 0; i < half; i++) { cosine[i] = std::cos (2 * std::numbers::pi * (double) i / n); sine[i] = -std::sin (2 * std::numbers::pi * (double) i / n); }
  for (size_t i = 1, j = 0; i < N; i++) { size_t bit = N >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; swap[i] = (uint32_t) j; }
  for (size_t i = 0; i < N; i++) window[i] = std::sqrt (.5 - .5 * std::cos (2 * std::numbers::pi * ((double) i + .5) / n));
  for (auto* x : { &xr, &xi, &rr, &ri }) x->assign (N, 0);
  for (auto* x : { &ref, &even, &bleed, &clean, &raw, &share }) x->assign (half + 1, 0);
  gain.assign (half + 1, 1);
}

/* In place, without scaling. With `re` and `im` the other way round it goes back. */
void Ducker::fft (Row& re, Row& im) const {
  const auto N = (size_t) n;
  for (size_t i = 1; i < N; i++) if (const size_t j = swap[i]; i < j) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
  for (size_t i = 0; i < N; i += 2) { const double a = re[i + 1], b = im[i + 1]; re[i + 1] = re[i] - a; im[i + 1] = im[i] - b; re[i] += a; im[i] += b; }
  for (size_t half = 2, step = N >> 2; half < N; half <<= 1, step >>= 1) for (size_t k = 0, w = 0; k < half; k++, w += step) {
    const double c = cosine[w], s = sine[w];
    for (size_t i = k; i < N; i += half << 1) { const size_t j = i + half; const double a = re[j] * c - im[j] * s, b = re[j] * s + im[j] * c; re[j] = re[i] - a; im[j] = im[i] - b; re[i] += a; im[i] += b; }
  }
}

void Ducker::tell (const std::optional<Profile>& p) {
  std::shared_ptr<Known> next;
  if (p) {
    next = std::make_shared<Known>();
    next->reach = p->reach;
    for (int k = 0; k <= n / 2; k++) {
      const double x = std::clamp (std::log2 (std::max ((double) k, .5) * ctx.rate / n / BLEED_FIRST) * BLEED_STEPS, 0., BLEED_BANDS - 1.001);
      const auto i = (size_t) x;
      const double u = x - (double) i;
      next->first.push_back (power (p->first[i] * (1 - u) + p->first[i + 1] * u)); next->left.push_back (power (p->left[i] * (1 - u) + p->left[i + 1] * u));
    }
  }
  ctx.run (*this, [this, w = std::shared_ptr<const Known> (std::move (next))] () mutable { std::swap (known, w); stale = true; });
}

void Ducker::settle() {
  stale = false;
  const double sense = now[1], cancel = now[5], low = now[6], high = now[7], part = (1 - (1 - cancel) * (1 - cancel)) * known->reach;
  for (size_t k = 0; k < share.size(); k++) {
    const double f = std::max ((double) k, .5) * ctx.rate / n;
    double dB = sense;
    for (size_t j = 8; j < SETTINGS; j += 3) if (now[j + 1] != 0) { const double x = std::log2 (f / now[j]) / now[j + 2]; dB += now[j + 1] * std::exp (-2.77 * x * x); } // half as much at half the width to either side
    const double in_ = (low <= 20 ? 1 : 1 / (1 + std::pow (low / f, 12))) * (high >= 20000 ? 1 : 1 / (1 + std::pow (f / high, 12)));
    share[k] = (known->first[k] - (known->first[k] - known->left[k]) * part * in_) * power (dB) * in_ * in_;
  }
}

void Ducker::clear() {
  Node::clear();
  for (auto& x : past) std::ranges::fill (x, 0.f);
  for (auto& x : made) std::ranges::fill (x, 0.f);
  for (auto* x : { &even, &bleed, &clean }) std::ranges::fill (*x, 0.);
  std::ranges::fill (gain, 1.);
  taken = false;
}
void Ducker::rest() { for (auto& x : set) x->final(); }

void Ducker::process() {
  if (at != ctx.frame()) { // it has rested, and its pieces always begin at the same places of the song
    for (auto& x : past) std::ranges::fill (x, 0.f);
    for (auto& x : made) std::ranges::fill (x, 0.f);
    at = ctx.frame();
  }
  for (size_t i = 0; i < SETTINGS; i++) {
    float v;
    if (set[i]->moves()) { float all[QUANTUM]; set[i]->fill (all); v = all[0]; } else v = set[i]->final();
    if (now[i] != v) { now[i] = v; stale = true; }
  }
  const auto to = (size_t) (at & mask), from = (size_t) ((at - most) & mask); // both are whole quanta
  for (size_t i = 0; i < 4; i++) std::copy_n (in[i / 2].bus->side ((int) (i % 2)), QUANTUM, past[i].data() + to);
  out[0].count = 2; out[0].silent = false;
  for (size_t i = 0; i < 2; i++) { std::copy_n (made[i].data() + from, QUANTUM, out[0].side ((int) i)); std::fill_n (made[i].data() + from, QUANTUM, 0.f); }
  at += QUANTUM;
  if (at % hop == 0) piece();
}

void Ducker::piece() {
  const auto N = (size_t) n, half = N / 2, M = (size_t) mask;
  const auto from = (size_t) ((at - n) & mask);
  const double duck = now[0], smooth = now[2], release = now[3], tail_ = now[4];
  if (known && duck > .01) {
    if (stale) settle();
    for (size_t i = 0; i < N; i++) { const size_t p = (from + i) & M; const double w = window[i]; xr[i] = past[0][p] * w; xi[i] = past[1][p] * w; rr[i] = past[2][p] * w; ri[i] = past[3][p] * w; }
    const double low_ = std::pow (10., -duck / 20), step = hop / ctx.rate, keep = std::exp (-step / .03), late_ = tail_ > .001 ? std::exp (-6.9 * step / tail_) : 0, shut = std::exp (-step / std::max (.003, release / 2.3)), prior = .6 + .38 * smooth;
    const auto wide = (int64_t) std::floor ((fast ? 1 : 3) * (.4 + 2.6 * smooth) + .5);
    fft (rr, ri);
    for (size_t k = 0; k <= half; k++) { const size_t m = (N - k) & (N - 1); ref[k] = (rr[k] * rr[k] + ri[k] * ri[k] + rr[m] * rr[m] + ri[m] * ri[m]) / 2; } // both sides together
    double sum = 0, some = 0;
    const auto last = (int64_t) half;
    for (int64_t k = -2; k <= last; k++) { // evened out over five frequencies, and a little in time
      if (k + 2 <= last) sum += ref[(size_t) (k + 2)];
      if (k - 3 >= 0) sum -= ref[(size_t) (k - 3)];
      if (k < 0) continue;
      const auto i = (size_t) k;
      const double x = std::max (0., sum) / 5, was = even[i];
      even[i] = x > was ? x + (was - x) * keep * .5 : x + (was - x) * keep;
      bleed[i] = std::max (even[i] * share[i], bleed[i] * late_);
      some += bleed[i];
    }
    bool changed = false;
    if (some > TINY || taken) {
      fft (xr, xi);
      for (size_t k = 0; k <= half; k++) {
        const size_t m = (N - k) & (N - 1);
        const double x = (xr[k] * xr[k] + xi[k] * xi[k] + xr[m] * xr[m] + xi[m] * xi[m]) / 2, e = bleed[k] * 2.2 + TINY;
        const double ratio = prior * clean[k] / e + (1 - prior) * std::max (0., x / e - 1), g = ratio / (1 + ratio); // what is there beside the bleed, judged by this piece and by the last
        clean[k] = g * g * x;
        raw[k] = g;
      }
      // evened out over neighbors, held a moment, and never below the lowest level
      double run = 0, low = 1;
      int count = 0;
      for (int64_t k = -wide; k <= last; k++) {
        if (k + wide <= last) { run += raw[(size_t) (k + wide)]; count++; }
        if (k - wide - 1 >= 0) { run -= raw[(size_t) (k - wide - 1)]; count--; }
        if (k < 0) continue;
        const auto i = (size_t) k;
        const double g = std::max (raw[i], std::min (1., run / count)), goal = low_ + (1 - low_) * g, held = low_ + (gain[i] - low_) * shut;
        gain[i] = std::max (goal, held);
        low = std::min (low, gain[i]);
      }
      changed = taken = low < .99999;
    } else std::ranges::fill (gain, 1.);
    if (changed) {
      for (size_t k = 0; k <= half; k++) { const double g = gain[k]; const size_t m = N - k; xr[k] *= g; xi[k] *= g; if (k && k < half) { xr[m] *= g; xi[m] *= g; } }
      fft (xi, xr); // back again
      for (size_t i = 0; i < N; i++) { const size_t p = (from + i) & M; const double w = window[i] / n / 2; made[0][p] += (float) (xr[i] * w); made[1][p] += (float) (xi[i] * w); }
      return;
    }
  } else { std::ranges::fill (gain, 1.); std::ranges::fill (clean, 0.); taken = false; }
  for (size_t i = 0; i < N; i++) { const size_t p = (from + i) & M; const double w = window[i] * window[i] / 2; made[0][p] += (float) (past[0][p] * w); made[1][p] += (float) (past[1][p] * w); }
}

} // namespace daw::fx
