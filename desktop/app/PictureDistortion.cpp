/* The picture of the distortion, as src/distortion-view.js of the Chrome version. */
#include "Picture.h"

namespace ui {

using namespace pic;
using G = daw::Glass;

namespace {

juce::Point<float> at (double x, double y) { return { (float) x, (float) y }; }

/* - Left, by frequency: what goes into the bend (Tight and Focus) and what is made of it afterwards (Low, Mid, High, Top and the cabinet), over the sound that
     comes in and goes out. On the rails below, what stays clean and what is cut.
   - Right: the bend itself, with Drive and Lean to drag, how far the sound reaches into it now, and the overtones that it adds. */
class DistortionPicture : public Picture {
public:
  explicit DistortionPicture (Subject& s) : Picture (s, "What is shaped before and after the drive by frequency, how the drive bends the wave, and the overtones it adds") {
    const auto bell = [this] (const char* name, Colour hue, const std::string& f, const std::string& g) { return Point { name, hue, Point::Look::dot, f, g, [this, f, g] { return std::pair (xOf (fx[f]) * F, yOf (fx[g])); }, [f, g] (double x, double y) { return Changes { { f, fOf (x / F) }, { g, dbOf (y) } }; } }; };
    const auto cut = [this] (const char* name, Colour hue, const std::string& f, int rail, bool high) { return Point { name, hue, Point::Look::ring, f, {}, [this, f, rail] { return std::pair (std::clamp (xOf (fx[f]) * F, .011, F - .008), RAILS[rail]); }, [f, high] (double x, double) { return Changes { { f, ! high && x <= .013 ? LOW : high && x >= F - .012 ? HIGH : fOf (x / F) } }; } }; };
    points ({ bell ("Focus", BEFORE, "focusFreq", "focus"), bell ("Low", AFTER, "lowFreq", "low"), bell ("Mid", AFTER, "midFreq", "mid"), bell ("High", AFTER, "highFreq", "high"), cut ("Tight", BEFORE, "tight", 0, false), cut ("Top", AFTER, "top", 0, true), cut ("Clean below", CLEAN, "clean", 1, false),
      { "Drive and lean", DRIVE, Point::Look::dot, "lean", "drive", [this] { return std::pair (X0 + (fx["lean"] + 1) / 2 * ACROSS, B1 - fx["drive"] / fx.dial ("drive").max * (B1 - B0)); },
        [this] (double x, double y) { const double lean = (x - X0) / ACROSS * 2 - 1; return Changes { { "lean", std::abs (lean) < .04 ? 0 : lean }, { "drive", (B1 - y) / (B1 - B0) * fx.dial ("drive").max } }; } } });
    for (size_t i = 0; i < 7; i++) list[i].band = (int) i;
    addAndMakeVisible (numbers); numbers.setTopLeftPosition (6, 5);
    sync();
  }
  bool shows (const Field& f) const override { return f.group != "Tone"; } // those are in the picture
  void synced() override {
    const auto c = daw::fx::crunch (fx.p, fx.rate());
    push = c.push; bent = c.bent; heard = -999;
    for (size_t i = 0; i < N; i++) { const double f = fOf ((double) i / (N - 1)); before[i] = c.before (f); after[i] = c.after (f); }
    most = .05; for (size_t i = 0; i < bend.size(); i++) { bend[i] = c.still (std::pow ((double) i / 80 - 1, 3)); most = std::max (most, std::abs (bend[i])); } // quiet sound gets most of the width and the height, or a strong drive would be a plain step
    show();
  }
  void chosen (int i) override { if (i < 7) { pick = i; show(); moved = true; } }
  void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { // how wide Mid is
    if (pick != 2 || (e.eventComponent == this && e.position.x > F * getWidth())) return;
    const auto& q = fx.dial ("midQ");
    put ({ { "midQ", std::clamp (fx["midQ"] * std::exp ((std::abs (w.deltaY) > 0 ? -w.deltaY : w.deltaX) * (e.mods.isShiftDown() ? .05 : .25)), q.min, q.max) } }, "wheel"); sync();
  }
  void measure (double ms) override {
    came.tick (scope, ms); went.tick (scope, ms);
    peak = std::max (scope.peak (G::earL, 1024), scope.peak (G::earR, 1024)) * 8 / push;
    reach = std::max (peak, reach * std::pow (.93, ms / (1000 / 60.)));
    const double level = reach > .002 ? std::min (1., reach) : .25;
    if (const int step = juce::roundToInt (20 * std::log10 (level)); step != heard) { heard = step; overtones (level); }
  }
  void draw (Pen& d) override {
    const double W = d.W, H = d.H, w = std::round (W * F), base = BASE * H; const bool boxed = ! fx.is ("cab", "none"), low = fx["clean"] > LOW;
    { // ---------- by frequency
      juce::Graphics::ScopedSaveState keep (d.g); d.g.reduceClipRegion (0, 0, (int) w, (int) H);
      d.fill (SOUND, d.spectrum (came, fx.rate(), 0, 0, w, base)); d.fill (faint (DRIVE, 0x40), d.spectrum (went, fx.rate(), 0, 0, w, base));
      constexpr int LINES[] { 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
      for (const int f : LINES) d.box (white (0x17), std::round (xOf (f) * w), 0, 1, base);
      for (const int db : { -12, 0, 12 }) d.box (white (db ? 0x14 : 0x45), 0, std::round (yOf (db) * H), w, 1);
      d.box (white (0x30), 0, std::round (base), w, 1);
      {
        juce::Graphics::ScopedSaveState in (d.g); d.g.reduceClipRegion (0, 0, (int) w, (int) base);
        for (const bool first : { false, true }) { juce::Path p; const auto& line = first ? before : after; for (size_t i = 0; i < N; i++) trace (p, at ((double) i / (N - 1) * w, yOf (std::max (line[i], -40.)) * H)); d.line (first ? BEFORE : AFTER, 2.5, p); }
      }
      for (const int f : LINES) d.words (hertz (f), xOf (f) * w + 4, base - 5, GREY);
      d.words ("Before the drive", w - 8, 16, BEFORE, Pen::right); d.words (boxed ? "After it, with cabinet" : "After it", w - 8, 31, AFTER, Pen::right);
      // the rails
      const double r0 = RAILS[0] * H, r1 = RAILS[1] * H, tx = list[4].at().first * W, hx = list[5].at().first * W, cx = list[6].at().first * W, from = std::max (tx, low ? cx : 0);
      d.box (white (0x1c), 0, r0 - 1, w, 2); d.box (white (0x1c), 0, r1 - 1, w, 2);
      d.box (faint (DRIVE, 0xc0), from, r0 - 1.5, std::max (0., hx - from), 3);
      if (low) { d.box (faint (CLEAN, 0x1c), 0, 0, cx, base); d.box (CLEAN, 0, r1 - 1.5, cx, 3); }
      d.words ("Tight " + fx.say ("tight"), tx + 13, r0 + 4, BEFORE);
      d.words (fx["top"] >= HIGH ? "Top open" : "Top " + fx.say ("top"), hx - 13, r0 + 4, AFTER, Pen::right);
      d.words (low ? "Clean below " + fx.say ("clean") : "Clean below: off", cx + 13, r1 + 4, CLEAN);
      for (size_t i = 0; i < 4; i++) { const auto [x, y] = list[i].at(); const double g = fx[list[i].up]; if (g != 0 || (int) i == pick) d.words (list[i].name, std::clamp (x * W, 20., w - 20), y * H + (g < 0 ? 23 : -14), list[i].hue, Pen::middle); }
    }
    // ---------- the bend
    const double X = X0 * W, wide = ACROSS * W, top = B0 * H, tall = (B1 - B0) * H, my = top + tall / 2, mx = X + wide / 2, r = std::cbrt (std::min (1., reach)) * wide / 2;
    d.box (white (0x0b), w, 0, W - w, H); d.box (white (0x30), w, 0, 1, H);
    if (r > 1) d.box (faint (DRIVE, 0x2e), mx - r, top, r * 2, tall);
    d.box (white (0x2a), X, std::round (my), wide, 1); d.box (white (0x2a), std::round (mx), top, 1, tall);
    juce::Path p; for (size_t i = 0; i < bend.size(); i++) trace (p, at (X + (double) i / 160 * wide, my - std::cbrt (bend[i] / most) * tall * .46));
    d.line (WHITE, 2.5, p);
    const auto [dx, dy] = list[7].at();
    d.box (faint (DRIVE, 0x80), dx * W - 1, dy * H, 2, B1 * H - dy * H);
    d.words ("Drive " + fx.say ("drive"), w + 9, H - 6, DRIVE);
    if (fx["lean"] != 0) d.words ("Lean " + fx.say ("lean"), W - 8, H - 6, EVEN, Pen::right);
    if (fx["gate"] > -80 && peak < std::pow (10., fx["gate"] / 20)) d.words ("Gate closed", mx, top - 3, GREY, Pen::middle);
    // ---------- the overtones
    const double foot = T1 * H, high = (T1 - T0) * H, each = (W - w - 16) / LAST;
    for (size_t i = 0; i < LAST; i++) { const double y = std::clamp ((tones[i] + 54) / 54, .012, 1.) * high; d.box (i ? i % 2 ? EVEN : Colour (0xffffd84d) : WHITE, w + 9 + (double) i * each, foot - y, each - 3, y); }
    d.words ("Overtones", w + 9, T0 * H - 3, GREY);
  }

private:
  static constexpr double F = .64, MID = .4, TALL = .31, MOST = 18, BASE = .79, RAILS[] { .86, .95 }, SIDE = .055, B0 = .07, B1 = .56, T0 = .64, T1 = .9, X0 = F + SIDE, ACROSS = 1 - SIDE / 2 - X0; // of the picture. TALL is for MOST decibels
  static constexpr size_t N = 257, LAST = 12; // how many overtones
  static inline const Colour BEFORE { 0xffffa552 }, AFTER { 0xff74bdff }, DRIVE { 0xffff6b5e }, CLEAN { 0xffa5e36a }, EVEN { 0xffd9a2ff };
  static double yOf (double db) { return MID - db / MOST * TALL; }
  static double dbOf (double y) { const double v = (MID - y) / TALL * MOST; return std::abs (v) < .4 ? 0 : v; }
  void show() { const auto& x = list[(size_t) pick]; std::vector<std::string> ids; if (! x.up.empty()) ids.push_back (x.up); ids.push_back (x.across); if (pick == 2) ids.push_back ("midQ"); numbers.show (x.name, x.hue, ids); }
  /* The overtones of a plain wave as loud as the sound is now, in decibels under the loudest. */
  void overtones (double level) {
    constexpr size_t n = 96; constexpr double TURN = 2 * std::numbers::pi;
    std::vector<double> wave (n); for (size_t i = 0; i < n; i++) wave[i] = level * std::sin (((double) i + .5) / n * TURN);
    wave = bent (std::move (wave));
    double top = 1e-9;
    for (size_t k = 0; k < LAST; k++) { double a = 0, b = 0; for (size_t i = 0; i < n; i++) { const double w = (double) (k + 1) * ((double) i + .5) / n * TURN; a += wave[i] * std::cos (w); b += wave[i] * std::sin (w); } tones[k] = std::hypot (a, b); top = std::max (top, tones[k]); }
    for (auto& v : tones) v = 20 * std::log10 (v / top + 1e-6);
  }
  Spectrum came { G::inL, .75 }, went { G::outL, .75 };
  std::array<double, N> before {}, after {}; std::array<double, 161> bend {}; std::array<double, LAST> tones {};
  std::function<std::vector<double> (std::vector<double>)> bent; double push = 1, most = 1, peak = 0, reach = 0; int heard = -999, pick = 0;
  Numbers numbers { fx, [this] (const Changes& c, const std::string& k) { put (c, k); sync(); } };
};

} // namespace

std::unique_ptr<Picture> distortionPicture (Subject& s) { return std::make_unique<DistortionPicture> (s); }

} // namespace ui
