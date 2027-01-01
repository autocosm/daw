/* The picture of Phase Control, as src/phase-view.js of the Chrome version. */
#include "../engine/effects/Compare.h"
#include "Picture.h"

namespace ui {

using namespace pic;
using G = daw::Glass;

namespace {

juce::Point<float> at (double x, double y) { return { (float) x, (float) y }; }
/* From red, for opposites, over yellow to green, for the same. */
Colour good (double c) { const double x = std::abs (std::clamp (c, -1., 1.)); return Colour (0xffffd84d).interpolatedWith (c < 0 ? Colour (0xffff5d5d) : Colour (0xff5fe08a), (float) x); }

struct Line : juce::Component { // a line of text beside the picture
  void say (const juce::String& s) { if (s == text) return; text = s; setVisible (s.isNotEmpty()); repaint(); }
  void paint (juce::Graphics& g) override { g.setColour (findColour (ui::on, true)); g.setFont (font (12)); g.drawFittedText (text, getLocalBounds(), juce::Justification::centredLeft, 1, .8f); }
  juce::String text;
};

/* - Left, by frequency: how far the two sounds are apart, as dots, and the curve by which this one is turned, with points to drag. Below it, how well they go
     together in each part of the spectrum.
   - Middle, over time: both waves at the last hit, and how much earlier or later this one comes, to drag.
   - Right: the two sounds against each other. A line upwards is the same in both, one across is the opposite. */
class PhasePicture : public Picture {
public:
  explicit PhasePicture (Subject& s) : Picture (s, "How far the two sounds are apart at each frequency, their waves over time, and one against the other"),
    hear ("Hear", { "Stereo", "Mono", "Side" }, [this] { return fx.listening() == "mono" ? 1 : fx.listening() == "side" ? 2 : 0; }, [this] (int i) { fx.listen (i == 1 ? "mono" : i == 2 ? "side" : ""); hear.sync(); moved = true; }) {
    std::vector<Point> p;
    for (int n = 1; n <= 4; n++) {
      const auto k = std::to_string (n);
      p.push_back ({ "Turn " + juce::String (n), HUES[n - 1], Point::Look::badge, "freq" + k, "turn" + k, [this, k] { return std::pair (xOf (fx["freq" + k]) * F, std::clamp (yOf (fx["turn" + k]), .06, .86)); }, [k] (double x, double y) { return Changes { { "freq" + k, fOf (x / F) }, { "turn" + k, turnOf (y) } }; } });
      p.back().face = juce::String (n); p.back().band = n;
    }
    p.push_back ({ "Rotate", TURN, Point::Look::ring, {}, "rotate", [this] { return std::pair (.011, yOf (fx["rotate"])); }, [] (double, double y) { return Changes { { "rotate", turnOf (y) } }; } });
    p.push_back ({ "Mono below", MONO, Point::Look::ring, "mono", {}, [this] { return std::pair (std::max (.034, xOf (fx["mono"]) * F), .78); }, [] (double x, double) { return Changes { { "mono", x <= .034 ? LOW : fOf (x / F) } }; } });
    p.push_back ({ "Time", TIME, Point::Look::dot, "delay", {}, [this] { return std::pair (tx (fx["delay"]), FLOOR - .02); }, [] (double x, double) { return Changes { { "delay", msOf (x) } }; } });
    points (std::move (p));
    above.row ({ { &time, 104 }, { &all, 112 } }); above.row ({ { &hear, hear.wide() } }); above.row ({ { &held, 0 } });
    time.onClick = [this] { align (false); }; all.onClick = [this] { align (true); };
    addAndMakeVisible (numbers); numbers.setTopLeftPosition (22, 5);
    sync();
  }
  bool shows (const Field& f) const override { return f.group != "Turns by frequency"; } // those are in the picture
  juce::Component* head() override { return &above; }
  int headTall (int) override { return above.tall(); }
  void told() override { time.say (finding && finding->kind == 1, share()); all.say (finding && finding->kind == 2, share()); }
  void synced() override {
    Json e = fx.data(); e["type"] = fx.type; e["id"] = fx.id; e["on"] = fx.on();
    late = (int) daw::Effect::from (e).latency (fx.rate());
    held.say (late ? "Takes " + juce::String (juce::roundToInt (late / fx.rate() * 1000)) + " ms. The other tracks wait for it." : juce::String());
    other = fx.track (fx.data().value ("key", std::string()));
    hear.sync(); show();
  }
  void chosen (int i) override { if (i < 4) { pick = i; show(); place(); moved = true; } }
  bool picked (const Point& p) const override { return p.band == pick + 1; }
  void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { // how wide a turn is
    if (pick < 1 || pick > 2 || (e.eventComponent == this && e.position.x > F * getWidth())) return;
    const auto q = "q" + std::to_string (pick + 1);
    put ({ { q, std::clamp (fx[q] * std::exp ((std::abs (w.deltaY) > 0 ? -w.deltaY : w.deltaX) * (e.mods.isShiftDown() ? .05 : .25)), fx.dial (q).min, fx.dial (q).max) } }, "wheel"); sync();
  }

  void measure (double ms) override { // some twenty times a second
    if ((since += ms) < 45) return;
    const double gone = std::min (1., since / 350); since = 0;
    const auto *a = sound (0), *b = sound (1);
    loud = std::min (power (a, SIZE), power (b, SIZE));
    sums.fade ((float) (1 - gone));
    if (loud > 1e-9) daw::fx::compare (a, b, (size_t) SIZE, sums);
    seen = daw::fx::togetherness (sums, fx.rate());
    double c = 0, x = 0, y = 0; for (const auto& s : seen) { c += s.c; x += s.a; y += s.b; }
    whole = x * y > 1e-12 ? c / std::sqrt (x * y) : 0;
    // the waves around the last hit: a new one when it is about as loud as the one on show
    const int half = juce::roundToInt (SHOWN / 2 * fx.rate()); float peak = 0; int spot = 0;
    for (int i = SIZE / 2; i < SIZE - half * 2; i++) if (const float v = std::abs (b[i]); v > peak) { peak = v; spot = i; }
    hit *= .93f;
    if (peak > 1e-4f && peak > hit) { hit = peak; waves[0].assign (a + spot - half, a + spot + half); waves[1].assign (b + spot - half, b + spot + half); }
  }

  void draw (Pen& d) override {
    const double W = d.W, H = d.H, w = std::round (W * F), t0 = w, t1 = std::round (W * (F + T)), base = FLOOR * H; const bool live = loud > 1e-9;
    const Colour hues[] { other ? WHITE : Colour (0xff6fd3ff), other ? Colour (0xffa8a3bf) : Colour (0xffff9a8f) };
    { // ---------- by frequency
      juce::Graphics::ScopedSaveState keep (d.g); d.g.reduceClipRegion (0, 0, (int) w, (int) H);
      constexpr int LINES[] { 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
      for (const int f : LINES) d.box (white (0x17), std::round (xOf (f) * w), 0, 1, base);
      for (const int deg : { -180, -90, 0, 90, 180 }) d.box (white (deg ? 0x17 : 0x50), 0, std::round (yOf (deg) * H), w, 1);
      d.box (Colour (0x125fe08a), 0, yOf (60) * H, w, (yOf (-60) - yOf (60)) * H); // where they help each other
      const bool low = fx["mono"] > LOW; const double edge_ = xOf (fx["mono"]) * w;
      if (low) { d.box (faint (MONO, 0x1e), 0, 0, edge_, base); d.box (faint (MONO, 0x90), std::round (edge_), 0, 1, base); }
      if (live) {
        double top = 0; for (const auto& s : seen) top = std::max (top, std::sqrt (s.a * s.b));
        for (const auto& s : seen) {
          const double x = xOf (s.f) * w, strong = std::sqrt (s.a * s.b), db = 10 * std::log10 (strong / std::max (top, 1e-30) + 1e-9);
          if (db < -55 || strong <= 0) continue;
          const double same = s.c / strong, sure = std::hypot (s.c, s.s) / strong, deg = std::atan2 (s.s, s.c) * 180 / std::numbers::pi, clear = std::clamp ((db + 55) / 40, 0., 1.), each = w / daw::fx::SIXTHS; const auto hue = good (same);
          d.box (hue.withAlpha ((float) (.15 + .85 * clear)), x - each / 2, base + 5, each - 1, H - base - 9);
          if (const double a = std::clamp ((sure - .25) / .5, 0., 1.) * (.25 + .75 * clear); a > .01) d.dot (hue.withAlpha ((float) a), x, std::clamp (yOf (deg), .02, .88) * H, 2 + 2.6 * clear); // only where there is anything to compare
        }
      } else d.box (white (0x14), 0, base + 5, w, H - base - 9);
      juce::Path p; double was = 1e9;
      for (double x = 0; x <= w; x += 2) { // round the clock: what leaves at the top comes back at the bottom
        double deg = std::remainder (daw::fx::phaseTurn (fx.p, fOf (x / w)), 360); if (deg >= 180) deg -= 360;
        const auto to = at (x, yOf (deg) * H);
        if (was < 1e8 && std::abs (deg - was) > 180) p.startNewSubPath (to); else trace (p, to);
        was = deg;
      }
      d.line (TURN, 2.5, p);
      for (const int f : LINES) d.words (hertz (f), xOf (f) * w + 4, base - 5, GREY);
      for (const int deg : { 180, 90, 0, -90, -180 }) d.words ((deg > 0 ? "+" : "") + number (deg, 0) + "°"_u, w - 6, yOf (deg) * H + (deg == 180 ? 13 : -4), GREY, Pen::right);
      if (low) d.words ("Mono below " + fx.say ("mono"), edge_ + 13, .78 * H + 4, MONO);
    }
    { // ---------- over time
      const double tw = t1 - t0, zero = H * .42, tall = H * .27, rail = (FLOOR - .02) * H;
      d.box (white (0x0b), t0, 0, tw, H); d.box (white (0x30), t0, 0, 1, H); d.box (white (0x30), t1, 0, 1, H);
      d.box (white (0x17), t0, std::round (zero), tw, 1); d.box (white (0x17), std::round (t0 + tw / 2), 34, 1, H * .72 - 34);
      juce::Graphics::ScopedSaveState keep (d.g); d.g.reduceClipRegion ((int) t0 + 1, 0, (int) tw - 1, (int) H);
      for (const size_t k : { 1u, 0u }) if (const auto& x = waves[k]; ! x.empty()) {
        float top = 1e-5f; for (const float v : x) top = std::max (top, std::abs (v));
        juce::Path p; for (double i = 0; i <= tw; i++) trace (p, at (t0 + i, zero - x[std::min (x.size() - 1, (size_t) (i / tw * (double) x.size()))] / top * tall));
        d.line (hues[k].withAlpha (live ? 1.f : .45f), 1.8, p);
      }
      d.box (white (0x40), tx (-30) * W, rail, (tx (30) - tx (-30)) * W, 1);
      for (const int v : { -20, -10, -5, -1, 0, 1, 5, 10, 20 }) d.box (v ? white (0x50) : WHITE, std::round (tx (v) * W), rail - (v ? 3 : 6), 1, v ? 7 : 13);
      const double delay = fx["delay"], dx = tx (delay) * W, zx = tx (0) * W;
      d.box (TIME, std::min (dx, zx), rail - 1, std::abs (dx - zx), 3);
      d.words (delay != 0 ? fx.say ("delay") : juce::String ("On time"), t0 + 9, 17, TIME);
      if (delay != 0) { const double m = std::abs (delay) * .343; d.words ((delay < 0 ? "Earlier, " : "Later, ") + juce::String (m * 3.281, 1) + " ft or " + (m < 1 ? juce::String (juce::roundToInt (m * 100)) + " cm" : juce::String (m, 1) + " m"), t0 + 9, 33, GREY); }
      d.words ("Earlier", t0 + 9, rail - 13, GREY); d.words ("Later", t1 - 9, rail - 13, GREY, Pen::right);
    }
    // ---------- one against the other
    const double cx = (t1 + W) / 2, cy = H * .43, R = std::min ((W - t1) / 2 - 12, H * .37);
    juce::Path net;
    for (const auto& [a, b] : { std::pair (at (0, -1), at (1, 0)), std::pair (at (1, 0), at (0, 1)), std::pair (at (0, 1), at (-1, 0)), std::pair (at (-1, 0), at (0, -1)), std::pair (at (0, -1), at (0, 1)), std::pair (at (-1, 0), at (1, 0)), std::pair (at (-.5, -.5), at (.5, .5)), std::pair (at (.5, -.5), at (-.5, .5)) }) { net.startNewSubPath (a); net.lineTo (b); }
    net.applyTransform (juce::AffineTransform::scale ((float) R).translated ((float) cx, (float) cy)); d.line (white (0x22), 1, net);
    if (live) {
      constexpr int n = 1400; const auto *a = sound (0) + SIZE - n, *b = sound (1) + SIZE - n; float ta = 1e-4f, tb = 1e-4f;
      for (int i = 0; i < n; i++) { ta = std::max (ta, std::abs (a[i])); tb = std::max (tb, std::abs (b[i])); }
      if (! other) ta = tb = std::max (ta, tb); // two tracks are rarely equally loud, and that is not what this is about
      juce::RectangleList<float> dots; dots.ensureStorageAllocated (n);
      for (int i = 0; i < n; i++) { const double l = a[i] / ta, r = b[i] / tb; dots.addWithoutMerging ({ (float) (cx + (r - l) / 2 * R - .8), (float) (cy - (l + r) / 2 * R - .8), 1.6f, 1.6f }); }
      d.g.setColour (good (whole).withAlpha (.7f * d.bright)); d.g.fillRectList (dots);
    }
    d.words (other ? "This" : "L", t1 + 9, 17, hues[0]); d.words (other ? str (other->name).substring (0, 14) : juce::String ("R"), W - 9, 17, hues[1], Pen::right);
    const double mx = t1 + 14, mw = W - 14 - mx, my = FLOOR * H - 2, x = mx + (whole + 1) / 2 * mw;
    d.box (white (0x2a), mx, my, mw, 5); d.box (white (0x70), std::round (mx + mw / 2), my - 3, 1, 11);
    if (live) { d.box (good (whole), std::min (x, mx + mw / 2), my, std::abs (x - mx - mw / 2), 5); d.dot (good (whole), x, my + 2.5, 5); }
    d.words (number (-1, 0), mx, my + 18, GREY); d.words ("+1", mx + mw, my + 18, GREY, Pen::right);
    d.words (live ? "Correlation " + (whole >= 0 ? juce::String ("+") : "−"_u) + juce::String (std::abs (whole), 2) : juce::String ("Correlation"), cx, my - 9, live ? good (whole) : GREY, Pen::middle);
    if (! fx.listening().empty()) d.words (fx.listening() == "mono" ? "You hear it in mono" : "You hear only the sides", cx, 33, WHITE, Pen::middle);
  }

private:
  static constexpr double F = .5, T = .25, MID = .46, TALL = .36, FLOOR = .9, SHOWN = .008; // of the picture, TALL for 180 degrees; seconds of wave
  static constexpr int SIZE = 8192, FAR = 16384, LOOKS = 12; // samples at a time to draw and to find something, and how often it looks for that
  static inline const Colour TURN { 0xffffd84d }, TIME { 0xff55dcc7 }, MONO { 0xffbba5ff }, HUES[] { Colour (0xffff7b7b), Colour (0xffffa552), Colour (0xffa5e36a), Colour (0xff74bdff) };
  static double yOf (double deg) { return MID - deg / 180 * TALL; }
  static double turnOf (double y) { const double v = (MID - y) / TALL * 180; return std::abs (v) < 4 ? 0 : v; }
  /* Time to the right is later. The scale is wider around the middle, where a hair matters. */
  static double tx (double ms) { return F + T * (.5 + std::copysign (std::sqrt (std::abs (ms) / 30), ms) * .46); }
  static double msOf (double x) { const double v = ((x - F) / T - .5) / .46, k = std::min (1., std::abs (v)), out = std::copysign (k * k * 30, v); return std::abs (out) < .02 ? 0 : out; }
  static double power (const float* x, int n) { double sum = 0; for (int i = 0; i < n; i += 4) sum += (double) x[i] * x[i]; return sum * 4 / n; }
  const float* sound (int k) const { return scope.last (k ? G::earR : G::earL, SIZE); } // the two that are compared, as they come out
  void show() { const auto k = std::to_string (pick + 1); numbers.show ({}, HUES[pick], { "turn" + k, "freq" + k, "q" + k }); }

  /* Listens for a few seconds and then sets what brings the two together. */
  void align (bool turns) {
    if (finding && finding->kind == (turns ? 2 : 1)) { finding.reset(); told(); return; }
    if (! other && ! fx.is ("place", "left") && ! fx.is ("place", "right")) { put ({ { "place", "right" } }, once ("place")); sync(); } // one side has to move
    struct Work { daw::fx::Sums sums { (size_t) FAR * 2 }; double wait = 0; bool any = false; std::vector<float> own = std::vector<float> ((size_t) FAR); };
    auto work = std::make_shared<Work>();
    find ({ turns ? 2 : 1, 0, 0, [this, work] (double ms) {
      if ((work->wait += ms) < 260) return work->any;
      work->wait = 0;
      const bool right = fx.is ("place", "right"); const auto *l = scope.last (G::inL, FAR + late), *r = scope.last (G::inR, FAR + late), *to = other ? scope.last (G::earR, FAR) : right ? l : r; // this one as it came in, as late as it goes out
      const float a = other ? fx.is ("place", "left") ? 1.f : right ? 0.f : .5f : right ? 0.f : 1.f, b = other ? fx.is ("place", "left") ? 0.f : right ? 1.f : fx.is ("place", "side") ? -.5f : .5f : right ? 1.f : 0.f;
      for (size_t i = 0; i < (size_t) FAR; i++) work->own[i] = l[i] * a + r[i] * b;
      work->any = power (work->own.data(), FAR) > 1e-8 && power (to, FAR) > 1e-8;
      if (work->any) daw::fx::compare (work->own.data(), to, (size_t) FAR, work->sums);
      return work->any;
    }, [this, work, turns] {
      const auto s = daw::fx::solve (work->sums, fx.rate());
      if (! s || s->alike < .3) { fx.host.say ("Too little in common with " + (other ? str (other->name) : juce::String ("the other side")) + ". Nothing was changed."); return; }
      Changes c { { "delay", s->delay }, { "flip", s->flip ? "on" : "off" } };
      if (turns) { for (const auto* k : { "rotate", "turn1", "turn2", "turn3", "turn4" }) c.emplace_back (k, 0); for (const auto& [k, v] : s->fit()) { std::erase_if (c, [&] (const auto& x) { return x.first == k; }); c.emplace_back (k, v); } }
      put (c, once ("align")); sync();
      fx.host.say ((s->delay != 0 ? fx.say ("delay") : juce::String ("Same time")) + (s->flip ? ", flipped" : "") + (turns ? ", phase matched" : "") + ". Undo brings the old setting back.");
    }, LOOKS * 260. });
  }

  const daw::edit::Track* other = nullptr;
  int pick = 0, late = 0;
  daw::fx::Sums sums { (size_t) SIZE }; std::vector<daw::fx::Together> seen; double since = 0, whole = 0, loud = 0;
  std::array<std::vector<float>, 2> waves; float hit = 0;
  Listener time { "Align time", "Listen, and find the time and the polarity that fit best" }, all { "Match phase", "Listen, and find the time, the polarity and the turns that fit best" };
  OneOf hear; Line held; Rows above;
  Numbers numbers { fx, [this] (const Changes& c, const std::string& k) { put (c, k); sync(); } };
};

} // namespace

std::unique_ptr<Picture> phasePicture (Subject& s) { return std::make_unique<PhasePicture> (s); }

} // namespace ui
