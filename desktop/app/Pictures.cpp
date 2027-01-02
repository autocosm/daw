/* The smaller pictures: Graphic EQ, Gain Stage, Compressor, Saturation, Reverb and Maximizer, as in src/fx-views.js, graphic-view.js, gain-view.js and
   maximizer-view.js of the Chrome version. */
#include "Picture.h"
#include "../engine/Limiter.h"
#include "../engine/Loudness.h"

namespace ui {

using namespace pic;
using G = daw::Glass;

namespace {

inline const Colour LEFT { 0xff6fd3ff }, RIGHT { 0xffff9a8f }, WARM { 0xffffd84d }, COOL { 0xff74bdff }, GLOW { 0xffff6b6b };
juce::String level (double v, double floor, int digits = 1) { return v <= floor ? "−∞"_u : number (v, digits); }
/* A button that stands above the settings, and says how far it has listened. */
struct Listener : Press { Listener (const juce::String& words, const juce::String& name_) : Press (words), plain (words) { size = 12.5f; name (name_); } void say (bool lit, const juce::String& now) { setToggleState (lit, juce::dontSendNotification); setButtonText (lit ? now : plain); } const juce::String plain; };

// ---------- Graphic EQ
class GraphicPicture : public Picture {
public:
  explicit GraphicPicture (Subject& s) : Picture (s, "Ten sliders, the curve they make, and the sound") {
    std::vector<Point> p;
    for (size_t i = 0; i < N; i++) p.push_back ({ str (fx.dial (IDS[i]).label), HUE, Point::Look::cap, {}, IDS[i], [this, i] { return std::pair (xOf (HZ[i]), yOf (fx[IDS[i]])); }, [i] (double, double y) { return Changes { { IDS[i], dbOf (y) } }; } });
    points (std::move (p)); sync();
  }
  bool shows (const Field& f) const override { return f.group != "Bands"; }
  void synced() override { const auto c = daw::fx::graphicCurve (fx.p, fx.rate()); for (size_t i = 0; i < line.size(); i++) line[i] = c.dB (fOf ((double) i / (double) (line.size() - 1))); evened = c.evened; }
  void measure (double ms) override { came.tick (scope, ms); went.tick (scope, ms); }
  // drawing across the sliders
  void mouseDown (const juce::MouseEvent& e) override { from = e.position; pen = false; name = once ("draw"); }
  void mouseDrag (const juce::MouseEvent& e) override {
    if (! pen && e.getDistanceFromDragStart() < 4) return;
    const double x0 = from.x / (float) getWidth(), y0 = from.y / (float) getHeight(), x1 = e.position.x / (float) getWidth(), y1 = e.position.y / (float) getHeight();
    pen = true; from = e.position;
    size_t near = 0; for (size_t i = 0; i < N; i++) if (std::abs (xOf (HZ[i]) - x1) < std::abs (xOf (HZ[near]) - x1)) near = i;
    Changes c;
    for (size_t i = 0; i < N; i++) { // those that were passed since the last move, and the one nearest to the mouse
      const double x = xOf (HZ[i]); const bool passed = x >= std::min (x0, x1) && x <= std::max (x0, x1);
      if (passed || i == near) c.emplace_back (IDS[i], std::clamp (dbOf (passed && x1 != x0 ? y0 + (y1 - y0) * (x - x0) / (x1 - x0) : y1), -12., 12.));
    }
    put (c, name); sync();
  }
  void draw (Pen& d) override {
    const double W = d.W, H = d.H, foot = H * .86;
    d.fill (faint (SOUND, 0x40), d.spectrum (came, fx.rate(), 0, 0, W, foot)); d.fill (faint (HUE, 0x30), d.spectrum (went, fx.rate(), 0, 0, W, foot));
    for (const int db : { -12, -6, 0, 6, 12 }) d.box (white (db ? 0x14 : 0x45), 0, std::round (yOf (db) * H), W, 1);
    bool none = true;
    for (size_t i = 0; i < N; i++) {
      const double x = std::round (xOf (HZ[i]) * W), v = fx[IDS[i]], y = yOf (v) * H, z = MID * H;
      none = none && v == 0;
      d.box (white (0x20), x - 2, (MID - TALL) * H, 4, TALL * 2 * H);
      if (v != 0) d.box (faint (HUE, 0xb0), x - 2, std::min (y, z), 4, std::abs (y - z));
    }
    juce::Path p; for (size_t i = 0; i < line.size(); i++) { const juce::Point<float> at ((float) ((double) i / (double) (line.size() - 1) * W), (float) (std::clamp (yOf (line[i]), .015, .85) * H)); if (i) p.lineTo (at); else p.startNewSubPath (at); }
    auto under = p; under.lineTo ((float) W, (float) (MID * H)); under.lineTo (0, (float) (MID * H)); under.closeSubPath();
    d.fill (faint (HUE, 0x1c), under); d.line (HUE, 2.5, p);
    for (size_t i = 0; i < N; i++) {
      const double v = fx[IDS[i]], at = std::clamp (xOf (HZ[i]) * W, 16., W - 16);
      d.words (HZ[i] >= 1000 ? hertz (HZ[i]) : juce::String (HZ[i]), at, H - 6, GREY, Pen::middle);
      if (v != 0) d.words ((v > 0 ? juce::String ("+") : "−"_u) + juce::String (std::abs (v), 1), at, H - 20, HUE, Pen::middle);
    }
    d.words ("+12", W - 5, yOf (12) * H - 5, GREY, Pen::right); d.words ("−12"_u, W - 5, yOf (-12) * H + 13, GREY, Pen::right);
    if (std::abs (evened) >= .05) d.words ("Kept as loud: " + (evened > 0 ? juce::String ("+") : "−"_u) + juce::String (std::abs (evened), 1) + " dB", W / 2, 14, GREY, Pen::middle);
    else if (none) d.words ("Drag a slider, or draw a line across them", W / 2, 14, GREY, Pen::middle);
  }
private:
  static constexpr size_t N = 10;
  static constexpr double HZ[N] { 31.5, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000 }, MID = .43, TALL = .335;
  static constexpr const char* IDS[N] { "g31", "g63", "g125", "g250", "g500", "g1000", "g2000", "g4000", "g8000", "g16000" };
  static inline const Colour HUE { 0xffffb454 };
  static double yOf (double db) { return MID - db / 12 * TALL; }
  static double dbOf (double y) { const double v = (MID - y) / TALL * 12; return std::abs (v) < .35 ? 0 : v; }
  Spectrum came { G::inL }, went { G::outL };
  std::array<double, 257> line {};
  double evened = 0;
  juce::Point<float> from; bool pen = false; std::string name;
};

// ---------- Gain Stage
class GainPicture : public Picture {
public:
  explicit GainPicture (Subject& s) : Picture (s, "How loud each side comes in and goes out, how the sides are connected, and the last seconds") {
    points ({ { "Gain", HUE, Point::Look::cap, {}, "gain", [this] { return std::pair (KNOB, place_ (fx["gain"])); }, [] (double, double y) { const double u = (.5 - y) / .36, v = std::copysign (std::pow (std::min (1., std::abs (u)), 2) * 36, u); return Changes { { "gain", std::abs (v) < .1 ? 0 : v } }; } } });
    set.onClick = [this] { listen(); };
    above.row ({ { &set, 130 } });
    sync();
  }
  juce::Component* head() override { return &above; }
  int headTall (int) override { return above.tall(); }
  void told() override { set.say (finding.has_value(), share()); }
  void synced() override { route = daw::fx::sidesOf (fx.p); }
  void measure (double ms) override {
    const int n = std::max (scope.fresh(), 64);
    constexpr G::Side S[] { G::inL, G::inR, G::outL, G::outR };
    std::array<double, 4> top, power;
    for (size_t k = 0; k < 4; k++) {
      top[k] = scope.peak (S[k], n); power[k] = scope.power (S[k], n);
      auto& s = now[k]; const double v = dB (top[k]);
      s.at += ms; s.db = std::max (v, s.db - ms * .03);
      if (v >= s.hold) { s.hold = v; s.at = 0; } else if (s.at > 2500) s.hold = std::max (v, s.hold - ms * .05);
    }
    double both = 0; const auto *l = scope.last (G::outL, n), *r = scope.last (G::outR, n); for (int i = 0; i < n; i++) both += std::pow (l[i] + r[i], 2) / 4; both /= n;
    inner = (power[0] + power[1]) / 2; came = std::max (top[0], top[1]);
    const double outer = (power[2] + power[3]) / 2, keep = std::exp (-ms / 500);
    single = single * keep + both; whole = whole * keep + outer; // how much a single speaker loses, over about half a second
    clock += ms; while (clock >= STEP) { clock -= STEP; past.push_back (col); col = {}; } if (past.size() > 1200) past.erase (past.begin(), past.begin() + 600);
    col.in = std::max (col.in, came); col.out = std::max (col.out, std::max (top[2], top[3])); col.power += outer; col.n++;
  }
  void draw (Pen& d) override {
    const double W = d.W, H = d.H, wide = std::max (9., W * .02);
    for (const int db : { -48, -36, -24, -12 }) d.box (white (0x12), 0, std::round (yOf (db) * H), W, 1);
    d.box (faint (GLOW, 0x70), 0, std::round (yOf (0) * H), W, 1); d.box (faint (HUE, 0x55), 0, std::round (yOf (AIM) * H), W, 1);
    for (const int db : { 0, -12, -24, -36, -48 }) d.words (number (db, 0), 5, yOf (db) * H + 4, db ? GREY : GLOW);
    const auto meter = [&] (double x, size_t k, Colour hue, const char* name) {
      const auto& s = now[k]; const double X = x * W, y = yOf (s.db) * H, zero = yOf (0) * H, foot = Y1 * H;
      d.box (white (0x12), X, Y0 * H, wide, (Y1 - Y0) * H); d.box (hue.withAlpha (.85f), X, std::max (y, zero), wide, foot - std::max (y, zero));
      if (y < zero) d.box (GLOW, X, y, wide, zero - y);
      if (s.hold > FLOOR) d.box (s.hold > 0 ? GLOW : WHITE, X, yOf (s.hold) * H - 1, wide, 2);
      d.words (name, X + wide / 2, H - 6, GREY, Pen::middle);
    };
    const double gap = (wide + 3) / W;
    meter (IN, 0, DIM, "L"); meter (IN + gap, 1, DIM, "R"); meter (OUT, 2, LEFT, "L"); meter (OUT + gap, 3, RIGHT, "R");
    for (const auto& [name, x, k] : { std::tuple ("In ", IN, 0), std::tuple ("Out ", OUT, 2) }) { const double v = std::max (now[(size_t) k].hold, now[(size_t) k + 1].hold); d.words (name + level (v, FLOOR), x * W + wide + 1, 14, v > 0 ? GLOW : GREY, Pen::middle); }
    // how the sides are connected
    const double a = .135 * W, b = .285 * W, rows[] { .3 * H, .7 * H }, half = (a + b) / 2, mid = H / 2;
    const bool live = fx.on(), mono = fx.is ("sound", "mono");
    const Colour sides[] { LEFT, RIGHT };
    const auto wire = [&] (double x, double y, double to, double end, Colour hue, bool flipped) {
      juce::Path p; p.startNewSubPath ((float) x, (float) y); p.cubicTo ((float) ((x + to) / 2), (float) y, (float) ((x + to) / 2), (float) end, (float) to, (float) end); d.line (hue, 3, p);
      if (! flipped) return;
      const double cx = x + (to - x) * .3, cy = y + (end - y) * .12; // a circle with a stroke through it: turned around
      d.dot (WHITE, cx, cy, 7.9); d.dot (DARK, cx, cy, 6.1); d.line (WHITE, 1.8, cx - 6.5, cy + 6.5, cx + 6.5, cy - 6.5);
    };
    for (size_t i = 0; i < 2; i++) { // from the left, then from the right
      const double l = route[i * 2], r = route[i * 2 + 1];
      if (mono) { if (l != 0 || r != 0) wire (a, rows[i], half, mid, sides[i], live && l + r < 0); }
      else for (size_t k = 0; k < 2; k++) if (const double v = k ? r : l; v != 0) wire (a, rows[i], b, rows[k], sides[i], live && v < 0);
      d.dot (l != 0 || r != 0 ? sides[i] : white (0x40), a, rows[i], 4.5); d.words (i ? "R" : "L", a, rows[i] - 10, sides[i], Pen::middle);
    }
    if (mono) { for (const double y : rows) wire (half, mid, b, y, WHITE, false); d.dot (WHITE, half, mid, 6); }
    for (size_t i = 0; i < 2; i++) { d.dot (WHITE, b, rows[i], 4.5); d.words (i ? "R" : "L", b, rows[i] - 10, GREY, Pen::middle); }
    // the gain
    const double kx = KNOB * W, ky = place_ (fx["gain"]) * H;
    d.box (white (0x20), kx - 2, .14 * H, 4, .72 * H); d.box (HUE, kx - 2, std::min (ky, H / 2), 4, std::abs (ky - H / 2));
    for (const int v : { -24, -12, -6, 0, 6, 12, 24 }) d.box (white (0x70), kx + 5, std::round (place_ (v) * H), v ? 4 : 8, 1);
    d.words (fx.say ("gain"), kx, H - 6, HUE, Pen::middle);
    // the last seconds
    const double x0 = std::round (.53 * W), foot = Y1 * H;
    const int count = (int) ((W - x0) / 2), size = (int) past.size(), from = size - count;
    d.box (white (0x0b), x0, 0, W - x0, H); d.box (white (0x30), x0, 0, 1, H);
    juce::RectangleList<float> under, over; juce::Path in, mean; double smooth = 0;
    for (int i = std::max (0, from - 20); i < size; i++) {
      const auto& c = past[(size_t) i]; smooth += (c.power / std::max (1, c.n) - smooth) * .12;
      if (i < from) continue;
      const double x = W - (size - i) * 2, out = dB (c.out), y = yOf (out) * H;
      if (out > FLOOR) (out > 0 ? over : under).addWithoutMerging ({ (float) x, (float) y, 2, (float) (foot - y) });
      const auto to = [&] (juce::Path& p, double v) { const juce::Point<float> at ((float) x + 1, (float) (yOf (v) * H)); trace (p, at); };
      to (in, dB (c.in)); to (mean, 10 * std::log10 (smooth + 1e-9));
    }
    d.g.setColour (HUE.withAlpha (.44f * d.bright)); d.g.fillRectList (under); d.g.setColour (GLOW.withAlpha (.56f * d.bright)); d.g.fillRectList (over);
    d.line (DIM, 1.2, in); d.line (WHITE, 1.8, mean);
    double sum = 0; int n = 0; for (int i = std::max (0, size - 75); i < size; i++) { sum += past[(size_t) i].power; n += past[(size_t) i].n; }
    d.words ("Average " + level (10 * std::log10 (sum / std::max (1, n) + 1e-9), FLOOR) + " dB", x0 + 9, 14, WHITE); d.words ("Peaks out", x0 + 9, H - 6, HUE); d.words ("in", x0 + 72, H - 6, DIM);
    d.words ("Aim " + number (AIM, 0), W - 6, yOf (AIM) * H - 5, HUE, Pen::right);
    const double loss = 10 * std::log10 (single / std::max (whole, 1e-12) + 1e-6); const bool heard = whole > 1e-6;
    d.words (mono && live ? juce::String ("You hear it in mono") : heard ? "In mono " + (loss > -.05 ? juce::String ("0") : number (loss)) + " dB" : juce::String ("In mono"), W - 6, 14, mono && live ? WHITE : heard && loss < -6 ? GLOW : GREY, Pen::right);
  }
private:
  static constexpr double FLOOR = -60, TOP = 6, Y0 = .1, Y1 = .9, IN = .065, OUT = .42, KNOB = .345, STEP = 40, AIM = -18, MOST = -6;
  static inline const Colour HUE { 0xff7ee0a1 }, DIM { 0xffa8a3bf };
  static double yOf (double db) { return Y1 - (std::clamp (db, FLOOR, TOP) - FLOOR) / (TOP - FLOOR) * (Y1 - Y0); }
  static double place_ (double v) { return .5 - std::copysign (std::sqrt (std::abs (v) / 36) * .36, v); } // wider around the middle, where a decibel matters
  /* Listens, and sets the gain so that the sound is at AIM on the whole. */
  void listen() {
    auto powers = std::make_shared<std::vector<double>>(); auto high = std::make_shared<double> (0);
    find ({ 1, 0, 0, [this, powers, high] (double) { if (inner <= 1e-7) return false; powers->push_back (inner); *high = std::max (*high, came); return true; }, [this, powers, high] {
      const auto mean = [&] (double over) { double s = 0; int n = 0; for (const double x : *powers) if (x > over) { s += x; n++; } return s / std::max (1, n); };
      const double loud = 10 * std::log10 (mean (mean (0) / 10)), top = dB (*high), v = std::clamp (std::round (std::min (AIM - loud, MOST - top) * 10) / 10, -36., 36.); // pauses do not count
      put ({ { "gain", v } }, once ("set")); sync();
      fx.host.say ("It came in at " + number (loud, 0) + " dB with peaks at " + number (top, 0) + ". Gain is now " + fx.say ("gain", v) + ".");
    } });
  }
  struct Meter { double db = FLOOR, hold = FLOOR, at = 0; };
  struct Column { double in = 0, out = 0, power = 0; int n = 0; };
  std::array<Meter, 4> now; std::vector<Column> past; Column col;
  std::array<double, 4> route {};
  double single = 0, whole = 0, clock = 0, inner = 0, came = 0;
  Listener set { "Set gain", "Listen, and set the gain so that the sound is at −18 decibels on the whole"_u };
  Rows above;
};

// ---------- Compressor: the level curve with the present level on it, and the last few seconds
class CompressorPicture : public Picture {
public:
  explicit CompressorPicture (Subject& s) : Picture (s, "Compression curve and gain reduction") { sync(); }
  void synced() override { for (size_t i = 0; i < curve.size(); i++) curve[i] = daw::fx::compressed (fx.p, (double) i / 2 - 60); }
  void measure (double ms) override {
    now = std::max (dB (std::max (scope.peak (G::earL, 1024), scope.peak (G::earR, 1024))), now - 1.5 * ms / 16.7);
    for (clock += ms; clock >= 1000 / 60.; clock -= 1000 / 60.) past.emplace_back (now, scope.value (0));
    if (past.size() > 2000) past.erase (past.begin(), past.begin() + 800);
  }
  void draw (Pen& d) override {
    const double W = d.W, H = d.H, S = std::min (H, W * .4), X0 = S + 16;
    const auto at = [&] (double v) { return std::clamp ((v + 60) / 60, 0., 1.) * S; };
    for (const int v : { -48, -36, -24, -12 }) { d.box (white (0x17), at (v), H - S, 1, S); d.box (white (0x17), 0, H - at (v), S, 1); d.box (white (0x17), X0, H - at (v), W - X0, 1); d.words (number (v, 0), 5, H - at (v) - 4, GREY); }
    d.line (white (0x40), 1, 0, H, S, H - S);
    juce::Path p; for (size_t i = 0; i < curve.size(); i++) { const juce::Point<float> to ((float) at ((double) i / 2 - 60), (float) (H - at (curve[i]))); if (i) p.lineTo (to); else p.startNewSubPath (to); }
    d.line (WHITE, 2.5, p);
    if (now > -60) d.dot (WARM, at (now), H - at (curve[(size_t) std::clamp ((now + 60) * 2, 0., 120.)]), 6);
    d.box (white (0x30), S, 0, 1, H);
    const int count = (int) ((W - X0) / 2), size = (int) past.size();
    juce::RectangleList<float> levels; juce::Path down;
    for (int i = std::max (0, size - count); i < size; i++) {
      const auto [l, r] = past[(size_t) i]; const double x = W - (size - i) * 2;
      if (l > -60) levels.addWithoutMerging ({ (float) x, (float) (H - at (l)), 2, (float) at (l) });
      const juce::Point<float> to ((float) x, (float) std::min (H, -r / 60 * S * 2 + 2)); trace (down, to);
    }
    d.g.setColour (faint (SOUND, 0x66).withMultipliedAlpha (d.bright)); d.g.fillRectList (levels);
    d.box (white (0x70), X0, H - at (fx["threshold"]), W - X0, 1); d.line (COOL, 2, down);
    const double turned = past.empty() ? 0 : past.back().second;
    const auto* other = fx.track (fx.data().value ("key", std::string()));
    d.box (DARK, W - 158, 4, 158, 20);
    d.words ("Turned down " + (turned < -.05 ? juce::String (-turned, 1) : juce::String ("0")) + " dB", W - 10, 18, COOL, Pen::right);
    d.words (other ? "Reacting to " + str (other->name) : juce::String ("Level"), X0, H - 8, GREY); d.words ("Threshold", X0, H - at (fx["threshold"]) - 5, GREY);
  }
private:
  std::array<double, 121> curve {};
  std::vector<std::pair<double, double>> past;
  double now = -90, clock = 0;
};

// ---------- Saturation: the bend itself, and what it does to a plain wave
class SaturationPicture : public Picture {
public:
  explicit SaturationPicture (Subject& s) : Picture (s, "Saturation curve and its effect on a sine wave") { sync(); }
  void synced() override { bend = daw::fx::saturated (fx.p); }
  void measure (double ms) override { now = std::max ((double) std::max (scope.peak (G::inL, 1024), scope.peak (G::inR, 1024)), now * std::pow (.92, ms / 16.7)); }
  void draw (Pen& d) override {
    const double W = d.W, H = d.H, S = std::min (H, W * .4), top = std::max ({ 1., std::abs (bend (-1)), std::abs (bend (1)) }) * 1.12, from = S + 16;
    const auto Y = [&] (double y) { return H / 2 - std::clamp (y / top, -1., 1.) * H / 2; };
    d.box (white (0x2a), S / 2, 0, 1, H); d.box (white (0x2a), 0, H / 2, S, 1); d.box (white (0x2a), S, 0, 1, H); d.box (white (0x2a), from, H / 2, W - from, 1);
    if (now > .001) { const double w = std::min (1., now) * S / 2; d.box (faint (WARM, 0x30), S / 2 - w, 0, w * 2, H); }
    d.line (white (0x40), 1, 0, Y (-1), S, Y (1));
    juce::Path p; for (double x = 0; x <= S; x += 2) { const juce::Point<float> to ((float) x, (float) Y (bend (x / S * 2 - 1))); trace (p, to); }
    d.line (WHITE, 2.5, p);
    const auto wave = [&] (Colour c, double wide, const daw::fx::Curve& f) { juce::Path w; for (double x = from; x <= W; x += 2) { const juce::Point<float> to ((float) x, (float) Y (f (.7 * std::sin ((x - from) / (W - from) * juce::MathConstants<double>::pi * 4)))); trace (w, to); } d.line (c, wide, w); };
    wave (white (0x45), 1.5, [] (double x) { return x; }); wave (WARM, 2.5, bend);
    d.words ("In", 6, H / 2 - 6, GREY); d.words ("Out", S / 2 + 6, 18, GREY); d.words ("A plain wave before and after", from, H - 8, GREY);
  }
private:
  daw::fx::Curve bend;
  double now = 0;
};

// ---------- Reverb: the room over time, in decibels
class ReverbPicture : public Picture {
public:
  explicit ReverbPicture (Subject& s) : Picture (s, "How the reverb dies away") { sync(); }
  void synced() override {
    const auto now = std::tuple (fx.p.text ("kind"), fx["decay"], fx["bright"]);
    if (now == made) return;
    made = now;
    const auto b = daw::fx::roomOf (fx.p, RATE); // its shape is about the same at any rate
    top = 1e-9;
    for (size_t c = 0; c < 2; c++) {
      const auto& x = b->sides[std::min (c, b->sides.size() - 1)]; auto& out = shape[c]; out.clear();
      for (size_t i = 0; i < x.size(); i += BLOCK) { float m = 0; for (size_t j = i; j < std::min (x.size(), i + BLOCK); j++) m = std::max (m, std::abs (x[j])); out.push_back (m); top = std::max (top, (double) m); }
    }
  }
  void draw (Pen& d) override {
    const double W = d.W, H = d.H, pre = fx["predelay"], mix = fx["mix"], span = std::max (.6, (fx["decay"] * 1.1 + pre) * 1.05), mid = H / 2;
    double step = 5; for (const double s : { 5., 2., 1., .5, .2, .1 }) if (span / s <= 9) step = s;
    for (double t = step; t < span; t += step) { const double x = t / span * W; d.box (white (0x17), x, 0, 1, H); d.words (juce::String (t, step < 1 ? 1 : 0) + " s", x + 5, H - 8, GREY); }
    d.box (WHITE.withAlpha ((float) std::min (1., 1.2 - mix * .8)), 0, 22, 3, H - 44);
    juce::RectangleList<float> bars;
    for (double x = 0; x < W; x += 3) {
      const double t0 = x / W * span - pre, t1 = t0 + 3 / W * span;
      if (t1 < 0) continue;
      for (size_t c = 0; c < 2; c++) {
        const auto& s = shape[c]; float m = 0;
        const int from = std::max (0, (int) (t0 * RATE / BLOCK)), end = std::min ((int) s.size(), std::max (from + 1, (int) std::ceil (t1 * RATE / BLOCK)));
        for (int j = from; j < end; j++) m = std::max (m, s[(size_t) j]);
        const double y = m > 0 ? std::clamp ((dB (m / top) + 60) / 60, 0., 1.) * (mid - 26) : 0;
        if (y > 0) bars.addWithoutMerging ({ (float) x, (float) (c ? mid + 1 : mid - 1 - y), 2, (float) y });
      }
    }
    d.g.setColour (COOL.withAlpha ((float) (.35 + mix * .65) * d.bright)); d.g.fillRectList (bars);
    d.words ("Left", W - 10, 18, GREY, Pen::right); d.words ("Right", W - 10, H - 8, GREY, Pen::right);
  }
private:
  static constexpr double RATE = 44100; static constexpr size_t BLOCK = 256;
  std::tuple<std::string, double, double> made;
  std::array<std::vector<float>, 2> shape; double top = 1;
};

// ---------- Maximizer
class MaximizerPicture : public Picture {
public:
  explicit MaximizerPicture (Subject& s) : Picture (s, "How far the song is turned up, what the limiter took off its peaks in the last seconds, and how it turns down around a peak"), ear (s.rate()) {
    points ({
      { "Loudness", UP, Point::Look::cap, {}, "gain", [this] { return std::pair (AT, place_ (fx["gain"])); }, [] (double, double y) { const double v = std::clamp ((.5 - y) / .4 * 24, -12., 24.); return Changes { { "gain", std::abs (v) < .15 ? 0 : v } }; } },
      { "Ceiling", TAKEN, Point::Look::cap, {}, "ceiling", [this] { return std::pair (TO, yOf (fx["ceiling"])); }, [] (double, double y) { return Changes { { "ceiling", std::clamp (FLOOR + (Y1 - y) / (Y1 - Y0) * (TOP - FLOOR), -12., 0.) } }; } },
      { "Look-ahead", LOOK, Point::Look::dot, "ahead", {}, [this] { return std::pair (preX (fx["ahead"]), HI); }, [] (double x, double) { return Changes { { "ahead", std::clamp ((MIDDLE - x) / (MIDDLE - NEAR) * PRE, 0., .008) } }; }, {}, true },
      { "Release", BACK, Point::Look::dot, "release", {}, [this] { return std::pair (relX (fx["release"]), HI + (LO - HI) * .37); }, [] (double x, double) { return Changes { { "release", relOf (x) } }; } },
    });
    same.size = 12.5f; same.name ("Same loudness: hear the limiting without the added volume"); same.onClick = [this] { fx.listen (fx.listening() == "same" ? "" : "same"); sync(); };
    above.row ({ { &same, 130 } });
    sync();
  }
  juce::Component* head() override { return &above; }
  int headTall (int) override { return above.tall(); }
  void synced() override { same.setToggleState (fx.listening() == "same", juce::dontSendNotification); peak(); }
  void measure (double ms) override {
    const int n = scope.fresh(); const double rate = fx.rate();
    const auto *l = scope.last (G::outL, n), *r = scope.last (G::outR, n);
    for (int i = 0; i < n; i++) { sum += ear.add (l[i], r[i]); if (++many >= (int) (rate / 10)) { hops.push_back (sum / many); sum = 0; many = 0; if (hops.size() > 30) hops.erase (hops.begin()); } }
    const double off = -20 * std::log10 (std::max (1e-6, 1 - (double) scope.furthest (0))), high = dB (scope.furthest (1)) + fx["ceiling"];
    since += ms; if (off > most || since > 6000) { most = off; since = 0; }
    col.taken = std::max (col.taken, off); col.peak = std::max (col.peak, scope.furthest (1) > 0 ? high : -120);
    double all = 0; for (const double h : hops) all += h;
    for (clock += ms; clock >= 40; clock -= 40) { col.loud = hops.empty() ? -200 : daw::Ear::lufs (all / (double) hops.size()) + (fx.listening() == "same" ? fx["gain"] : 0); past.push_back (col); col = {}; }
    if (past.size() > 1600) past.erase (past.begin(), past.begin() + 800);
  }
  void draw (Pen& d) override {
    const double W = d.W, H = d.H, a = std::round (.135 * W), b = std::round (TO * W), foot = Y1 * H, ceiling = fx["ceiling"], goal = fx.data().is_object() && fx.data().contains ("goal") && fx.data()["goal"].is_number() ? fx.data()["goal"].get<double>() : -14;
    // how far it turns up
    const double kx = AT * W, ky = place_ (fx["gain"]) * H, zero = place_ (0) * H;
    for (const int v : { 24, 18, 12, 6, 0, -6, -12 }) { const double y = std::round (place_ (v) * H); d.box (white (v ? 0x38 : 0x90), kx - 11, y, v ? 5 : 8, 1); if (kx > 44) d.words ((v > 0 ? "+" : "") + number (v, 0), kx - 15, y + 4, GREY, Pen::right); }
    d.box (white (0x20), kx - 2, place_ (24) * H, 4, (place_ (-12) - place_ (24)) * H); d.box (UP, kx - 2, std::min (ky, zero), 4, std::abs (ky - zero));
    d.words (fx.say ("gain"), kx, H - 6, UP, Pen::middle);
    // the last seconds
    d.box (white (0x0a), a, 0, b - a, H);
    for (const int db : { 0, -6, -12, -18, -24, -30 }) d.box (white (db ? 0x14 : 0x40), a, std::round (yOf (db) * H), b - a, 1);
    const int size = (int) past.size(), from = std::max (0, size - (int) ((b - a) / 3));
    juce::RectangleList<float> kept, off; juce::Path loud;
    for (int i = from; i < size; i++) {
      const auto& c = past[(size_t) i]; const double x = b - (size - i) * 3, top = yOf (c.peak) * H, under = yOf (c.peak - c.taken) * H;
      if (c.peak > FLOOR) { kept.addWithoutMerging ({ (float) x, (float) under, 2, (float) (foot - under) }); if (c.taken > .05) off.addWithoutMerging ({ (float) x, (float) top, 2, (float) std::max (1., under - top) }); }
      if (c.loud > FLOOR) { const juce::Point<float> to ((float) x + 1, (float) (yOf (c.loud) * H)); trace (loud, to); }
    }
    d.g.setColour (Colour (0x90a4a7bd).withMultipliedAlpha (d.bright)); d.g.fillRectList (kept); d.g.setColour (TAKEN.withMultipliedAlpha (d.bright)); d.g.fillRectList (off);
    for (const int db : { 0, -6, -12, -18, -24, -30 }) d.words (number (db, 0), a + 5, yOf (db) * H - 3, GREY);
    const double gy = std::round (yOf (goal) * H) + .5, cy = std::round (yOf (ceiling) * H) + .5;
    d.line (faint (UP, 0xb0), 1, a, gy, b, gy, { 2, 4 }); d.line (TAKEN, 1.5, a, cy, b, cy, { 6, 4 }); d.line (WHITE, 2, loud);
    const double heard = past.empty() ? -200 : past.back().loud, taken_ = past.empty() ? 0 : past.back().taken;
    d.words (heard > -70 ? "Last 3 s " + number (heard) + " LUFS" : juce::String ("Loudness"), a + 6, H - 6, WHITE);
    d.words (number (goal, goal == std::round (goal) ? 0 : 1) + " LUFS", b - 6, gy - 5, UP, Pen::right);
    d.words ("Taken off " + juce::String (taken_, 1) + " dB" + (b - a > 170 ? ", most " + juce::String (most, 1) : juce::String()), a + 6, 14, TAKEN);
    if (b - a > 210) d.words ("Ceiling " + number (ceiling) + " dB", b - 6, H - 6, TAKEN, Pen::right);
    // one peak seen closely
    const double X = NEAR * W, E = END * W, m = MIDDLE * W, hi = HI * H, lo = LO * H, px = preX (fx["ahead"]) * W;
    d.box (white (0x0a), X - 6, 0, E - X + 12, H); d.box (faint (LOOK, 0x1c), px, hi, m - px, lo - hi);
    d.box (Colour (0x90a4a7bd), m - 2, lo, 4, foot - lo); d.box (TAKEN, m - 2, hi, 4, lo - hi); d.box (white (0x30), X, hi, E - X, 1); d.box (white (0x30), X, foot, E - X, 1);
    juce::Path p; for (const auto& [x, v] : shape) { const juce::Point<float> to ((float) (x * W), (float) (hi + v * (lo - hi))); trace (p, to); }
    d.line (WHITE, 2.5, p);
    d.words ("Around a peak", X, 14, GREY); d.words ("Before", X, H - 6, DIM); d.words ("after", E, H - 6, DIM, Pen::right);
    d.words (fx["ahead"] > 0 ? fx.say ("ahead") : juce::String ("None"), std::clamp ((px + m) / 2 - 2, X + 18, std::max (X + 18, m - 20)), foot - 8, LOOK, Pen::middle);
    d.words (fx.say ("release"), std::clamp (relX (fx["release"]) * W, m + 26, std::max (m + 26, E - 20)), foot - 8, BACK, Pen::middle);
  }
private:
  static constexpr double TOP = 9, FLOOR = -36, Y0 = .1, Y1 = .9, AT = .075, TO = .7, NEAR = .74, END = .985, PRE = .009, MIDDLE = NEAR + (END - NEAR) * .42, HI = .22, LO = .62;
  static inline const Colour UP { 0xff7ee0a1 }, TAKEN { 0xffffb35c }, LOOK { 0xff6fd3ff }, BACK { 0xffe09bff }, DIM { 0xff8f8aa8 };
  static double yOf (double db) { return Y1 - (std::clamp (db, FLOOR, TOP) - FLOOR) / (TOP - FLOOR) * (Y1 - Y0); }
  static double place_ (double v) { return .5 - v / 24 * .4; }
  static double preX (double s) { return MIDDLE - s / PRE * (MIDDLE - NEAR); }
  static double relX (double s) { return MIDDLE + (END - MIDDLE) * (.16 + .8 * std::log (s / .01) / std::log (100)); }
  static double relOf (double x) { return .01 * std::pow (100, std::clamp (((x - MIDDLE) / (END - MIDDLE) - .16) / .8, 0., 1.)); }
  /* How far the gain is down around one peak: what the limiter itself makes of it, on the scales of Look-ahead and Release. */
  void peak() {
    const auto now = std::tuple (fx["ahead"], fx["release"], fx.p.text ("kind"));
    if (now == made) return;
    made = now;
    constexpr double rate = 8000; constexpr int at = 160, n = at + 20800;
    std::vector<float> l ((size_t) n), out ((size_t) n), out2 ((size_t) n), taken ((size_t) n), high ((size_t) n);
    l[at] = 2; auto r = l;
    daw::Limiter core (rate); const int late = daw::Limiter::latency (rate);
    core.set ({ fx["release"], fx["ahead"], 1, fx.is ("kind", "clean") ? 0. : fx.is ("kind", "balanced") ? 1. : 2. });
    core.run (l.data(), r.data(), out.data(), out2.data(), taken.data(), high.data(), n);
    const double deep = std::max (1e-6f, *std::ranges::max_element (taken));
    const auto v = [&] (double s) { return std::clamp (taken[(size_t) std::clamp (at + late + (int) std::round (s * rate), 0, n - 1)] / deep, 0., 1.); };
    shape.clear();
    for (int k = 0; k <= 36; k++) { const double s = PRE * (1 - k / 36.); shape.emplace_back (preX (s), v (-s)); }
    for (int k = 0; k <= 48; k++) { const double x = MIDDLE + (END - MIDDLE) * k / 48; shape.emplace_back (x, v (k < 8 ? .01 * k / 8 : relOf (x))); }
  }
  struct Column { double taken = 0, peak = -120, loud = -200; };
  std::vector<Column> past; Column col;
  std::vector<std::pair<double, double>> shape; std::tuple<double, double, std::string> made { -1, -1, {} };
  daw::Ear ear; std::vector<double> hops; double sum = 0, most = 0, since = 0, clock = 0; int many = 0;
  Press same { "Same loudness" }; Rows above;
};

} // namespace

std::unique_ptr<Picture> pictureOf (Subject& s) {
  if (s.type == "eq") return eqPicture (s);
  if (s.type == "multiband") return multibandPicture (s);
  if (s.type == "gate") return gatePicture (s);
  if (s.type == "envelope") return envelopePicture (s);
  if (s.type == "debleed") return bleedPicture (s);
  if (s.type == "delay") return delayPicture (s);
  if (s.type == "space") return spacePicture (s);
  if (s.type == "distortion") return distortionPicture (s);
  if (s.type == "phase") return phasePicture (s);
  if (s.type == "width") return widthPicture (s);
  if (auto moving = motionPicture (s)) return moving;
  if (s.type == "graphic") return std::make_unique<GraphicPicture> (s);
  if (s.type == "gain") return std::make_unique<GainPicture> (s);
  if (s.type == "compressor") return std::make_unique<CompressorPicture> (s);
  if (s.type == "saturation") return std::make_unique<SaturationPicture> (s);
  if (s.type == "reverb") return std::make_unique<ReverbPicture> (s);
  if (s.type == "maximizer") return std::make_unique<MaximizerPicture> (s);
  return {};
}

} // namespace ui
