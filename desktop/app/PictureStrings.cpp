/* The pictures of the String Model: the string with what plays it, how long each harmonic rings, the body, and the knobs of the chosen instrument. As
   src/strings-view.js of the Chrome version. */
#include "../engine/instruments/StringModel.h"
#include "Effects.h"
#include "Synths.h"

#include <deque>

namespace ui {

using namespace pic;
using namespace daw::edit;
using G = daw::Glass;
using Model = daw::inst::StringModel;

namespace {

inline const Colour STRING { 0xffffe9b0 }, PLAY { 0xffffd84d }, PICKUP { 0xff6fd3ff }, RING { 0xff74e0a8 }, DAMP { 0xffff9a8f }, BODY { 0xffffa552 }, FINGER { 0xffd9a2ff }, HOLE { 0xff0c0b12 };
constexpr double PI = juce::MathConstants<double>::pi;
double position (double v, double min, double max) { return std::log (v / min) / std::log (max / min); } // on a dial that goes by ratios
double along (double x, double min, double max) { return min * std::pow (max / min, std::clamp (x, 0., 1.)); }
juce::Path rounded (double x, double y, double w, double h, double r) { juce::Path p; p.addRoundedRectangle ((float) x, (float) y, (float) w, (float) h, (float) r); return p; }

// ---------- the string
class StringPicture : public Picture {
public:
  explicit StringPicture (Voicing& s) : Picture (s, "The string") {
    points ({
      { "Pickup", PICKUP, Point::Look::ring, "pickup", {}, [this] { return std::pair (across (fx["pickup"]), REST + .21); }, [] (double x, double) { return Changes { { "pickup", place (x) } }; }, [this] { return fx.is ("listen", "pickup"); }, true },
      { "Where and how hard it is played", PLAY, Point::Look::dot, "position", "force", [this] { return std::pair (across (fx["position"]), height()); },
        [] (double x, double y) { return Changes { { "position", place (x) }, { "force", std::clamp ((REST - .1 - y) / (HIGH - .1), 0., 1.) } }; }, {}, true } });
    sync();
  }
  /* The newest note tells how its string stands, about 70 times a second. */
  void measure (double) override {
    const float since = scope.value (0);
    const bool sounds = scope.value (2) > 0;
    if (! sounds || since < before) { if (! trail.empty()) moved = true; trail.clear(); size = .02; }
    before = sounds ? since : 1e9f;
    if (! sounds || scope.furthest (1) <= 0) return;
    const int n = std::min (scope.fresh(), Scope::LONG) / G::STEP * G::STEP;
    const auto* all = scope.last (G::earL, std::max (1, n));
    for (int at = 0; at < n; at += G::STEP) {
      const auto* x = all + at;
      if (std::all_of (x, x + Model::SHAPE, [] (float v) { return v == 0; })) continue;
      auto& s = trail.emplace_back(); std::copy_n (x, Model::SHAPE, s.begin());
      if (trail.size() > 7) trail.pop_front();
      moved = true;
    }
  }
  void draw (Pen& p) override {
    const double W = p.W, T = p.H, y0 = REST * T, a = LEFT * W, b = RIGHT * W, x = across (fx["position"]) * W, y = height() * T, force = fx["force"];
    const bool fretted = fx.is ("kind", "fretted");
    // what it is stretched over
    if (fretted || fx.is ("kind", "sitar")) {
      p.box (white (0x0b), a, y0 - T * .1, (b - a) * .72, T * .2);
      for (int i = 1; i <= 19; i++) {
        const auto fret = [&] (int k) { return a + (b - a) * (1 - std::exp2 (-k / 12.)); };
        const double f = fret (i);
        if (f > a + (b - a) * .72) break;
        p.box (white (0x26), f, y0 - T * .1, 1.5, T * .2);
        if (i == 3 || i == 5 || i == 7 || i == 9 || i == 12 || i == 15) p.dot (white (0x26), (f + fret (i - 1)) / 2, y0 + T * .055, 2.2);
      }
    }
    if (const double mute = fx["mute"]; fretted && mute > 0) {
      const double wide = (b - a) * (.04 + .16 * mute);
      p.fill (DAMP.withAlpha ((float) (.15 + .3 * mute)), rounded (b - wide, y0 - T * .15, wide, T * .3, 9));
      p.words ("Palm", b - wide / 2, y0 + T * .15 + 13, DAMP, Pen::middle);
    }
    if (const double h = fx["harmonic"]; fretted && h > 0) { const double f = a + (b - a) / (std::round (h) + 1); p.dot (FINGER, f, y0 - 6, 6); p.words ("Finger", f, y0 - 18, FINGER, Pen::middle); }
    p.box (GREY, a - 4, y0 - T * .11, 4, T * .22);
    juce::Path bridge; bridge.addTriangle ((float) b - 3, (float) y0, (float) b + 9, (float) (y0 + T * .13), (float) b - 9, (float) (y0 + T * .13)); p.fill (GREY, bridge);
    p.words ("Nut", a, T - 8, GREY, Pen::middle); p.words ("Bridge", b - 4, T - 8, GREY, Pen::middle);
    if (fx.is ("listen", "pickup")) {
      const double at = across (fx["pickup"]) * W; const bool right = at > W * .8;
      const auto box = rounded (at - 8, y0 + T * .13, 16, T * .16, 4);
      p.fill (HOLE, box); p.line (PICKUP, 1.5, box);
      p.words ("Pickup", at + (right ? -13 : 13), y0 + T * .27, PICKUP, right ? Pen::right : Pen::left);
    }
    // the string, or the strings of a note
    if (! trail.empty()) {
      double top = 0; for (const float v : trail.back()) top = std::max (top, (double) std::abs (v));
      size = std::max ({ size * .995, top, .004 });
      const double k = T * .34 / std::max (size, .35 * size + .01);
      for (size_t j = 0; j < trail.size(); j++) {
        const bool last = j + 1 == trail.size();
        juce::Path line; for (size_t i = 0; i < trail[j].size(); i++) trace (line, { (float) (a + (b - a) * (double) i / (double) (trail[j].size() - 1)), (float) (y0 - trail[j][i] * k) });
        p.line (STRING.withAlpha (last ? 1.f : .08f + .3f * (float) j / (float) trail.size()), last ? 2.4 : 1.4, line);
      }
    } else {
      const int many = juce::roundToInt (fx["strings"]);
      for (int i = 0; i < many; i++) { const double at = y0 + (i - (many - 1) / 2.) * (many > 1 ? 4 : 0); p.line (STRING, 2, a, at, b, at); }
    }
    // what plays it
    if (fx.is ("exciter", "pluck")) { if (trail.empty()) { juce::Path s; s.startNewSubPath ((float) a, (float) y0); s.lineTo ((float) x, (float) y); s.lineTo ((float) b, (float) y0); p.line (PLAY, 1.5, s, { 5, 4 }); } }
    else if (fx.is ("exciter", "bow")) { p.line (PLAY, 3, x - 12, T * .1, x + 5, T * .9); p.line (PLAY.withAlpha (.7f), 1, x - 17, T * .1, x, T * .9); }
    else if (fx.is ("exciter", "hammer")) { p.line (PLAY, 2.5, x, y, x, 6); p.fill (PLAY.withAlpha ((float) (.35 + .5 * fx["hardness"])), rounded (x - 10, y - 5, 20, 17, 7)); }
    else if (fx.is ("exciter", "magnet")) for (const double r : { 14, 24, 34 }) { juce::Path arc; const auto R = (float) (r * (.6 + force * .6)); arc.addCentredArc ((float) x, (float) y, R, R, 0, (float) (PI * .7), (float) (PI * 1.3), true); p.line (PLAY, 1.5, arc, { 2, 4 }); }
    else {
      juce::Path s; int64_t n = 5;
      for (int i = 0; i <= 90; i++) { n = n * 16807 % 2147483647; trace (s, { (float) (a + (b - a) * i / 90), (float) (y0 - ((double) n / 1073741823.5 - 1) * T * .22 * (.3 + force)) }); }
      p.line (PLAY.withAlpha (.8f), 1, s);
    }
    const bool right = x > W * .66;
    p.words (fx.say ("position") + " from the bridge, force " + fx.say ("force"), x + (right ? -16 : 16), std::max (13., y - 9), PLAY, right ? Pen::right : Pen::left);
  }
private:
  static constexpr double LEFT = .045, RIGHT = .955, REST = .56, HIGH = .4; // where the string begins and ends, and how far it can be pulled, in parts of the picture
  static double across (double v) { return RIGHT - v * (RIGHT - LEFT); }
  static double place (double x) { return std::clamp ((RIGHT - x) / (RIGHT - LEFT), .02, .5); }
  double height() const { return REST - .1 - fx["force"] * (HIGH - .1); }
  std::deque<std::array<float, Model::SHAPE>> trail;
  double size = .02;
  float before = 1e9f;
};

// ---------- how long each harmonic rings
class RingPicture : public Picture {
public:
  explicit RingPicture (Voicing& s) : Picture (s, "How long each harmonic rings"), most (daw::inst::stretched (1, PICK)) {
    deaf = true;
    points ({
      { "Ring", RING, Point::Look::dot, {}, "ring", [this] { return std::pair (across (1), down (fx["ring"])); }, [] (double, double y) { return Changes { { "ring", seconds (y) } }; } },
      { "Damping and stiffness", DAMP, Point::Look::dot, "stiff", "damp", [this] { const double k = daw::inst::stretched (fx["stiff"], PICK); return std::pair (across (k), down (lasts (k))); },
        [this] (double x, double y) {
          const double k = std::clamp ((x - LEFT) / (.98 - LEFT) * WIDE + .4, (double) PICK, most), ring = fx["ring"];
          double lo = 0, hi = 1; for (int i = 0; i < 24; i++) { const double m = (lo + hi) / 2; if (daw::inst::stretched (m, PICK) < k) lo = m; else hi = m; }
          const double rate = (60 / std::min (seconds (y), ring * .995) - 60 / ring) / std::max (1e-6, share (F0 * k) - share (F0));
          return Changes { { "stiff", k <= PICK * 1.0002 ? 0 : lo }, { "damp", std::clamp (std::log (std::max (rate, 3.) / 3) / std::log (1000.), 0., 1.) } };
        }, {}, false, true } });
    sync();
  }
  void draw (Pen& p) override {
    const double W = p.W, T = p.H, w = std::max (3., W / WIDE * .5), position_ = fx["position"], hard = fx["hardness"], stiff = fx["stiff"];
    for (const auto& [t, words] : { std::pair (.1, "0.1 s"), std::pair (1., "1 s"), std::pair (10., "10 s") }) { const double y = std::round (down (t) * T); p.box (white (0x17), 0, y, W, 1); p.words (words, W - 6, y - 4, GREY, Pen::right); }
    for (int n = 1; n <= COUNT; n++) {
      const double k = daw::inst::stretched (stiff, n), x = across (k) * W, y = down (lasts (k)) * T;
      const double loud = fx.is ("exciter", "noise") ? .8 : std::pow (std::abs (std::sin (n * PI * position_)), .7) * (.35 + .65 * std::pow (hard, n / 12.));
      if (x > W) break;
      p.box (white (0x2b), across (n) * W - .5, FLOOR * T, 1, 5); // where it would be on a string without stiffness
      p.box (RING.withAlpha ((float) (.16 + .84 * std::clamp (loud, 0., 1.))), x - w / 2, y, w, FLOOR * T - y);
    }
    juce::Path line; for (double k = 1; k <= WIDE; k += .25) trace (line, { (float) (across (k) * W), (float) (down (lasts (k)) * T) });
    p.line (white (0xa0), 1.5, line);
    const auto ring = "Ring " + fx.say ("ring"), rest = "Damping " + fx.say ("damp") + ", stiffness " + fx.say ("stiff");
    const auto f = font (11.5f, Weight::bold);
    const bool both = textWidth (f, ring) + textWidth (f, rest) + 30 < W;
    p.words (ring, 8, 14, RING); p.words (rest, W - 6, both ? 14 : 28, DAMP, Pen::right);
    for (const int n : { 1, 4, 8, 12, 16, 20 }) p.words (juce::String (n), across (n) * W, T - 6, GREY, Pen::middle);
  }
private:
  static constexpr double RATE = 48000, F0 = 261.63, LEFT = .03, WIDE = 27, TOP = .13, FLOOR = .87;
  static constexpr int COUNT = 20, PICK = 8;
  static double across (double k) { return LEFT + (k - .4) / WIDE * (.98 - LEFT); }
  static double down (double t) { return FLOOR - position (std::clamp (t, .02, 40.), .02, 40) * (FLOOR - TOP); }
  static double seconds (double y) { return along ((FLOOR - y) / (FLOOR - TOP), .02, 40); }
  static double share (double f) { return (1 - std::cos (2 * PI * f / RATE)) / (1 - std::cos (2 * PI * 4000 / RATE)); }
  double lasts (double k) const { return 60 / (60 / fx["ring"] + 3 * std::pow (1000, fx["damp"]) * (share (F0 * k) - share (F0))); }
  const double most;
};

// ---------- the body
class BodyPicture : public Picture {
public:
  explicit BodyPicture (Voicing& s) : Picture (s, "Body") {
    deaf = true;
    for (int i = 0; i < 160; i++) hz.push_back (LOW * std::exp (i / 159. * SPAN_));
    points ({ { "Body size and amount", WHITE, Point::Look::dot, "bodySize", "bodyMix", [this] { return std::pair (across (fx["bodySize"]), down (fx["bodyMix"])); },
      [] (double x, double y) { return Changes { { "bodySize", along ((.92 - x) / .84, .4, 2.5) }, { "bodyMix", std::clamp ((.84 - y) / .62, 0., 1.) } }; }, [this] { return ! fx.is ("body", "none"); }, true } });
    sync();
  }
  void synced() override {
    const auto now = std::tuple (fx.p.text ("body"), fx["bodySize"], fx["bodyRing"]);
    if (now != had) { had = now; curve = daw::inst::bodyCurve (std::get<0> (now), std::get<1> (now), std::get<2> (now), hz); }
  }
  void draw (Pen& p) override {
    const double W = p.W, T = p.H;
    for (const double f : { 100, 1000, 5000 }) { const double x = std::log (f / LOW) / SPAN_ * W; p.box (white (0x17), std::round (x), 0, 1, T); p.words (hertz (f), x + 4, T - 6, GREY); }
    if (fx.is ("body", "none")) { p.words ("Only the string", W / 2, T / 2, GREY, Pen::middle); return; }
    juce::Path line; for (size_t i = 0; i < curve.size(); i++) trace (line, { (float) ((double) i / 159 * W), (float) (std::clamp (.5 - curve[i] / 62 - .12, .02, .98) * T) });
    auto under = line; under.lineTo ((float) W, (float) T); under.lineTo (0, (float) T); under.closeSubPath();
    p.fill (BODY.withAlpha ((float) (.1 + .45 * fx["bodyMix"])), under); p.line (BODY, 2, line);
    const double x = across (fx["bodySize"]) * W; const bool right = x > W * .5;
    p.words ("Size " + fx.say ("bodySize") + ", " + fx.say ("bodyMix"), x + (right ? -14 : 14), down (fx["bodyMix"]) * T + 4, WHITE, right ? Pen::right : Pen::left);
  }
private:
  static constexpr double LOW = 50, SPAN_ = 5.298317366548036; // up to 10 kHz
  static double across (double v) { return .92 - position (v, .4, 2.5) * .84; } // a large body is low, so to the left
  static double down (double v) { return .84 - v * .62; }
  std::vector<double> hz, curve;
  std::tuple<std::string, double, double> had { "?", 0, 0 };
};

}

std::unique_ptr<Picture> stringPicture (Voicing& s) { return std::make_unique<StringPicture> (s); }
std::unique_ptr<Picture> ringPicture (Voicing& s) { return std::make_unique<RingPicture> (s); }
std::unique_ptr<Picture> bodyPicture (Voicing& s) { return std::make_unique<BodyPicture> (s); }

// ---------- the knobs that only one of its instruments has
void OwnKnobs::sync() {
  if (const auto now = fx.p.text ("kind"); now != kind) {
    kind = now; knobs.clear();
    for (const auto& f : settingsOf (fx.type, fx.params())) if (f.group == "Instrument" && f.options.empty()) {
      const auto id = f.id, lane = "snd." + fx.type + "." + id;
      auto k = std::make_unique<Knob> (f.dial, Handle { [this, id] { return fx.value (id); }, [this, id] (double v) { fx.turn ({ { id, v } }, id); },
        [this, lane] { return ! fx.host.pen().could (fx.strip, lane); }, [this, name = str (f.label)] { fx.host.say (name + " follows its automation."); } });
      addAndMakeVisible (*k);
      knobs.emplace_back (id, std::move (k));
    }
    resized();
  }
  for (const auto& k : knobs) k.second->sync();
}
void OwnKnobs::resized() {
  const int n = (int) knobs.size();
  if (! n || getWidth() < 20) return;
  const int most = std::max (1, getWidth() / 54), columns = n == 4 && most >= 2 && most < 4 ? 2 : std::min (n, most), rows = (n + columns - 1) / columns;
  const int wide = std::min (84, getWidth() / columns), high = std::min (82, (getHeight() - 4) / rows);
  for (int i = 0; i < n; i++) { auto& k = *knobs[(size_t) i].second; k.dial = std::clamp (high - 34, 22, 42); k.setBounds (i % columns * wide, 6 + i / columns * high, wide, high); }
}
Knob* OwnKnobs::find (const std::string& id) const { for (const auto& k : knobs) if (k.first == id) return k.second.get(); return nullptr; }

} // namespace ui
