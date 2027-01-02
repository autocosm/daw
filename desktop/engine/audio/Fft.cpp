#include "Fft.h"

#include <array>
#include <bit>
#include <cmath>
#include <mutex>
#include <numbers>

namespace daw::audio {

void Bins::times (const Bins& b) {
  const float r0 = re[0], i0 = im[0];
  const size_t n = re.size();
  float *const r = re.data(), *const i = im.data();
  const float *const br = b.re.data(), *const bi = b.im.data();
  for (size_t k = 0; k < n; k++) {
    const float a = r[k], c = i[k];
    r[k] = a * br[k] - c * bi[k];
    i[k] = a * bi[k] + c * br[k];
  }
  re[0] = r0 * b.re[0]; im[0] = i0 * b.im[0];
}
void Bins::add (const Bins& a, const Bins& b) {
  const float r0 = re[0], i0 = im[0];
  const size_t n = re.size();
  float *const r = re.data(), *const i = im.data();
  const float *const ar = a.re.data(), *const ai = a.im.data(), *const br = b.re.data(), *const bi = b.im.data();
#if defined(__clang__)
#pragma clang loop vectorize(assume_safety)
#elif defined(__GNUC__)
#pragma GCC ivdep
#elif defined(_MSC_VER)
#pragma loop(ivdep)
#endif
  for (size_t k = 0; k < n; k++) {
    r[k] += ar[k] * br[k] - ai[k] * bi[k];
    i[k] += ar[k] * bi[k] + ai[k] * br[k];
  }
  re[0] = r0 + a.re[0] * b.re[0]; im[0] = i0 + a.im[0] * b.im[0];
}

/* Stockham's way, four at a time: no shuffling, and the inner loops run over numbers that lie next to each other. The real parts of the
   n/2 numbers come first in memory and then the imaginary ones. */
Fft::Fft (int n) : size (n), turnRe ((size_t) n / 4 + 1), turnIm ((size_t) n / 4 + 1) {
  for (int k = 0; k <= n / 4; k++) { const double a = -2 * std::numbers::pi * k / n; turnRe[(size_t) k] = (float) std::cos (a); turnIm[(size_t) k] = (float) std::sin (a); }
  for (int left = n / 2, s = 1; left > 1; ) {
    Stage x;
    x.radix = left % 4 == 0 ? 4 : 2;
    x.m = left / x.radix; x.s = s;
    for (int j = 1; j < x.radix; j++) for (int part = 0; part < 2; part++) for (int p = 0; p < x.m; p++) {
      const double a = -2 * std::numbers::pi * j * p / left;
      x.w.push_back ((float) (part ? std::sin (a) : std::cos (a)));
    }
    left = x.m; s *= x.radix;
    stages.push_back (std::move (x));
  }
}
Fft::~Fft() = default;

float* Fft::complex (float* x, float* y) const {
  const int n = size / 2;
  for (const auto& st : stages) {
    const int m = st.m, s = st.s;
    const float *const xr = x, *const xi = x + n;
    float *const yr = y, *const yi = y + n;
    const float* const w = st.w.data();
    if (st.radix == 4) {
      const float *const w1r = w, *const w1i = w + m, *const w2r = w + 2 * m, *const w2i = w + 3 * m, *const w3r = w + 4 * m, *const w3i = w + 5 * m;
      const int q = m * s; // a quarter of all
      const auto turn = [&] (int i, int o, float r1, float i1, float r2, float i2, float r3, float i3, int step) {
        const float ar = xr[i], ai = xi[i], br = xr[i + q], bi = xi[i + q], cr = xr[i + 2 * q], ci = xi[i + 2 * q], dr = xr[i + 3 * q], di = xi[i + 3 * q];
        const float acr = ar + cr, aci = ai + ci, amr = ar - cr, ami = ai - ci, bdr = br + dr, bdi = bi + di, bmr = br - dr, bmi = bi - di;
        yr[o] = acr + bdr; yi[o] = aci + bdi;
        const float ur = amr + bmi, ui = ami - bmr, vr = acr - bdr, vi = aci - bdi, tr = amr - bmi, ti = ami + bmr;
        yr[o + step] = ur * r1 - ui * i1; yi[o + step] = ur * i1 + ui * r1;
        yr[o + 2 * step] = vr * r2 - vi * i2; yi[o + 2 * step] = vr * i2 + vi * r2;
        yr[o + 3 * step] = tr * r3 - ti * i3; yi[o + 3 * step] = tr * i3 + ti * r3;
      };
      if (s == 1) for (int p = 0; p < m; p++) turn (p, 4 * p, w1r[p], w1i[p], w2r[p], w2i[p], w3r[p], w3i[p], 1);
      else for (int p = 0; p < m; p++) {
        const float r1 = w1r[p], i1 = w1i[p], r2 = w2r[p], i2 = w2i[p], r3 = w3r[p], i3 = w3i[p];
        const int from = s * p, to = 4 * s * p;
#if defined(__clang__)
#pragma clang loop vectorize(assume_safety)
#elif defined(__GNUC__)
#pragma GCC ivdep
#elif defined(_MSC_VER)
#pragma loop(ivdep)
#endif
        for (int k = 0; k < s; k++) turn (from + k, to + k, r1, i1, r2, i2, r3, i3, s);
      }
    } else { // the last one, when there is an odd number of doublings
      for (int k = 0; k < s; k++) {
        const float ar = xr[k], ai = xi[k], br = xr[k + s], bi = xi[k + s];
        yr[k] = ar + br; yi[k] = ai + bi; yr[k + s] = ar - br; yi[k + s] = ai - bi;
      }
    }
    std::swap (x, y);
  }
  return x;
}

void Fft::forward (const float* from, Bins& to, std::vector<float>& work) const {
  const int n = size / 2;
  float *const a = work.data(), *const b = work.data() + size;
  for (int i = 0; i < n; i++) { a[i] = from[2 * i]; a[n + i] = from[2 * i + 1]; }
  const float* const z = complex (a, b);
  const float *const zr = z, *const zi = z + n;
  float *const re = to.re.data(), *const im = to.im.data();
  re[0] = zr[0] + zi[0]; im[0] = zr[0] - zi[0];
  for (int k = 1; k <= n / 2; k++) {
    const int j = n - k;
    const float er = .5f * (zr[k] + zr[j]), ei = .5f * (zi[k] - zi[j]), or_ = .5f * (zi[k] + zi[j]), oi = -.5f * (zr[k] - zr[j]);
    const float c = turnRe[(size_t) k], s = turnIm[(size_t) k], tr = or_ * c - oi * s, ti = or_ * s + oi * c;
    re[j] = er - tr; im[j] = ti - ei;
    re[k] = er + tr; im[k] = ei + ti;
  }
}

void Fft::back (const Bins& from, float* to, std::vector<float>& work) const {
  const int n = size / 2;
  float *const a = work.data(), *const b = work.data() + size;
  const float *const re = from.re.data(), *const im = from.im.data();
  /* The way back is the way there with the real and imaginary parts changed over. */
  float *const zr = a + n, *const zi = a;
  zr[0] = .5f * (re[0] + im[0]); zi[0] = .5f * (re[0] - im[0]);
  for (int k = 1; k <= n / 2; k++) {
    const int j = n - k;
    const float er = .5f * (re[k] + re[j]), ei = .5f * (im[k] - im[j]), dr = .5f * (re[k] - re[j]), di = .5f * (im[k] + im[j]);
    const float c = turnRe[(size_t) k], s = -turnIm[(size_t) k], or_ = dr * c - di * s, oi = dr * s + di * c;
    zr[j] = er + oi; zi[j] = or_ - ei;
    zr[k] = er - oi; zi[k] = ei + or_;
  }
  const float* const z = complex (a, b);
  const float *const xi = z, *const xr = z + n;
  const float g = 1.f / (float) n;
  for (int i = 0; i < n; i++) { to[2 * i] = xr[i] * g; to[2 * i + 1] = xi[i] * g; }
}

const Fft& Fft::of (int size) {
  static std::array<std::unique_ptr<Fft>, 32> all;
  static std::mutex lock;
  const std::scoped_lock hold (lock);
  auto& x = all[(size_t) std::countr_zero ((unsigned) size)];
  if (! x) x = std::make_unique<Fft> (size);
  return *x;
}

} // namespace daw::audio
