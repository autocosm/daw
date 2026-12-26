#include "Sounds.h"
#include "Units.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <numbers>
#include <numeric>
#include <stdexcept>

namespace daw {

void Source::read (float* const* out, int64_t start, int n) {
  const int64_t from = std::clamp<int64_t> (start, 0, length), to = std::clamp<int64_t> (start + n, from, length);
  const int lead = (int) std::clamp<int64_t> (from - start, 0, n), inside = (int) (to - from);
  float* at[2] {};
  for (int c = 0; c < sides; c++) {
    std::fill_n (out[c], lead, 0.f);
    at[c] = out[c] + lead;
    std::fill_n (at[c] + inside, n - lead - inside, 0.f);
  }
  if (inside > 0) fill (at, from, inside);
}

namespace {
  std::runtime_error unreadable (const juce::File& f) { return std::runtime_error (f.getFileName().toStdString() + " could not be read as audio."); }

  /* A sound file as it is. */
  class FileSource : public Source {
  public:
    FileSource (std::unique_ptr<juce::AudioFormatReader> r, bool likeChrome) : reader (std::move (r)), lift (likeChrome && ! reader->usesFloatingPointData && reader->bitsPerSample <= 16 ? 1.0f + 1.0f / (float) ((1 << (reader->bitsPerSample - 1)) - 1) : 1.0f) {
      sides = (int) std::min (2u, reader->numChannels); rate = reader->sampleRate; length = reader->lengthInSamples;
    }
  protected:
    void fill (float* const* out, int64_t start, int n) override {
      reader->read (out, sides, start, n);
      if (lift != 1.0f) for (int c = 0; c < sides; c++) for (int i = 0; i < n; i++) if (out[c][i] > 0) out[c][i] *= lift;
    }
  private:
    std::unique_ptr<juce::AudioFormatReader> reader;
    const float lift;
  };

  /* Brings a sound to another sample rate. Every new sample is a sum of the old ones around it, weighted by a sinc under a Kaiser window. */
  class RateSource : public Source {
  public:
    RateSource (std::unique_ptr<Source> s, double to) : from (std::move (s)) {
      sides = from->sides; rate = to;
      length = (int64_t) std::ceil ((double) from->length * to / from->rate);
      const auto a = (int64_t) std::llround (from->rate), b = (int64_t) std::llround (to), shared = std::gcd (a, b);
      up = b / shared; down = a / shared;
      /* The weights for each place that a new sample can have between two old ones. */
      const double cut = std::min (1.0, to / from->rate) * .5 * (1 - EDGE / 2), reach = HALF / std::min (1.0, to / from->rate);
      half = (int) std::ceil (reach); taps = 2 * half;
      weights.resize ((size_t) (up * taps));
      for (int64_t phase = 0; phase < up; phase++) {
        double sum = 0;
        float* w = weights.data() + phase * taps;
        std::vector<double> exact ((size_t) taps);
        for (int k = 0; k < taps; k++) {
          const double x = k - half + 1 - (double) phase / (double) up, t = x / reach;
          const double sinc = x == 0 ? 2 * cut : std::sin (2 * std::numbers::pi * cut * x) / (std::numbers::pi * x);
          sum += exact[(size_t) k] = std::abs (t) >= 1 ? 0 : sinc * bessel (BETA * std::sqrt (1 - t * t));
        }
        for (int k = 0; k < taps; k++) w[k] = (float) (exact[(size_t) k] / sum); // a steady level stays exactly where it is
      }
    }
  protected:
    void fill (float* const* out, int64_t start, int n) override {
      const int64_t first = start * down / up - half + 1, last = (start + n - 1) * down / up + half;
      const int size = (int) (last - first + 1);
      for (int c = 0; c < sides; c++) old[c].resize ((size_t) size);
      float* into[2] { old[0].data(), old[1].data() };
      from->read (into, first, size);
      for (int i = 0; i < n; i++) {
        const int64_t place = (start + i) * down, whole = place / up;
        const float* w = weights.data() + (place - whole * up) * taps;
        for (int c = 0; c < sides; c++) {
          const float* x = old[c].data() + (whole - half + 1 - first);
          double sum = 0;
          for (int k = 0; k < taps; k++) sum += (double) w[k] * x[k];
          out[c][i] = (float) sum;
        }
      }
    }
  private:
    static constexpr double HALF = 64, BETA = 12, EDGE = .08; // old samples on either side; how much the window dampens; the part of the range in which highs fade out
    static double bessel (double x) { double sum = 1, term = 1; for (int k = 1; term > sum * 1e-17; k++) { term *= x / (2 * k) * (x / (2 * k)); sum += term; } return sum; }
    std::unique_ptr<Source> from;
    int64_t up, down;
    int half, taps;
    std::vector<float> weights, old[2];
  };

  class PairSource : public Source {
  public:
    PairSource (std::unique_ptr<Source> l, std::unique_ptr<Source> r) : from { std::move (l), std::move (r) } {
      sides = 2; rate = from[0]->rate; length = std::max (from[0]->length, from[1]->length);
      for (int s = 0; s < 2; s++) use[s] = heard (*from[s]);
    }
  protected:
    void fill (float* const* out, int64_t start, int n) override {
      for (auto& b : work) b.resize ((size_t) n);
      float* const into[2] { work[0].data(), work[1].data() };
      for (int s = 0; s < 2; s++) {
        from[s]->read (into, start, n);
        if (use[s] == 3) for (int i = 0; i < n; i++) out[s][i] = work[0][(size_t) i] / 2 + work[1][(size_t) i] / 2;
        else std::copy_n (into[use[s] == 2 ? 1 : 0], n, out[s]);
      }
    }
  private:
    /* Which sides have any sound: 1 the first, 2 the second, 3 both. */
    static int heard (Source& s) {
      if (s.sides < 2) return 1;
      std::vector<float> l (Sound::SIZE), r (Sound::SIZE);
      float* const into[2] { l.data(), r.data() };
      int found = 0;
      const auto loud = [] (float x) { return std::abs (x) > 1e-4f; };
      for (int64_t at = 0; at < s.length && found != 3; at += Sound::SIZE) {
        s.read (into, at, Sound::SIZE);
        if (std::any_of (l.begin(), l.end(), loud)) found |= 1;
        if (std::any_of (r.begin(), r.end(), loud)) found |= 2;
      }
      return found ? found : 1;
    }
    std::unique_ptr<Source> from[2];
    int use[2] {};
    std::vector<float> work[2];
  };

  class BackSource : public Source {
  public:
    explicit BackSource (std::unique_ptr<Source> s) : from (std::move (s)) { sides = from->sides; rate = from->rate; length = from->length; }
  protected:
    void fill (float* const* out, int64_t start, int n) override {
      from->read (out, length - start - n, n);
      for (int c = 0; c < sides; c++) std::reverse (out[c], out[c] + n);
    }
  private:
    std::unique_ptr<Source> from;
  };

  juce::AudioFormatManager& formats() {
    static juce::AudioFormatManager all;
    static const bool ready = [] {
      all.registerFormat (new juce::WavAudioFormat(), true);
      all.registerFormat (new juce::AiffAudioFormat(), false);
      all.registerFormat (new juce::FlacAudioFormat(), false);
      all.registerFormat (new juce::OggVorbisAudioFormat(), false);
      all.registerFormat (new juce::OpusAudioFormat(), false);
     #if JUCE_MAC
      all.registerFormat (new juce::CoreAudioFormat(), false); // M4A and what else the system knows
     #endif
      return true; // not JUCE's MP3 decoder: it takes anything for an MP3, and makes noise of it. See openFile
    }();
    juce::ignoreUnused (ready);
    return all;
  }

  /* A WAV file that says it is longer than it is, as when it was cut off or its recorder never came to the end. JUCE reads nothing of
     such a file, and Chrome as much as there is. This one gives the right lengths in place of the wrong ones. */
  class MendedWav : public juce::InputStream {
  public:
    explicit MendedWav (std::unique_ptr<juce::InputStream> s) : from (std::move (s)) {}
    /* Null if there is nothing to mend in it. */
    static std::unique_ptr<juce::InputStream> mend (const juce::File& file) {
      auto out = std::make_unique<MendedWav> (file.createInputStream());
      if (! out->from) return nullptr;
      auto& in = *out->from;
      const auto all = in.getTotalLength();
      char id[4] {};
      if (in.read (id, 4) != 4 || std::memcmp (id, "RIFF", 4) != 0 || ! in.setPosition (8) || in.read (id, 4) != 4 || std::memcmp (id, "WAVE", 4) != 0) return nullptr;
      for (int64_t at = 12; at + 8 <= all; ) {
        in.setPosition (at);
        if (in.read (id, 4) != 4) return nullptr;
        const auto size = (int64_t) (uint32_t) in.readInt();
        if (std::memcmp (id, "data", 4) == 0) {
          if (size > 0 && at + 8 + size <= all) return nullptr;
          const auto put = [&] (int64_t where, int64_t n) { for (int i = 0; i < 4; i++) out->fixed[where + i] = (uint8_t) (std::min<int64_t> (n, 0xfffffffe) >> (8 * i)); };
          put (4, all - 8); put (at + 4, all - at - 8);
          in.setPosition (0);
          return out;
        }
        at += 8 + size + (size & 1);
      }
      return nullptr;
    }
    juce::int64 getTotalLength() override { return from->getTotalLength(); }
    juce::int64 getPosition() override { return from->getPosition(); }
    bool setPosition (juce::int64 p) override { return from->setPosition (p); }
    bool isExhausted() override { return from->isExhausted(); }
    int read (void* to, int n) override {
      const auto at = from->getPosition();
      const int got = from->read (to, n);
      for (const auto& [where, byte] : fixed) if (where >= at && where < at + got) static_cast<uint8_t*> (to)[where - at] = byte;
      return got;
    }
  private:
    std::unique_ptr<juce::InputStream> from;
    std::map<int64_t, uint8_t> fixed;
  };

  /* What the start of an MP3 frame says: how many samples are in it, and how many bytes it has. 0 if it is none. */
  struct Frame { int samples = 0, bytes = 0, info = 0; }; // `info`: where a frame about the whole file has its text
  Frame frameOfMp3 (const uint8_t* d) {
    if (d[0] != 0xff || (d[1] & 0xe6) != 0xe2) return {}; // only layer 3
    const int version = (d[1] >> 3) & 3, kbit = d[2] >> 4, speed = (d[2] >> 2) & 3;
    if (version == 1 || kbit == 0 || kbit == 15 || speed == 3) return {};
    static constexpr int full[] { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 }, half[] { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160 }, rates[] { 44100, 48000, 32000 };
    const bool first = version == 3, mono = (d[3] & 0xc0) == 0xc0; // `first`: MPEG 1, and not one of the lower rates
    const int rate = rates[speed] >> (first ? 0 : version == 2 ? 1 : 2), samples = first ? 1152 : 576;
    return { samples, samples / 8 * 1000 * (first ? full : half)[kbit] / rate + ((d[2] >> 1) & 1), 4 + (first ? mono ? 17 : 32 : mono ? 9 : 17) };
  }

  /* An MP3 begins with a bit of silence that its encoder needed, and ends with some more. Most encoders write down how much, in a frame
     of their own at the start, and like Chrome we take it away then. The rest of the length is counted, since only the frames know it. */
  struct Mp3 { bool is = false; int64_t skip = 0, length = 0; }; // samples
  Mp3 mp3 (juce::InputStream& file) {
    juce::BufferedInputStream in (file, 1 << 16);
    const int64_t end = in.getTotalLength();
    uint8_t d[512] {};
    const auto look = [&] (int64_t at, int n) { std::fill_n (d, n, (uint8_t) 0); in.setPosition (at); in.read (d, n); };
    int64_t at = 0;
    for (look (0, 10); std::memcmp (d, "ID3", 3) == 0 && at < end; look (at, 10)) at += 10 + ((d[6] & 127) << 21 | (d[7] & 127) << 14 | (d[8] & 127) << 7 | (d[9] & 127)); // names and pictures
    look (at, sizeof d);
    const Frame first = frameOfMp3 (d);
    Mp3 m;
    if (first.samples) { // another one has to follow, or it only looks like one
      uint8_t next[4] {};
      in.setPosition (at + first.bytes); in.read (next, 4);
      m.is = at + first.bytes >= end || frameOfMp3 (next).samples > 0;
    }
    if (! m.is) return m;
    const uint8_t* p = d + first.info;
    const auto big = [] (const uint8_t* x) { return (int64_t) juce::ByteOrder::bigEndianInt (x); };
    if (std::memcmp (p, "Xing", 4) == 0 || std::memcmp (p, "Info", 4) == 0) {
      const auto has = big (p + 4);
      const int64_t frames = has & 1 ? big (p + 8) : 0;
      p += 8 + (has & 1 ? 4 : 0) + (has & 2 ? 4 : 0) + (has & 4 ? 100 : 0) + (has & 8 ? 4 : 0);
      if (frames && (std::memcmp (p, "LAME", 4) == 0 || std::memcmp (p, "Lavf", 4) == 0 || std::memcmp (p, "Lavc", 4) == 0)) {
        const int before = p[21] << 4 | p[22] >> 4, after = (p[22] & 15) << 8 | p[23];
        m.skip = before + 529; // the decoder itself is 529 samples late
        m.length = std::max<int64_t> (0, frames * first.samples - before - after);
        return m;
      }
      at += first.bytes; // no sound in this one
    }
    while (at + 4 <= end) {
      look (at, 4);
      if (const Frame f = frameOfMp3 (d); f.samples) { m.length += f.samples; at += f.bytes; }
      else at++;
    }
    return m;
  }

  /* Writes a packed sound out in full, since formats such as MP3 cannot be read from the middle to the exact sample. */
  juce::File unpacked (const juce::File& file, juce::AudioFormatReader& reader, const Mp3& cut, const juce::File& cache) {
    const auto to = cache.getChildFile (juce::String::toHexString ((file.getFullPathName() + file.getLastModificationTime().toString (true, true)).hashCode64()) + ".wav");
    if (to.existsAsFile()) return to;
    const auto part = to.withFileExtension ("part");
    cache.createDirectory(); part.deleteFile();
    {
      std::unique_ptr<juce::OutputStream> out = part.createOutputStream();
      if (! out) throw std::runtime_error ("There is no room to unpack " + file.getFileName().toStdString() + ".");
      const auto options = juce::AudioFormatWriterOptions().withSampleRate (reader.sampleRate).withNumChannels ((int) std::min (2u, reader.numChannels)).withBitsPerSample (32)
                                                           .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
      const auto writer = juce::WavAudioFormat().createWriterFor (out, options);
      const int64_t all = cut.is ? cut.skip + cut.length : reader.lengthInSamples;
      if (cut.is) reader.lengthInSamples = all; // its own is a guess
      juce::AudioBuffer<float> some ((int) std::min (2u, reader.numChannels), 1 << 14);
      bool fine = writer != nullptr;
      for (int64_t at = 0; fine && at < all; at += some.getNumSamples()) { // from the very start, since only that is exact
        const int n = (int) std::min<int64_t> (some.getNumSamples(), all - at), skip = (int) std::clamp<int64_t> (cut.skip - at, 0, n);
        reader.read (some.getArrayOfWritePointers(), some.getNumChannels(), at, n);
        const float* from[2] { some.getReadPointer (0, skip), some.getReadPointer (some.getNumChannels() - 1, skip) };
        if (n > skip) fine = writer->writeFromFloatArrays (from, some.getNumChannels(), n - skip);
      }
      if (! fine) throw std::runtime_error ("There is no room to unpack " + file.getFileName().toStdString() + ".");
    }
    if (! part.moveFileTo (to)) throw std::runtime_error ("There is no room to unpack " + file.getFileName().toStdString() + ".");
    return to;
  }
}

std::unique_ptr<Source> openFile (const juce::File& file, const Reading& how) {
  static std::mutex one; // the list of formats is shared
  std::unique_ptr<juce::AudioFormatReader> reader;
  bool packed = false;
  Mp3 cut;
  {
    const std::lock_guard lock (one);
    if (auto stream = file.createInputStream()) {
      // MP3s are always read by the same decoder, so that they begin at the same sample on every system
      cut = mp3 (*stream);
      stream->setPosition (0);
      if (cut.is) reader.reset (juce::MP3AudioFormat().createReaderFor (stream.release(), true));
      else reader.reset (formats().createReaderFor (std::move (stream)));
      if (! cut.is && (! reader || reader->lengthInSamples == 0)) if (auto mended = MendedWav::mend (file)) reader.reset (juce::WavAudioFormat().createReaderFor (mended.release(), true));
    }
    if (cut.is) packed = true;
    else if (reader) for (auto* f : formats()) if (f->getFormatName() == reader->getFormatName()) packed = f->isCompressed() && ! reader->getFormatName().containsIgnoreCase ("FLAC");
  }
  if (! reader || reader->sampleRate <= 0 || reader->numChannels < 1) throw unreadable (file);
  if (packed) {
    const auto plain = unpacked (file, *reader, cut, how.cache);
    const std::lock_guard lock (one);
    reader.reset (formats().createReaderFor (plain));
    if (! reader) throw unreadable (file);
  }
  return std::make_unique<FileSource> (std::move (reader), how.likeChrome);
}
std::unique_ptr<Source> atRate (std::unique_ptr<Source> s, double rate) { if (std::abs (s->rate - rate) < .5) return s; return std::make_unique<RateSource> (std::move (s), rate); }
std::unique_ptr<Source> pairOf (std::unique_ptr<Source> l, std::unique_ptr<Source> r) { return std::make_unique<PairSource> (std::move (l), std::move (r)); }
std::unique_ptr<Source> backward (std::unique_ptr<Source> s) { return std::make_unique<BackSource> (std::move (s)); }

Sound::Sound (std::unique_ptr<Source> s)
  : sides (s->sides), rate (s->rate), length (s->length), streamed ((double) s->length / s->rate >= LONG), source (std::move (s)), pieces ((size_t) ((length + SIZE - 1) >> BITS)) {
  if (! streamed) for (int i = 0; i < count(); i++) need (i);
  float start[2] {};
  float* const into[2] { start, start + 1 };
  if (length > 0) source->read (into, 0, 1);
  first = start[0];
  if (! streamed) source.reset(); // all of it is in memory, and some computers let nobody rename or delete a file that is open
}
Sound::~Sound() { for (auto& p : pieces) delete p.load(); }

const Sound::Piece* Sound::need (int i) {
  if (const auto* had = at (i)) return had;
  const std::lock_guard lock (reading);
  if (const auto* had = at (i)) return had;
  auto made = std::make_unique<Piece>();
  made->data.resize ((size_t) (sides * SIZE));
  float* const into[2] { made->data.data(), made->data.data() + (sides > 1 ? SIZE : 0) };
  source->read (into, (int64_t) i << BITS, SIZE);
  const auto* piece = made.release();
  pieces[(size_t) i].store (piece, std::memory_order_release);
  return piece;
}
std::unique_ptr<const Sound::Piece> Sound::drop (int i) { return std::unique_ptr<const Piece> (pieces[(size_t) i].exchange (nullptr, std::memory_order_acq_rel)); }

} // namespace daw
