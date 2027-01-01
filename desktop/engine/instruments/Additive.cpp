/* Additive synth: src/additive.js. A sound put together from up to 32 harmonics, each with a level of its own. Two such sets of levels, tone A
   and tone B, can be morphed into each other.

   Most notes are a single oscillator that plays the finished sum. More blocks are made only for what a finished sum can't do:
   - highs that fade, enter or brighten by themselves: the harmonics are split into groups by height, with a level each
   - a morph that moves: both tones sound, with a level each
   - stretch, where harmonics leave their places: a sine for each of the strongest ones */
#include "Harmonics.h"
#include "Synth.h"

#include <algorithm>
#include <mutex>
#include <sstream>

namespace daw::inst {

Levels levelsOf (const std::string& text) {
  Levels out {};
  std::istringstream in (text);
  size_t n = 0;
  for (std::string x; n < out.size() && in >> x; ) { const double v = std::strtod (x.c_str(), nullptr); out[n++] = std::isfinite (v) ? std::clamp (v, 0., 1.) : 0; }
  return out;
}

namespace {

constexpr int COUNT = HARMONICS;
constexpr double LOUD = .35, STRETCH = 360, SLOPE = 9, TOP = 18; // STRETCH: cents an octave, at full stretch. SLOPE: decibels an octave when brightness is moved all the way, and TOP the most it lifts anything
constexpr size_t SINES[] = { 24, 24, 20, 16, 12 }; // the most sines in a strand, by the number of strands
struct Span { int from, to; double middle() const { return std::sqrt ((double) from * to); } };
constexpr Span GROUPS[] = { { 1, 1 }, { 2, 2 }, { 3, 4 }, { 5, 8 }, { 9, 16 }, { 17, 32 } }, FEW[] = { { 1, 1 }, { 2, 3 }, { 4, 9 }, { 10, 32 } }, WHOLE[] = { { 1, COUNT } };

/* The levels of one tone as they sound: cut off after `partials`, tilted, odd or even ones lowered, and made evenly loud. */
Levels heard (const std::string& text, const Settings& p, double lift) {
  auto out = levelsOf (text);
  double power = 0;
  for (int n = 1; n <= COUNT; n++) {
    auto& v = out[(size_t) n - 1];
    v = n > p["partials"] ? 0 : v * std::pow (10., (p["tilt"] + lift * SLOPE) * std::log2 ((double) n) / 20) * (n % 2 ? 1 + std::min (0., p["odd"]) : 1 - std::max (0., p["odd"]));
    power += v * v / 2;
  }
  power = std::sqrt (power);
  for (auto& v : out) v = power > 1e-6 ? v / power : 0;
  return out;
}
struct Spectrum { Levels mix, a, b; const Levels& of (char tone) const { return tone == 'A' ? a : tone == 'B' ? b : mix; } };
/* What a note plays, all of it at rest. */
Spectrum spectrum (const Settings& p, double velocity) {
  const double lift = -p["velBright"] * (1 - std::floor (velocity / 8 + .5) * 8 / 127); // in steps, so that waves can be used again
  Spectrum s { {}, heard (p.text ("toneA"), p, lift), heard (p.text ("toneB"), p, lift) };
  for (size_t i = 0; i < COUNT; i++) s.mix[i] = s.a[i] + (s.b[i] - s.a[i]) * p["morph"];
  return s;
}

/* The finished sums, kept for the next note that needs them. */
PeriodicPtr sumOf (double rate, const Levels& levels, Span span) {
  static std::mutex lock;
  static std::map<std::vector<float>, PeriodicPtr> made;
  std::vector<float> im (COUNT + 1), key;
  for (int n = span.from; n <= span.to; n++) im[(size_t) n] = (float) levels[(size_t) n - 1];
  for (const float v : im) key.push_back (std::floor (v * 1000 + .5f));
  key.push_back ((float) rate);
  const std::scoped_lock held (lock);
  auto& x = made[key];
  if (! x) {
    if (made.size() > 300) { made.clear(); return made[key] = std::make_shared<const Periodic> (rate, std::vector<float> (COUNT + 1), im, false); }
    x = std::make_shared<const Periodic> (rate, std::vector<float> (COUNT + 1), im, false);
  }
  return x;
}

class AdditiveVoice final : public Tone {
public:
  AdditiveVoice (Hand& h, Node& where, PatchPtr with, double note_, double velocity_, double t, std::optional<double> fromFreq) : Tone (h, where, std::move (with), note_, velocity_, t) {
    const auto& p = patch->p;
    const double start = p["glide"] > .001 && fromFreq ? *fromFreq : freq;
    begin (lfo, t);
    const bool morphs = p["fMorph"] != 0 || p["lfoMorph"] != 0 || uses (p, { "morph" }), brightens = p["fBright"] != 0 || uses (p, { "bright" });
    sines = p["stretch"] > 0 || uses (p, { "stretch" });
    const bool shaped = p["damp"] > 0 || p["bloom"] > .01, spread = brightens || shaped;
    const int n = std::clamp ((int) std::floor (p["unison"] + .5), 1, 4);
    const auto signal = [&] (double v) { auto& c = ctx.make<Constant> (v); begin (c, t); return &c; };
    if (morphs) morph = signal (p["morph"]);
    if (brightens) bright = signal (0);
    const auto levels = spectrum (p, velocity);
    auto& body = gain (LOUD / std::sqrt ((double) n)); // evenly loud with any number of strands
    body.connect (vca);
    for (const auto& span : spread ? n > 1 ? std::span<const Span> (FEW) : std::span<const Span> (GROUPS) : std::span<const Span> (WHOLE)) if (span.from <= p["partials"]) {
      Node* end = &body;
      if (shaped) { auto& g = shape (span.middle(), t); g.connect (*end); end = &g; }
      if (bright) { auto& g = follow (*bright, [&] (double x) { return std::pow (10., std::min (x * SLOPE * std::log2 (span.middle()), TOP) / 20); }); g.connect (*end); end = &g; }
      for (const char tone : morph ? std::string_view ("AB") : std::string_view ("m")) {
        Node* into = end;
        if (morph) {
          into = tone == 'A' ? &follow (*morph, [] (double x) { return 1 - std::clamp (x, 0., 1.); }) : &follow (*morph, [] (double x) { return std::clamp (x, 0., 1.); });
          into->connect (*end);
        }
        for (int s = 0; s < n; s++) {
          const double pos = n == 1 ? 0 : (double) s / (n - 1) * 2 - 1;
          Node* side = into;
          if (n > 1) { side = &ctx.make<Panner> (pos * p["width"]); side->connect (*into); }
          const auto add = [&] (int harmonic, PeriodicPtr w, Gain* level) {
            auto& o = ctx.make<Oscillator> (std::move (w), start * ratio() * harmonic);
            if (level) o.connect (*level).connect (*side); else o.connect (*side);
            begin (o, t);
            strands.push_back ({ &o, level, span, tone, pos, harmonic });
          };
          if (! sines) add (1, sumOf (ctx.rate, levels.of (tone), span), nullptr);
          else for (const int h_ : strongest (levels, (size_t) n)) if (h_ >= span.from && h_ <= span.to) add (h_, waveOf (ctx.rate, "sine"), &gain (levels.of (tone)[(size_t) h_ - 1]));
        }
      }
    }
    if (p["noise"] > 0 || uses (p, { "noise" })) {
      auto& s = ctx.make<Tape> (noiseOf (ctx.rate));
      s.setLoop (true);
      band = &ctx.make<Biquad> (Biquad::Type::bandpass, std::clamp (freq * 4, 200., 9000.), .6);
      gainN = &gain();
      s.connect (*band).connect (*gainN).connect (vca);
      begin (s, t, chance (hand, t, note_) * 2);
    }
    set (true);
    if (start != freq) glideTo (note_, t);
    amp = std::make_unique<Env> (vca.gain, Env::Shape { p["attack"], p["decay"], p["sustain"], .25 * std::pow (velocity / 127, 1.5) }, t);
    cables = std::make_unique<Cables> (*this, note_, velocity, t);
    for (auto& s : strands) pitches.push_back (&s.o->detune);
  }

  void tweak (const PatchPtr& to) override {
    const Gather gather (ctx, blocks);
    const PatchPtr old = patch;
    patch = to;
    const auto& p = patch->p;
    if (std::ranges::any_of (std::array { "toneA", "toneB", "partials", "tilt", "odd", "morph", "velBright" }, [&] (auto* id) { return ! (p.at (id) == old->p.at (id)); })) {
      const auto levels = spectrum (p, velocity);
      if (morph) turn (morph->offset, p["morph"], false);
      for (auto& s : strands)
        if (s.level) turn (s.level->gain, levels.of (s.tone)[(size_t) s.harmonic - 1], false);
        else at ([o = s.o, w = sumOf (ctx.rate, levels.of (s.tone), s.span)] { o->setWave (w); });
    }
    set (false);
    cables->set (patch);
  }

  void glideTo (double to, double t) override {
    const Gather gather (ctx, blocks);
    pitch = to; note = (int) to; freq = hzOf (to);
    for (auto& s : strands) {
      const double hz = freq * ratio() * s.harmonic;
      s.o->frequency.cancel (t);
      s.o->frequency.toward (hz, t, std::max (patch->p["glide"], .001) / 4);
      s.o->frequency.aimed = hz;
    }
    if (band) band->frequency.toward (std::clamp (freq * 4, 200., 9000.), t, .02);
    if (cables) cables->glide (to, t);
  }

  /* The knobs that are cables. */
  std::vector<Cable> links (const Settings& p) const override {
    std::vector<Cable> out;
    const auto link = [&] (const char* knob, const char* from, const char* to, double span = 1) { if (p[knob] != 0) out.push_back ({ knob, from, to, 0, p[knob] * span }); };
    link ("lfoPitch", "lfo1", "pitch"); link ("lfoAmp", "lfo1", "trem", .5); link ("lfoMorph", "lfo1", "morph"); link ("fMorph", "env2", "morph"); link ("fBright", "env2", "bright");
    return out;
  }
  std::optional<double> span (std::string_view to) const override {
    if (to == "pitch") return 2400;
    if (to == "morph" || to == "bright" || to == "stretch" || to == "noise" || to == "trem") return 1;
    return Tone::span (to);
  }
  Ends reached (std::string_view to) override {
    Ends out;
    if (to == "pitch") for (auto& s : strands) out.emplace_back (&s.o->detune, 1);
    else if (to == "morph") { if (morph) out.emplace_back (&morph->offset, 1); }
    else if (to == "bright") { if (bright) out.emplace_back (&bright->offset, 1); }
    else if (to == "stretch") { if (sines) for (auto& s : strands) if (s.harmonic > 1) out.emplace_back (&s.o->detune, STRETCH * std::log2 ((double) s.harmonic)); }
    else if (to == "noise") { if (gainN) out.emplace_back (&gainN->gain, 1); }
    else if (to == "trem") out.emplace_back (&trem.gain, 1);
    else return Tone::reached (to);
    return out;
  }

private:
  struct Strand { Oscillator* o; Gain* level; Span span; char tone; double pos; int harmonic; }; // `level` is there when it is a sine

  double ratio() const { return std::exp2 (patch->p["oct"] + patch->p["semi"] / 12); }

  template <class F> Gain& follow (Constant& source, F&& f) {
    auto& w = ctx.make<Shaper> (audio::wave (fx::curve (1025, f)));
    auto& g = gain (0);
    source.connect (w).connect (g.gain);
    return g;
  }
  /* The harmonics that get a sine when there is not room for all. */
  std::vector<int> strongest (const Spectrum& s, size_t strands_) const {
    std::vector<std::pair<double, int>> all;
    for (int n = 1; n <= COUNT; n++) {
      const auto i = (size_t) n - 1;
      const double v = morph ? std::max (s.a[i], s.b[i]) : s.mix[i];
      if (v > 1e-4 && freq * ratio() * n < 20000) all.emplace_back (v, n);
    }
    std::ranges::stable_sort (all, std::greater {}, [] (const auto& x) { return x.first; });
    if (all.size() > SINES[strands_]) all.resize (SINES[strands_]);
    std::vector<int> out;
    for (const auto& x : all) out.push_back (x.second);
    return out;
  }
  /* A level that lets high groups in later and lets them fade sooner, as in a struck or a bowed sound. */
  Gain& shape (double n, double t) {
    const auto& p = patch->p;
    auto& g = gain();
    const double late = p["bloom"] * std::log2 (n) / 5, full = t + std::max (late, .002);
    if (late > .003) { g.gain.setAt (0, t); g.gain.setAt (0, t + late * .3); g.gain.lineTo (1, full); }
    g.gain.setAt (1, full);
    const double speed = p["damp"] * p["damp"] * (n - 1) * std::sqrt (freq / 262); // a second
    if (speed > .001) g.gain.toward (0, full, 1 / speed);
    return g;
  }
  void set (bool first) {
    const auto& p = patch->p;
    for (auto& s : strands) {
      turn (s.o->detune, p["fine"] + s.pos * p["spread"] + (s.level ? p["stretch"] * STRETCH * std::log2 ((double) s.harmonic) : 0), first);
      if (first) s.o->frequency.aimed = s.o->frequency.planned(); else turn (s.o->frequency, freq * ratio() * s.harmonic, false);
    }
    if (gainN) turn (gainN->gain, p["noise"], first);
    if (wave != p.text ("lfoShape")) {
      wave = p.text ("lfoShape");
      if (first) lfo.setWave (waveOf (ctx.rate, wave)); else at ([this, w = waveOf (ctx.rate, wave)] { lfo.setWave (w); });
    }
    turn (lfo.frequency, p["lfoRate"], first);
    turn (trem.gain, 1 - p["lfoAmp"] / 2, first);
  }

  std::vector<Strand> strands;
  Constant *morph = nullptr, *bright = nullptr;
  Biquad* band = nullptr;
  Gain* gainN = nullptr;
  bool sines = false;
  std::string wave;
};

class Additive final : public Synth {
public:
  explicit Additive (Hand& h) : Synth (h, Schema::source ("additive")) {}
protected:
  std::shared_ptr<Tone> voice (const PatchPtr& with, double note, double velocity, double t, std::optional<double> from) override { return born<AdditiveVoice> (hand, effects.input, with, note, velocity, t, from); }
};

}
std::unique_ptr<Instrument> makeAdditive (Hand& h) { return std::make_unique<Additive> (h); }
Levels harmonics (const Settings& p, double velocity) { return spectrum (p, velocity).mix; }

} // namespace daw::inst
