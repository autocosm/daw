#include "Bleed.h"

#include <juce_core/juce_core.h>

namespace daw::fx {

namespace {
  constexpr double LOW = 20, HIGH = 20000, EASE = .002; // seconds: what fades in before and out after the filter
  int tapsAt (double rate) { return 8192 * (rate > 64000 ? 2 : 1); }
  std::pair<double, double> rangeOf (const Settings& p) { return std::minmax ({ p["low"], p["high"] }); }

  /* Only the frequencies of the range, without moving them in time. */
  void within (std::vector<float>& f, double low, double high, double rate) {
    const size_t taps = f.size(), n = taps * 2;
    std::vector<float> re (f), im (n);
    re.resize (n);
    fft (re, im);
    for (size_t k = 0; k < n; k++) {
      const double hz = std::max (.5, (double) std::min (k, n - k)) * rate / (double) n, g = (low <= LOW ? 1 : 1 / (1 + std::pow (low / hz, 12))) * (high >= HIGH ? 1 : 1 / (1 + std::pow (hz / high, 12))) / (double) n;
      re[k] = (float) (re[k] * g); im[k] = (float) (im[k] * -g);
    }
    fft (re, im);
    std::copy_n (re.begin(), taps, f.begin());
  }
}

std::optional<Bleed> Bleed::from (const Json& d) {
  if (! d.is_object()) return {};
  const auto num = [&] (const char* id, double a, double b) -> std::optional<double> { const auto it = d.find (id); if (it == d.end() || ! it->is_number()) return {}; const double v = it->get<double>(); return v >= a && v <= b ? std::optional (v) : std::nullopt; };
  const auto list = [&] (const char* id, BleedLevels& to) { const auto it = d.find (id); if (it == d.end() || ! it->is_array() || it->size() != to.size()) return false; for (size_t i = 0; i < to.size(); i++) { if (! (*it)[i].is_number()) return false; to[i] = (*it)[i].get<double>(); } return true; };
  const auto rate = num ("rate", 8000, 400000), refs = num ("refs", 1, 2), sides = num ("sides", 1, 2), arrive = num ("arrive", -.1, .5), high = num ("high", 0, 1e4);
  const auto data = d.find ("data");
  Bleed x;
  if (! rate || ! refs || ! sides || ! arrive || ! high || data == d.end() || ! data->is_string() || ! list ("first", x.first) || ! list ("left", x.left)) return {};
  x.rate = *rate; x.refs = (int) *refs; x.sides = (int) *sides; x.arrive = *arrive; x.high = *high;
  x.fall = num ("fall", 0, 200).value_or (0); x.clean = num ("clean", 0, 1e5).value_or (0);
  juce::MemoryOutputStream bytes;
  if (! juce::Base64::convertFromBase64 (bytes, juce::String (data->get<std::string>()))) return {};
  const auto size = bytes.getDataSize();
  if (size != 0 && size != (size_t) (tapsAt (x.rate) * x.refs * x.sides) * 2) return {};
  const auto* b = static_cast<const uint8_t*> (bytes.getData());
  for (size_t i = 0; i < size; i += 2) x.data.push_back ((int16_t) (b[i] | b[i + 1] << 8));
  return x;
}
std::optional<Bleed> Bleed::of (const Json& e) {
  const auto key = e.find ("key"), had = e.find ("learned");
  return key != e.end() && key->is_string() && ! key->get<std::string>().empty() && had != e.end() ? from (*had) : std::nullopt;
}

BleedFilter bleedFilter (const Bleed& d, double rate) {
  const auto n = d.data.size() / (size_t) (d.refs * d.sides);
  const int own = (int) std::floor (BLEED_EARLY * d.rate + .5), taps = tapsAt (rate);
  const double speed = d.rate / rate, k = d.high / 32767, low = std::min (1., 1 / speed), W = 24 / low;
  BleedFilter out;
  out.pre = (int) std::floor (BLEED_EARLY * rate + .5);
  if (n == 0) return out;
  for (int t = 0; t < d.sides; t++) for (int j = 0; j < d.refs; j++) {
    if (j == 0) out.sides.emplace_back();
    const auto* f = d.data.data() + (size_t) (t * d.refs + j) * n;
    std::vector<float> to ((size_t) taps);
    if (speed == 1) for (size_t i = 0; i < to.size(); i++) to[i] = (float) (f[i] * k);
    else for (int i = 0; i < taps; i++) { // between its samples, with everything above half of the lower rate left out
      const double x = (i - out.pre) * speed + own;
      double s = 0;
      for (int m = std::max (0, (int) std::ceil (x - W)), z = std::min ((int) n - 1, (int) std::floor (x + W)); m <= z; m++) {
        const double u = (x - m) * low, a = std::numbers::pi * u;
        s += f[m] * (std::abs (u) < 1e-9 ? 1 : std::sin (a) / a) * (.5 + .5 * std::cos (std::numbers::pi * (x - m) / W));
      }
      to[(size_t) i] = (float) (s * k * low * speed);
    }
    out.sides.back().push_back (std::move (to));
  }
  return out;
}

BleedFilter bleedCut (const BleedFilter& whole, const Bleed& d, const Settings& p, double rate) {
  const double length = p["length"], mid = whole.pre + d.arrive * rate, ahead = std::max (.0005, length / 4) * rate, end = length * rate, ease = EASE * rate + length * rate * .15;
  const auto [low, high] = rangeOf (p);
  double all = 0, kept = 0;
  auto cut = whole;
  for (auto& list : cut.sides) for (auto& f : list) {
    for (size_t i = 0; i < f.size(); i++) {
      const double x = (double) i - mid, u = x < 0 ? std::clamp ((x + ahead + ease) / ease, 0., 1.) : std::clamp ((end + ease - x) / ease, 0., 1.), v = f[i] * (.5 - .5 * std::cos (std::numbers::pi * u));
      all += (double) f[i] * f[i]; kept += v * v;
      f[i] = (float) v;
    }
    if (low > LOW || high < HIGH) within (f, low, high, rate);
  }
  cut.reach = all > 0 ? kept / all : 0;
  return cut;
}

double bleedShape (const Settings& p, double f) {
  double sum = p["sense"];
  for (const char* n : { "1", "2", "3" }) { const auto of = [&] (const char* id) { return p[std::string (id) + n]; }; const double x = std::log2 (f / of ("freq")) / of ("width"); sum += of ("amount") * std::exp (-2.77 * x * x); }
  return sum;
}
BleedAt bleedAt (const Bleed& d, const Settings& p, double reach, double f) {
  const double at = std::clamp (std::log2 (f / BLEED_FIRST) * BLEED_STEPS, 0., BLEED_BANDS - 1.001);
  const auto i = (size_t) at;
  const double u = at - (double) i, first = d.first[i] * (1 - u) + d.first[i + 1] * u, left = d.left[i] * (1 - u) + d.left[i + 1] * u;
  const auto [low, high] = rangeOf (p);
  if (f < low || f > high) return { first, {} };
  const double keep = 1 - p["cancel"], part = (1 - keep * keep) * (d.high > 0 ? reach : 0), a = std::pow (10., first / 10);
  return { first, 10 * std::log10 (std::max (1e-12, a - (a - std::pow (10., left / 10)) * part)) + bleedShape (p, f) };
}

} // namespace daw::fx
