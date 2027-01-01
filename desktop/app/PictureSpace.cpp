/* The pictures of the delay and of the Advanced Reverb, as src/delay-view.js and src/space-view.js of the Chrome version. */
#include "Picture.h"

namespace ui {

using namespace pic;
using G = daw::Glass;

namespace {

constexpr int LINES[] { 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
inline const Colour SIDES[] { Colour (0xff6fd3ff), Colour (0xffff9a8f) };
inline const Colour YELLOW { 0xffffd84d }, ORANGE { 0xffffa552 }, GREEN { 0xffa5e36a }, PURPLE { 0xffd9a2ff };
juce::Point<float> at (double x, double y) { return { (float) x, (float) y }; }
/* The place in a list of note lengths that comes nearest to a time. */
template <size_t N> int nearest (const std::array<double, N>& notes, double beat, double t) { int best = 0; for (size_t i = 1; i < N; i++) if (std::abs (notes[i] * beat - t) < std::abs (notes[(size_t) best] * beat - t)) best = (int) i; return best; }

/* ---------- Delay. On the left, time: the sound itself and then each echo, the left side above the middle and the right side below. A bar lights up as the
   sound that is playing comes round again. Points set time, level and feedback, and in Steps every bar is a slider with its pan underneath. On the right, how
   each repeat gets thinner and darker. */
class DelayPicture : public Picture {
public:
  explicit DelayPicture (Subject& s) : Picture (s, "The echoes over time, and how each repeat changes in tone") {
    points ({ { "Time and mix", YELLOW, Point::Look::dot, "time", "mix", [this] { const auto e = first (0); return std::pair (X (e.t), top (e)); }, [this] (double x, double y) { const auto e = first (0); auto c = time ("note", "time", back (x)); c.emplace_back ("mix", mixFrom (y, e)); return c; }, [this] { return ! steps(); } },
      { "Right time and mix", YELLOW, Point::Look::dot, "timeR", "mix", [this] { const auto e = first (1); return std::pair (X (e.t), top (e)); }, [this] (double x, double y) { const auto e = first (1); auto c = time ("noteR", "timeR", back (x)); c.emplace_back ("mix", mixFrom (y, e)); return c; }, [this] { return fx.is ("mode", "dual"); } },
      { "Feedback", ORANGE, Point::Look::ring, "time", "feedback", [this] { const auto e = first (2); return std::pair (X (e.t), again (e)); }, [this] (double x, double y) {
          const auto e = first (2); auto c = time ("note", "time", back (x) / 2);
          if (wet() > .001) c.emplace_back ("feedback", loud ((turned() ? y - MID : MID - y) / HALF) / wet() / e.full);
          return c; }, [this] { return ! steps() && ! slap(); } },
      { "Low cut", GREEN, Point::Look::dot, "lowCut", {}, [this] { return std::pair (toneX (fx["lowCut"]), toneY (-3)); }, [] (double x, double) { return Changes { { "lowCut", fromTone (x) } }; } },
      { "High cut", PURPLE, Point::Look::dot, "highCut", {}, [this] { return std::pair (toneX (fx["highCut"]), toneY (-3)); }, [] (double x, double) { return Changes { { "highCut", fromTone (x) } }; } } });
    for (int i = 0; i < STEPS * 2; i++) { cells.push_back (std::make_unique<Cell> (*this, i % STEPS, i >= STEPS)); addChildComponent (*cells.back()); }
    sync(); span = wanted();
  }
  bool shows (const Field& f) const override { return f.group != "Level of each step" && f.group != "Pan of each step"; } // they are in the picture
  void synced() override {
    times = daw::fx::delayTimes (fx.p, fx.beat());
    list[0].across = list[2].across = idOf ("note", "time"); list[1].across = idOf ("noteR", "timeR");
    arrange();
  }
  void resized() override { place(); arrange(); }
  void measure (double ms) override { // how loud it was, a sixtieth of a second at a time
    clock += scope.fresh() / fx.rate();
    const auto now = (int64_t) (clock / SLICE);
    for (auto i = std::max (newest + 1, now - LONG + 1); i <= now; i++) past[(size_t) (i % LONG)] = 0;
    newest = now;
    if (const int n = scope.fresh()) past[(size_t) (now % LONG)] = std::max ({ past[(size_t) (now % LONG)], scope.peak (G::inL, n), scope.peak (G::inR, n) });
    if (const double goal = wanted(); ! isMouseButtonDown (true) && std::abs (goal / span - 1) > 1e-4) { // it stays put while something is dragged
      span *= std::pow (goal / span, 1 - std::pow (.78, ms / (1000 / 60.))); if (std::abs (goal / span - 1) < .004) span = goal;
      place(); arrange(); moved = true;
    }
  }
  void draw (Pen& d) override {
    const double W = std::round (d.W * WIDE), H = d.H, beat = fx.beat(), mix = fx["mix"], dry = std::min (1., 2 - 2 * mix), send = wet();
    const auto px = [&] (double t) { return X (t) * d.W; }; const auto live = [] (double m) { return std::clamp (std::sqrt (m) * 1.3, 0., 1.); };
    // beats, or milliseconds
    double unit = tempo() ? beat * 32 : 5;
    if (tempo()) { for (const double k : { .25, .5, 1., 2., 4., 8., 16., 32. }) if (k * beat / span * W > 58) { unit = k * beat; break; } }
    else for (const double k : { .02, .05, .1, .2, .25, .5, 1., 2., 5. }) if (k / span * W > 58) { unit = k; break; }
    for (int k = 0; k * unit < span; k++) {
      const double x = std::round (px (k * unit)), t = k * unit, n = t / beat;
      d.box (white (0x17), x, 0, 1, H);
      if (k && x < W - 44) d.words (! tempo() ? t < .9995 ? juce::String (juce::roundToInt (t * 1000)) + " ms" : plain (t) + " s" : n < 1 ? (n < .3 ? "¼"_u : n < .6 ? "½"_u : "¾"_u) + " beat" : plain (n) + (n < 1.01 ? " beat" : " beats"), x + 4, H - 6, GREY);
    }
    const double thick = steps() ? std::clamp (stepWide() * d.W * .5, 4., 22.) : std::clamp (std::min (times[0], times[1]) / span * W * .3, 5., 14.);
    const auto bar = [&] (double x, double from, double to, Colour hue, double glow, double alpha) { // from and to are heights
      const double y = std::min (from, to) * H, tall = std::max (1.5, std::abs (to - from) * H);
      juce::Path p; p.addRoundedRectangle ((float) (x - thick / 2), (float) y, (float) thick, (float) tall, (float) std::min (3., tall / 2));
      d.fill (hue.withAlpha ((float) alpha), p); if (glow > .02) d.fill (WHITE.withAlpha ((float) (glow * .75)), p);
    };
    if (steps()) {
      const int n = count(); const double room = LEVEL - PEAK, w = stepWide() * d.W;
      for (int i = 0; i < n; i++) {
        const double t = (i + 1) * times[0], x = px (t), level = fx[id ("level", i)], pan = fx[id ("pan", i)];
        juce::Path back_; back_.addRoundedRectangle ((float) (x - w * .42), (float) (PEAK * H), (float) (w * .84), (float) (room * H), 4); back_.addRoundedRectangle ((float) (x - w * .42), (float) ((PAN - REACH) * H), (float) (w * .84), (float) (2 * REACH * H), 4);
        d.fill (white (i % 4 == 3 ? 0x14 : 0x0b), back_); d.box (white (0x40), x - w * .3, std::round (PAN * H), w * .6, 1);
        if (level > 0) { const auto hue = pan < -.01 ? SIDES[0] : pan > .01 ? SIDES[1] : YELLOW; bar (x, LEVEL, LEVEL - std::sqrt (level) * room, hue, live (heard (t)) * level, .85); d.dot (hue, x, (PAN + pan * REACH) * H, 4.5); }
        if (w > 13) d.words (juce::String (i + 1), x, (LEVEL + .055) * H, GREY, Pen::middle);
      }
      d.words ("L", 5, (PAN - REACH) * H + 8, SIDES[0]); d.words ("R", 5, (PAN + REACH) * H, SIDES[1]);
      d.words (juce::String (n) + (n == 1 ? " step of " : " steps of ") + fx.say (tempo() ? "step" : "stepTime") + (fx["feedback"] > .004 ? ", then again at " + fx.say ("feedback") : juce::String()), 9, 16, YELLOW);
    } else {
      d.box (white (0x55), 0, std::round (MID * H), W, 1);
      {
        juce::Graphics::ScopedSaveState keep (d.g); d.g.reduceClipRegion (0, 0, (int) W, (int) H);
        const double x0 = px (0), all = tall (dry) * HALF, lit = live (heard (0)) * all, gap = 1 / H;
        bar (x0, MID - all, MID + all, WHITE, 0, .3); bar (x0, MID - lit, MID + lit, WHITE, 0, .85); // the sound itself
        const auto known = echoes();
        for (size_t k = known.size(); k-- > 0;) {
          const auto& e = known[k]; const double x = px (e.t), shine = live (heard (e.t)), fade = .45 + .45 / e.n;
          if (e.l * send > 1e-4) bar (x, MID - gap, MID - tall (e.l * send) * HALF, SIDES[0], shine * std::min (1., e.l), fade);
          if (e.r * send > 1e-4) bar (x, MID + gap, MID + tall (e.r * send) * HALF, SIDES[1], shine * std::min (1., e.r), fade);
        }
      }
      d.words ("L", W - 18, MID * H - 7, SIDES[0]); d.words ("R", W - 18, MID * H + 16, SIDES[1]);
      const auto say = [&] (size_t i, const juce::String& s) { const auto [x, y] = list[i].at(); d.words (s, std::min (x * d.W + 13, W - 90), std::clamp (y * H + (y > MID ? 16 : -8), 14., H - 22), list[i].hue); };
      say (0, fx.say (idOf ("note", "time")) + ", mix " + fx.say ("mix"));
      if (fx.is ("mode", "dual")) say (1, fx.say (idOf ("noteR", "timeR")));
      if (! slap()) say (2, "Feedback " + fx.say ("feedback"));
    }
    // tone: each repeat goes through the filters once more
    d.box (white (0x0b), W, 0, d.W - W, H); d.box (white (0x30), W, 0, 1, H);
    juce::Graphics::ScopedSaveState keep (d.g); d.g.reduceClipRegion ((int) W + 1, 0, (int) (d.W - W), (int) H);
    for (const int f : { 100, 1000, 10000 }) { const double x = toneX (f) * d.W; d.box (white (0x1e), std::round (x), 0, 1, H); d.words (hertz (f), x, H - 6, GREY, Pen::middle); }
    const bool more = feedback() > .004;
    for (const auto& [n, alpha] : { std::pair (8, .2), std::pair (4, .33), std::pair (2, .55), std::pair (1, 1.) }) if (n == 1 || more) {
      juce::Path p;
      for (double x = W; x <= d.W; x += 2) { const double f = LOW * std::exp (((x / d.W - WIDE) / TONE - EDGE / 2) / (1 - EDGE) * SPAN), a = std::pow (f / fx["lowCut"], 4), b = std::pow (f / fx["highCut"], 4); trace (p, at (x, std::min (1.1, toneY (n * 10 * std::log10 (std::max (1e-12, a / (1 + a) / (1 + b))))) * H)); }
      d.line (WHITE.withAlpha ((float) alpha), n == 1 ? 2.5 : 1.5, p);
    }
    d.words (fx.say ("lowCut"), W + 9, 17, GREEN); d.words (fx.say ("highCut"), d.W - 9, 17, PURPLE, Pen::right);
    if (more) d.words ("Repeats 1, 2, 4 and 8", (W + d.W) / 2, H - 23, GREY, Pen::middle);
  }

private:
  static constexpr double TONE = .27, WIDE = 1 - TONE, LEFT = .035, EDGE = .1, HALF = .4, MID = .5, LEVEL = .66, PEAK = .1, PAN = .81, REACH = .07, LOUDEST = std::numbers::sqrt2, SLICE = 1 / 60.; // of the picture; the loudest one side gets
  static constexpr int STEPS = 16; static constexpr int64_t LONG = 1024;
  static double tall (double v) { return std::sqrt (std::max (0., v) / LOUDEST); } // stretched, so that quiet echoes can still be seen
  static double loud (double y) { y = std::clamp (y, 0., 1.); return y * y * LOUDEST; }
  static double toneX (double f) { return WIDE + TONE * (EDGE / 2 + xOf (f) * (1 - EDGE)); }
  static double fromTone (double x) { return fOf (((x - WIDE) / TONE - EDGE / 2) / (1 - EDGE)); }
  static double toneY (double db) { return .24 - db / 48 * .62; }
  static juce::String plain (double v) { auto s = juce::String (v, 2); while (s.containsChar ('.') && (s.endsWithChar ('0') || s.endsWithChar ('.'))) { const bool end = s.endsWithChar ('.'); s = s.dropLastCharacters (1); if (end) break; } return s; }
  static std::string id (const char* k, int i) { return k + std::to_string (i + 1); }
  struct Echo { double t, l, r; int n = 1; double full = 1; };
  bool slap() const { return fx.is ("mode", "slap"); }
  bool steps() const { return fx.is ("mode", "steps"); }
  bool tempo() const { return fx.is ("sync", "tempo") && ! slap(); }
  int count() const { return juce::roundToInt (fx["steps"]); }
  double wet() const { return std::min (1., 2 * fx["mix"]); }
  double feedback() const { return slap() ? 0 : fx["feedback"]; }
  std::string idOf (const char* note, const char* time_) const { return slap() ? "slap" : tempo() ? note : time_; }

  /* How much time to show: about six repeats, in whole beats when it follows the tempo. */
  double wanted() const {
    if (steps()) return times[0] * (count() + .5);
    if (slap()) return .25;
    const double need = std::max (times[0], times[1]) * (fx.is ("mode", "dual") ? 3.4 : 5.4), unit = tempo() ? fx.beat() : .25;
    return unit * std::pow (2., std::max (tempo() ? -1. : 0., std::ceil (std::log2 (need / unit))));
  }
  double X (double t) const { return (LEFT + t / span * (1 - LEFT)) * WIDE; }
  double back (double x) const { return std::max (0., (x / WIDE - LEFT) / (1 - LEFT)) * span; }
  /* The setting that comes nearest to a time. */
  Changes time (const char* note, const char* free, double t) const {
    if (slap()) return { { "slap", t } };
    if (! tempo()) return { { free, t } };
    int best = 0; const auto far = [&] (int i) { return std::abs (std::log (daw::fx::DELAY_NOTES[(size_t) i] * fx.beat() / std::max (t, 1e-3))); };
    for (int i = 1; i < (int) daw::fx::DELAY_NOTES.size(); i++) if (far (i) < far (best)) best = i;
    return { { note, best } };
  }
  /* The echo that a point stands on, from the times and levels alone: the first, the first of the right side, and the second. */
  Echo first (int which) const {
    const auto [near, far] = daw::fx::delaySides (fx.p); const double g = feedback(); const bool dual = fx.is ("mode", "dual"), pong = fx.is ("mode", "pingpong");
    if (which == 1) return { times[1], far, near };
    const double l = dual ? near : pong ? near * LOUDEST : 1, r = dual ? far : pong ? far * LOUDEST : 1;
    if (which == 0) return { times[0], l, r };
    return pong ? Echo { 2 * times[0], r * g, l * g, 2, std::max (l, r) } : Echo { 2 * times[0], l * g, r * g, 2, std::max (l, r) };
  }
  std::vector<Echo> echoes() const {
    const auto [near, far] = daw::fx::delaySides (fx.p); const double g = feedback(); const bool pong = fx.is ("mode", "pingpong");
    std::vector<Echo> all;
    const auto train = [&] (double t, double l, double r) { double level = 1; for (int n = 1; n * t <= span && level > .004; n++, level *= g) { const bool turn = pong && n % 2 == 0; all.push_back ({ n * t, (turn ? r : l) * level, (turn ? l : r) * level, n }); } };
    if (fx.is ("mode", "dual")) { train (times[0], near, far); train (times[1], far, near); } else if (pong) train (times[0], near * LOUDEST, far * LOUDEST); else train (times[0], 1, 1);
    std::ranges::stable_sort (all, {}, &Echo::t);
    return all;
  }
  /* A point is at the end of its bar, on its louder side. */
  static bool below (const Echo& e) { return e.r > e.l + 1e-6; }
  double top (const Echo& e) const { return MID + (below (e) ? 1 : -1) * tall (std::max (e.l, e.r) * wet()) * HALF; }
  double mixFrom (double y, const Echo& e) const { const double v = loud ((below (e) ? y - MID : MID - y) / HALF) / std::max (e.l, e.r); return v >= 1 ? std::max (.5, fx["mix"]) : v / 2; }
  bool turned() const { const auto [near, far] = daw::fx::delaySides (fx.p); return fx.is ("mode", "pingpong") ? near > far + 1e-6 : fx.is ("mode", "dual") && far > near + 1e-6; }
  double again (const Echo& e) const { return MID + (turned() ? 1 : -1) * tall (std::max (e.l, e.r) * wet()) * HALF; }
  double heard (double ago) const { const auto i = (int64_t) ((clock - ago) / SLICE); float m = 0; for (const auto k : { i - 1, i, i + 1 }) if (k >= 0 && k > newest - LONG + 2 && k <= newest) m = std::max (m, past[(size_t) (k % LONG)]); return m; }

  // ---------- steps
  double stepWide() const { return (1 - LEFT) * WIDE * times[0] / span; }
  /* The level of a step, or its pan below that. */
  struct Cell : juce::Component {
    Cell (DelayPicture& p, int i, bool pan_) : on (p), index (i), pan (pan_) { setWantsKeyboardFocus (true); setMouseClickGrabsKeyboardFocus (true); setTitle ("Step " + juce::String (i + 1) + (pan ? " pan" : " level")); setMouseCursor (pan ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::PointingHandCursor); }
    std::string id_ (int i) const { return id (pan ? "pan" : "level", i); }
    void paint (juce::Graphics& g) override { if (hasKeyboardFocus (false)) { g.setColour (WHITE); g.drawRoundedRectangle (getLocalBounds().toFloat().withTrimmedLeft (1).withTrimmedRight (1).reduced (1), 4, 1.5f); } }
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override { repaint(); }
    double from (const juce::MouseEvent& e) const {
      const double y = e.getEventRelativeTo (&on).position.y / (double) std::max (1, on.getHeight());
      if (pan) { const double v = std::clamp ((y - PAN) / REACH, -1., 1.); return std::abs (v) < .12 ? 0 : v; }
      const double v = std::clamp ((LEVEL - y) / (LEVEL - PEAK), 0., 1.); return v * v;
    }
    void set (int i, double v) { on.turnStep (id_ (i), v, key); }
    void mouseDown (const juce::MouseEvent& e) override {
      if (e.mods.isPopupMenu()) return;
      key = on.once ("steps"); last = index; dragged = fresh = false;
      if (! pan && on.fx[id_ (index)] <= 0) { set (index, std::max (.04, from (e))); fresh = true; } // an empty step starts where it is pressed
    }
    void mouseDrag (const juce::MouseEvent& e) override {
      if (! dragged && e.getDistanceFromDragStart() < 3) return;
      dragged = true;
      const double x = e.getEventRelativeTo (&on).position.x / (double) std::max (1, on.getWidth());
      const int i = std::clamp (juce::roundToInt (on.back (x) / on.times[0]) - 1, 0, on.count() - 1), way = i < last ? -1 : 1;
      for (int k = last == i ? i : last + way;; k += way) { set (k, from (e)); if (k == i) break; } // sideways it goes on over the others
      last = i;
    }
    void mouseUp (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu() && ! dragged && ! pan && ! fresh) set (index, 0); } // a click on a step that sounds turns it off
    void mouseDoubleClick (const juce::MouseEvent&) override { if (pan) { key = on.once ("steps"); set (index, 0); } }
    bool keyPressed (const juce::KeyPress& k) override {
      using K = juce::KeyPress;
      if (k.getModifiers().isCommandDown() || k.getModifiers().isAltDown()) return false;
      if (k.isKeyCode (K::leftKey) || k.isKeyCode (K::rightKey)) { on.cells[(size_t) (std::clamp (index + (k.isKeyCode (K::rightKey) ? 1 : -1), 0, on.count() - 1) + (pan ? STEPS : 0))]->grabKeyboardFocus(); return true; }
      key = "step" + id_ (index);
      if (k.isKeyCode (K::upKey) || k.isKeyCode (K::downKey)) set (index, on.fx[id_ (index)] + (k.isKeyCode (K::upKey) ? 1 : -1) * (pan ? -.1 : .05));
      else if (k.isKeyCode (K::deleteKey) || k.isKeyCode (K::backspaceKey)) set (index, 0);
      else return false;
      return true;
    }
    DelayPicture& on;
    const int index; const bool pan;
    int last = 0; bool dragged = false, fresh = false; std::string key;
  };
  void turnStep (const std::string& k, double v, const std::string& step) { const auto& dial = fx.dial (k); put ({ { k, std::clamp (v, dial.min, dial.max) } }, step); moved = true; arrange(); }
  void arrange() {
    const int n = steps() ? count() : 0; const double W = getWidth(), H = getHeight(), w = stepWide() * W;
    for (auto& c : cells) {
      c->setVisible (c->index < n && W > 0);
      if (! c->isVisible()) continue;
      const double x = X ((c->index + 1) * times[0]) * W - w / 2;
      c->setBounds (juce::Rectangle<double> (x, (c->pan ? PAN - REACH - .03 : PEAK) * H, w, (c->pan ? 2 * REACH + .06 : LEVEL - PEAK) * H).toNearestInt());
      c->setDescription (fx.say (c->id_ (c->index)));
    }
  }
  std::array<double, 2> times { .25, .25 };
  double span = 1, clock = 0;
  std::array<float, (size_t) LONG> past {}; int64_t newest = 0;
  std::vector<std::unique_ptr<Cell>> cells;
};

/* ---------- Advanced Reverb. On the left, frequency: the blue curve is how long each frequency rings, the white one is the equalizer for what comes out, and
   the buttons above choose which of them has its points out. The picked point's numbers are beside the buttons, to type over. On the right, time: the sound
   itself, the wait before the room answers, and how the room dies away. */
class SpacePicture : public Picture {
public:
  explicit SpacePicture (Subject& s) : Picture (s, "How long each frequency rings, the equalizer, and the room over time"),
    tools ("Show", { "Decay", "EQ" }, [this] { return (int) eq; }, [this] (int i) { eq = i == 1; rebuild(); place(); moved = true; }) {
    std::vector<Point> p;
    for (int k = 0; k < 2; k++) for (int i = 0; i < (k ? 7 : 6); i++) {
      const auto f = id (k ? "eqFreq" : "bandFreq", i), v = k ? i == 0 || i == 6 ? std::string() : id ("eqGain", i) : id ("band", i);
      Point x { (k ? "EQ " : "Decay ") + juce::String (i + 1), HUES[std::min (i, 5)], k ? Point::Look::dot : Point::Look::ring, f, v, [this, f, v, k] { return std::pair (xOf (fx[f]) * WIDE, v.empty() ? yGain (-3) : k ? yGain (fx[v]) : yRing (fx[v])); }, [f, v, k] (double x_, double y) {
        Changes c { { f, fOf (x_ / WIDE) } }; const double up = std::abs (MID - y) < .012 ? 0 : (MID - y) / TALL;
        if (! v.empty()) c.emplace_back (v, k ? up * 18 : std::pow (2., up * 2));
        return c; }, [this, k] { return (int) eq == k; } };
      x.band = k * 10 + i; p.push_back (std::move (x));
    }
    p.push_back ({ "Pre-delay and mix", YELLOW, Point::Look::dot, "predelay", "mix", [this] { return std::pair (X (when.wait), BASE - fx["mix"] * HIGH_); }, [this] (double x, double y) { return Changes { tempo() ? note ("preNote", tOf (x)) : std::pair<std::string, Json> ("predelay", tOf (x)), { "mix", (BASE - y) / HIGH_ } }; } });
    p.push_back ({ "Decay and distance", ORANGE, Point::Look::dot, "decay", "distance", [this] { return std::pair (X (when.wait + fx["decay"]), BASE - fx["distance"] * HIGH_); }, [this] (double x, double y) { return Changes { { "decay", tOf (x) - when.wait }, { "distance", (BASE - y) / HIGH_ } }; } });
    p.push_back ({ "Length", GREEN, Point::Look::ring, "hold", {}, [this] { return std::pair (X (when.wait + when.hold), .93); }, [this] (double x, double) { const double t = tOf (x) - when.wait; return Changes { tempo() ? note ("holdNote", t) : std::pair<std::string, Json> ("hold", t) }; }, [this] { return cut(); } });
    points (std::move (p));
    addAndMakeVisible (tools); addAndMakeVisible (numbers); tools.setColour (on, GREY); tools.setColour (edge, GREY.withAlpha (.5f));
    sync();
  }
  bool shows (const Field& f) const override { return f.group != "EQ of the reverb" && f.group != "Decay by frequency"; } // they are in the picture
  void synced() override {
    when = daw::fx::spaceTimes (fx.p, fx.beat());
    list[13].across = tempo() ? "preNote" : "predelay"; list[15].across = tempo() ? "holdNote" : "hold";
    decay = daw::fx::spaceDecay (fx.p); bands = daw::fx::spaceBands (fx.p);
    apart = false; for (int i = 1; i < 6; i++) apart = apart || (fx[id ("eqGain", i)] != 0 && ! fx.is (id ("eqPlace", i).c_str(), "both"));
    for (const bool side : { false, true }) gains[side] = daw::fx::spaceEq (fx.p, side, fx.rate());
    // the room itself, when something turned that it is made of
    Json now = Json::array ({ fx.p.text ("kind"), fx.p.text ("shape"), cut() ? when.hold : 0. });
    for (const auto* k : { "size", "decay", "distance", "density", "bright" }) now.push_back (fx[k]);
    for (int i = 0; i < 6; i++) { const double v = fx[id ("band", i)]; now.push_back (v); if (v != 1) { now.push_back (fx[id ("bandFreq", i)]); if (i > 0 && i < 5) now.push_back (fx[id ("bandQ", i)]); } }
    if (now != made) {
      made = now; shape.clear(); loudest = 1e-6;
      const auto room = daw::fx::spaceRoom (fx.p, fx.beat(), RATE); // its shape is about the same at any rate
      const auto& s = room->sides; const size_t n = s[0].size();
      for (size_t i = 0; i < n; i += BLOCK) { float m = 0; for (size_t j = i; j < std::min (n, i + BLOCK); j++) m = std::max ({ m, std::abs (s[0][j]), std::abs (s[1][j]) }); shape.push_back (m); loudest = std::max (loudest, (double) m); }
    }
    tools.sync(); rebuild();
  }
  void resized() override { place(); arrange(); }
  void measure (double ms) override { came.tick (scope, ms); }
  void chosen (int i) override { if (const int b = list[(size_t) i].band; b >= 0) { pick[b >= 10] = b % 10; rebuild(); moved = true; } }
  bool picked (const Point& p) const override { return p.band >= 0 && p.band == (eq ? 10 : 0) + pick[eq]; }
  void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { // how wide the picked point's band is
    const int i = pick[eq];
    if (i < 1 || i > (eq ? 5 : 4) || (eq && i == 5) || (e.eventComponent == this && e.position.x > WIDE * getWidth())) return;
    const auto q = id (eq ? "eqQ" : "bandQ", i);
    if (! fx.p.has (q)) return;
    put ({ { q, std::clamp (fx[q] * std::exp ((std::abs (w.deltaY) > 0 ? -w.deltaY : w.deltaX) * (e.mods.isShiftDown() ? .05 : .25)), fx.dial (q).min, fx.dial (q).max) } }, "wheel" + q);
    sync();
  }

  void draw (Pen& d) override {
    const double W = std::round (d.W * WIDE), H = d.H, mix = fx["mix"]; const bool frozen = fx.is ("freeze", "on");
    { // ---------- frequency
      juce::Graphics::ScopedSaveState keep (d.g); d.g.reduceClipRegion (0, 0, (int) W, (int) H);
      d.fill (SOUND, d.spectrum (came, fx.rate(), 0, 0, W, H));
      for (const int f : LINES) d.box (white (0x1e), std::round (xOf (f) * W), 0, 1, H);
      for (const int k : { -2, -1, 0, 1, 2 }) d.box (white (k ? 0x17 : 0x50), 0, std::round (yRing (std::pow (2., k)) * H), W, 1);
      const auto curve = [&] (const std::function<double (double)>& f, Colour hue, double wide, std::initializer_list<float> dash = {}, Colour under = {}) {
        juce::Path p; for (double x = 0; x <= W; x += 2) trace (p, at (x, std::clamp (f (fOf (x / W)), -.1, 1.1) * H));
        d.line (hue, wide, p, dash);
        if (! under.isTransparent()) { p.lineTo (at (W, MID * H)); p.lineTo (at (0, MID * H)); p.closeSubPath(); d.fill (under, p); }
      };
      // the decay that the style itself has, as a dotted line under what the points make of it
      curve ([&] (double f) { return yRing (decay (f) / fx["decay"]); }, faint (RING, eq ? 0x40 : 0xa0), 1.5, { 2, 5 });
      const auto tone = [&] (float alpha) { for (const bool side : { true, false }) if (! side || apart) curve ([&] (double f) { return yGain (gains[side] (f)); }, (side ? PURPLE : WHITE).withAlpha (alpha), eq ? 2.5 : 1.5, {}, eq && ! side ? white (0x14) : Colour()); };
      if (! eq) tone (.45f);
      curve ([&] (double f) { return yRing (bands (f)); }, RING, eq ? 1.5 : 2.5, {}, eq ? Colour() : faint (RING, 0x26));
      if (eq) tone (1);
      for (const int f : LINES) d.words (hertz (f), xOf (f) * W + 4, H - 6, GREY);
      for (const int k : { -1, 0, 1 }) d.words (eq ? (k > 0 ? "+" : "") + number (k * 9, 0) + " dB" : fx.say ("decay", fx["decay"] * std::pow (2., k)), 6, yRing (std::pow (2., k)) * H - 4, eq ? GREY : RING);
      if (apart && eq) { d.words ("Mid", W - 62, H - 24, WHITE); d.words ("Side", W - 34, H - 24, PURPLE); }
      const auto [x, y] = list[(size_t) ((eq ? 6 : 0) + pick[eq])].at(); juce::Path ring; ring.addCentredArc ((float) (x * d.W), (float) (std::clamp (y, .04, .96) * H), 13, 13, 0, 0, 2 * juce::MathConstants<float>::pi, true); d.line (WHITE, 2, ring);
    }
    // ---------- time
    d.box (white (0x0b), W, 0, d.W - W, H); d.box (white (0x30), W, 0, 1, H);
    const double floor = BASE * H, step = BLOCK / RATE, from = std::floor (X (0) * d.W);
    for (const double t : { .1, .5, 1., 2., 5., 10. }) { const double x = X (t) * d.W; d.box (white (0x17), std::round (x), 0, 1, H); 
      if (d.W - W > 260 || (t != .5 && t != 2)) d.words (t < 1 ? "." + juce::String (juce::roundToInt (t * 10)) : juce::String (juce::roundToInt (t)) + " s", x, H - 6, GREY, Pen::middle);
    }
    d.box (WHITE.withAlpha ((float) std::min (1., 1.2 - mix * .8)), from - 1, floor - HIGH_ * H, 3, HIGH_ * H); // the sound itself
    juce::RectangleList<float> bars;
    for (double x = from; x < d.W; x += 3) {
      const double a = tOf (x / d.W) - when.wait, z = tOf ((x + 3) / d.W) - when.wait;
      if (z <= 0) continue;
      float m = 0; const int first = std::max (0, (int) std::floor (a / step)), end = std::min ((int) shape.size(), std::max (first + 1, (int) std::ceil (z / step)));
      for (int j = first; j < end; j++) m = std::max (m, shape[(size_t) j]);
      const double y = frozen ? .62 : m > 0 ? std::clamp ((20 * std::log10 (m / loudest) + 60) / 60, 0., 1.) : 0;
      if (y > 0) bars.addWithoutMerging ({ (float) x, (float) (floor - y * HIGH_ * H), 2, (float) (y * HIGH_ * H) });
    }
    d.g.setColour ((frozen ? FROST : RING).withAlpha ((float) (.35 + mix * .65) * d.bright)); d.g.fillRectList (bars);
    if (frozen) d.words ("Frozen: nothing new comes in", (W + d.W) / 2, floor + 16, FROST, Pen::middle);
    d.words (when.wait > 0 ? fx.say (tempo() ? "preNote" : "predelay") : juce::String ("No wait"), W + 9, 17, YELLOW); d.words ("mix " + fx.say ("mix"), W + 9, 33, YELLOW);
    d.words ("Decay " + fx.say ("decay"), d.W - 9, 17, ORANGE, Pen::right); d.words ("distance " + fx.say ("distance"), d.W - 9, 33, ORANGE, Pen::right);
    if (cut()) { const double x = list[15].at().first * d.W; const bool right = x > d.W - 90; d.line (faint (GREEN, 0x90), 1.5, x, floor - HIGH_ * H, x, H * .93, { 2, 4 }); d.words ("Length " + fx.say (tempo() ? "holdNote" : "hold"), x + (right ? -13 : 13), H * .93 + 4, GREEN, right ? Pen::right : Pen::left); }
  }

private:
  static constexpr double PAD = .3, WIDE = 1 - PAD, MID = .54, TALL = .36, LAST = 13, T0 = .055, BASE = .84, HIGH_ = .62, RATE = 24000; // of the height, for four times the decay or 18 dB; seconds
  static constexpr size_t BLOCK = 64;
  static inline const Colour HUES[] { Colour (0xffff7b7b), Colour (0xffffa552), Colour (0xffffd84d), Colour (0xffa5e36a), Colour (0xff55dcc7), Colour (0xff74bdff) }, RING { 0xff6fd3ff }, FROST { 0xffe8fbff };
  static std::string id (const char* k, int i) { return k + std::to_string (i + 1); }
  static double X (double t) { return WIDE + PAD * (T0 + std::pow (std::clamp (t, 0., LAST) / LAST, .4) * (.94 - T0)); }
  static double tOf (double x) { return std::pow (std::clamp (((x - WIDE) / PAD - T0) / (.94 - T0), 0., 1.), 2.5) * LAST; }
  static double yRing (double v) { return MID - std::log2 (v) / 2 * TALL; }
  static double yGain (double db) { return MID - db / 18 * TALL; }
  bool tempo() const { return fx.is ("sync", "tempo"); }
  bool cut() const { return ! fx.is ("shape", "open"); }
  std::pair<std::string, Json> note (const char* k, double t) const { return { k, std::clamp ((double) nearest (daw::fx::SPACE_NOTES, fx.beat(), t), fx.dial (k).min, fx.dial (k).max) }; }

  void rebuild() {
    const int i = pick[eq]; const bool ends = eq && (i == 0 || i == 6);
    numbers.show ({}, HUES[std::min (i, 5)], eq ? ends ? std::vector<std::string> { id ("eqFreq", i), id ("eqSlope", i) } : std::vector<std::string> { id ("eqFreq", i), id ("eqGain", i), id ("eqQ", i), id ("eqPlace", i) } : std::vector<std::string> { id ("bandFreq", i), id ("band", i), id ("bandQ", i) });
  }
  void arrange() { tools.setBounds (6, 5, tools.wide(), 22); numbers.arrange (tools.getRight() + 6, 5); }
  bool eq = false, apart = false; int pick[2] { 3, 3 };
  OneOf tools; Numbers numbers { fx, [this] (const Changes& c, const std::string& k) { put (c, k); sync(); } };
  daw::fx::SpaceTimes when { 0, 1 };
  daw::fx::Curve decay, bands, gains[2];
  Json made; std::vector<float> shape; double loudest = 1;
  Spectrum came { G::earL };
};

} // namespace

std::unique_ptr<Picture> delayPicture (Subject& s) { return std::make_unique<DelayPicture> (s); }
std::unique_ptr<Picture> spacePicture (Subject& s) { return std::make_unique<SpacePicture> (s); }

} // namespace ui
