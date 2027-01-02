/* Sampler: recorded instruments: src/sampler.js. What it plays is in Recordings.h.

   A recording that stops while its sound still rings has a loop at its end, brought to an even level. The note takes over the fading there. */
#include "Recordings.h"
#include "Synth.h"

#include <algorithm>
#include <numbers>

namespace daw::inst {

namespace {
  constexpr double PI = std::numbers::pi, LOUD = .95, TOP = 20000, UNDAMPED = 2.5;

  class SampleNote final : public Tone {
  public:
    SampleNote (Hand& h, Node& where, PatchPtr with, const Recordings::Kit& k, const Recordings::Zone& z, const SamplePtr& sound, double note_, double velocity_, double t, std::optional<double> from)
      : Tone (h, where, std::move (with), note_, velocity_, t), kit (k), zone (z), src (ctx.make<Tape> (sound)), filter (ctx.make<Biquad>()), fall (gain()) {
      const auto& p = patch->p;
      const double start = p["glide"] > .001 && from ? *from : freq;
      src.connect (filter).connect (fall).connect (vca);
      pitches = { &src.detune };
      src.rate.set (rateOf (start)); src.rate.aimed = rateOf (start);
      skip = std::clamp (p["start"], 0., sound->duration() * .8);
      speed = rateOf (freq) * std::exp2 ((p["oct"] * 1200 + p["semi"] * 100 + p["fine"] + zone.cents) / 1200);
      begin (lfo, t);
      if (zone.loop) src.setLoop (true, zone.loop->first, zone.loop->second);
      begin (src, t, skip);
      const double lasts = fade (t, p["endless"], sound->duration());
      set (true);
      if (start != freq) { slid = start; glideTo (note_, t); }
      amp = std::make_unique<Env> (vca.gain, Env::Shape { p["attack"], p["decay"], p["sustain"], LOUD * zone.gain * std::pow (velocity / 127, 2 * p["velocity"]) }, p["attack"] > .003 || skip > 0 ? t : std::max (0., t - .0022)); // open by the time the hammer strikes
      cables = std::make_unique<Cables> (*this, note_, velocity, t, slid);
      if (p["keyPan"] > 0) reached ("pan")[0].param->set (std::clamp ((note_ - 60) / 36, -1., 1.) * p["keyPan"]);
      if (lasts < 600) { gone = t + lasts; rest (gone); }
    }
    /* The highest strings of a grand piano have no dampers. */
    void release (double t) override { finish (t, note + 12 * patch->p["oct"] >= kit.free ? std::max (patch->p["release"], UNDAMPED) : patch->p["release"]); }
    double over() const override { return std::min (ends, gone); }
    void tweak (const PatchPtr& to) override {
      const Gather gather (ctx, blocks);
      cables->brace (to);
      patch = to;
      set (false);
      cables->set (patch);
    }
    void glideTo (double to, double t) override {
      const Gather gather (ctx, blocks);
      pitch = to; note = (int) to; freq = hzOf (to);
      src.rate.cancel (t); src.rate.toward (rateOf (freq), t, std::max (patch->p["glide"], .001) / 4); src.rate.aimed = rateOf (freq);
      if (cables) cables->glide (to, t);
    }
    std::vector<Cable> links (const Settings& p) const override {
      std::vector<Cable> out;
      const auto link = [&] (const char* knob, const char* from, const char* to, double span = 1) { if (p[knob] != 0) out.push_back ({ knob, from, to, 0, p[knob] * span }); };
      link ("lfoPitch", "lfo1", "pitch"); link ("lfoFilter", "lfo1", "cutoff", 1200); link ("lfoAmp", "lfo1", "trem", .5); link ("fAmount", "env2", "cutoff", 1200);
      return out;
    }
    std::optional<double> span (std::string_view to) const override {
      if (to == "pitch") return 2400;
      if (to == "cutoff") return 7200;
      if (to == "resonance") return 24;
      if (to == "trem") return 1;
      return Tone::span (to);
    }
    Ends reached (std::string_view to) override {
      if (to == "pitch") return { { &src.detune, 1 } };
      if (to == "cutoff") return { { &filter.detune, 1 } };
      if (to == "resonance") return { { &filter.q, 1 } };
      if (to == "trem") return { { &trem.gain, 1 } };
      return Tone::reached (to);
    }
  private:
    double rateOf (double hz) const { return hz / hzOf (zone.key); }
    /* How the sound dies away. Before its loop the recording does that itself, and `endless` holds against it. Gives the seconds until nothing is left. */
    double fade (double t, double endless, double lasts) {
      if (! zone.loop) return (lasts - skip) / speed;
      const double wait = std::max (0., zone.loop->first - skip) / speed, lift = zone.fall * endless * wait * speed / 20, slope = zone.fall * (1 - endless) * speed; // decibels a second
      auto& g = fall.gain;
      if (lift > .005) { g.setAt (1, t); g.expTo (std::pow (10., lift), t + wait); g.setAt (std::pow (10., lift), t + wait); }
      if (slope > .02) g.toward (0, t + wait, 20 / std::numbers::ln10 / slope);
      return slope > .02 ? wait + 70 / slope : FOREVER;
    }
    void set (bool first) {
      const auto& p = patch->p;
      const bool moves = p["fAmount"] != 0 || p["lfoFilter"] != 0 || uses (p, { "cutoff" });
      turn (src.detune, p["oct"] * 1200 + p["semi"] * 100 + p["fine"] + zone.cents, first);
      const double bright = p["cutoff"] * std::exp2 (-5 * p["fVel"] * (1 - velocity / 127));
      turn (filter.frequency, p["cutoff"] >= TOP && p["fVel"] == 0 && ! moves ? ctx.rate / 2 : std::min (bright, ctx.rate / 2), first); // there, all of it passes
      turn (filter.q, p["resonance"], first);
      if (wave != p.text ("lfoShape")) {
        wave = p.text ("lfoShape");
        if (first) lfo.setWave (waveOf (ctx.rate, wave)); else at ([this, w = waveOf (ctx.rate, wave)] { lfo.setWave (w); });
      }
      turn (lfo.frequency, p["lfoRate"], first);
      turn (trem.gain, 1 - p["lfoAmp"] / 2, first);
    }
    const Recordings::Kit& kit;
    const Recordings::Zone& zone;
    Tape& src;
    Biquad& filter;
    Gain& fall;
    double skip = 0, speed = 1, gone = FOREVER;
    std::string wave;
  };

  /* What all notes of a track go through: stereo width, low cut, tremolo. */
  class Desk {
  public:
    Desk (Hand& h, Node& out) : input (h.ctx.make<Gain>()), hand (h), ctx (h.ctx), cut (ctx.make<Biquad> (Biquad::Type::highpass, 0, -3)) {
      input.sides (2);
      auto &apart = ctx.make<Splitter>(), &again = ctx.make<Splitter>();
      auto &join = ctx.make<Merger>(), &last = ctx.make<Merger>();
      for (auto*& g : own) g = &ctx.make<Gain>();
      for (auto*& g : other) g = &ctx.make<Gain> (0);
      for (auto*& g : trem) g = &ctx.make<Gain>();
      input.connect (apart);
      for (int i = 0; i < 2; i++) { apart.connect (*own[i], i); apart.connect (*other[i], i); own[i]->connect (join, 0, i); other[i]->connect (join, 0, 1 - i); }
      join.connect (cut).connect (again);
      for (int i = 0; i < 2; i++) { again.connect (*trem[i], i); trem[i]->connect (last, 0, i); }
      last.connect (out);
    }
    void apply (const Settings& p, int sides, const fx::Clock& clock) {
      const auto to = [&] (Param& x, double v) { hand.aim (x, v, .02); };
      const double width = sides > 1 ? p["width"] : 1, late = p["tremPan"] * PI, d = p["tremolo"] / 2;
      for (int i = 0; i < 2; i++) { to (own[i]->gain, (1 + width) / 2); to (other[i]->gain, (1 - width) / 2); to (trem[i]->gain, 1 - d); }
      to (cut.frequency, p["lowCut"] > 20.5 ? p["lowCut"] : 0);
      if (d > 0 && ! depth) swing (p["tremRate"], clock);
      if (depth) { to (depth->gain, d); to (same->gain, d * std::cos (late)); to (behind->gain, d * std::sin (late)); for (auto* w : waves) to (w->frequency, p["tremRate"]); }
    }
    Gain& input;
  private:
    /* The waves stand where they would be if they had always run through the song, so that parts recorded at different times join. */
    void swing (double rate, const fx::Clock& clock) {
      const double t = ctx.now(), turn = 2 * PI * rate * (clock.pos + t);
      depth = &ctx.make<Gain> (0); same = &ctx.make<Gain> (1); behind = &ctx.make<Gain> (0); // left: a sine. Right: the same, later by up to half a turn, which is a mix of a sine and a cosine
      depth->connect (trem[0]->gain); same->connect (trem[1]->gain); behind->connect (trem[1]->gain);
      for (int i = 0; i < 2; i++) {
        const double at = turn + (i ? PI / 2 : 0);
        auto& w = *(waves[i] = &ctx.make<Oscillator> (std::make_shared<const Periodic> (ctx.rate, std::vector { 0.f, (float) std::sin (at) }, std::vector { 0.f, (float) std::cos (at) }, false), rate));
        w.frequency.aimed = rate;
        if (i == 0) { w.connect (*depth); w.connect (*same); } else w.connect (*behind);
        w.start (t);
      }
    }
    Hand& hand;
    Context& ctx;
    Biquad& cut;
    Gain *own[2], *other[2], *trem[2], *depth = nullptr, *same = nullptr, *behind = nullptr;
    Oscillator* waves[2] { nullptr, nullptr };
  };

  class Sampler final : public Synth {
  public:
    explicit Sampler (Hand& h) : Synth (h, Schema::source ("sampler")), desk (h, effects.input), all (Recordings::current()) { most = 40; } // a piano with its pedal down
    void apply (std::string_view id) override { Synth::apply (id); desk.apply (p, Recordings::kit (p.text ("instrument")).sides, clock); }
  protected:
    std::shared_ptr<Tone> voice (const PatchPtr& with, double note, double velocity, double t, std::optional<double> from) override {
      const auto& s = with->p;
      const auto& kit = Recordings::kit (s.text ("instrument"));
      const auto* zone = all->zone (kit, note + 12 * s["oct"] + s["semi"], layerAt (kit, s, velocity));
      const auto sound = zone ? all->sample (*zone) : nullptr;
      return sound ? born<SampleNote> (hand, desk.input, with, kit, *zone, sound, note, velocity, t, from) : nullptr;
    }
  private:
    Desk desk;
    const std::shared_ptr<const Recordings> all;
  };
}

int layerAt (const Recordings::Kit& kit, const Settings& p, double velocity) { return kit.layerOf (std::clamp (84 + (velocity - 84) * p["velTone"] + p["touch"] * 63, 1., 127.)); }

std::unique_ptr<Instrument> makeSampler (Hand& h) { return std::make_unique<Sampler> (h); }

} // namespace daw::inst
