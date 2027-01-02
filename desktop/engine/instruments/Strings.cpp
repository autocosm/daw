/* String Model: guitars, basses, bowed strings, pianos, sitars and strings that nobody could build: src/strings.js. The string itself is in StringModel.cpp. Here
   are what a note is made of, and what all notes of a track share: the body, and strings that nobody plays but that ring along.

   Bodies and those extra strings answer in the same way to everything, so each is worked out once, as a short recording of its answer to a click, and the sound
   is convolved with it (what is called commuted synthesis when it is done before the string). */
#include "StringModel.h"
#include "Synth.h"

#include <algorithm>
#include <mutex>
#include <numbers>

namespace daw::inst {

namespace {
  constexpr double PI = std::numbers::pi, LOUD = .2, ALONG = 5; // how loud a note is, and the seconds that the other strings ring on

  // ---------- bodies
  struct Mode { double hz, seconds, level; }; // `seconds` until it is 60 dB down
  struct Body { std::vector<Mode> modes; double from, to; int many; double seconds; std::function<double (double)> level; }; // the lowest resonances, and the crowd above them
  const std::map<std::string, Body, std::less<>>& bodies() {
    const auto slope = [] (double high, double at, double by) { return [=] (double f) { return high * std::pow (at / f, by); }; };
    const auto hill = [] (double high, double at, double wide, double base) { return [=] (double f) { return high * (base + std::exp (-std::pow (std::log2 (f / at) / wide, 2))); }; };
    static const std::map<std::string, Body, std::less<>> all {
      { "guitar", { { { 102, .34, 1 }, { 204, .24, 1.1 }, { 286, .16, .6 }, { 392, .14, .5 }, { 540, .1, .4 } }, 600, 7500, 60, .11, slope (.42, 700, .45) } },
      { "jumbo", { { { 88, .4, 1.15 }, { 172, .28, 1.1 }, { 235, .2, .8 }, { 340, .15, .5 } }, 420, 9500, 70, .12, slope (.4, 700, .28) } },
      { "violin", { { { 274, .12, .9 }, { 452, .09, 1 }, { 540, .09, 1.1 }, { 820, .06, .5 } }, 950, 9000, 60, .045, hill (.5, 2600, .9, .35) } },
      { "cello", { { { 98, .2, .9 }, { 184, .16, 1.1 }, { 219, .16, 1 }, { 345, .1, .6 } }, 420, 6000, 60, .07, hill (.45, 1300, 1.1, .3) } },
      { "piano", { { { 62, .4, .5 }, { 96, .4, .7 }, { 141, .36, .7 }, { 187, .3, .7 } }, 220, 8000, 90, .24, slope (.42, 900, .4) } },
      { "banjo", { { { 295, .16, .9 }, { 470, .15, 1 }, { 640, .14, .9 }, { 860, .12, .9 }, { 1130, .1, .7 } }, 1300, 8000, 40, .06, hill (.5, 2400, 1.2, .3) } },
      { "gourd", { { { 128, .2, .8 }, { 262, .16, 1 }, { 505, .12, 1 }, { 890, .09, .9 }, { 1480, .07, .8 } }, 1700, 8000, 40, .06, slope (.42, 1700, .3) } },
      { "harp", { { { 142, .3, .8 }, { 246, .24, 1 }, { 395, .18, .8 }, { 620, .14, .6 } }, 760, 7000, 50, .13, slope (.4, 900, .5) } },
      { "metal", { { { 188, 1.6, 1 }, { 317, 1.4, .9 }, { 512, 1.2, .8 }, { 829, 1, .7 }, { 1290, .8, .6 }, { 1977, .6, .5 } }, 2300, 9000, 24, .4, [] (double) { return .25; } } } };
    return all;
  }
  const std::vector<int>& tuning (const std::string& name) {
    static const std::map<std::string, std::vector<int>> all { { "fifths", { 0, 7, 12, 19, 24, 31 } }, { "octaves", { 0, 12, 24, 36 } }, { "major", { 0, 2, 4, 5, 7, 9, 11, 12, 14, 16, 19 } }, { "minor", { 0, 2, 3, 5, 7, 8, 10, 12, 14, 15, 19 } },
      { "raga", { 0, 1, 4, 5, 7, 8, 11, 12, 13, 16, 19 } }, { "all", { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 } } };
    const auto it = all.find (name);
    return it == all.end() ? all.at ("fifths") : it->second;
  }
  struct Luck { int64_t seed; double operator()() { seed = seed * 16807 % 2147483647; return (double) seed / 2147483647; } };
  /* All resonances of a body. */
  std::vector<Mode> modesOf (const Body& b, double size, double ring) {
    Luck luck { 97 };
    std::vector<Mode> out;
    for (const auto& m : b.modes) out.push_back ({ m.hz / size, m.seconds * ring, m.level * .5 });
    for (int i = 0; i < b.many; i++) {
      const double f = b.from * std::pow (b.to / b.from, (i + luck() * .9) / b.many), high = b.level (f) * (.55 + .9 * luck());
      out.push_back ({ f / size, b.seconds * ring * std::pow (b.from / f, .35), luck() > .5 ? high : -high });
    }
    return out;
  }

  /* What was worked out last is kept, for all tracks. */
  SamplePtr keep (const std::string& key, const std::function<std::shared_ptr<Sample>()>& make) {
    static std::mutex lock;
    static std::vector<std::pair<std::string, SamplePtr>> made;
    const auto find = [&] { return std::ranges::find (made, key, &std::pair<std::string, SamplePtr>::first); };
    { const std::scoped_lock held (lock); if (const auto it = find(); it != made.end()) return it->second; }
    auto x = make();
    double sum = 0; // as loud as what goes in, if that had all frequencies alike
    for (const auto& side : x->sides) for (const double v : side) sum += v * v / 2;
    const double g = 1 / std::sqrt (sum > 0 ? sum : 1);
    for (auto& side : x->sides) for (auto& v : side) v = (float) (v * g);
    const std::scoped_lock held (lock);
    if (const auto it = find(); it != made.end()) return it->second;
    if (made.size() > 16) made.erase (made.begin());
    made.emplace_back (key, x);
    return x;
  }
  std::string keyOf (std::initializer_list<std::string> parts) { std::string out; for (const auto& x : parts) out += x + ","; return out; }

  SamplePtr bodySound (double rate, const std::string& kind, double size, double ring) {
    return keep (keyOf ({ "body", kind, std::to_string (size), std::to_string (ring), std::to_string (rate) }), [&] {
      auto modes = modesOf (bodies().at (kind), size, ring);
      std::erase_if (modes, [&] (const Mode& m) { return m.hz >= rate * .45; });
      double most = 0; for (const auto& m : modes) most = std::max (most, m.seconds);
      const int n = (int) std::ceil (rate * std::clamp (most * .8, .05, 3.));
      auto out = std::make_shared<Sample>();
      out->rate = rate; out->sides.assign (2, std::vector<float> ((size_t) n));
      Luck luck { 5 };
      for (size_t i = 0; i < modes.size(); i++) for (auto& d : out->sides) {
        const auto& m = modes[i];
        const double w = 2 * PI * m.hz / rate, k = std::pow (10., -3 / m.seconds / rate), a = 2 * k * std::cos (w), kk = k * k, turn = i > 3 ? (luck() - .5) * 2.2 : 0; // the crowd is not the same on both sides
        const double high = std::pow (std::sqrt (m.hz / 300), .6);
        double y1 = std::sin (turn - w) / k, y2 = std::sin (turn - 2 * w) / kk;
        const int last = std::min (n, (int) std::ceil (m.seconds * 1.3 * rate));
        for (int j = 0; j < last; j++) { const double y = a * y1 - kk * y2; y2 = y1; y1 = y; d[(size_t) j] = (float) (d[(size_t) j] + y * m.level * high); }
      }
      for (auto& d : out->sides) for (int j = 0; j < 200 && j < n; j++) d[(size_t) (n - 1 - j)] = (float) (d[(size_t) (n - 1 - j)] * (j / 200.));
      return out;
    });
  }
  /* Strings that nobody plays: what they answer to a click. */
  SamplePtr alongSound (double rate, const std::string& tune, int root) {
    return keep (keyOf ({ "along", tune, std::to_string (root), std::to_string (rate) }), [&] {
      const int n = (int) (rate * ALONG);
      auto out = std::make_shared<Sample>();
      out->rate = rate; out->sides.assign (2, std::vector<float> ((size_t) n));
      const auto& steps = tuning (tune);
      for (size_t i = 0; i < steps.size(); i++) {
        const double total = rate / hzOf (48 + root + steps[i]), side = steps.size() > 1 ? (double) i / (double) (steps.size() - 1) : .5, L = std::cos (side * PI / 2), R = std::sin (side * PI / 2);
        const double whole = std::floor (total - 1), frac = total - .5 - whole, k = (1 - frac) / (1 + frac), fall = std::pow (10., -3 * total / rate / 4.2);
        std::vector<float> line ((size_t) whole);
        double old = 0, x1 = 0, y1 = 0;
        size_t at = 0;
        for (size_t j = 0; j < (size_t) n; j++) {
          const double x = line[at], y = k * (x - y1) + x1; // the part of a sample that it is late
          x1 = x; y1 = y;
          const double soft = (y + old) / 2; old = y;
          line[at] = (float) (soft * fall + (j < 6 ? .4 : 0));
          out->sides[0][j] = (float) (out->sides[0][j] + x * L); out->sides[1][j] = (float) (out->sides[1][j] + x * R);
          if (++at == line.size()) at = 0;
        }
      }
      for (auto& d : out->sides) for (int j = 0; j < 4000; j++) d[(size_t) (n - 1 - j)] = (float) (d[(size_t) (n - 1 - j)] * (j / 4000.));
      return out;
    });
  }

  /* What all notes of a track go through: the body, and beside it the strings that ring along. */
  class Box {
  public:
    Box (Hand& h, Node& to) : input (h.ctx.make<Gain>()), hand (h), out (to), dry (h.ctx.make<Gain>()), wet (h.ctx.make<Gain> (0)), along (h.ctx.make<Gain> (0)) { input.connect (dry).connect (out); }
    void apply (const Settings& p) {
      const auto to = [&] (Param& x, double v) { hand.aim (x, v, .02); };
      const bool none = p.is ("body", "none") || ! bodies().contains (p.text ("body")), has = ! none && p["bodyMix"] > 0, rings = p["along"] > 0;
      if (has && ! body) room (body, wet);
      if (rings && ! strings) room (strings, along);
      const double mix = none ? 0 : p["bodyMix"];
      to (dry.gain, 1 - .85 * mix); to (wet.gain, mix * 1.1); to (along.gain, p["along"] * .5);
      const auto short_ = [] (double v) { return std::floor (v * 100 + .5) / 100; };
      if (has) if (auto x = bodySound (hand.ctx.rate, p.text ("body"), short_ (p["bodySize"]), short_ (p["bodyRing"])); x != bodyNow) { bodyNow = x; body->change (x); }
      if (rings) if (auto x = alongSound (hand.ctx.rate, p.text ("alongTune"), (int) std::floor (p["alongRoot"] + .5)); x != alongNow) { alongNow = x; strings->change (x); }
    }
    Gain& input;
  private:
    void room (std::unique_ptr<fx::Rooms>& which, Gain& into) { which = std::make_unique<fx::Rooms> (hand, false); input.connect (which->input); which->output.connect (into).connect (out); }
    Hand& hand;
    Node& out;
    Gain &dry, &wet, &along;
    std::unique_ptr<fx::Rooms> body, strings;
    SamplePtr bodyNow, alongNow;
  };

  // ---------- a note
  constexpr size_t LIVE[] { StringModel::position, StringModel::force, StringModel::scrape, StringModel::ring, StringModel::keyRing, StringModel::damp, StringModel::stiff, StringModel::tension, StringModel::spread, StringModel::couple,
    StringModel::release, StringModel::pickup, StringModel::mute, StringModel::slap, StringModel::vibDepth, StringModel::vibRate, StringModel::vibDelay, StringModel::tremolo, StringModel::knock, StringModel::bounce, StringModel::lift,
    StringModel::buzz, StringModel::slide, StringModel::slideTime, StringModel::drum };
  template <class T> T pick (const std::string& word, std::initializer_list<std::pair<const char*, T>> all) { for (const auto& [name, x] : all) if (word == name) return x; return all.begin()->second; }

  class StringNote final : public Tone {
  public:
    StringNote (Hand& h, Node& where, PatchPtr with, double note_, double velocity_, double t, std::optional<double> fromFreq, const std::shared_ptr<Lamp>& lamp) : Tone (h, where, std::move (with), note_, velocity_, t) {
      const auto& p = patch->p;
      const double start = p["glide"] > .001 && fromFreq ? *fromFreq : freq, lowest = std::min (start, freq) * ratio();
      begin (lfo, t);
      using M = StringModel;
      const M::Start o { pick<M::Exciter> (p.text ("exciter"), { { "pluck", M::Exciter::pluck }, { "hammer", M::Exciter::hammer }, { "bow", M::Exciter::bow }, { "magnet", M::Exciter::magnet }, { "noise", M::Exciter::noise } }),
        pick<M::Kind> (p.text ("kind"), { { "fretted", M::Kind::fretted }, { "bowed", M::Kind::bowed }, { "keys", M::Kind::keys }, { "sitar", M::Kind::sitar }, { "raw", M::Kind::raw } }),
        p["strings"], p.is ("pair", "octave"), p["width"], p["hardness"], p["velTone"], std::clamp ((int) std::floor (p["harmonic"] + .5), 0, 4), p.is ("listen", "pickup"), std::clamp (velocity / 127, .01, 1.), chance (hand, t, note_),
        std::max (8., lowest / (p.is ("mono", "true") ? 8 : 2.5)), p["attack"] };
      kind = o.kind;
      const Env::Shape quick { o.exciter == M::Exciter::bow ? .002 : p["attack"], p["decay"], p["sustain"], LOUD };
      const double early = quick.a > .003 ? 0 : .0022; // open by the time the pick lets go
      string = &ctx.make<StringNode> (o, lamp);
      string->connect (vca);
      (*string)[M::gate].setAt (1, t);
      auto& hz = (*string)[M::freq]; hz.set (start * ratio()); hz.aimed = start * ratio();
      pitches.push_back (&(*string)[M::detune]);
      set (true);
      if (start != freq) { slid = start; glideTo (note_, t); }
      amp = std::make_unique<Env> (vca.gain, quick, std::max (0., t - early));
      cables = std::make_unique<Cables> (*this, note_, velocity, t, slid);
    }
    void release (double t) override { Tone::release (t); close (t); }
    void kill (double t) override { Tone::kill (t); close (t); }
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
      auto& hz = (*string)[StringModel::freq];
      hz.cancel (t); hz.toward (freq * ratio(), t, std::max (patch->p["glide"], .001) / 4); hz.aimed = freq * ratio();
      if (cables) cables->glide (to, t);
    }
    std::vector<Cable> links (const Settings& p) const override {
      std::vector<Cable> out;
      if (p["lfoPitch"] != 0) out.push_back ({ "lfoPitch", "lfo1", "pitch", 0, p["lfoPitch"] });
      if (p["lfoAmp"] != 0) out.push_back ({ "lfoAmp", "lfo1", "trem", 0, p["lfoAmp"] / 2 });
      return out;
    }
    std::optional<double> span (std::string_view to) const override {
      if (to == "pitch") return 2400;
      if (to == "position" || to == "pickup") return .4;
      if (to == "force" || to == "damp" || to == "stiff" || to == "trem") return 1;
      if (to == "own") return kind == StringModel::Kind::bowed ? 16 : kind == StringModel::Kind::keys ? 20 : 1;
      return Tone::span (to);
    }
    Ends reached (std::string_view to) override {
      const auto at = [&] (size_t i) { return Ends { { &(*string)[i], 1 } }; };
      if (to == "pitch") return at (StringModel::detune);
      if (to == "position") return at (StringModel::position);
      if (to == "force") return at (StringModel::force);
      if (to == "damp") return at (StringModel::damp);
      if (to == "stiff") return at (StringModel::stiff);
      if (to == "pickup") return at (StringModel::pickup);
      if (to == "own") { using K = StringModel::Kind; return at (kind == K::fretted ? StringModel::mute : kind == K::bowed ? StringModel::tremolo : kind == K::keys ? StringModel::bounce : kind == K::sitar ? StringModel::buzz : StringModel::drum); }
      if (to == "trem") return { { &trem.gain, 1 } };
      return Tone::reached (to);
    }
  private:
    double ratio() const { return std::exp2 (patch->p["oct"] + patch->p["semi"] / 12); }
    void close (double t) { auto& gate = (*string)[StringModel::gate]; gate.cancel (t); gate.setAt (0, t); gate.setAt (-1, ends); }
    void set (bool first) {
      const auto& p = patch->p;
      for (const auto i : LIVE) turn ((*string)[i], p[StringModel::NAMES[i]], first);
      if (! first) turn ((*string)[StringModel::freq], freq * ratio(), false);
      turn ((*string)[StringModel::detune], p["fine"], first);
      if (wave != p.text ("lfoShape")) {
        wave = p.text ("lfoShape");
        if (first) lfo.setWave (waveOf (ctx.rate, wave)); else at ([this, w = waveOf (ctx.rate, wave)] { lfo.setWave (w); });
      }
      turn (lfo.frequency, p["lfoRate"], first);
      turn (trem.gain, 1 - p["lfoAmp"] / 2, first);
    }
    StringNode* string = nullptr;
    StringModel::Kind kind;
    std::string wave;
  };

  class Strings final : public Synth {
  public:
    explicit Strings (Hand& h) : Synth (h, Schema::source ("strings")), box (h, effects.input) {}
    void apply (std::string_view id) override { Synth::apply (id); box.apply (p); }
    void show (Glass::Now& now) noexcept override {
      Synth::show (now);
      if (! lamp->fresh) return;
      lamp->fresh = false; now.ear[0] = lamp->shape.data(); now.values[1] = 1;
    }
  protected:
    std::shared_ptr<Tone> voice (const PatchPtr& with, double note, double velocity, double t, std::optional<double> from) override {
      const auto& s = with->p;
      if (s.is ("kind", "fretted") && s["strum"] > 0 && ! s.is ("mono", "true")) { // the notes of a chord one after the other
        if (std::abs (t - chord.t) < .004) chord.n++; else chord = { t, 0 };
        t += std::min (chord.n, 7) * s["strum"];
      }
      return born<StringNote> (hand, box.input, with, note, velocity, t, from, lamp);
    }
  private:
    Box box;
    struct { double t = -1; int n = 0; } chord;
    const std::shared_ptr<Lamp> lamp = std::make_shared<Lamp>();
  };
}

std::unique_ptr<Instrument> makeStrings (Hand& h) { return std::make_unique<Strings> (h); }

std::vector<double> bodyCurve (const std::string& kind, double size, double ring, const std::vector<double>& hz) {
  const auto it = bodies().find (kind);
  std::vector<double> out (hz.size());
  if (it == bodies().end()) return out;
  const auto modes = modesOf (it->second, size, ring);
  for (size_t i = 0; i < hz.size(); i++) {
    double sum = 0;
    for (const auto& m : modes) { const double wide = std::max (2.2 / m.seconds, m.hz * .03); sum += std::pow (m.level * std::pow (std::sqrt (m.hz / 300), .6), 2) / (1 + std::pow ((hz[i] - m.hz) / wide, 2)); }
    out[i] = 10 * std::log10 (sum + 1e-4);
  }
  return out;
}

} // namespace daw::inst
