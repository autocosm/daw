#include "Tone.h"

#include <algorithm>
#include <mutex>
#include <numbers>

namespace daw::inst {

namespace {
  constexpr double PI = std::numbers::pi;
  std::mutex lock; // of all that is kept here for the next note
  int32_t mul (int32_t a, int32_t b) { return (int32_t) ((uint32_t) a * (uint32_t) b); }
  int32_t shift (int32_t x, int by) { return (int32_t) ((uint32_t) x >> by); }
}

// ---------- the volume over time

Env::Env (Param& p, const Shape& e, double from) : base (e.base), peak (e.peak), param (p), a (std::max (e.a, .002)), tau (std::max (e.d, .005) / 4), s (e.s), t (from) {
  param.setAt (base, t);
  param.lineTo (base + peak, t + a);
  param.setAt (base + peak, t + a);
  param.toward (base + peak * s, t + a, tau);
}
double Env::at (double time) const {
  if (time >= off.t) return base + (off.v - base) * std::exp (-(time - off.t) / off.tau);
  const double x = time - t;
  if (x <= 0) return base;
  if (x < a) return base + peak * x / a;
  return base + peak * (s + (1 - s) * std::exp (-(x - a) / tau));
}
void Env::end (double time, double fade) {
  const double v = at (time);
  const bool rising = off.t == FOREVER && time > t && time < t + a;
  param.cancel (time);
  if (rising) param.lineTo (v, time); // canceling took away an attack still under way, so it is drawn again up to here
  param.setAt (v, time);
  param.toward (base, time, fade);
  off = { time, v, fade }; // a later kill goes on from the release
}

// ---------- waves, noise and chance

PeriodicPtr waveOf (double rate, std::string_view shape, double width) {
  if (shape == "sine") return Periodic::of (Periodic::Shape::sine, rate);
  if (shape == "triangle") return Periodic::of (Periodic::Shape::triangle, rate);
  if (shape == "sawtooth") return Periodic::of (Periodic::Shape::sawtooth, rate);
  if (shape == "square") return Periodic::of (Periodic::Shape::square, rate);
  static std::map<std::pair<double, int>, PeriodicPtr> made;
  const bool ramp = shape == "ramp";
  const int key = ramp ? -1 : (int) std::floor (width * 100 + .5), n = ramp ? 1024 : 512;
  const std::scoped_lock held (lock);
  auto& w = made[{ rate, key }];
  if (! w) {
    std::vector<float> re ((size_t) n), im ((size_t) n);
    for (int k = 1; k < n; k++) if (ramp) im[(size_t) k] = (float) (2 / (k * PI)); else re[(size_t) k] = (float) (2 / (k * PI) * std::sin (k * PI * key / 100));
    w = std::make_shared<const Periodic> (rate, re, im);
  }
  return w;
}

SamplePtr noiseOf (double rate, bool pink) {
  static std::map<std::pair<double, bool>, SamplePtr> made;
  const std::scoped_lock held (lock);
  auto& x = made[{ rate, pink }];
  if (x) return x;
  auto out = std::make_shared<Sample>();
  out->rate = rate;
  auto& d = out->sides.emplace_back ((size_t) (rate * 3));
  double a = 0, b = 0, c = 0;
  int64_t seed = 4711;
  for (auto& v : d) {
    seed = seed * 16807 % 2147483647;
    const double w = (double) seed / 1073741823.5 - 1;
    if (! pink) { v = (float) (w * .6); continue; }
    a = .99765 * a + w * .099046; b = .963 * b + w * .2965164; c = .57 * c + w * 1.0526913; // Paul Kellet's economy filter, about -3 dB per octave
    v = (float) ((a + b + c + w * .1848) * .25);
  }
  return x = out;
}

double chance (const Hand& hand, double t, double note) {
  const double at = hand.songTime (t).value_or (t);
  int32_t x = mul ((int32_t) (uint32_t) (int64_t) (std::floor (at * 1000 + .137 + .5) + 1), (int32_t) 2654435761u) ^ mul ((int32_t) (note + 1), 40503);
  x = mul (x ^ shift (x, 15), 1 | x);
  x ^= (int32_t) ((uint32_t) x + (uint32_t) mul (x ^ shift (x, 7), 61 | x));
  return (double) (uint32_t) (x ^ shift (x, 14)) / 4294967296.;
}

// ---------- what every note has

Tone::Tone (Hand& h, Node& where, PatchPtr p, double note_, double velocity_, double t)
  : Voice (h), patch (std::move (p)), pitch (note_), freq (hzOf (note_)), velocity (velocity_), t0 (t), lfo (ctx.make<Oscillator> (Periodic::Shape::sine)), vca (gain (0)), trem (gain()), dest (where), last (&trem) {
  note = (int) note_;
  vca.connect (trem).connect (dest);
}

void Tone::at (std::function<void()> f) { hand.at ([f = std::move (f), here = std::weak_ptr<int> (alive)] { if (! here.expired()) f(); }); }

/* Puts one more block before the way out, the first time a cable needs it. */
template <class N> N& Tone::extra (N*& which) {
  if (! which) { which = &ctx.make<N>(); last->disconnect(); last->connect (*which); last = which; last->connect (dest); }
  return *which;
}

std::optional<double> Tone::span (std::string_view to) const {
  if (to == "volume" || to == "pan") return 1;
  if (to == "lfo1") return 4800;
  return {};
}
Tone::Ends Tone::reached (std::string_view to) {
  if (to == "volume") {
    if (! push) { // cables add up, but only from silence to twice as loud
      auto& g = extra (swell);
      push = &gain();
      push->connect (ctx.make<Shaper> (audio::wave ({ -1, 0, 1 }))).connect (g.gain);
    }
    return { { push, 1 } };
  }
  if (to == "pan") { if (! panner) extra (panner).sides (2); return { { &panner->pan, 1 } }; }
  if (to == "lfo1") return { { &lfo.detune, 1 } };
  return {};
}

void Tone::finish (double t, double r) {
  r = std::max (r, .015);
  amp->end (t, r / 5);
  const double other = std::max (patch->p["fRelease"], .015) / 5;
  if (r > .02) { for (auto* e : { &fenv, &fenv2 }) if (*e) (*e)->end (t, other); if (cables) cables->end (t, r); }
  ends = t + r * 1.6 + .02;
  for (auto* s : sources) s->stop (ends);
}

// ---------- oscillators, noise and a filter

namespace {
  double loudness (std::string_view shape) { return shape == "sawtooth" || shape == "ramp" ? .7 : shape == "square" ? .5 : shape == "pulse" ? .55 : 1; }
  int voicesIn (const Settings& p) { return std::max (1, (int) std::floor (p["unison"] + .5)); }
}

SynthVoice::SynthVoice (Hand& h, Node& where, PatchPtr with, double note_, double velocity_, double t, std::optional<double> fromFreq)
  : Tone (h, where, std::move (with), note_, velocity_, t), mix (gain()), lfoPitch (gain()), lfoFilter (gain()), lfoAmp (gain()), gainA (gain()) {
  const auto& p = patch->p;
  const double start = p["glide"] > .001 && fromFreq ? *fromFreq : freq;
  if (! p.is ("filterType", "off")) {
    filter = &ctx.make<Biquad>();
    auto* out = &mix.connect (*filter);
    if (p.is ("slope", "24")) out = &out->connect (*(steep = &ctx.make<Biquad>()));
    out->connect (vca);
  } else mix.connect (vca);
  lfo.connect (lfoPitch); lfo.connect (lfoFilter); lfo.connect (lfoAmp);
  for (auto* f : { filter, steep }) if (f) lfoFilter.connect (f->detune);
  lfoAmp.connect (trem.gain);
  begin (lfo, t);

  // Oscillator A, with copies of it spread in pitch and stereo
  gainA.connect (mix);
  const int n = voicesIn (p);
  const bool wide = uses (p, { "width" }) && p.is ("oscAShape", "pulse");
  for (int i = 0; i < n; i++) {
    auto& o = addOsc ('A', start, t);
    o.pos = n == 1 ? 0 : (double) i / (n - 1) * 2 - 1;
    uni.push_back (&o);
    Node* from = o.o;
    if (wide) { // a pulse whose width can move: a saw less the same saw a little later. Its width is how much later
      auto& late = ctx.make<DelayLine> (.1);
      auto &less = gain (-1), &out = gain();
      from->connect (less).connect (out); from->connect (late).connect (out);
      lates.push_back (&late); wides.push_back (&out);
      from = &out;
    }
    if (n > 1) from->connect (ctx.make<Panner> (o.pos * p["width"])).connect (gainA); else from->connect (gainA);
  }
  if (p["oscBLevel"] > 0 || p["fm"] > 0 || uses (p, { "levelB", "fm", "from oscB" })) {
    oscB = addOsc ('B', start, t).o;
    gainB = &gain(); fm = &gain();
    oscB->connect (*gainB).connect (mix);
    oscB->connect (*fm);
    for (auto* o : uni) fm->connect (o->o->frequency);
  }
  if (p["sub"] > 0) addOsc ('S', start, t).o->connect (*(gainS = &gain())).connect (mix);
  if (p["noise"] > 0 || uses (p, { "noise" })) {
    auto& s = ctx.make<Tape> (noiseOf (ctx.rate, patch->noise == "pink"));
    s.setLoop (true);
    if (patch->tracked) s.rate.set (std::clamp (std::exp2 ((note_ - 60) / 12), .05, 16.));
    gainN = &gain();
    s.connect (*gainN).connect (mix);
    begin (s, t, chance (hand, t, note_) * 2);
  }
  set (patch, true);
  if (start != freq) { slid = start; glideTo (note_, t); }

  amp = std::make_unique<Env> (vca.gain, Env::Shape { p["attack"], p["decay"], p["sustain"], .25 * std::pow (velocity / 127, 1.5) }, t);
  if (filter) {
    const Env::Shape e { p["fAttack"], p["fDecay"], p["fSustain"], p["fAmount"] * 1200 * (1 - p["fVel"] + p["fVel"] * velocity / 127), (note_ - 60) * 100 * p["keyTrack"] };
    fenv = std::make_unique<Env> (filter->detune, e, t);
    if (steep) {
      auto& sweep = ctx.make<Constant> (0);
      begin (sweep, t);
      sweep.connect (steep->detune);
      fenv2 = std::make_unique<Env> (sweep.offset, e, t);
    }
  }
  for (auto& o : oscs) pitches.push_back (&o->o->detune);
  if (! cablesOf (p).empty()) cables = std::make_unique<Cables> (*this, note_, velocity, t, slid);
}

double SynthVoice::ratio (char kind) const {
  const auto& p = patch->p;
  if (kind == 'S') return .5;
  return kind == 'A' ? std::exp2 (p["oscAOct"] + p["oscASemi"] / 12) : std::exp2 (p["oscBOct"] + p["oscBSemi"] / 12);
}
SynthVoice::Osc& SynthVoice::addOsc (char kind, double hz, double t) {
  auto& o = ctx.make<Oscillator> (Periodic::Shape::sine, hz * ratio (kind));
  lfoPitch.connect (o.detune);
  begin (o, t);
  oscs.push_back (std::make_unique<Osc> (Osc { &o, kind }));
  return *oscs.back();
}

std::optional<double> SynthVoice::span (std::string_view to) const {
  if (to == "pitch" || to == "pitchB") return 2400;
  if (to == "width") return .45;
  if (to == "levelA" || to == "levelB" || to == "noise") return 1;
  if (to == "fm") return 8;
  if (to == "cutoff") return 7200;
  if (to == "resonance") return 24;
  return Tone::span (to);
}
Tone::Ends SynthVoice::reached (std::string_view to) {
  Ends out;
  if (to == "pitch") for (auto& o : oscs) out.emplace_back (&o->o->detune, 1);
  else if (to == "pitchB") { if (oscB) out.emplace_back (&oscB->detune, 1); }
  else if (to == "width") for (auto* d : lates) out.emplace_back (&d->time, 1 / (freq * ratio ('A')));
  else if (to == "levelA") out.emplace_back (&gainA.gain, .7 / std::sqrt ((double) uni.size()));
  else if (to == "levelB") { if (gainB) out.emplace_back (&gainB->gain, .7); }
  else if (to == "noise") { if (gainN) out.emplace_back (&gainN->gain, 1); }
  else if (to == "fm") { if (fm) out.emplace_back (&fm->gain, freq); }
  else if (to == "cutoff") { for (auto* f : { filter, steep }) if (f) out.emplace_back (&f->detune, 1); }
  else if (to == "resonance") { if (filter) out.emplace_back (&filter->q, patch->p.is ("filterType", "bandpass") ? .5 : 1); }
  else return Tone::reached (to);
  return out;
}

void SynthVoice::bend (double most, double t) { if (most > bent) { bent = most; if (cables) cables->recalm (t); } }

/* Sends the settings to a new note, or changes to one that sounds. */
void SynthVoice::set (const PatchPtr& to, bool first) {
  const Gather gather (ctx, blocks);
  if (! first && cables) cables->brace (to); // before anything moves
  const PatchPtr old = patch;
  patch = to;
  const auto& p = patch->p;
  for (auto& x : oscs) {
    auto& o = *x;
    const std::string shape = o.kind == 'S' ? "sine" : p.text (o.kind == 'A' ? "oscAShape" : "oscBShape");
    const double width = o.kind == 'S' ? .5 : p[o.kind == 'A' ? "oscAWidth" : "oscBWidth"];
    if (! lates.empty() && o.kind == 'A') { if (first) o.o->setWave (waveOf (ctx.rate, "sawtooth")); }
    else if (first || o.shape != shape || (shape == "pulse" && o.width != width)) {
      if (first) o.o->setWave (waveOf (ctx.rate, shape, width)); else at ([&o, w = waveOf (ctx.rate, shape, width)] { o.o->setWave (w); });
      o.shape = shape; o.width = width;
    }
    if (first) o.o->frequency.aimed = o.o->frequency.planned(); else turn (o.o->frequency, freq * ratio (o.kind), false);
  }
  const double wide = p["oscAWidth"];
  for (auto* o : uni) turn (o->o->detune, p["oscAFine"] + o->pos * p["spread"], first);
  for (auto* g : wides) turn (g->gain, .5 / std::max (wide, 1 - wide), first); // as loud as the wave without a cable
  for (auto* d : lates) turn (d->time, wide / (freq * ratio ('A')), first);
  turn (gainA.gain, p["oscALevel"] * loudness (p.text ("oscAShape")) / std::sqrt ((double) uni.size()), first);
  if (oscB) {
    turn (oscB->detune, p["oscBFine"], first);
    turn (gainB->gain, p["oscBLevel"] * loudness (p.text ("oscBShape")), first);
    turn (fm->gain, p["fm"] * freq, first);
  }
  if (gainS) turn (gainS->gain, p["sub"], first);
  if (gainN) turn (gainN->gain, p["noise"], first);
  if (filter) {
    const auto& kind = p.text ("filterType");
    const bool band = kind == "bandpass";
    const auto type = band ? Biquad::Type::bandpass : kind == "highpass" ? Biquad::Type::highpass : Biquad::Type::lowpass;
    const auto change = [this, type] { for (auto* f : { filter, steep }) if (f) f->setType (type); };
    if (first) change(); else if (! old->p.is ("filterType", kind)) at (change);
    turn (filter->frequency, p["cutoff"], first);
    turn (filter->q, band ? .5 + p["resonance"] * .5 : p["resonance"] + (steep ? 2.33 : 0), first); // two stages this far apart are flat together
    if (steep) { turn (steep->frequency, p["cutoff"], first); turn (steep->q, band ? .7 : -5.33, first); }
  }
  if (wave != p.text ("lfoShape")) {
    wave = p.text ("lfoShape");
    if (first) lfo.setWave (waveOf (ctx.rate, wave)); else at ([this, w = waveOf (ctx.rate, wave)] { lfo.setWave (w); });
  }
  turn (lfo.frequency, p["lfoRate"], first);
  turn (lfoPitch.gain, p["lfoPitch"], first);
  turn (lfoFilter.gain, p["lfoFilter"] * 1200, first);
  turn (lfoAmp.gain, p["lfoAmp"] / 2, first);
  turn (trem.gain, 1 - p["lfoAmp"] / 2, first);
  if (first) return;
  if (cables) cables->set (patch); else if (! cablesOf (p).empty()) cables = std::make_unique<Cables> (*this, pitch, velocity, t0);
}

void SynthVoice::glideTo (double to, double t) {
  const Gather gather (ctx, blocks);
  const double from = freq, tau = std::max (patch->p["glide"], .001) / 4;
  pitch = to; note = (int) to; freq = hzOf (to);
  if (cables) cables->glide (to, t, from); // first, so that it is safe when the pitch moves
  const auto slide = [&] (Param& x, double v) { x.toward (v, t, tau); x.aimed = v; };
  for (auto& o : oscs) { o->o->frequency.cancel (t); slide (o->o->frequency, freq * ratio (o->kind)); }
  if (fm) slide (fm->gain, patch->p["fm"] * freq);
  for (auto* d : lates) slide (d->time, patch->p["oscAWidth"] / (freq * ratio ('A')));
}

/* `cents` and `lift` are what oscillator B does to the cutoff and the resonance with the settings `p`, on the way there from `was`, and `reach`
   gives the least and the most that the other cables add. `from` is a pitch from which the note slides. */
double SynthVoice::calm (const Settings& p, const Settings& was, double cents, double lift, const Cables::Reaches& reach, std::optional<double> slides) {
  if (! filter || (cents == 0 && lift == 0)) return 1;
  using Two = std::array<double, 2>;
  const double from = slides.value_or (freq), rate = ctx.rate;
  const bool band = p.is ("filterType", "bandpass"), high_ = p.is ("filterType", "highpass"), two = p.is ("slope", "24");
  const auto sum = [] (std::initializer_list<Two> all) { Two out { 0, 0 }; for (const auto& x : all) { out[0] += x[0]; out[1] += x[1]; } return out; };
  const auto both = [&] (std::string_view id) { return std::max (p[id], was[id]); };
  const auto swing = [] (double v) { return Two { -v, v }; };
  const auto way = [] (double v) { return Two { std::min (0., v), std::max (0., v) }; };
  const auto tune = [] (const Settings& x) { return 1200 * x["oscBOct"] + 100 * x["oscBSemi"] + x["oscBFine"]; };
  const auto wide = sum ({ reach ("cutoff"), way (fenv->peak), { fenv->base, fenv->base }, swing (both ("lfoFilter") * 1200), way (1200 * std::log2 (was["cutoff"] / p["cutoff"])) });
  const auto high = sum ({ reach ("pitch"), reach ("pitchB"), swing (both ("lfoPitch") + bent * 100), way (tune (was) - tune (p)) });
  const double low = std::min (from, freq) * std::exp2 ((tune (p) + high[0]) / 1200), top = std::max (from, freq) * std::exp2 ((tune (p) + high[1]) / 1200);
  const double mid = std::sqrt (low * top), half = 600 * std::log2 (top / low);
  const double loud = both ("resonance") + reach ("resonance")[1], q = band ? .5 + loud * .5 : loud + (two ? 2.33 : 0);
  struct Pass { double q, lift; };
  std::vector<Pass> stages { { q, band ? lift / 2 : lift } };
  if (two) stages.push_back ({ band ? .7 : -5.33, 0 });
  const auto& shape = p.text ("oscBShape");
  /* What counts most is how fast the swing is next to the cutoff, so this goes through all that the two can be to each other, and through the
     pitches meanwhile: some are in step with the sample rate, which helps or harms. */
  const auto list = [&] {
    std::vector<Swing> out;
    const double begins = wide[0] - half - 50, all = wide[1] + half + 50 - begins;
    const int n = (int) std::min (240., std::ceil (all / 10));
    const auto add = [&] (double hz, double cutoff) { for (const auto& x : stages) out.push_back ({ rate, std::min (hz, rate * .49), shape, p["cutoff"] * std::exp2 (cutoff / 1200), cents, x.q, x.lift, band, high_ }); };
    for (int i = 0; i <= n; i++) {
      const double at = begins + all * i / n, least = std::min (half, std::max (-half, wide[0] - at)), up = least + (std::min (half, std::max (least, wide[1] - at)) - least) * std::fmod (i * .618, 1);
      add (mid * std::exp2 (up / 1200), at + up);
    }
    for (int k = (int) std::ceil (rate / top); k <= std::min (24., rate / low); k++) for (const double at : { 0., .5, 1. }) add (rate / k, wide[0] + (wide[1] - wide[0]) * at);
    return out;
  };
  std::string key = shape + p.text ("filterType") + (two ? "24" : "12");
  for (const double x : { rate, p["cutoff"], cents, lift, q, wide[0], wide[1], low, top }) key.append (reinterpret_cast<const char*> (&x), sizeof x);
  return calmShare (key, list, cents, stages[0].lift, q, band, wide[1] - wide[0] + 2 * half > 200);
}

} // namespace daw::inst
