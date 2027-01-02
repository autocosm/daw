/* What De-Bleed learns before it can work: how the other microphone's sound arrives in this one: src/debleed-learn.js.

   Both sounds are recorded beforehand. This finds the filter that makes the bleed out of the other microphone's sound, with every delay and every reflection in it. It is the one that
   leaves the least when its result is taken away, over the moments in which only the bleed is heard. Those moments are found first by how loud the two are beside each other, and then
   again by what is left: a moment with much left has something of its own in it, and counts for less. It also measures how loud the bleed is at every frequency before and after, which
   the Ducker needs for what a filter cannot take away.

   The least is found with correlations: they say what the filter must be for a steady sound, and what is still left after that is corrected in a few more rounds. */
#include "Bleed.h"
#include "../Units.h"

#include <juce_core/juce_core.h>

namespace daw::fx {
namespace {

constexpr int B = 2048, MOST = 180, ROUNDS = 14; // samples that are judged together; pieces it learns from
using Row = std::vector<double>;
using Sound = std::vector<float>;
double db (double p) { return 10 * std::log10 (std::max (p, 1e-12)); }
double rounded (double x, double digits) { const double k = std::pow (10., digits); return whole (x * k) / k; }

bool alike (const TwoSides& x) {
  float top = 0, far = 0;
  for (size_t i = 0; i < x.l.size(); i++) { top = std::max (top, std::abs (x.l[i])); far = std::max (far, std::abs (x.l[i] - x.r[i])); }
  return (double) far <= top * 1e-4;
}

/* Half a spectrum. */
struct Spec { Row re, im; explicit Spec (size_t n = 0) : re (n), im (n) {} };
struct Thin { std::vector<float> re, im; };

/* The spectra of one or two sounds that lie in the real and the imaginary part. `fft` gives the mirror image, so the signs are turned here. */
template <class F> void apart (const Sound& re, const Sound& im, F&& f) {
  const size_t n = re.size();
  for (size_t k = 0; k <= n / 2; k++) { const size_t m = (n - k) & (n - 1); f (k, ((double) re[k] + re[m]) / 2, ((double) im[m] - im[k]) / 2, ((double) im[k] + im[m]) / 2, ((double) re[k] - re[m]) / 2); }
}

class Learner {
public:
  Learner (const TwoSides& own, const TwoSides& other, double r, const std::function<bool (double)>& p)
    : rate (r), progress (p), pre ((int) std::floor (BLEED_EARLY * r + .5)), taps ((size_t) (8192 * (r > 64000 ? 2 : 1))), N (taps * 2), half (taps), blocks (taps / B), len (own.l.size()), count (len / B),
      xs (alike (own) ? std::vector { &own.l } : std::vector { &own.l, &own.r }), rs (alike (other) ? std::vector { &other.l } : std::vector { &other.l, &other.r }), X (xs.size()), R (rs.size()),
      Ex (count), Er (count), w (count), keep (count), re (N), im (N), filters (X, std::vector (R, Row (taps))) {}

  std::optional<Json> run() {
    /* How loud both are, moment by moment. From here on this sound stands `pre` later than it is, so that a filter can reach back. High frequencies count for more than their
       level, since the low ones are much louder in most sounds. */
    for (const bool mine : { true, false }) for (const auto* d : mine ? xs : rs) for (size_t b = 0; b < count; b++) {
      const int64_t shift = pre; // of both, so that the bleed stands beside what it comes from
      double s = 0;
      for (int64_t i = std::max<int64_t> (1, (int64_t) b * B - shift), z = (int64_t) (b + 1) * B - shift; i < z; i++) { const double v = (*d)[(size_t) i] - .9 * (*d)[(size_t) i - 1]; s += v * v; }
      (mine ? Ex : Er)[b] += s / (double) (mine ? X : R);
    }
    top = count ? std::ranges::max (Er) : 0;
    if (! (top > B * 1e-10)) return {};
    std::vector<size_t> live;
    for (size_t b = 0; b < count; b++) if (Er[b] > top * 1e-5 && Er[b] > B * 1e-11 && Ex[b] > B * 1e-13) live.push_back (b);
    if (live.size() < 12) return {};
    Row ratios;
    for (const auto b : live) ratios.push_back (Ex[b] / Er[b]);
    std::ranges::sort (ratios);
    base = ratios[(size_t) std::floor ((double) ratios.size() * .1)]; // how loud the bleed is beside the other microphone when nothing else is there
    rest (.02);

    // pieces of `taps` samples, the most telling ones first
    double sum = 0;
    for (const auto b : live) sum += Er[b];
    mid = sum / (double) live.size() * base;
    loud = around (Er, blocks + 1); // the other microphone's sound goes on counting for as long as the filter is, or a moment after a hit would count a thousand times as much as the hit
    Row guess (count);
    for (size_t b = 0; b < count; b++) guess[b] = std::max (Ex[b] - 1.2 * base * Er[b], .05 * base * Er[b]) * (only (b) ? 1 : 10);
    weigh (guess);
    std::vector<std::pair<size_t, double>> telling;
    for (size_t p = 0; p < count / blocks; p++) { double s = 0; for (size_t b = p * blocks; b < (p + 1) * blocks; b++) s += w[b] * Er[b]; if (s > 0) telling.emplace_back (p, s); }
    std::ranges::stable_sort (telling, std::greater(), &std::pair<size_t, double>::second);
    if (telling.size() > (size_t) MOST) telling.resize ((size_t) MOST);
    for (const auto& [p, _] : telling) pieces.push_back (p);
    std::ranges::sort (pieces);
    if (pieces.empty()) return {};
    for (size_t i = 0; i < pieces.size(); i++) { // the other sound's spectra are needed again in every round
      const int64_t a = ((int64_t) pieces[i] - 1) * (int64_t) taps;
      for (size_t k = 0; k < N; k++) { re[k] = at (*rs[0], a + (int64_t) k); im[k] = R > 1 ? at (*rs[1], a + (int64_t) k) : 0; }
      fft (re, im);
      std::vector<Thin> s (R, Thin { Sound (half + 1), Sound (half + 1) });
      apart (re, im, [&] (size_t k, double ar, double ai, double br, double bi) { s[0].re[k] = (float) ar; s[0].im[k] = (float) ai; if (R > 1) { s[1].re[k] = (float) br; s[1].im[k] = (float) bi; } });
      specs.push_back (std::move (s));
      rest (.02 + .08 * (double) i / (double) pieces.size());
    }
    left = Ex;
    better (2);
    for (const int steps : { 2, 3 }) { round (&filters, true); weigh (left); better (steps); }
    return result();
  }

private:
  using Filters = std::vector<std::vector<Row>>; // for each side of this sound one for each of the other
  struct Crossed { Filters cross, own; };
  using Each = std::function<void (size_t piece, const std::vector<Sound>& rest)>;

  void rest (double part) { if (progress && ! progress (part)) throw std::runtime_error ("Stopped."); }
  static float at (const Sound& x, int64_t i) { return i < 0 || i >= (int64_t) x.size() ? 0.f : x[(size_t) i]; }
  bool only (size_t b) const { return Er[b] > top * 1e-5 && Ex[b] > B * 1e-13 && Ex[b] < Er[b] * base * 2.5; }
  Row around (const Row& E, size_t back) const { Row out (count); for (size_t b = 0; b < count; b++) for (size_t k = b > back ? b - back : 0; k <= std::min (count - 1, b + 1); k++) out[b] = std::max (out[b], E[k]); return out; }
  void weigh (const Row& list) {
    const auto near = around (list, 2);
    for (size_t b = 0; b < count; b++) w[b] = Er[b] > top * 1e-6 ? B / (near[b] + .01 * base * loud[b] + 1e-4 * mid) : 0;
    /* Where this microphone has a sound of its own, that sound is in the other one too, and the filter should make as little of it as it can: `keep` weighs that. It is kept so low that
       it only matters where the bleed leaves a choice. */
    double much = 0, all = 0;
    for (size_t b = 0; b < count; b++) { keep[b] = near[b] > 8 * base * loud[b] && Er[b] > top * 1e-6 ? 1 / loud[b] : 0; much += keep[b] * Er[b]; all += w[b] * Er[b]; }
    const double k = much > 0 ? (R > 1 ? .02 : .008) * all / much : 0;
    for (auto& x : keep) x *= k;
  }

  /* From a spectrum to a sound, which is then in `re`, and the other way. */
  void back (const Spec& s) {
    for (size_t k = 0; k <= half; k++) { const size_t m = (N - k) & (N - 1); re[k] = re[m] = (float) (s.re[k] / (double) N); im[k] = (float) (s.im[k] / (double) N); if (m != k) im[m] = -im[k]; }
    fft (re, im);
  }
  Row cut (const Spec& s) { back (s); return { re.begin(), re.begin() + (long) taps }; }
  Spec forth (const Row& d) {
    std::ranges::fill (re, 0.f); std::ranges::fill (im, 0.f);
    for (size_t i = 0; i < d.size(); i++) re[i] = (float) d[i];
    fft (re, im);
    Spec s (half + 1);
    for (size_t k = 0; k <= half; k++) { s.re[k] = re[k]; s.im[k] = -im[k]; }
    return s;
  }

  /* One round over all pieces with some filters: what they make out of the other sound, or with `whole_` what is left of this one without that. Returns how it goes together with the
     other sound, and with `both` also how that one goes together with itself. */
  Crossed round (const Filters* use, bool whole_, bool both = false, const Each& each = {}) {
    std::vector<std::vector<Spec>> H, cross (X, std::vector (R, Spec (half + 1))), own (both ? R : 0, std::vector (R, Spec (half + 1)));
    if (use) for (const auto& list : *use) { H.emplace_back(); for (const auto& f : list) H.back().push_back (forth (f)); }
    std::vector<Sound> e (X, Sound (taps)), made = e;
    for (size_t i = 0; i < pieces.size(); i++) {
      const size_t p = pieces[i], a = p * taps;
      const auto& S = specs[i];
      if (use) {
        std::ranges::fill (re, 0.f); std::ranges::fill (im, 0.f);
        for (size_t k = 0; k <= half; k++) {
          double y[4] {};
          for (size_t t = 0; t < X; t++) for (size_t j = 0; j < R; j++) { const double c = H[t][j].re[k], s = H[t][j].im[k], u = S[j].re[k], v = S[j].im[k]; y[t * 2] += c * u - s * v; y[t * 2 + 1] += c * v + s * u; }
          const size_t m = (N - k) & (N - 1);
          const auto n = (double) N; // the two results are the real and the imaginary part of one transform
          re[k] = (float) ((y[0] - y[3]) / n); im[k] = (float) ((y[1] + y[2]) / n);
          if (m != k) { re[m] = (float) ((y[0] + y[3]) / n); im[m] = (float) ((y[2] - y[1]) / n); }
        }
        fft (re, im);
      }
      for (size_t t = 0; t < X; t++) {
        const auto& y = t ? im : re;
        if (use) std::copy_n (y.begin() + (long) taps, taps, made[t].begin());
        for (size_t k = 0; k < taps; k++) e[t][k] = whole_ ? (float) ((double) at (*xs[t], (int64_t) (a + k) - pre) - (use ? y[taps + k] : 0)) : y[taps + k];
      }
      if (whole_) for (size_t b = 0; b < blocks; b++) {
        double s = 0;
        for (const auto& d : e) for (size_t k = b * B + 1; k < (b + 1) * B; k++) { const double v = d[k] - .9 * d[k - 1]; s += v * v; }
        left[p * blocks + b] = s / (double) X;
      }
      if (each) each (p, e);
      const auto g = [&] (size_t k, const Row& v) { // it goes from one to the next without a step, and is low as early as it can
        const size_t b = (a + k) / B;
        const double u = (double) ((a + k) % B) / B, here = v[b], beside = u < .5 ? (b > 0 ? v[b - 1] : here) : (b + 1 < count ? v[b + 1] : here), x = std::abs (u - .5) * 2;
        return std::min (here, beside) * x + here * (1 - x);
      };
      std::ranges::fill (re, 0.f); std::ranges::fill (im, 0.f);
      for (size_t k = 0; k < taps; k++) {
        const double v = g (k, w), c = g (k, keep);
        for (size_t t = 0; t < X; t++) (t ? im : re)[taps + k] = (float) (whole_ ? e[t][k] * v - (use ? made[t][k] * c : 0) : e[t][k] * (v + c));
      }
      const auto add = [] (Spec& to, size_t k, double r, double i_, double x, double y) { to.re[k] += r * x + i_ * y; to.im[k] += r * y - i_ * x; };
      fft (re, im);
      apart (re, im, [&] (size_t k, double ar, double ai, double br, double bi) { for (size_t j = 0; j < R; j++) { add (cross[0][j], k, S[j].re[k], S[j].im[k], ar, ai); if (X > 1) add (cross[1][j], k, S[j].re[k], S[j].im[k], br, bi); } });
      if (both) {
        std::ranges::fill (re, 0.f); std::ranges::fill (im, 0.f); // softly cut out, so that no frequency comes out below nothing
        for (size_t k = 0; k < taps; k++) {
          const double v = std::sqrt (2.67 * (g (k, w) + g (k, keep))) * (.5 - .5 * std::cos (2 * std::numbers::pi * ((double) k + .5) / (double) taps));
          re[k] = (float) (at (*rs[0], (int64_t) (a + k)) * v); if (R > 1) im[k] = (float) (at (*rs[1], (int64_t) (a + k)) * v);
        }
        fft (re, im);
        apart (re, im, [&] (size_t k, double ar, double ai, double br, double bi) { const double mine[2][2] { { ar, ai }, { br, bi } }; for (size_t x = 0; x < R; x++) for (size_t j = 0; j < R; j++) add (own[x][j], k, mine[j][0], mine[j][1], mine[x][0], mine[x][1]); });
      }
      rest (.1 + .85 * (done + (double) i / (double) pieces.size()) / ROUNDS);
    }
    done++;
    Crossed out;
    const auto cutAll = [&] (const std::vector<std::vector<Spec>>& from, Filters& to) { for (const auto& list : from) { to.emplace_back(); for (const auto& s : list) to.back().push_back (cut (s)); } };
    cutAll (cross, out.cross); cutAll (own, out.own);
    return out;
  }

  /* For a steady sound with these correlations, solves for the filter that explains `goal` best. By conjugate gradients. */
  void steady (const Filters& own) {
    ridge = 0;
    for (size_t j = 0; j < R; j++) ridge = std::max (ridge, own[j][j][0]);
    ridge = std::max (ridge * 1e-7, 30 / base);
    toep.clear(); tame.clear();
    for (size_t i = 0; i < R; i++) {
      toep.emplace_back();
      for (size_t j = 0; j < R; j++) { Row d (N); for (size_t k = 0; k < taps; k++) d[k ? N - k : 0] = own[i][j][k]; for (size_t k = 1; k < taps; k++) d[k] = own[j][i][k]; toep.back().push_back (forth (d)); }
      Row d (N);
      for (size_t k = 0; k < taps; k++) { const double u = 1 - (double) k / (double) taps; d[k] = own[i][i][k] * u; if (k) d[N - k] = own[i][i][k] * u; }
      auto s = forth (d).re;
      for (auto& v : s) v = 1 / (std::max (0., v) + ridge);
      tame.push_back (std::move (s));
    }
  }
  static double dot (const std::vector<Row>& a, const std::vector<Row>& b) { double s = 0; for (size_t j = 0; j < a.size(); j++) for (size_t i = 0; i < a[j].size(); i++) s += a[j][i] * b[j][i]; return s; }
  std::vector<Row> times (const std::vector<Row>& v) {
    std::vector<Spec> V;
    for (const auto& d : v) V.push_back (forth (d));
    std::vector<Row> out;
    for (size_t i = 0; i < R; i++) {
      Spec s (half + 1);
      for (size_t j = 0; j < R; j++) { const auto &a = toep[i][j], &c = V[j]; for (size_t k = 0; k <= half; k++) { s.re[k] += a.re[k] * c.re[k] - a.im[k] * c.im[k]; s.im[k] += a.re[k] * c.im[k] + a.im[k] * c.re[k]; } }
      auto y = cut (s);
      for (size_t k = 0; k < taps; k++) y[k] += ridge * v[i][k];
      out.push_back (std::move (y));
    }
    return out;
  }
  std::vector<Row> ease (const std::vector<Row>& v) {
    std::vector<Row> out;
    for (size_t j = 0; j < R; j++) { auto s = forth (v[j]); for (size_t k = 0; k <= half; k++) { s.re[k] *= tame[j][k]; s.im[k] *= tame[j][k]; } out.push_back (cut (s)); }
    return out;
  }
  std::vector<Row> solve (const std::vector<Row>& goal) {
    std::vector<Row> x (R, Row (taps)), r = goal, z = ease (r), p = z;
    double rz = dot (r, z);
    const double enough = rz * 1e-7;
    for (int i = 0; i < 60 && rz > enough && rz > 0; i++) {
      const auto q = times (p);
      const double a = rz / dot (p, q);
      if (! (a > 0) || ! std::isfinite (a)) break;
      for (size_t j = 0; j < R; j++) for (size_t k = 0; k < taps; k++) { x[j][k] += a * p[j][k]; r[j][k] -= a * q[j][k]; }
      z = ease (r);
      const double next = dot (r, z), b = next / rz;
      rz = next;
      for (size_t j = 0; j < R; j++) for (size_t k = 0; k < taps; k++) p[j][k] = z[j][k] + b * p[j][k];
    }
    return x;
  }
  /* What is best for a steady sound is only nearly right for a real one, so it goes there in steps: each looks at what is really left. */
  void better (int steps) {
    const auto now = round (done ? &filters : nullptr, true, true);
    steady (now.own);
    auto r = now.cross;
    for (size_t t = 0; t < X; t++) for (size_t j = 0; j < R; j++) for (size_t k = 0; k < taps; k++) r[t][j][k] -= ridge * filters[t][j][k];
    Filters p;
    Row rz;
    for (const auto& l : r) { p.push_back (solve (l)); rz.push_back (dot (l, p.back())); }
    for (int i = 0; i < steps; i++) {
      auto q = round (&p, false).cross;
      for (size_t t = 0; t < X; t++) {
        double pq = 0;
        for (size_t j = 0; j < R; j++) for (size_t k = 0; k < taps; k++) { q[t][j][k] += ridge * p[t][j][k]; pq += q[t][j][k] * p[t][j][k]; }
        const double a = pq > 0 ? rz[t] / pq : 0;
        for (size_t j = 0; j < R; j++) for (size_t k = 0; k < taps; k++) { filters[t][j][k] += a * p[t][j][k]; r[t][j][k] -= a * q[t][j][k]; }
        if (i == steps - 1) continue;
        const auto next = solve (r[t]);
        const double sum = dot (r[t], next), b = rz[t] > 0 ? sum / rz[t] : 0;
        rz[t] = sum;
        for (size_t j = 0; j < R; j++) for (size_t k = 0; k < taps; k++) p[t][j][k] = next[j][k] + b * p[t][j][k];
      }
    }
  }

  /* What is left, and by how much it is quieter. */
  Json result() {
    const size_t F = 2048 * (rate > 64000 ? 2 : 1);
    Sound fr (F), fi (F);
    std::vector<float> hann (F);
    for (size_t i = 0; i < F; i++) hann[i] = (float) (.5 - .5 * std::cos (2 * std::numbers::pi * ((double) i + .5) / (double) F));
    struct Heard { double other, mine, rest; };
    std::array<std::vector<Heard>, BLEED_BANDS> heard;
    /* The power in every band of a stretch of up to two sounds, both together. Bands that are narrower than one frequency here take the nearest. */
    const auto powers = [&] (const std::vector<const Sound*>& list, int64_t a) {
      for (size_t k = 0; k < F; k++) { fr[k] = at (*list[0], a + (int64_t) k) * hann[k]; fi[k] = list.size() > 1 ? at (*list[1], a + (int64_t) k) * hann[k] : 0; }
      fft (fr, fi);
      const auto of = [&] (size_t k) { const size_t m = (F - k) & (F - 1); const auto q = [] (double x) { return x * x; }; return (q (fr[k]) + q (fi[k]) + q (fr[m]) + q (fi[m])) / 2 * (list.size() > 1 ? 1 : 2); };
      std::array<double, BLEED_BANDS> sums {};
      std::array<int, BLEED_BANDS> n {};
      for (size_t k = 1; k <= F / 2; k++) if (const double b = whole (std::log2 ((double) k * rate / (double) F / BLEED_FIRST) * BLEED_STEPS); b >= 0 && b < BLEED_BANDS) { sums[(size_t) b] += of (k); n[(size_t) b]++; }
      for (size_t b = 0; b < sums.size(); b++) if (n[b]) sums[b] /= n[b]; else sums[b] = of (std::min (F / 2, (size_t) std::max (1., whole (BLEED_FIRST * std::pow (2., (double) b / BLEED_STEPS) * (double) F / rate))));
      return sums;
    };
    // when the bleed comes, beside the other sound: where the filter is the strongest
    Row strong (taps);
    for (const auto& list : filters) for (const auto& f : list) for (size_t k = 0; k < taps; k++) strong[k] += f[k] * f[k];
    const auto three = [&] (size_t k) { return strong[k ? k - 1 : 0] + strong[k] + strong[k + 1]; };
    size_t peak = 0;
    for (size_t k = 1; k + 1 < taps; k++) if (three (k) > three (peak)) peak = k;
    const auto middle = peak;
    if (middle > 0 && strong[middle - 1] > strong[peak]) peak = middle - 1; // the strongest of the three, since the one beside it may point the other way
    if (middle + 1 < taps && strong[middle + 1] > strong[peak]) peak = middle + 1;
    double main = 0, high = 0, clean = 0, before = 0, after = 0;
    for (const auto& list : filters) for (const auto& f : list) { if (std::abs (f[peak]) > std::abs (main)) main = f[peak]; for (const double v : f) high = std::max (high, std::abs (v)); }
    round (&filters, true, false, [&] (size_t p, const std::vector<Sound>& e) {
      std::vector<const Sound*> list;
      for (const auto& x : e) list.push_back (&x);
      for (size_t b = 0; b < blocks; b++) {
        const size_t n = p * blocks + b;
        if (! only (n)) continue;
        clean += B / rate; before += Ex[n]; after += left[n];
        if ((b + 1) * B < F || (rate > 64000 && ! (b & 1))) continue;
        const int64_t from = (int64_t) ((n + 1) * B) - (int64_t) F;
        const auto x = powers (xs, from - pre), r = powers (rs, from - (int64_t) peak), l = powers (list, from - (int64_t) (p * taps));
        for (size_t k = 0; k < heard.size(); k++) if (r[k] > 1e-14) heard[k].push_back ({ r[k] * (double) (3 - R), x[k] * (double) (3 - X), l[k] * (double) (3 - X) });
      }
    });
    const double fall = db (before) - db (after);
    const bool helps = fall > 1;
    /* As loud as the bleed is beside the other sound, in decibels. Where one moment has much more than the others, something else was playing. A band where nothing was heard takes its
       neighbor's, and all are evened out a little. */
    const auto levels = [&] (double Heard::* what) {
      std::array<std::optional<double>, BLEED_BANDS> typical;
      for (size_t b = 0; b < typical.size(); b++) {
        auto all = heard[b];
        if (all.size() < 4) continue;
        std::ranges::stable_sort (all, {}, [&] (const Heard& h) { return h.*what / h.other; });
        all.resize ((size_t) std::ceil ((double) all.size() * .85));
        double x = 0, r = 0;
        for (const auto& h : all) { x += h.*what; r += h.other; }
        typical[b] = db (x / r) + .5;
      }
      BleedLevels have, out;
      for (size_t i = 0; i < have.size(); i++) {
        std::optional<size_t> near;
        for (size_t j = 0; j < have.size(); j++) if (typical[j] && (! near || std::abs ((int) j - (int) i) < std::abs ((int) *near - (int) i))) near = j;
        have[i] = typical[i] ? *typical[i] : near ? *typical[*near] : -120;
      }
      for (size_t i = 0; i < have.size(); i++) out[i] = rounded (std::max (-90., (have[i ? i - 1 : 0] + have[i] * 2 + have[std::min (i + 1, have.size() - 1)]) / 4), 1);
      return out;
    };
    const auto first = levels (&Heard::mine);
    auto last = helps ? levels (&Heard::rest) : first;
    for (size_t i = 0; i < last.size(); i++) last[i] = std::min (last[i], first[i]);
    std::vector<uint8_t> bytes;
    if (helps) for (const auto& list : filters) for (const auto& f : list) for (const double v : f) { const auto x = (uint16_t) (int16_t) whole (v / high * 32767); bytes.push_back ((uint8_t) (x & 255)); bytes.push_back ((uint8_t) (x >> 8)); }
    rest (1);
    return { { "rate", rate }, { "refs", R }, { "sides", X }, { "first", first }, { "left", last }, { "fall", rounded (std::max (0., fall), 1) }, { "clean", rounded (clean, 1) }, { "level", rounded (db (base), 1) },
      { "arrive", helps ? rounded (((double) peak - pre) / rate, 6) : 0 }, { "flip", helps && main < 0 }, { "high", helps ? high : 0 }, { "data", juce::Base64::toBase64 (bytes.data(), bytes.size()).toStdString() } };
  }

  const double rate;
  const std::function<bool (double)>& progress;
  const int pre;
  const size_t taps, N, half, blocks, len, count;
  const std::vector<const Sound*> xs, rs;
  const size_t X, R;
  double top = 0, base = 0, mid = 0, ridge = 0;
  Row Ex, Er, w, keep, loud, left;
  Sound re, im;
  std::vector<size_t> pieces;
  std::vector<std::vector<Thin>> specs;
  Filters filters;
  std::vector<std::vector<Spec>> toep;
  std::vector<Row> tame;
  int done = 0;
};

} // namespace

std::optional<Json> learnBleed (const TwoSides& own, const TwoSides& other, double rate, const std::function<bool (double)>& progress) { return Learner (own, other, rate, progress).run(); }

} // namespace daw::fx
