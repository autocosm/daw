#include "Dls.h"

#include <algorithm>
#include <stdexcept>

namespace daw::inst {

namespace {
  enum Src { NONE = 0, LFO = 1, VEL = 2, KEY = 3, EG2 = 5, VIB = 9 };
  enum Dst { GAIN = 1, PITCH = 3, PAN = 4, LFO_FREQ = 0x104, LFO_DELAY = 0x105, VIB_FREQ = 0x114, VIB_DELAY = 0x115, ATTACK = 0x206, DECAY = 0x207, RELEASE = 0x209, SUSTAIN = 0x20a, DELAY = 0x20b, HOLD = 0x20c,
    ATTACK2 = 0x30a, DECAY2 = 0x30b, SUSTAIN2 = 0x30e, CUTOFF = 0x500, RESONANCE = 0x501 };

  /* A file in pieces. What lies beyond its end reads as an error, since it is cut off then. */
  struct Reader {
    const std::vector<uint8_t>& d;
    uint8_t u8 (size_t p) const { if (p >= d.size()) throw std::runtime_error ("This sound bank is cut off."); return d[p]; }
    uint32_t u32 (size_t p) const { return u16 (p) | (uint32_t) u16 (p + 2) << 16; }
    uint16_t u16 (size_t p) const { return (uint16_t) (u8 (p) | u8 (p + 1) << 8); }
    std::string name (size_t p) const { std::string s; for (size_t i = 0; i < 4; i++) s += (char) u8 (p + i); return s; }
    struct Chunk { std::string id; size_t head, start, end; };
    /* A LIST is named by its type. */
    std::vector<Chunk> split (size_t start, size_t end) const {
      std::vector<Chunk> out;
      for (size_t p = start; p + 8 <= end; ) {
        const size_t size = u32 (p + 4);
        const bool list = name (p) == "LIST" && p + 12 <= end;
        out.push_back ({ name (list ? p + 8 : p), p, p + (list ? 12 : 8), std::min (p + 8 + size, end) });
        p += 8 + size + (size & 1);
      }
      return out;
    }
  };
  using Chunks = std::vector<Reader::Chunk>;
  const Reader::Chunk* pick (const Chunks& list, std::string_view id) { for (const auto& c : list) if (c.id == id) return &c; return nullptr; }

  double secs (double timecents) { return timecents <= -32768 ? 0 : std::exp2 (timecents / 1200); }
  double hz (double cents) { return 8.1758 * std::exp2 (cents / 1200); }

  std::mutex door;
  std::shared_ptr<const DlsBank> bank;
}

std::shared_ptr<const DlsBank> DlsBank::open (const juce::File& file) {
  juce::MemoryBlock bytes;
  if (! file.loadFileAsData (bytes)) throw std::runtime_error (file.getFileName().toStdString() + " cannot be read.");
  return std::make_shared<const DlsBank> (std::vector<uint8_t> (bytes.begin(), bytes.end()));
}
std::shared_ptr<const DlsBank> DlsBank::own() {
#if JUCE_MAC
  try { return open (juce::File ("/System/Library/Components/CoreAudio.component/Contents/Resources/gs_instruments.dls")); } catch (const std::exception&) {}
#elif JUCE_WINDOWS
  try { return open (juce::File::getSpecialLocation (juce::File::windowsSystemDirectory).getChildFile ("drivers\\gm.dls")); } catch (const std::exception&) {}
#endif
  return nullptr;
}
std::shared_ptr<const DlsBank> DlsBank::current() { const std::scoped_lock held (door); return bank; }
void DlsBank::use (std::shared_ptr<const DlsBank> b) { const std::scoped_lock held (door); bank = std::move (b); }

DlsBank::DlsBank (std::vector<uint8_t> file) : data (std::move (file)) {
  const Reader r { data };
  if (data.size() < 12 || r.name (0) != "RIFF") throw std::runtime_error ("This is not a DLS sound bank.");
  if (r.name (8) == "sfbk") throw std::runtime_error ("This is a SoundFont (.sf2). Choose a DLS file (.dls).");
  if (r.name (8) != "DLS ") throw std::runtime_error ("This is not a DLS sound bank.");

  const auto wsmp = [&] (const Reader::Chunk* c) -> std::optional<Wsmp> {
    if (! c) return {};
    const size_t loop = c->start + r.u32 (c->start);
    Wsmp w { r.u16 (c->start + 4), (int16_t) r.u16 (c->start + 6), (int32_t) r.u32 (c->start + 8) / 655360. };
    if (r.u32 (c->start + 16) && loop + 16 <= c->end) { w.loops = true; w.start = r.u32 (loop + 8); w.length = r.u32 (loop + 12); }
    return w;
  };
  const auto art = [&] (const Chunks& list) {
    std::vector<Joint> out;
    for (const auto& l : list) if (l.id == "lart" || l.id == "lar2") for (const auto& a : r.split (l.start, l.end)) if (a.id == "art1" || a.id == "art2") {
      size_t p = a.start + r.u32 (a.start);
      for (auto i = r.u32 (a.start + 4); i > 0 && p + 12 <= a.end; i--, p += 12) out.push_back ({ r.u16 (p), r.u16 (p + 2), r.u16 (p + 4), (int32_t) r.u32 (p + 8) / 65536. });
    }
    return out;
  };
  const auto named = [&] (const Chunks& list) {
    std::string s;
    if (const auto* info = pick (list, "INFO")) { const auto in = r.split (info->start, info->end); if (const auto* n = pick (in, "INAM")) for (size_t p = n->start; p < n->end && r.u8 (p); p++) s += (char) r.u8 (p); }
    while (! s.empty() && s.back() == ' ') s.pop_back();
    return s;
  };

  const auto top = r.split (12, data.size());
  const auto *pool = pick (top, "wvpl"), *table = pick (top, "ptbl"), *lins = pick (top, "lins");
  if (! pool || ! lins) throw std::runtime_error ("This sound bank has no instruments in it.");
  std::map<size_t, const Wave*> byOffset;
  for (const auto& w : r.split (pool->start, pool->end)) if (w.id == "wave") {
    const auto cs = r.split (w.start, w.end);
    auto& x = *waves.emplace_back (std::make_unique<Wave>());
    x.wsmp = wsmp (pick (cs, "wsmp"));
    if (const auto* d = pick (cs, "data")) { x.from = d->start; x.to = d->end; }
    if (const auto* f = pick (cs, "fmt ")) { x.tag = r.u16 (f->start); x.sides = r.u16 (f->start + 2); x.rate = (int) r.u32 (f->start + 4); x.bits = r.u16 (f->start + 14); }
    if (x.tag != 1 || (x.bits != 8 && x.bits != 16 && x.bits != 24)) unreadable++;
    byOffset[w.head - pool->start] = &x;
  }
  std::vector<const Wave*> cues;
  if (table) {
    size_t p = table->start + r.u32 (table->start), i = 0;
    for (const size_t n = r.u32 (table->start + 4); i < n && p + 4 <= table->end; i++, p += 4) {
      const auto it = byOffset.find (r.u32 (p));
      cues.push_back (it != byOffset.end() ? it->second : i < waves.size() ? waves[i].get() : nullptr);
    }
  }
  if (cues.empty()) for (const auto& w : waves) cues.push_back (w.get());

  name = named (top);
  for (const auto& c : r.split (lins->start, lins->end)) if (c.id == "ins ") {
    const auto cs = r.split (c.start, c.end);
    const auto *h = pick (cs, "insh"), *regions = pick (cs, "lrgn");
    if (! h || ! regions) continue;
    const auto where = r.u32 (h->start + 4);
    const auto shared = art (cs);
    Sound s { named (cs), (where >> 31) == 1, (int) (where & 0x7fff), (int) (r.u32 (h->start + 8) & 127), {} };
    for (const auto& g : r.split (regions->start, regions->end)) if (g.id == "rgn " || g.id == "rgn2") {
      const auto rs = r.split (g.start, g.end);
      const auto *rh = pick (rs, "rgnh"), *link = pick (rs, "wlnk");
      const size_t cue = link ? r.u32 (link->start + 8) : cues.size();
      const Wave* wave = cue < cues.size() ? cues[cue] : nullptr;
      if (! rh || ! wave || ! wave->to) continue;
      const int vlo = r.u16 (rh->start + 4), vhi = r.u16 (rh->start + 6);
      auto own = wsmp (pick (rs, "wsmp"));
      auto joints = art (rs);
      s.regions.push_back ({ r.u16 (rh->start), r.u16 (rh->start + 2), vlo, ! vlo && ! vhi ? 127 : vhi, wave, own ? *own : wave->wsmp.value_or (Wsmp()), joints.empty() ? shared : std::move (joints) });
    }
    sounds.push_back (std::move (s));
  }
  if (sounds.empty()) throw std::runtime_error ("This sound bank has no instruments in it.");
  std::ranges::stable_sort (sounds, {}, [] (const Sound& s) { return std::pair { s.bank, s.program }; });
}

const DlsBank::Sound* DlsBank::find (int program, bool drum) const { for (const auto& s : sounds) if (s.drum == drum && (drum || s.program == program)) return &s; return nullptr; }

SamplePtr DlsBank::sample (const Wave& w) const {
  const std::scoped_lock held (lock);
  if (const auto it = made.find (&w); it != made.end()) return it->second;
  SamplePtr out;
  const size_t step = (size_t) (w.bits / 8 * w.sides), n = step && w.to > w.from ? (w.to - w.from) / step : 0;
  if (w.tag == 1 && (w.bits == 8 || w.bits == 16 || w.bits == 24) && n > 0 && w.rate > 0) {
    auto x = std::make_shared<Sample>();
    x->rate = w.rate;
    for (int c = 0; c < std::min (w.sides, 2); c++) {
      auto& d = x->sides.emplace_back();
      d.reserve (n);
      const auto* p = data.data() + w.from + (size_t) (c * w.bits / 8);
      for (size_t i = 0; i < n; i++, p += step) d.push_back (w.bits == 16 ? (float) (int16_t) (p[0] | p[1] << 8) / 32768.f : w.bits == 8 ? (float) (p[0] - 128) / 128.f : (float) (p[0] | p[1] << 8 | (int8_t) p[2] * 65536) / 8388608.f);
    }
    out = std::move (x);
  }
  return made[&w] = out;
}

// ---------- one region of one note

DlsVoice::DlsVoice (Hand& hand, Node& dest, SamplePtr sample, const DlsBank::Region& region, int note, double velocity, double t, const Changes& o)
  : src (hand.ctx.make<Tape> (sample)), vca (hand.ctx.make<Gain> (0)), started (t) {
  auto& ctx = hand.ctx;
  const auto& w = region.wsmp;
  using Sums = std::map<int, double>;
  Sums sum, lfoTo, vibTo, egTo;
  double keyScale = 100, velGain = 1;
  for (const auto& c : region.art) {
    if (c.ctl) continue; // needs a wheel or a pedal, which rest at zero here
    if (c.src == KEY && c.dst == PITCH) { keyScale = c.scale / 128; continue; }
    if (c.src == VEL && c.dst == GAIN) { velGain = std::min (1.5, std::abs (c.scale) / 960); continue; }
    const double k = c.src == KEY ? note / 128. : c.src == VEL ? velocity / 128 : c.src == NONE || c.src == LFO || c.src == VIB || c.src == EG2 ? 1 : 0;
    if (k != 0) (c.src == LFO ? lfoTo : c.src == VIB ? vibTo : c.src == EG2 ? egTo : sum)[c.dst] += c.scale * k;
  }
  const auto of = [] (const Sums& s, int dst, double other) { const auto it = s.find (dst); return it == s.end() ? other : it->second; };
  const auto time = [&] (int dst) { return secs (of (sum, dst, -40000)); };

  const double rate = std::exp2 (((note - w.root) * keyScale + w.fine + of (sum, PITCH, 0)) / 1200);
  src.rate.set (rate);
  src.detune.set (o.tune);
  down = std::max (0., -o.tune);
  if (w.loops && w.length > 0) src.setLoop (true, (double) w.start / region.wave->rate, ((double) w.start + w.length) / region.wave->rate);
  else lasts = sample->duration() / rate;
  auto& pan = ctx.make<Panner> (std::clamp (of (sum, PAN, 0) / 500, -1., 1.));
  Node* node = &src;
  stops.push_back (&src);
  const auto second = [&] (double peak, double base) { return Env::Shape { time (ATTACK2), time (DECAY2) / 2, of (sum, SUSTAIN2, 1000) / 1000, peak, base }; };
  if (const auto cut = sum.find (CUTOFF); cut != sum.end() && cut->second < 13500) {
    auto& f = ctx.make<Biquad> (Biquad::Type::lowpass, std::min (hz (cut->second), ctx.rate / 2.1), of (sum, RESONANCE, 0) / 10);
    if (const double x = of (egTo, CUTOFF, 0); x != 0) fenv = std::make_unique<Env> (f.detune, second (x, 0), t);
    node = &node->connect (f);
  }
  if (const double x = of (egTo, PITCH, 0); x != 0) { penv = std::make_unique<Env> (src.detune, second (x, o.tune), t); down += std::abs (x); }
  const auto lfo = [&] (double depth, double speed, double wait) {
    if (depth == 0) return;
    auto& l = ctx.make<Oscillator> (Periodic::Shape::sine, speed);
    auto& g = ctx.make<Gain> (depth);
    l.connect (g).connect (src.detune);
    l.start (t + wait);
    stops.push_back (&l);
    down += std::abs (depth);
  };
  lfo (of (lfoTo, PITCH, 0), hz (of (sum, LFO_FREQ, -851)), time (LFO_DELAY));
  lfo (of (vibTo, PITCH, 0), hz (of (sum, VIB_FREQ, -851)), time (VIB_DELAY));
  lfo (o.vibrato, 5.2, .15);
  node->connect (vca).connect (pan).connect (dest);

  // The volume: a straight attack, then straight lines in decibels
  const double db = w.gain + of (sum, GAIN, 0) / 10 + 40 * std::log10 (std::max (velocity, 1.) / 127) * velGain;
  e.t0 = t + time (DELAY); e.peak = .5 * std::pow (10., db / 20);
  e.t1 = e.t0 + std::max (time (ATTACK), .001) + o.attack;
  e.t2 = e.t1 + time (HOLD);
  const double drop = std::clamp (1 - of (sum, SUSTAIN, 1000) / 1000, 0., 1.); // share of the 96 dB that there are
  e.t3 = e.t2 + std::max (time (DECAY) * drop, .001);
  e.sus = e.peak * std::pow (10., -96 * drop / 20);
  rel = std::max (time (RELEASE), .05) * o.release;
  auto& g = vca.gain;
  g.setAt (0, e.t0);
  g.lineTo (e.peak, e.t1);
  g.setAt (e.peak, e.t2);
  g.expTo (std::max (e.sus, 1e-6), e.t3);
  src.start (t);
  if (w.loops && w.length > 0 && drop > .9) stop (e.t3 + .05); // it has faded to silence then
}
double DlsVoice::over() const { return std::min (ends, started + lasts * std::exp2 ((down + bent) / 1200) + .02); }
double DlsVoice::level (double t) const {
  if (t >= off.t) return off.v * std::exp (-(t - off.t) / off.tau);
  if (t <= e.t0) return 0;
  if (t < e.t1) return e.peak * (t - e.t0) / (e.t1 - e.t0);
  if (t < e.t2) return e.peak;
  if (t < e.t3) return e.peak * std::pow (std::max (e.sus, 1e-6) / e.peak, (t - e.t2) / (e.t3 - e.t2));
  return e.sus;
}
void DlsVoice::end (double t, double r) {
  const double v = level (t);
  auto& g = vca.gain;
  const bool fresh = off.t == FOREVER;
  g.cancel (t);
  // canceling took away a slope still under way, so it is drawn again up to here
  if (fresh && t > e.t0 && t < e.t1) g.lineTo (v, t);
  else if (fresh && t > e.t2 && t < e.t3) g.expTo (std::max (v, 1e-6), t);
  g.setAt (v, t);
  g.toward (0, t, r / 11);
  off = { t, v, r / 11 };
  stop (t + r + .02);
}

} // namespace daw::inst
