/* The pictures of effects that move: phaser, flanger, chorus, ring modulator and rotary speaker, as src/modulation-view.js, ring-view.js and rotary-view.js
   of the Chrome version. */
#include "Picture.h"

namespace ui {

using namespace pic;
using G = daw::Glass;

namespace {

constexpr double TURN = 2 * std::numbers::pi, PAD = .27, WIDE = 1 - PAD; // PAD is the wave's part of the picture
constexpr int LINES[] { 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
inline const Colour SIDES[] { Colour (0xff6fd3ff), Colour (0xffff9a8f) };
inline const Colour NEAR { 0xffffd84d }, FAR { 0xffffa552 }, CUT { 0xffa5e36a }, SPEED { 0xffd9a2ff };
inline const Colour VOICES[] { Colour (0xffff7b7b), Colour (0xffffa552), Colour (0xffffd84d), Colour (0xffa5e36a), Colour (0xff55dcc7), Colour (0xff74bdff) };
double part (double x) { return x - std::floor (x); }
juce::Point<float> at (double x, double y) { return { (float) x, (float) y }; }

/* The wave that moves an effect: a point for its speed, and for a second setting upwards. */
class Wave {
public:
  Wave (Subject& s, std::string u, juce::String n) : fx (s), up (std::move (u)), name (std::move (n)) {}
  std::string speed() const { return fx.is ("sync", "tempo") ? "note" : "rate"; }
  Point point() const {
    return { "Speed", SPEED, Point::Look::dot, speed(), up, [this] { return std::pair (along (fx[speed()]), .86 - fx.dial (up).position (fx[up]) * .66); },
      [this] (double x, double y) { return Point::Changes { { speed(), fx.dial (speed()).value (std::clamp ((x - LEFT) / SPAN_, 0., 1.)) }, { up, fx.dial (up).value (std::clamp ((.86 - y) / .66, 0., 1.)) } }; } };
  }
  /* Where it is: as the sound has it, or from the place in the song where there is none. */
  double now (const Scope& s) const {
    if (s.fresh() > 0 && fx.on() && fx["mix"] > 0) return s.value (0);
    return part (daw::fx::sweepHz (fx.p, fx.beat()) * fx.host.desk().player.position());
  }
  /* `ahead` are the turns by which each line is ahead of the first. */
  void draw (Pen& d, double now, const std::vector<double>& ahead, const Colour* hues) const {
    const double X = std::round (WIDE * d.W), w = d.W - X, mid = d.H * .53, tall = d.H * .25;
    const auto id = speed(); const auto& dial = fx.dial (id);
    d.box (white (0x0b), X, 0, w, d.H); d.box (white (0x30), X, 0, 1, d.H);
    const auto line = [&] (double v, const juce::String& word) { if (v < dial.min || v > dial.max) return; const double x = along (v) * d.W; d.box (white (0x17), std::round (x), 0, 1, d.H); if (word.isNotEmpty()) d.words (word, x, d.H - 6, GREY, Pen::middle); };
    if (dial.step > 0) for (const int v : { 0, 3, 5, 7, 10, 12 }) line (v, w > 170 || v % 5 == 0 ? str (dial.names[(size_t) v]) : juce::String());
    else for (const double v : { .1, 1., 10. }) line (v, juce::String (v, v < 1 ? 1 : 0) + " Hz");
    for (size_t i = 0; i < ahead.size(); i++) { // one turn of the wave, with a dot where it is now
      juce::Path p; for (double x = 0; x <= w; x += 3) trace (p, at (X + x, mid - daw::fx::sweepWave (fx.p, x / w + ahead[i]) * tall));
      d.line (hues[i].withAlpha (.55f), 1.5, p); d.dot (hues[i], X + now * w, mid - daw::fx::sweepWave (fx.p, now + ahead[i]) * tall, 4);
    }
    d.words (fx.say (id), X + 9, 17, SPEED); d.words (name + " " + fx.say (up), d.W - 9, 17, SPEED, Pen::right);
  }
private:
  static constexpr double INNER = .08, SPAN_ = PAD * (1 - 2 * INNER), LEFT = WIDE + PAD * INNER; // room for the point at either end
  double along (double v) const { return LEFT + fx.dial (speed()).position (v) * SPAN_; }
  Subject& fx;
  const std::string up;
  const juce::String name;
};
/* Frequencies from side to side of a part of the picture, and the words for them. */
void scale (Pen& d, double w, double tall) { for (const int f : LINES) d.box (white (0x1e), std::round (xOf (f) * w), 0, 1, tall); }
void scaled (Pen& d, double w, double y) { for (const int f : LINES) d.words (hertz (f), xOf (f) * w + 4, y, GREY); }

// ---------- phaser and flanger: the curve for each side as it is now
class SweptPicture : public Picture {
public:
  explicit SweptPicture (Subject& s) : Picture (s, s.type == "phaser" ? "What the phaser does to each frequency" : "What the flanger does to each frequency"), flanger (s.type == "flanger"), near (flanger ? "near" : "low"), far (flanger ? "far" : "high"), wave (s, "stereo", "Stereo") {
    const auto end = [this] (const std::string& id, Colour hue) {
      Point p { str (fx.dial (id).label), hue, Point::Look::dot, id, "feedback", [this, id] { return std::pair (xOf (mark (fx[id])) * WIDE, feed()); }, [this, id] (double x, double y) { return Changes { { id, mark (fOf (x / WIDE)) }, { "feedback", (.5 - y) / FEED } }; } };
      p.back = flanger; return p;
    };
    points ({ { "Low cut", CUT, Point::Look::dot, "lowCut", "mix", [this] { return std::pair (std::max (.014, xOf (fx["lowCut"]) * WIDE), .93 - fx["mix"] * .86); }, [] (double x, double y) { return Changes { { "lowCut", fOf ((x <= .014 ? 0 : x) / WIDE) }, { "mix", (.93 - y) / .86 } }; } },
      end (far, FAR), end (near, NEAR), wave.point() });
    sync();
  }
  void synced() override { list.back().across = wave.speed(); }
  void measure (double ms) override { went.tick (scope, ms); }
  void draw (Pen& d) override {
    const double W = std::round (d.W * WIDE), H = d.H, now = wave.now (scope);
    std::vector<double> ahead { 0 }; if (fx["stereo"] > .5) ahead.push_back (fx["stereo"] / 360);
    const Colour one[] { WHITE }; const auto* hues = ahead.size() > 1 ? SIDES : one;
    {
      juce::Graphics::ScopedSaveState keep (d.g); d.g.reduceClipRegion (0, 0, (int) W, (int) H);
      d.fill (SOUND, d.spectrum (went, fx.rate(), 0, 0, W, H));
      if (const double from = xOf (fx["lowCut"]) * W; from > 1) { d.box (faint (CUT, 0x1c), 0, 0, from, H); d.box (faint (CUT, 0x80), std::round (from), 0, 1, H); } // what is below is left alone
      scale (d, W, H);
      for (const int dB_ : { -12, 0, 12 }) { const double y = yOf (dB_) * H; d.box (white (dB_ ? 0x1c : 0x55), 0, std::round (y), W, 1); d.words (dB_ > 0 ? juce::String ("+12") : number (dB_, 0), 6, y - 4, GREY); }
      // how far the sweep goes, at the height of the feedback
      const double a = xOf (mark (fx[near])) * W, b = xOf (mark (fx[far])) * W, lo = std::min (a, b), hi = std::max (a, b), fy = feed() * H;
      d.box (faint (NEAR, 0x14), lo, 0, hi - lo, H); d.line (faint (NEAR, 0xb0), 2, lo, fy, hi, fy, { 2, 5 });
      for (size_t i = 0; i < ahead.size(); i++) {
        const double w = daw::fx::sweptTo (fx.p, now + ahead[i]), often = flanger ? w : 0; // how often the curve repeats, in times per hertz
        const auto y = [&] (double v) { return yOf (std::clamp (v, -40., 40.)) * H; }; const auto dB_ = [&] (double f) { return daw::fx::sweptDb (fx.p, f, w); };
        const double close = often > 0 ? std::clamp (std::ceil (W * xOf (W / (SPAN * 9 * often))), 0., W + 1) : W + 1; // from here, notches are less than 9 pixels apart
        juce::Path p; for (double x = 0; x < close; x++) trace (p, at (x, y (dB_ (fOf (x / W)))));
        d.line (hues[i], 2, p);
        if (close < W) { // too close together to see one by one: the space between the highest and the lowest
          std::vector<juce::Point<float>> top, low;
          for (double x = close; x <= W + 8; x += 8) { double least = 99, most = -99; for (int j = 0; j < 16; j++) { const double v = dB_ (LOW * std::exp (x / W * SPAN) + j / 16. / often); least = std::min (least, v); most = std::max (most, v); } top.push_back (at (x, y (most))); low.push_back (at (x, y (least))); }
          juce::Path edge, area; for (const auto& q : top) { trace (edge, q); trace (area, q); } for (size_t k = low.size(); k-- > 0;) area.lineTo (low[k]); area.closeSubPath();
          d.fill (hues[i].withAlpha (.28f), area); d.line (hues[i], 2, edge);
        }
        d.dot (hues[i], xOf (mark (w)) * W, fy, 4); // what is being swept
      }
      scaled (d, W, H - 6);
      const double above = fy > 60 ? -17 : 25; const bool first = a <= b;
      d.words (fx.say (first ? near : far), std::clamp (lo + 6, 4., W - 4), fy + above, first ? NEAR : FAR, Pen::right); d.words (fx.say (first ? far : near), std::clamp (hi - 6, 4., W - 4), fy + above, first ? FAR : NEAR);
      if (hi - lo > 120) d.words ("Feedback " + fx.say ("feedback"), (lo + hi) / 2, fy + above, GREY, Pen::middle);
      const auto [cx, cy] = list[0].at();
      d.words ((fx["lowCut"] > fx.dial ("lowCut").min ? "Low cut " + fx.say ("lowCut") + ", mix " : juce::String ("Mix ")) + fx.say ("mix"), cx * d.W + 16, cy * H + 4, CUT);
      if (ahead.size() > 1) { d.words ("L", W - 28, 17, SIDES[0]); d.words ("R", W - 14, 17, SIDES[1]); }
    }
    wave.draw (d, now, ahead, hues);
  }
private:
  static constexpr double RANGE = 24, FEED = .4; // FEED: of the height, for full feedback
  static double yOf (double v) { return .5 - v / RANGE / 2 * .92; }
  /* A delay is shown at the first frequency that it cancels. The same brings it back. */
  double mark (double v) const { return flanger ? 1 / ((fx.is ("polarity", "minus") ? 1 : 2) * v) : v; }
  double feed() const { return .5 - fx["feedback"] * FEED; }
  const bool flanger; const std::string near, far;
  Wave wave; Spectrum went { G::outL };
};

// ---------- chorus: every voice by how late it is and where it plays
class ChorusPicture : public Picture {
public:
  explicit ChorusPicture (Subject& s) : Picture (s, "The voices of the chorus by delay and pan"), wave (s, "mix", "Mix") {
    points ({ { "Delay and width", WHITE, Point::Look::ring, "delay", "width", [this] { return std::pair (X (fx["delay"]), row (-fx["width"])); }, [] (double x, double y) { return Changes { { "delay", back (x) }, { "width", (.47 - y) / TALL } }; } },
      { "Depth", WHITE, Point::Look::ring, "depth", {}, [this] { return std::pair (X (fx["delay"] + depth()), row (std::max (fx["width"], .5))); }, [this] (double x, double) { return Changes { { "depth", back (x) - fx["delay"] } }; } }, wave.point() });
    sync();
  }
  void synced() override { list.back().across = wave.speed(); }
  void draw (Pen& d) override {
    const double W = std::round (d.W * WIDE), H = d.H, now = wave.now (scope), mix = fx["mix"], dry = std::min (1., 2 - 2 * mix), wet = std::min (1., 2 * mix), hz = daw::fx::sweepHz (fx.p, fx.beat());
    const int n = juce::String (fx.p.text ("voices")).getIntValue() > 0 ? juce::String (fx.p.text ("voices")).getIntValue() : (int) fx["voices"];
    const auto px = [&] (double t) { return X (t) * d.W; };
    for (const int ms : { 0, 2, 5, 10, 20, 30, 40, 50 }) { const double x = px (ms / 1000.); d.box (white (ms ? 0x1c : 0x55), std::round (x), 0, 1, H); if (x < W - 38) d.words (ms ? juce::String (ms) + " ms" : juce::String ("0"), x + 4, H - 6, GREY); } // stretched for short delays, where small changes are heard most
    for (const auto& [word, pan] : { std::pair ("L", -1), std::pair ("C", 0), std::pair ("R", 1) }) { d.box (white (0x14), 0, std::round (row (pan) * H), W, 1); d.words (word, 7, row (pan) * H + 4, GREY); }
    const double from = px (fx["delay"] - depth()), to = px (fx["delay"] + depth());
    d.box (faint (NEAR, 0x14), from, 0, to - from, H);
    d.dot (WHITE.withAlpha ((float) (.25 + .75 * dry)), px (0), row (0) * H, 7); d.words ("Dry", px (0) + 12, row (0) * H - 9, GREY);
    std::vector<double> ahead;
    for (int i = 0; i < n; i++) {
      const double y = row (n > 1 ? fx["width"] * (2. * i / (n - 1) - 1) : 0) * H; const auto hue = VOICES[i % 6];
      ahead.push_back ((double) i / n);
      juce::Path p; p.addRoundedRectangle ((float) from - 1.5f, (float) y - 1.5f, (float) std::max (to - from, .1) + 3, 3, 1.5f); d.fill (faint (hue, 0x70), p);
      for (int k = 8; k >= 0; k--) { // where it was a moment ago fades away
        const double late = fx["delay"] + depth() * daw::fx::sweepWave (fx.p, now - k * .02 * std::min (1., hz) + ahead.back());
        d.dot (hue.withAlpha ((float) (k ? .3 * (1 - k / 9.) : .35 + .65 * wet)), px (late), y, k ? 5 : 7);
      }
    }
    const auto [tx, ty] = list[0].at(); const auto [dx, dy] = list[1].at();
    d.words (fx.say ("delay") + ", width " + fx.say ("width"), tx * d.W + 17, ty * H - 12, WHITE); d.words ("±"_u + fx.say ("depth", depth()), dx * d.W + 17, dy * H + 4, WHITE);
    const double off = 1200 * std::log2 (1 + depth() * hz * (fx.is ("shape", "triangle") ? 4 : TURN));
    d.words ("Out of tune by up to " + number (off, off < 10 ? 1 : 0) + " cents", W - 9, H - 23, GREY, Pen::right);
    wave.draw (d, now, ahead, VOICES);
  }
private:
  static constexpr double MOST = .055, LEFT = .06, TALL = .33;
  static double X (double t) { return (LEFT + std::sqrt (std::max (0., t) / MOST) * (1 - LEFT)) * WIDE; }
  static double back (double x) { return std::pow (std::max (0., (x / WIDE - LEFT) / (1 - LEFT)), 2) * MOST; }
  static double row (double pan) { return .47 + pan * TALL; }
  double depth() const { return std::min (fx["depth"], fx["delay"] - .0005); } // no voice comes before the plain sound
  Wave wave;
};

// ---------- ring modulator: what comes in and what goes out by frequency, with the carrier to drag
class RingPicture : public Picture {
public:
  explicit RingPicture (Subject& s) : Picture (s, "The carrier, and what it makes of the sound"), wave (s, "depth", "Depth") {
    points ({ { "Carrier and mix", NEAR, Point::Look::dot, "freq", "mix", [this] { return std::pair (std::max (.012, X (note() ? 440 * std::pow (2., (fx["pitch"] - 69) / 12) : fx["freq"])), BASE - fx["mix"] * (BASE - TOP)); },
        [this] (double x, double y) { return Changes { note() ? std::pair<std::string, Json> ("pitch", 69 + 12 * std::log2 (back (x) / 440)) : std::pair<std::string, Json> ("freq", back (x)), { "mix", (BASE - y) / (BASE - TOP) } }; } },
      { "Low cut", CUT, Point::Look::ring, "lowCut", {}, [this] { return std::pair (X (fx["lowCut"]), .93); }, [] (double x, double) { return Changes { { "lowCut", back (x) } }; } },
      { "High cut", FAR, Point::Look::ring, "highCut", {}, [this] { return std::pair (X (fx["highCut"]), .93); }, [] (double x, double) { return Changes { { "highCut", back (x) } }; } }, wave.point() });
    sync();
  }
  void synced() override { list[0].across = note() ? "pitch" : "freq"; list.back().across = wave.speed(); }
  void measure (double ms) override { came.tick (scope, ms); went.tick (scope, ms); }
  void draw (Pen& d) override {
    const double W = std::round (d.W * WIDE), H = d.H, now = wave.now (scope), from = std::round (EDGE * W), base = H * .86;
    const auto* other = fx.track (fx.data().value ("key", std::string()));
    const bool shifting = fx.is ("kind", "up") || fx.is ("kind", "down") || fx.is ("kind", "split"), foreign = other && ! shifting, wide = fx["spread"] > 0 || fx.is ("kind", "split");
    const auto pace = daw::fx::ringPace (fx.p, fx.beat()); const double swept = pace.swing * std::sin (now * TURN);
    const auto px = [&] (double v) { return X (v) * d.W; };
    const Colour one[] { NEAR }; const auto* hues = wide ? SIDES : one; const size_t count = wide ? 2 : 1;
    {
      juce::Graphics::ScopedSaveState keep (d.g); d.g.reduceClipRegion (0, 0, (int) W, (int) H);
      d.fill (SOUND, d.spectrum (came, fx.rate(), from, 0, W - from, base)); d.fill (faint (NEAR, 0x38), d.spectrum (went, fx.rate(), from, 0, W - from, base));
      d.box (white (0x0a), 0, 0, from, H); d.box (white (0x30), from, 0, 1, H);
      for (const int f : LINES) d.box (white (0x1e), std::round (px (f)), 0, 1, H);
      d.box (white (0x45), 0, std::round (base), W, 1);
      d.line (white (0x66), 2, px (fx["lowCut"]), H * .93, px (fx["highCut"]), H * .93); // what the cuts leave
      if (! foreign) {
        if (pace.swing > 0) { const double a = px (std::max (.5, pace.left - pace.swing)), b = px (pace.right + pace.swing); d.box (faint (NEAR, 0x1a), a, 0, std::max (1., b - a), base); }
        for (size_t i = 0; i < count; i++) { const double x = px (std::max (.5, (i ? pace.right : pace.left) + swept)); d.box (hues[i], x - 1, 0, 2, base); juce::Path p; p.addTriangle ((float) x - 5, 0, (float) x + 5, 0, (float) x, 7); d.fill (hues[i], p); }
      }
      // the loudest tone, and the two it turns into
      const double heard = loudest(); tone = heard > 0 ? tone > 0 && std::abs (std::log (heard / tone)) < .3 ? tone * .7 + heard * .3 : heard : 0;
      if (tone > 0 && ! foreign) {
        const double tx = px (tone), wet = std::min (1., 2 * fx["mix"]);
        for (size_t i = 0; i < count; i++) { const auto hue = hues[i].withAlpha ((float) (.25 + .6 * wet)); for (const double v : daw::fx::ringTurns (fx.p, tone, (i ? pace.right : pace.left) + swept, i == 1)) {
          const double x = px (std::max (1., v)), lean = x > tx ? -1 : 1; if (std::abs (x - tx) < 2) continue;
          juce::Path p; p.startNewSubPath (at (tx, base)); p.quadraticTo (at ((tx + x) / 2, base - std::min (H * .45, std::abs (x - tx) * .5 + 14)), at (x, base)); d.line (hue, 1.5, p);
          juce::Path tip; tip.addTriangle (at (x, base), at (x + lean * 7, base - 8), at (x + lean * 9, base - 1)); d.fill (hue, tip);
        } }
        d.dot (WHITE, tx, base, 4);
      }
      for (const int f : LINES) d.words (hertz (f), px (f) + 4, 16, GREY);
      const auto [cx, cy] = list[0].at(); const bool right = cx * d.W > W - 190;
      d.words ((foreign ? juce::String ("Mix ") : fx.say (note() ? "pitch" : "freq") + ", mix ") + fx.say ("mix"), cx * d.W + (right ? -15 : 15), cy * H + 4, NEAR, right ? Pen::right : Pen::left);
      if (fx["lowCut"] > 20) d.words (fx.say ("lowCut"), px (fx["lowCut"]) - 13, H * .93 + 4, CUT, Pen::right);
      if (fx["highCut"] < 20000) { const double x = px (fx["highCut"]); const bool left = x > W - 70; d.words (fx.say ("highCut"), x + (left ? -13 : 13), H * .93 + 4, FAR, left ? Pen::right : Pen::left); }
      if (foreign) d.words ("Multiplied by " + str (other->name), from + 10, H * .82, NEAR);
      if (wide) { d.words ("L", W - 28, 33, SIDES[0]); d.words ("R", W - 14, 33, SIDES[1]); }
    }
    const Colour plain[] { foreign ? Colour (0xff8f8aa8) : WHITE };
    wave.draw (d, now, { 0 }, plain);
  }
private:
  static constexpr double TOP = .14, BASE = .84, EDGE = .07; // the carrier goes lower than the picture. Below 20 hertz it has a strip of its own, where it is heard as a movement and not as a tone
  static double X (double v) { return (v >= LOW ? EDGE + xOf (v) * (1 - EDGE) : EDGE * std::max (0., std::log (v / .5) / std::log (LOW / .5))) * WIDE; }
  static double back (double x) { x /= WIDE; return x >= EDGE ? fOf ((x - EDGE) / (1 - EDGE)) : .5 * std::pow (LOW / .5, std::clamp (x / EDGE, 0., 1.)); }
  bool note() const { return fx.is ("tune", "note"); }
  /* The loudest tone coming in, or 0. */
  double loudest() const {
    const double hz = fx.rate() / Spectrum::WIDE; int best = 0; double most = -75;
    for (int i = 2; i < 6000 / hz; i++) if (const double v = came.bin (i); v > most) { most = v; best = i; }
    if (! best) return 0;
    const double a = came.bin (best - 1), b = came.bin (best), c = came.bin (best + 1), d = a - 2 * b + c;
    return (best + (d < 0 ? (a - c) / 2 / d : 0)) * hz;
  }
  Wave wave; Spectrum came { G::inL, .7 }, went { G::outL, .7 }; double tone = 0;
};

/* ---------- Rotary speaker. On the left, which notes go to the horn and which to the drum. In the middle, both from above as they turn, with the two microphones
   to drag. On the right, how fast they turn: the points are the slow and the fast speed, the dots where horn and drum are now. */
class RotaryPicture : public Picture {
public:
  explicit RotaryPicture (Subject& s) : Picture (s, "The rotary speaker from above, its crossover and its speeds") {
    std::vector<Point> p {
      { "Crossover and balance", HORN, Point::Look::dot, "split", "balance", [this] { return std::pair (xOf (fx["split"]) * LEFT, .5 - fx["balance"] * .3); }, [] (double x, double y) { return Changes { { "split", fOf (x / LEFT) }, { "balance", std::abs (.5 - y) < .012 ? 0 : (.5 - y) / .3 } }; } },
      { "High cut", CUT, Point::Look::ring, "highCut", {}, [this] { return std::pair (xOf (fx["highCut"]) * LEFT, .9); }, [] (double x, double) { return Changes { { "highCut", fOf (x / LEFT) } }; } },
      { "Microphones", SIDES[1], Point::Look::dot, "angle", "distance", [this] { const auto m = mic (1); return std::pair (m.x / (double) std::max (1, getWidth()), m.y / (double) std::max (1, getHeight())); }, [this] (double x, double y) {
        const auto c = middle(); const double dx = std::max (0., x * getWidth() - c.x), dy = y * getHeight() - c.y;
        return Changes { { "angle", std::clamp (std::atan2 (dx, dy) / std::numbers::pi * 360, 0., 180.) }, { "distance", (std::hypot (dx, dy) - body() - 10) / std::max (1., room() - body() - 10) } }; } },
      { "Slow speed and drum speed", SLOW, Point::Look::dot, "slow", "drum", [this] { return std::pair (speedX (fx["slow"]), up ("drum")); }, [this] (double x, double y) { return Changes { { "slow", speedOf (x) }, { "drum", down ("drum", y) } }; } },
      { "Fast speed and speed-up", SPEED, Point::Look::dot, "fast", "rise", [this] { return std::pair (speedX (fx["fast"]), up ("rise")); }, [this] (double x, double y) { return Changes { { "fast", speedOf (x) }, { "rise", down ("rise", y) } }; } } };
    p[2].over = true;
    points (std::move (p)); sync();
  }
  void measure (double ms) override { into.tick (scope, ms, 1, 0); }
  void draw (Pen& d) override {
    const double W = d.W, H = d.H, A = std::round (LEFT * W), Z = std::round ((1 - RIGHT) * W), foot = H * .86;
    // the crossover
    {
      juce::Graphics::ScopedSaveState keep (d.g); d.g.reduceClipRegion (0, 0, (int) A, (int) H);
      d.fill (SOUND, d.spectrum (into, fx.rate(), 0, 0, A, foot));
      for (const int f : { 100, 1000, 10000 }) d.box (white (0x1e), std::round (xOf (f) * A), 0, 1, H);
      for (const bool high : { false, true }) {
        const auto hue = high ? HORN : DRUM; juce::Path p;
        for (double x = 0; x <= A; x += 2) trace (p, at (x, H * std::clamp (.3 - 20 * std::log10 (share (fOf (x / A), high) + 1e-5) / 60, 0., .86)));
        d.line (hue, 2, p); p.lineTo (at (A, foot)); p.lineTo (at (0, foot)); p.closeSubPath(); d.fill (faint (hue, 0x16), p);
      }
      d.box (faint (HORN, 0x70), std::round (xOf (fx["split"]) * A), 0, 1, foot);
      d.words ("100", xOf (100) * A + 4, H * .9, GREY); d.words ("1k", xOf (1000) * A + 4, H * .9, GREY);
      d.words ("Drum", 9, 17, DRUM); d.words ("Horn", A - 9, 17, HORN, Pen::right);
      const auto [cx, cy] = list[0].at(); const bool flip = cx * W > A - 90;
      d.words (fx.say ("split") + (std::abs (fx["balance"]) > .005 ? ", " + fx.say ("balance") : juce::String()), cx * W + (flip ? -14 : 14), cy * H + 4, HORN, flip ? Pen::right : Pen::left);
    }
    // from above
    const auto c = middle(); const double R = body();
    const auto [hornTurn, hornHz, drumTurn, drumHz] = turning();
    {
      juce::Graphics::ScopedSaveState keep (d.g); d.g.reduceClipRegion ((int) A, 0, (int) (Z - A), (int) H);
      juce::Path box; box.addRoundedRectangle ((float) (c.x - R), (float) (c.y - R), (float) R * 2, (float) R * 2, 7); d.fill (white (0x12), box); d.line (white (0x45), 1.5, box);
      for (const double k : { 0., .5, 1. }) { juce::Path ring; const auto r = (float) away (k); ring.addEllipse ((float) c.x - r, (float) c.y - r, r * 2, r * 2); d.line (white (0x14), 1.5, ring); }
      // the drum: a scoop on one side of a wheel. Half a turn points at the listener, down
      const double wheel = R * .86, sweep = std::min (.45, drumHz * .035), da = TURN / 4 + (drumTurn - .5) * TURN, ha = TURN / 4 + (hornTurn - .5) * TURN;
      d.dot (faint (DRUM, 0x26), c.x, c.y, wheel);
      const auto about = [&] (double a, double r) { return at (c.x + std::cos (a) * r, c.y + std::sin (a) * r); };
      juce::Path scoop; for (int k = 0; k <= 24; k++) trace (scoop, about (da - .8 - sweep + (1.6 + sweep) * k / 24, wheel)); for (int k = 24; k >= 0; k--) scoop.lineTo (about (da - .8 - sweep + (1.6 + sweep) * k / 24, wheel * .72)); scoop.closeSubPath();
      d.fill (faint (DRUM, 0xa0), scoop);
      // the horn, with a blind one on the other side for balance
      const auto cone = [&] (double a) { juce::Path p; p.startNewSubPath (at (0, -R * .07)); p.quadraticTo (at (R * .4, -R * .09), at (R * .66, -R * .24)); p.lineTo (at (R * .66, R * .24)); p.quadraticTo (at (R * .4, R * .09), at (0, R * .07)); p.closeSubPath(); p.applyTransform (juce::AffineTransform::rotation ((float) a).translated ((float) c.x, (float) c.y)); return p; };
      d.line (faint (HORN, 0x60), 1.5, cone (ha + TURN / 2));
      if (hornHz > 2) for (int k = 3; k > 0; k--) d.fill (HORN.withAlpha (.16f), cone (ha - k * std::min (.25, hornHz * .03)));
      d.fill (HORN, cone (ha)); d.dot (DARK, c.x, c.y, R * .1);
      // the microphones, and how much sound each gets from the horn
      for (const int side : { -1, 1 }) {
        const auto m = mic (side); const auto hue = SIDES[side > 0]; const double face = (1 + std::cos (TURN * (hornTurn - .5 + side * fx["angle"] / 720))) / 2, dx = c.x - m.x, dy = c.y - m.y, l = std::max (1., std::hypot (dx, dy));
        d.line (hue.withAlpha ((float) (.1 + .75 * face)), 1 + 3 * face, m.x + dx / l * (l - R * .7), m.y + dy / l * (l - R * .7), m.x, m.y); d.dot (hue, m.x, m.y, side > 0 ? 9 : 6.5);
      }
      const auto l = mic (-1), r = mic (1); const double low = std::min (H - 8, l.y + 21);
      if (r.x - l.x > 30) { d.words ("L", l.x, low, SIDES[0], Pen::middle); d.words ("R", r.x, low, SIDES[1], Pen::middle); }
      d.words ("Mics " + fx.say ("angle") + " apart, distance " + fx.say ("distance"), c.x, 15, SIDES[1], Pen::middle);
    }
    // the speeds
    d.box (white (0x0b), Z, 0, W - Z, H); d.box (white (0x30), A, 0, 1, H); d.box (white (0x30), Z, 0, 1, H);
    for (const double v : { .2, 1., 5., 10. }) { const double x = std::round (speedX (v) * W); d.box (white (0x17), x, 0, 1, H); if (v < 10) d.words (juce::String (v, v < 1 ? 1 : 0) + " Hz", x, H - 6, GREY, Pen::middle); }
    const double line = H * .78;
    for (const bool drum : { false, true }) {
      const auto hue = drum ? DRUM : HORN; const double y = line + (drum ? 9 : -9), r = drum ? fx["drum"] : 1, hz = drum ? drumHz : hornHz, x0 = speedX (fx["slow"] * r) * W, x1 = speedX (fx["fast"] * r) * W;
      juce::Path p; p.addRoundedRectangle ((float) std::min (x0, x1) - 1.5f, (float) y - 1.5f, (float) std::abs (x1 - x0) + 3, 3, 1.5f); d.fill (faint (hue, 0x55), p);
      d.dot (hue.withAlpha (hz > LO ? 1.f : .4f), speedX (std::max (LO, hz)) * W, y, 5.5);
    }
    for (const int i : { 3, 4 }) { const auto [x, y] = list[(size_t) i].at(); d.line (faint (i == 3 ? SLOW : SPEED, fx.is ("speed", i == 3 ? "slow" : "fast") ? 0xc0 : 0x50), 1.5, x * W, y * H, x * W, line, { 2, 4 }); }
    d.words ("Slow " + fx.say ("slow"), Z + 9, 15, SLOW); d.words ("Fast " + fx.say ("fast"), W - 9, 15, SPEED, Pen::right);
    d.words ("Drum " + fx.say ("drum"), Z + 9, 31, SLOW); d.words ("in " + fx.say ("rise"), W - 9, 31, SPEED, Pen::right);
  }
private:
  static constexpr double LEFT = .32, RIGHT = .27, TOP = .16, BASE = .68, LO = .15, HI = 14; // of the picture, and hertz
  static inline const Colour HORN { 0xffffd84d }, DRUM { 0xffffa552 }, SLOW { 0xff74bdff };
  // the cabinet from above
  juce::Point<double> middle() const { return { getWidth() * (LEFT + (1 - LEFT - RIGHT) / 2), getHeight() * .44 }; }
  double room() const { return std::min (getHeight() * .5, getWidth() * (1 - LEFT - RIGHT) / 2 - 16); } // how far away a microphone can be,
  double body() const { return room() * .42; }                                                           // and the cabinet's size
  double away (double k) const { return body() + 10 + k * (room() - body() - 10); }
  juce::Point<double> mic (int side) const { const auto c = middle(); const double a = fx["angle"] / 360 * std::numbers::pi, r = away (fx["distance"]); return { c.x + side * std::sin (a) * r, c.y + std::cos (a) * r }; }
  static double speedX (double hz) { return 1 - RIGHT + RIGHT * (.09 + .82 * std::clamp (std::log (hz / LO) / std::log (HI / LO), 0., 1.)); }
  static double speedOf (double x) { return LO * std::pow (HI / LO, std::clamp (((x - 1 + RIGHT) / RIGHT - .09) / .82, 0., 1.)); }
  double up (const char* id) const { return BASE - fx.dial (id).position (fx[id]) * (BASE - TOP - .1); }
  double down (const char* id, double y) const { return fx.dial (id).value (std::clamp ((BASE - y) / (BASE - TOP - .1), 0., 1.)); }
  /* How loud a frequency is in the horn or the drum. */
  double share (double f, bool high) const { const double a = std::pow (f / fx["split"], 4), b = std::pow (f / fx["highCut"], 4), even = fx["balance"]; return std::min (1., high ? 1 + even : 1 - even) * (high ? a / (1 + a) / std::sqrt (1 + b) : 1 / (1 + a)); }
  /* How far horn and drum have turned, and how fast they go. */
  std::array<double, 4> turning() const {
    if (scope.fresh() > 0 && fx.on() && fx["mix"] > 0) return { scope.value (0), std::max (0.f, scope.value (1)), scope.value (2), std::max (0.f, scope.value (3)) };
    const double hz = fx.is ("speed", "stop") ? 0 : fx[fx.p.text ("speed")], drum = hz * fx["drum"], t = fx.host.desk().player.position();
    return { part (hz * t), hz, part (drum * t), drum };
  }
  Spectrum into { G::earL, .75 };
};

} // namespace

std::unique_ptr<Picture> motionPicture (Subject& s) {
  if (s.type == "phaser" || s.type == "flanger") return std::make_unique<SweptPicture> (s);
  if (s.type == "chorus") return std::make_unique<ChorusPicture> (s);
  if (s.type == "ring") return std::make_unique<RingPicture> (s);
  if (s.type == "rotary") return std::make_unique<RotaryPicture> (s);
  return {};
}

} // namespace ui
