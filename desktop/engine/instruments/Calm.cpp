/* Oscillator B on the filter: the end of src/voice.js explains why.

   A filter keeps its last two samples, and when its cutoff swings about twice as fast as it rings, each swing pushes them up a little more. The
   note then grows without end within milliseconds. How far a cutoff or a resonance may swing without that follows from trying it out in
   numbers. `settles` says whether the filter calms down by itself, `calmShare` how much of the swing is safe: 1 for most sounds. */
#include "Tone.h"

#include <mutex>
#include <numbers>

namespace daw::inst {

namespace {
  constexpr double PI = std::numbers::pi, CALM = .3, LOUD = 30; // it has to calm down at least this share as fast as when nothing moves it, and may not make a noise this many times louder meanwhile
  constexpr int WAVE = 512, STEPS = 256;
  using Turn = std::array<float, WAVE + 1>;

  /* One turn of a wave as the browser plays it, at a pitch of `share` of half the sample rate. It has a table for every third of an octave with
     the overtones that fit, goes over from one to the next, and scales down what swings over at the corners. */
  const Turn& turnOf (std::string_view shape, double share) {
    static const auto sine = [] { std::array<float, WAVE> x; for (int i = 0; i < WAVE; i++) x[(size_t) i] = (float) std::sin (2 * PI * i / WAVE); return x; }();
    thread_local std::map<std::pair<char, double>, Turn> made;
    const bool plain = shape == "sine", saw = shape == "sawtooth", soft = shape == "triangle";
    const double place = plain ? 0 : std::floor (20 * (1 + std::max (0., 3 * std::log2 (share * 2048))) + .5) / 20;
    const std::pair key { plain ? 'i' : saw ? 'w' : soft ? 't' : 'q', place };
    if (const auto it = made.find (key); it != made.end()) return it->second;
    if (made.size() > 500) made.clear();
    auto& out = made[key];
    out.fill (0);
    const double table = std::floor (place);
    const auto fits = [] (double n) { return 2048 * std::exp2 (-n / 3); };
    for (int k = 1; k < WAVE / 2 && (k == 1 || (! plain && k <= fits (table))); k += saw ? 1 : 2) {
      const double size = plain ? 1 : soft ? 8 / ((PI * k) * (PI * k)) * (k % 4 == 1 ? 1 : -1) : (saw ? (k % 2 ? 2 : -2) : 4) / (PI * k) / 1.179;
      const double some = plain || k <= fits (table + 1) ? size : size * (table + 1 - place);
      for (int i = 0; i <= WAVE; i++) out[(size_t) i] = (float) (out[(size_t) i] + some * (double) sine[(size_t) (i * k % WAVE)]);
    }
    return out;
  }

  const auto NOISE = [] {
    std::array<int8_t, 1024> x;
    int32_t seed = 7;
    for (auto& v : x) { seed = (int32_t) ((uint32_t) seed * 48271u + 11u); v = (int8_t) ((seed >> 16 & 1) * 2 - 1); }
    return x;
  }();

  bool settles (const Swing& o) {
    const auto [rate, hz, shape, cutoff, cents, q, lift, band, high] = o;
    const auto round = [] (double x) { return std::floor (x + .5); };
    const double top = rate / 2, turn = hz / rate * WAVE, once = rate / hz;
    const auto& wave = turnOf (shape, hz / top);
    const int first = (int) round (once * std::max (1., std::min (6., round (1500 / once)))), n = (int) round (once * std::max ({ 4., std::min (16., round (4500 / once)), std::ceil (600 / once) }));
    /* What it keeps of the last two samples it gave, and how much it lets in, for every place between the lowest and the highest cutoff. */
    const double one = band ? 0 : high ? -2 : 2, two = band ? -1 : 1;
    std::array<double, STEPS + 2> A, B, C;
    for (size_t i = 0; i < A.size(); i++) {
      const double x = (double) i / STEPS * 2 - 1, w = PI * std::min (cutoff * std::exp2 (cents * x / 1200) / top, 1.), res = q + lift * x;
      const double a = std::sin (w) / (2 * (band ? std::max (.001, res) : std::pow (10., res / 20))), c = std::cos (w);
      A[i] = 2 * c / (1 + a); B[i] = (a - 1) / (1 + a); C[i] = (band ? a : high ? (1 + c) / 2 : (1 - c) / 2) / (1 + a);
    }
    const double open = cents != 0 ? (std::log2 (top / cutoff) * 1200 / cents + 1) * STEPS / 2 : cutoff < top ? STEPS + 1 : -1, all = band || high ? 0 : 1; // from there on, all goes through, or nothing
    const bool up = cents >= 0;
    const double flat = band && lift != 0 ? (1 - q / lift) * STEPS / 2 : -1; // where the resonance of a band falls to nothing, everything passes too
    const double w = PI * std::min (cutoff / top, .95), lean = 2 * std::cos (w); // how large it rings, wherever in its own wave it is, follows from this
    const double size0 = std::sin (w) / (2 * (band ? std::max (.001, q) : std::pow (10., q / 20))), still = cutoff < top ? std::log ((1 - size0) / (1 + size0)) / 2 : -9;
    for (int turn4 = 0; turn4 < (once < 24 ? 4 : 1); turn4++) { // with few samples in a turn, it matters where in the wave they are
      double y = 1, z = 0, sum = 0, at = turn4 * .25 * turn, u = 0, v = 0; // y and z ring by themselves, u and v are of a noise that comes in
      bool over = false;
      for (int i = 1; i <= first + n; i++) {
        const auto s = (size_t) at;
        const double k = std::max (0., std::min ((double) STEPS, ((double) wave[s] + ((double) wave[s + 1] - (double) wave[s]) * (at - (double) s) + 1) * STEPS / 2));
        const auto j = (size_t) k;
        const double part = k - (double) j;
        const bool bare = band && (lift > 0 ? k <= flat : lift < 0 && k >= flat), pass = bare || (up ? k >= open : k <= open);
        const double a = pass ? 0 : A[j] + (A[j + 1] - A[j]) * part, b = pass ? 0 : B[j] + (B[j + 1] - B[j]) * part, x = NOISE[(size_t) (i & 1023)];
        if ((at += turn) >= WAVE) at -= WAVE;
        const double now = pass ? (bare ? x : all * x) : (C[j] + (C[j + 1] - C[j]) * part) * (x + one * NOISE[(size_t) ((i - 1) & 1023)] + two * NOISE[(size_t) ((i - 2) & 1023)]) + a * u + b * v, next = a * y + b * z;
        v = u; u = now; z = y; y = next;
        if (u > LOUD || u < -LOUD) return false;
        if (i % 16 && i != first && i != first + n) continue;
        const double size = std::sqrt (y * y + z * z - lean * y * z);
        if (! (size > 1e-30)) { over = true; y = 1; z = 0; continue; } // it has forgotten all that was
        if (i > first) sum += std::log (size);
        y /= size; z /= size;
      }
      if (! over && ! (sum / n < CALM * still)) return false;
    }
    return true;
  }
}

/* The largest share of the swing with which all that `list` makes settle. Of what the filter only passes, a sweep or a slide, not every spot can
   be tried: unless all of the swing is safe there, that takes a share so small that nothing up to it can run away, except close to half the
   sample rate, where only an even smaller one may do. */
double calmShare (const std::string& key, const std::function<std::vector<Swing>()>& list, double cents, double lift, double q, bool band, bool sweeps) {
  static std::mutex lock;
  static std::map<std::string, double> known;
  { const std::scoped_lock held (lock); if (const auto it = known.find (key); it != known.end()) return it->second; }
  const auto all = list();
  std::map<double, bool> tries;
  double k = 20;
  int sure = 100;
  size_t worst = 0;
  const auto small = [&] (double share) {
    const double more = std::abs (lift) * share;
    return std::abs (cents) * share <= 1200 * std::log2 (1 + .4 / (band ? q + more : std::pow (10., (q + more) / 20))) && ! (band && more > q / 2);
  };
  while (sure > 0 && ! small (sure / 100.)) sure--;
  const auto holds = [&] (Swing o, double share) { o.cents = o.cents * share / 20; o.lift = o.lift * share / 20; return settles (o); };
  const auto safe = [&] (double share) {
    if (const auto it = tries.find (share); it != tries.end()) return it->second;
    bool good = holds (all[worst], share);
    for (size_t i = 0; good && i < all.size(); i++) if (! holds (all[i], share)) { worst = i; good = false; }
    return tries[share] = good;
  };
  if (! safe (20)) {
    if (sweeps) k = 0; else do k--; while (k > sure / 5. && ! (safe (k) && safe (k - 1))); // two in a row, or it may be luck
    if (k <= sure / 5.) {
      k = 0;
      for (const double x : { sure / 5., sure / 10., sure / 20. }) if (x > 0 && safe (x)) { k = x; break; }
    }
  }
  const std::scoped_lock held (lock);
  if (known.size() > 2000) known.clear();
  return known[key] = k / 20;
}

} // namespace daw::inst
