#include "Originals.h"
#include "../ProjectFile.h"
#include "DawData.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <numbers>

namespace daw::inst {

namespace {
  constexpr double RATE = 44100;
  using Row = std::vector<double>;
  using Sides = std::vector<Row>;

  [[noreturn]] void bad() { throw std::runtime_error ("This is not a recording of Open Samples."); }

  /* Blocks of 512 samples, most of them stored as differences of as few bits as will do. */
  std::vector<std::vector<float>> ncw (const juce::MemoryBlock& file) {
    const auto* const d = static_cast<const uint8_t*> (file.getData());
    const auto size = file.getSize();
    const auto u16 = [&] (size_t at) { if (at + 2 > size) bad(); return (uint32_t) juce::ByteOrder::littleEndianShort (d + at); };
    const auto u32 = [&] (size_t at) { if (at + 4 > size) bad(); return (uint32_t) juce::ByteOrder::littleEndianInt (d + at); };
    const size_t sides = u16 (8), bits = u16 (10), length = u32 (16), table = u32 (20), data = u32 (24);
    if (sides < 1 || sides > 2 || bits < 8 || bits > 32 || u32 (12) != (uint32_t) RATE || data < table || data > size || length > (size_t) RATE * 600) bad();
    std::vector<std::vector<float>> out (sides);
    std::vector<int64_t> block[2];
    for (size_t k = 0; k + 1 < (data - table) / 4; k++) {
      size_t p = data + u32 (table + k * 4);
      uint32_t both = 0;
      for (size_t c = 0; c < sides; c++) {
        if (const auto magic = u32 (p); magic != 0x3E9A0C16 && magic != 0x160C9A3E) bad();
        int64_t now = (int32_t) u32 (p + 4);
        const int width = (int16_t) u16 (p + 8);
        both = u16 (p + 10);
        const size_t w = width ? (size_t) std::abs (width) : bits;
        if (w > 32 || p + 16 + w * 64 > size) bad();
        block[c].resize (512);
        for (size_t i = 0; i < 512; i++) {
          uint64_t v = 0;
          const size_t at = i * w;
          for (size_t b = 0; b < w; b++) v |= (uint64_t) (d[p + 16 + (at + b) / 8] >> ((at + b) & 7) & 1) << b;
          const int64_t x = v >> (w - 1) & 1 ? (int64_t) v - ((int64_t) 1 << w) : (int64_t) v;
          if (width > 0) { block[c][i] = now; now += x; } else block[c][i] = x;
        }
        p += 16 + w * 64;
      }
      if (sides == 2 && both & 1) for (size_t i = 0; i < 512; i++) { const auto a = block[0][i], b = block[1][i]; block[0][i] = a + b; block[1][i] = a - b; }
      for (size_t c = 0; c < sides; c++) for (const auto x : block[c]) if (out[c].size() < length) out[c].push_back ((float) ((double) x / (double) ((int64_t) 1 << (bits - 1))));
    }
    if (out[0].size() != length) bad();
    return out;
  }
  std::vector<std::vector<float>> wav (const juce::MemoryBlock& file) {
    const std::unique_ptr<juce::AudioFormatReader> r (juce::WavAudioFormat().createReaderFor (new juce::MemoryInputStream (file, false), true));
    if (! r || ! juce::exactlyEqual (r->sampleRate, RATE) || r->numChannels < 1 || r->numChannels > 2 || r->lengthInSamples < 1 || r->lengthInSamples > (juce::int64) RATE * 600) bad();
    std::vector<std::vector<float>> out (r->numChannels, std::vector<float> ((size_t) r->lengthInSamples));
    float* const to[2] { out[0].data(), out.back().data() };
    if (! r->read (to, (int) r->numChannels, 0, (int) r->lengthInSamples)) bad();
    return out;
  }

  // ---------- as in docs/tools/samples.py, whose names these are
  constexpr size_t STEP = 2205; // level() looks at pieces of 50 ms
  double power (const Sides& x, size_t a, size_t b) { double s = 0; for (const auto& c : x) for (size_t i = a; i < b; i++) s += c[i] * c[i]; return s / (double) ((b - a) * x.size()); }
  double dB (double p) { return 10 * std::log10 (p + 1e-12); }
  Row level (const Sides& x) { Row out; for (size_t i = 0; (i + 1) * STEP <= x[0].size(); i++) out.push_back (dB (power (x, i * STEP, (i + 1) * STEP))); return out; }
  double between (double at, const Row& x, const Row& y) {
    if (at <= x.front()) return y.front();
    if (at >= x.back()) return y.back();
    const auto i = (size_t) (std::ranges::upper_bound (x, at) - x.begin());
    return y[i - 1] + (y[i] - y[i - 1]) * (at - x[i - 1]) / (x[i] - x[i - 1]);
  }

  /* The sound with a loop at its end, from `start` to `end`, which has been found already. */
  void loop (Sides& x, size_t start, size_t end) {
    const size_t n = x[0].size();
    const auto fade = (size_t) (std::min (.35, .3 * (double) n / RATE) * RATE);
    if (start < fade || end <= start || end > n || end < STEP * 4) bad();
    // how fast the sound dies away, which goes by what came before the end
    const auto lv = level (x);
    size_t last = n - 1323;
    const auto at = [&] (size_t to, size_t back) { const size_t k = to / STEP - back; return lv[k]; };
    while (last > STEP * 5 && at (last, 1) < at (last, 4) - 3 && (double) last > std::max ((double) n - .4 * RATE, .8 * (double) n)) last -= 882;
    const auto from = (size_t) (std::max (0., (double) last / RATE - 1.8) / .05), to = std::min (lv.size(), (size_t) ((double) last / RATE / .05));
    double fall = .8;
    if (to > from + 1) {
      const double m = (double) (to - from), middle = (m - 1) / 2; double mean = 0, a = 0, b = 0;
      for (size_t i = from; i < to; i++) mean += lv[i] / m;
      for (size_t i = from; i < to; i++) { const double t = (double) (i - from) - middle; a += t * (lv[i] - mean); b += t * t; }
      fall = std::max (fall, -a / b / .05);
    }
    // how alike what leads into the loop and its end are
    double dot = 0, own = 0, other = 0;
    for (size_t i = 0; i < fade; i++) {
      const size_t p = start - fade + i, q = end - fade + i;
      double u = 0, v = 0; for (const auto& c : x) { u += c[p]; v += c[q]; }
      u *= std::pow (10, fall * (double) p / RATE / 20); v *= std::pow (10, fall * (double) q / RATE / 20);
      dot += u * v; own += u * u; other += v * v;
    }
    const double like = dot / std::sqrt (own * other + 1e-12);
    const double lean = (dB (power (x, start - fade, start)) - dB (power (x, end - fade, end))) / ((double) (end - start) / RATE); // what takes the end of this loop to the level of its start
    for (auto& c : x) {
      Row was (fade);
      for (size_t i = 0; i < fade; i++) was[i] = c[start - fade + i] * std::pow (10, lean * ((double) i - (double) fade) / RATE / 20);
      for (size_t i = start; i < end; i++) c[i] *= std::pow (10, lean * (double) (i - start) / RATE / 20);
      for (size_t i = 0; i < fade; i++) {
        const double u = ((double) i + .5) / (double) fade * std::numbers::pi / 2, p = std::cos (u) * std::cos (u), q = std::sin (u) * std::sin (u);
        c[end - fade + i] = (c[end - fade + i] * p + was[i] * q) / std::sqrt (p * p + q * q + 2 * p * q * std::max (like, 0.)); // neither a dip nor a bump
      }
    }
    // what is left of the beating is evened out slowly, from the level at the loop's start round to there again
    const size_t k = (end - start) / STEP;
    Row raw (k), even (k);
    for (size_t i = 0; i < k; i++) raw[i] = dB (power (x, start + i * STEP, start + (i + 1) * STEP));
    for (size_t i = 0; i < k; i++) even[i] = (raw[(i + k - 1) % k] + raw[i] + raw[(i + 1) % k]) / 3;
    if (k && std::ranges::max (even) - std::ranges::min (even) > 1) {
      const double rim = (even.front() + even.back()) / 2;
      Row times { 0 }, turns { 0 };
      for (size_t i = 0; i < k; i++) { times.push_back (((double) i + .5) * (double) STEP); turns.push_back (std::clamp (rim - even[i], -6., 6.)); }
      times.push_back ((double) (end - start)); turns.push_back (0);
      for (size_t i = start; i < end; i++) { const double g = std::pow (10, between ((double) (i - start), times, turns) / 20); for (auto& c : x) c[i] *= g; }
    }
    for (auto& c : x) { c.resize (end); for (size_t i = 0; i < STEP; i++) c.push_back (c[start + i]); } // a little of the loop's start again
    double big = 0; for (const auto& c : x) for (const double v : c) big = std::max (big, std::abs (v));
    if (big > .95) for (auto& c : x) for (auto& v : c) v *= .95 / big;
  }
}

const Originals& Originals::all() {
  static const auto it = [] {
    const auto d = nlohmann::json::parse (DawData::originals_json, DawData::originals_json + DawData::originals_jsonSize);
    Originals o;
    o.from = juce::String::fromUTF8 (d.at ("from").get<std::string>().c_str());
    for (const auto& k : Recordings::kits()) {
      auto& list = o.kits[k.id];
      for (const auto& x : d.at ("kits").at (k.id)) for (const auto& z : k.zones) if (z.key == x[0].get<int>() && z.layer == x[1].get<int>())
        list.push_back ({ &z, x[2].get<int64_t>(), juce::String (x[3].get<std::string>()), juce::String::fromUTF8 (x[4].get<std::string>().c_str()) });
    }
    return o;
  }();
  return it;
}

std::vector<std::vector<float>> unpacked (const juce::MemoryBlock& file) {
  return file.getSize() > 128 && static_cast<const uint8_t*> (file.getData())[0] == 1 ? ncw (file) : wav (file);
}

std::vector<std::vector<float>> prepared (const Recordings::Zone& zone, const std::vector<std::vector<float>>& sound) {
  Sides x;
  for (const auto& c : sound) x.emplace_back (c.begin(), c.end());
  if (x.empty() || x[0].size() < STEP * 6) bad();
  if (x.size() == 2) { // microphones apart hear single keys far to one side, and the next recorded key on the other: that is brought most of the way to the middle
    const size_t n = std::min (x[0].size(), (size_t) RATE * 2);
    double s[2] {}; for (size_t c = 0; c < 2; c++) for (size_t i = 0; i < n; i++) s[c] += x[c][i] * x[c][i];
    if (s[0] > 0 && s[1] > 0) { const double lean = 10 * std::log10 (s[0] / s[1]) * .7; for (auto& v : x[0]) v *= std::pow (10, -lean / 40); for (auto& v : x[1]) v *= std::pow (10, lean / 40); }
  }
  double peak = 0; for (const auto& c : x) for (const double v : c) peak = std::max (peak, std::abs (v));
  if (! (peak > 0)) bad();
  size_t first = 0;
  while (std::ranges::none_of (x, [&] (const Row& c) { return std::abs (c[first]) > peak * .012; })) first++;
  first -= std::min (first, (size_t) 44);
  for (auto& c : x) { c.erase (c.begin(), c.begin() + (long) first); for (auto& v : c) v = v / peak * .7; }
  if (zone.loop) loop (x, (size_t) std::llround (zone.loop->first * RATE), (size_t) std::llround (zone.loop->second * RATE));
  else { // it is over by itself
    const auto lv = level (x);
    const double top = std::ranges::max (lv);
    size_t last = lv.size() - 1; while (lv[last] <= top - 66) last--;
    const size_t n = std::min (x[0].size(), (size_t) ((double) (last + 2) * .05 * RATE)), out = std::min ((size_t) 3528, n);
    for (auto& c : x) { c.resize (n); for (size_t i = 0; i < out; i++) c[n - out + i] *= 1 - (double) i / (double) (out - 1); }
  }
  for (auto& c : x) for (size_t i = 0; i < 30; i++) c[i] *= (double) i / 29;
  std::vector<std::vector<float>> out;
  for (const auto& c : x) { auto& o = out.emplace_back(); o.reserve (c.size()); for (const double v : c) o.push_back ((float) v); }
  return out;
}

void keep (const Recordings::Zone& zone, const std::vector<std::vector<float>>& sound, const juce::File& folder) {
  const auto to = folder.getChildFile (juce::String (zone.key) + "-" + juce::String (zone.layer) + ".flac");
  const auto fail = [&] { throw std::runtime_error ("The recordings can\xe2\x80\x99t be written to " + folder.getFullPathName().toStdString() + "."); };
  if (! haveFolder (folder)) fail(); // several arrive at once
  const juce::TemporaryFile temp (to);
  {
    std::unique_ptr<juce::OutputStream> file = temp.getFile().createOutputStream();
    if (! file) fail();
    const auto w = juce::FlacAudioFormat().createWriterFor (file, juce::AudioFormatWriterOptions().withSampleRate (RATE).withNumChannels ((int) sound.size()).withBitsPerSample (24).withQualityOptionIndex (5));
    const float* const from[2] { sound[0].data(), sound.back().data() };
    if (! w || ! w->writeFromFloatArrays (from, (int) sound.size(), (int) sound[0].size())) fail();
  }
  if (! temp.overwriteTargetFileWithTemporary()) fail();
}

} // namespace daw::inst
