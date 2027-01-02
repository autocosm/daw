/* The picture of De-Bleed, as src/debleed-view.js of the Chrome version. */
#include "../edit/Learn.h"
#include "../engine/effects/Bleed.h"
#include "Picture.h"

namespace ui {

using namespace pic;
using G = daw::Glass;

namespace {

void to (juce::Path& p, double x, double y) { trace (p, { (float) x, (float) y }); }

/* - Left, by frequency: this microphone, gray, and what is left of it, green. The pink line is how loud the bleed comes in, and Duck turns down what does not stand out over the dotted one.
     The yellow curve lifts or lowers that: Sensitivity for all of it, three points around one frequency each. The S plays what is taken away there. The two rings on the rail are the range.
   - Right on top, how Duck goes about it: after the sound that is wanted it goes down within Release, by Duck at most, and comes back up after Tail.
   - Right below, how the other microphone's sound arrives in this one, as it was learned: how much later, how loud, and all its reflections. Length says how much of that is used, and
     Cancel how much of it is taken away. */
class BleedPicture : public Picture {
public:
  explicit BleedPicture (Subject& s) : Picture (s, "By frequency, this microphone, the bleed in it and what is left; how it is turned down; and how the other microphone arrives here"),
    with (s, "Take out", "Take out: choose a track", [this] (const std::string& id) { put ({ { "key", id } }, once ("key")); sync(); if (! id.empty() && ! bleed) fx.host.learner().begin (fx.strip, fx.id); }),
    alone ("Solo", { "Solo off", "This mic", "Other mic", "Both" }, [this] { return soloed(); }, [this] (int i) { hear (i); }),
    compare ("A/B", { "With", "Without" }, [this] { return bypassed() ? 1 : 0; }, [this] (int i) { listen (i ? "aside" : ""); }) {
    const auto ready = [this] { return bleed.has_value(); };
    std::vector<Point> p;
    for (int n = 1; n <= 3; n++) {
      const auto f = "freq" + std::to_string (n), a = "amount" + std::to_string (n);
      p.push_back ({ "Point " + juce::String (n), MORE, Point::Look::badge, f, a, [this, f, a] { return std::pair (at (fx[f]), yOf (fx["sense"] + fx[a])); }, [this, f, a] (double x, double y) { return Changes { { f, fOf (x / F) }, { a, dbOf (y) - fx["sense"] } }; }, ready });
      p.back().face = juce::String (n); p.back().band = n;
    }
    p.push_back ({ "Sensitivity", MORE, Point::Look::slim, {}, "sense", [this] { return std::pair (F - .017, yOf (fx["sense"])); }, [] (double, double y) { return Changes { { "sense", dbOf (y) } }; }, ready });
    p.push_back ({ "From", RANGE, Point::Look::ring, "low", {}, [this] { return std::pair (edge (fx["low"]), RAIL); }, [this] (double x, double) { return Changes { { "low", x <= .01 ? LOW : std::min (fOf (x / F), fx["high"] / 1.1) } }; } });
    p.push_back ({ "Up to", RANGE, Point::Look::ring, "high", {}, [this] { return std::pair (edge (fx["high"]), RAIL); }, [this] (double x, double) { return Changes { { "high", x >= F - .01 ? HIGH : std::max (fOf (x / F), fx["low"] * 1.1) } }; } });
    p.push_back ({ "Release", TIME, Point::Look::dot, "release", {}, [this] { return std::pair (A + wide (0), depth (fx["duck"])); }, [this] (double x, double) { return Changes { { "release", thin (0, x - A) } }; } });
    p.push_back ({ "Duck", DOWN, Point::Look::slim, {}, "duck", [this] { return std::pair ((A + WIDE * .34 + Z) / 2, depth (fx["duck"])); }, [] (double, double y) { return Changes { { "duck", (y - U0) / (U1 - U0) * MOST } }; }, {}, false, true });
    p.push_back ({ "Tail", TIME, Point::Look::dot, "tail", {}, [this] { return std::pair (Z + wide (1), depth (fx["duck"])); }, [this] (double x, double) { return Changes { { "tail", thin (1, x - Z) } }; } });
    p.push_back ({ "Length and Cancel", PATH, Point::Look::dot, "length", "cancel", [this] { return std::pair (tx (bleed->arrive + fx["length"]), cut (fx["cancel"])); }, [this] (double x, double y) { return Changes { { "length", xt (x) - bleed->arrive }, { "cancel", (V1 - y) / (V1 - V0) } }; }, [this] { return helps(); } });
    points (std::move (p));
    solo ({ [this] { return bleed ? pick - 1 : -1; }, [this] { return fx.listening() == around(); }, [this] (bool v) { listen (v ? around() : ""); }, [this] { return "what is taken away around point " + juce::String (pick); }, [this] (double dx, const std::string& k) {
      const auto f = "freq" + std::to_string (pick); put ({ { f, std::clamp (fx[f] * std::exp (dx / F * SPAN), LOW, HIGH) } }, k); sync(); } });
    teach.size = gone.size = 12.5f;
    teach.onClick = [this] { fx.host.learner().press (fx.strip, fx.id); };
    gone.onClick = [this] { listen (fx.listening() == "taken" ? "" : "taken"); };
    above.row ({ { &with, 0 }, { &teach, 108 } }); above.row ({ { &alone, 0 } }); above.row ({ { &compare, 0 }, { &gone, 108 } });
    sync();
  }
  bool shows (const Field& f) const override { const char n = f.id.back(); return f.id != "key" && (n < '1' || n > '3' || n - '0' == pick); }
  juce::Component* head() override { return &above; }
  int headTall (int) override { return above.tall(); }
  void chosen (int i) override { if (i > 2 || i + 1 == pick) return; const bool on = fx.listening().starts_with ("point"); pick = i + 1; if (on) fx.listen (around()); if (picking) picking(); sync(); }
  bool picked (const Point& p) const override { return p.band == pick; }
  bool off (const Point& p) const override { return p.band > 0 && p.band != pick && fx["amount" + std::to_string (p.band)] == 0; }
  void synced() override {
    const auto& d = fx.data();
    const auto it = d.find ("learned"); const auto& now = it == d.end() ? nothing : *it;
    const auto from = d.value ("key", std::string());
    with.sync (from);
    if (now != learned || from != of) { learned = now; of = from; bleed = daw::fx::Bleed::of (d); whole.reset(); }
    if (helps() && ! whole) { whole = daw::fx::bleedFilter (*bleed, fx.rate()); made = {}; }
    if (helps()) if (const std::array<double, 3> is { fx["length"], fx["low"], fx["high"] }; made.empty() || is != sought) { sought = is; used = daw::fx::bleedCut (*whole, *bleed, fx.p, fx.rate()); made = { 1 }; path.clear(); }
    if (! bleed && ! fx.listening().empty()) fx.listen ({});
    told();
    const auto* t = fx.host.desk().song().strip (daw::edit::Place (fx.strip).track);
    const bool had = alone.isVisible(); alone.setVisible (t && other()); alone.sync(); compare.sync();
    compare.setEnabled (bleed.has_value()); gone.setEnabled (bleed.has_value()); gone.setToggleState (fx.listening() == "taken", juce::dontSendNotification);
    if (had != alone.isVisible()) { above.resized(); if (picking) picking(); }
  }
  void told() override { const auto part = making(); teach.setEnabled (other() != nullptr); teach.say (part.has_value(), "Learning " + juce::String (juce::roundToInt (part.value_or (0) * 100)) + "%"); if (! part) teach.setButtonText (bleed ? "Learn again" : "Learn"); moved = true; }
  void measure (double ms) override {
    if (const auto part = making(); part || learning) { learning = part.has_value(); told(); }
    mine.tick (scope, ms); theirs.tick (scope, ms); rest.tick (scope, ms);
    levels (mine, own); levels (rest, left); if (other()) levels (theirs, far); else far.fill (-200);
  }
  void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { // over the left part the width of the point that is picked, over the upper right Duck
    const auto at_ = e.getEventRelativeTo (this).position; const double x = at_.x / (float) getWidth(), y = at_.y / (float) getHeight(), by = (std::abs (w.deltaY) > 0 ? w.deltaY : -w.deltaX) * (e.mods.isShiftDown() ? .1 : 1);
    if (x <= F) { const auto id = "width" + std::to_string (pick); put ({ { id, std::clamp (fx[id] * std::exp (-by * .4), .3, 4.) } }, "wheel"); } else if (y <= .5) put ({ { "duck", std::clamp (fx["duck"] - by * 4, 0., MOST) } }, "wheel duck"); else return;
    sync();
  }

  void draw (Pen& d) override {
    const double W = d.W, H = d.H, w = std::round (W * F), base = BASE * H, top = H * .06;
    const bool past = bypassed(), through = bleed && fx.on() && ! past && other(), taken = ! fx.listening().empty() && ! past;
    if (past) d.bright = .4f;
    const float bright = d.bright;
    const auto X = [&] (size_t i) { return (double) i / (COLS - 1) * w; };
    const auto Y = [&] (double db) { return top + std::clamp ((-14 - db) / 76, 0., 1.) * (base - top); };
    const auto hz = [] (size_t i) { return fOf ((double) i / (COLS - 1)); };
    const double low = std::min (fx["low"], fx["high"]), high = std::max (fx["low"], fx["high"]);

    // by frequency
    for (const int f : { 100, 1000, 10000 }) d.box (white (0x17), std::round (xOf (f) * w), 0, 1, base);
    d.box (white (0x26), 0, std::round (MID * H), w, 1);
    const auto area = [&] (const Levels& v, Colour c) { juce::Path p; to (p, 0, base); for (size_t i = 0; i < COLS; i++) to (p, X (i), Y (v[i])); to (p, w, base); p.closeSubPath(); d.fill (c, p); };
    area (own, Colour (0x668f8aa8)); if (through) area (left, faint (taken ? DOWN : LEFT, 0xa0));
    if (bleed) {
      juce::Graphics::ScopedSaveState keep (d.g); d.g.reduceClipRegion (0, 0, (int) w, (int) base);
      juce::Path first, now; bool on1 = false, on2 = false;
      for (size_t i = 0; i < COLS; i++) {
        const auto e = daw::fx::bleedAt (*bleed, fx.p, helps() ? used.reach : 0, hz (i));
        const auto add = [&] (juce::Path& p, bool& on, std::optional<double> v) { if (! v || far[i] < -110) { on = false; return; } const juce::Point<float> a ((float) X (i), (float) Y (far[i] + *v)); if (on) p.lineTo (a); else p.startNewSubPath (a); on = true; };
        add (first, on1, e.first); add (now, on2, e.now);
      }
      d.line (BLEED, 1.8, first); if (fx["duck"] > 0) d.line (MORE, 1.2, now, { 2, 3 });
      juce::Path curve; for (size_t i = 0; i < COLS; i++) to (curve, X (i), yOf (daw::fx::bleedShape (fx.p, hz (i))) * H);
      d.line (MORE, 2.2, curve); to (curve, w, MID * H); to (curve, 0, MID * H); curve.closeSubPath(); d.fill (faint (MORE, 0x1f), curve);
    }
    const double a = at (low) * W, b = at (high) * W;
    d.bright = 1;
    d.box (Colour (0x9c17161c), 0, 0, a, base); d.box (Colour (0x9c17161c), b, 0, w - b, base);
    d.bright = bright;
    if (low > LOW) d.box (RANGE, a, 0, 1, base);
    if (high < HIGH) d.box (RANGE, b, 0, 1, base);
    d.box (white (0x1c), 0, RAIL * H - 1, w, 2); d.box (RANGE, a, RAIL * H - 1.5, b - a, 3);
    for (const int f : { 100, 1000, 10000 }) d.words (hertz (f), xOf (f) * w, H - 4, GREY, Pen::middle);
    if (! bleed) {
      const auto part = making(); const auto* o = other();
      const auto& song = fx.host.desk().song();
      d.bright = 1;
      d.words (part ? "Learning how " + str (o ? o->name : "the other track") + " arrives here" : song.tracks.size() + song.buses.size() < 2 ? juce::String ("This needs another track to take out") : ! o ? juce::String ("Choose the other microphone under Take out") : juce::String ("Press Learn to find out how it arrives here"), w / 2, H * .3, WHITE, Pen::middle);
      if (part) { d.words (juce::String (juce::roundToInt (*part * 100)) + "%", w / 2, H * .3 + 18, WHITE, Pen::middle); d.box (white (0x26), w * .3, H * .3 + 28, w * .4, 4); d.box (MORE, w * .3, H * .3 + 28, w * .4 * *part, 4); }
      d.bright = bright;
    } else {
      d.words ("Amount at " + juce::String (pick) + ": " + fx.say ("amount" + std::to_string (pick)), 8, 16, MORE);
      d.words ("Bleed", 8, 32, BLEED); d.words ("This mic", 48, 32, GREY); d.words (taken ? "What is taken away" : "What is left", 104, 32, taken ? DOWN : LEFT);
    }

    // how Duck goes about it
    d.box (white (0x0b), w, 0, W - w, H); d.box (white (0x30), w, 0, 1, H); d.box (white (0x30), w, std::round (H * .5), W - w, 1);
    const double x0 = X0 * W, x1 = X1 * W, u0 = U0 * H, u1 = U1 * H, lo = depth (fx["duck"]) * H, r = (A + wide (0)) * W, z = Z * W, t = (Z + wide (1)) * W, up = t + .04 * WIDE * W;
    for (const int v : { 10, 20, 30 }) d.box (white (0x14), x0, std::round (depth (v) * H), x1 - x0, 1);
    d.box (faint (LEFT, 0x30), x0, u1 + 3, A * W - x0, 4); d.box (faint (BLEED, 0x90), x0, u1 + 9, z - x0, 4);
    juce::Path line; to (line, x0, u0); to (line, A * W, u0); to (line, r, lo); to (line, t, lo); to (line, up, u0); to (line, x1, u0);
    auto under = line; to (under, x1, u1); to (under, x0, u1); under.closeSubPath(); d.fill (faint (DOWN, 0x24), under); d.line (WHITE, 2.5, line);
    d.words ("Release " + fx.say ("release"), x0, 16, TIME); d.words ("Duck " + fx.say ("duck"), x1 - 4, u1 - 6, DOWN, Pen::right); d.words ("Tail " + fx.say ("tail"), x1, 16, TIME, Pen::right);

    // how the other microphone arrives
    const double v0 = V0 * H, v1 = V1 * H, mid = (v0 + v1) / 2, tall = (v1 - v0) / 2;
    if (helps()) {
      const int n = std::max (20, juce::roundToInt (x1 - x0));
      trail (n);
      for (const int ms : { 0, 10, 50, 100 }) { const double x = std::round (tx (ms / 1000.) * W); d.box (white (0x17), x, v0, 1, v1 - v0); d.words (juce::String (ms) + (ms == 100 ? " ms" : ""), x, H - 4, GREY, Pen::middle); }
      for (const auto& [q, color, s] : { std::tuple (&path[0], Colour (0xaa8f8aa8), tall), std::tuple (&path[1], PATH, tall * fx["cancel"]) }) for (int i = 0; i < n; i++) { const auto [most, least] = (*q)[(size_t) i]; const double y = mid - most * s, y2 = mid - least * s; if (y2 - y > .3) d.box (color, x0 + i, y, 1, std::max (1., y2 - y)); }
      const double cx = tx (bleed->arrive + fx["length"]) * W, cy = cut (fx["cancel"]) * H;
      d.box (PATH, cx, cy, 1, v1 - cy); d.line (PATH, 1, x0, cy, cx, cy, { 3, 3 });
      const double ms = bleed->arrive * 1000;
      d.words ((std::abs (ms) < .05 ? juce::String ("Arrives at the same time") : "Arrives " + juce::String (std::abs (ms), 1) + " ms " + (ms > 0 ? "later" : "earlier")) + ", " + number (number_ ("level"), 0) + " dB" + (learned.value ("flip", false) ? ", flipped" : ""), x0, H * .5 + 16, PATH);
      if (x1 - x0 > 260) d.words (fx["cancel"] > 0 ? "Cancel " + fx.say ("cancel") : juce::String ("Cancel off"), x1, H * .5 + 16, GREY, Pen::right);
    } else if (bleed) { 
      const bool narrow = x1 - x0 < 290; double y = mid - (narrow ? 14 : 6);
      for (const char* said : { "It arrives a different way every time,", narrow ? "so there is nothing for Cancel." : "so there is nothing for Cancel. Duck does the work.", narrow ? "Duck does the work." : "" }) { d.words (said, x0, y, GREY); y += 17; }
    }
    else d.words ("How the other mic arrives here", (x0 + x1) / 2, mid, GREY, Pen::middle);

    // by how much it is quieter now
    if (through && ! taken) { const auto sum = [] (const Levels& v) { double s = 0; for (const double x : v) s += std::pow (10., x / 10); return 10 * std::log10 (s + 1e-12); }; if (const double loud = sum (own); loud > -75) d.words (number (std::min (0., sum (left) - loud)) + " dB now", w - 26, 16, LEFT, Pen::right); }
  }

private:
  static constexpr size_t COLS = 200;
  using Levels = std::array<double, COLS>;
  // of the picture: the left part; the middle and the height of the yellow curve, for so many decibels; the upper right, the lower right, and the seconds it shows; the most that Duck does
  static constexpr double F = .6, MID = .4, TALL = .3, REACH = 24, BASE = .84, RAIL = .9, X0 = F + .035, X1 = .978, WIDE = X1 - X0, U0 = .12, U1 = .42, V0 = .63, V1 = .9, BEFORE = .006, AFTER = .16, MOST = 40;
  static constexpr double A = X0 + .13 * WIDE, Z = X0 + .64 * WIDE, PARTS[2][2] { { .04, .3 }, { 0, .3 } }; // where the wanted sound ends, and the bleed; the least width of Release and Tail, and how much more there is with the knob all the way up
  static constexpr const char* TIMES[2] { "release", "tail" };
  static inline const Colour LEFT { 0xff8fe3a4 }, BLEED { 0xffff8fc7 }, MORE { 0xffffd84d }, DOWN { 0xffff8a8a }, TIME { 0xffd9a2ff }, PATH { 0xff6fd3ff }, RANGE { 0xff6fd3ff };
  static double at (double f) { return xOf (f) * F; }
  static double edge (double f) { return std::clamp (at (f), .008, F - .008); } // where its ring is all to be seen
  static double yOf (double db) { return MID - db / REACH * TALL; }
  static double dbOf (double y) { return (MID - y) / TALL * REACH; }
  static double depth (double db) { return U0 + std::clamp (db / MOST, 0., 1.) * (U1 - U0); }
  static double cut (double v) { return V1 - (V1 - V0) * v; }
  static double tx (double t) { return X0 + std::sqrt (std::clamp ((t + BEFORE) / (AFTER + BEFORE), 0., 1.)) * WIDE; }
  static double xt (double x) { const double v = std::clamp ((x - X0) / WIDE, 0., 1.); return v * v * (AFTER + BEFORE) - BEFORE; }
  double wide (size_t i) const { return (PARTS[i][0] + PARTS[i][1] * fx.dial (TIMES[i]).position (fx[TIMES[i]])) * WIDE; }
  double thin (size_t i, double w) const { return fx.dial (TIMES[i]).value (std::clamp ((w / WIDE - PARTS[i][0]) / PARTS[i][1], 0., 1.)); }

  const daw::edit::Track* other() const { return fx.track (fx.data().value ("key", std::string())); }
  bool helps() const { return bleed && bleed->high > 0; }
  bool bypassed() const { return fx.listening() == "aside"; }
  std::string around() const { return "point" + std::to_string (pick); }
  std::optional<double> making() const { return fx.host.learner().making (fx.id); }
  double number_ (const char* k) const { const auto it = learned.find (k); return it != learned.end() && it->is_number() ? it->get<double>() : 0; }
  void listen (const std::string& what) { fx.listen (what); sync(); }
  /* The power at each of some places from the lowest to the highest frequency, in decibels, with 3 more for every octave up, as our ears judge it. */
  void levels (const Spectrum& s, Levels& out) const {
    const double hz = fx.rate() / Spectrum::WIDE; constexpr int n = Spectrum::WIDE / 2;
    for (size_t i = 0; i < COLS; i++) {
      const double f = fOf ((double) i / (COLS - 1)), a = f * .985 / hz, b = f * 1.015 / hz;
      double db;
      if (b - a < 1) { const double m = f / hz; const int j = std::min (n - 2, (int) m); const double u = m - j; db = s.bin (j) * (1 - u) + s.bin (j + 1) * u; }
      else { double sum = 0; int c = 0; for (int j = (int) a; j < std::min ((double) n, b); j++) { sum += std::pow (10., s.bin (j) / 10); c++; } db = 10 * std::log10 (sum / std::max (1, c) + 1e-20); }
      out[i] = db + 3 * std::log2 (f / 1000);
    }
  }
  /* The filter, and what is used of it, as the highest and the lowest value for every pixel. */
  void trail (int n) {
    if (path.size() == 2 && (int) path[0].size() == n) return;
    path.assign (2, std::vector<std::pair<double, double>> ((size_t) n));
    double top = 1e-9; const double rate = fx.rate();
    for (const auto& [f, out] : { std::pair (static_cast<const daw::fx::BleedFilter*> (&*whole), &path[0]), std::pair (static_cast<const daw::fx::BleedFilter*> (&used), &path[1]) }) for (const auto& side : f->sides) for (const auto& x : side) for (size_t i = 0; i < x.size(); i++) {
      const double t = ((double) i - f->pre) / rate; const int at_ = (int) ((tx (t) - X0) / WIDE * n);
      if (t < -BEFORE || at_ >= n) continue;
      auto& q = (*out)[(size_t) at_]; q.first = std::max (q.first, (double) x[i]); q.second = std::min (q.second, (double) x[i]); top = std::max (top, (double) std::abs (x[i]));
    }
    for (auto& all : path) for (auto& [a, b] : all) { a = std::pow (a / top, .45); b = -std::pow (-b / top, .45); }
  }
  /* Which of the two microphones is heard: the tracks' own solos, so they show on the tracks too. -1 if others are as well. */
  std::vector<std::string> solos() const {
    std::vector<std::string> out; const auto& s = fx.host.desk().song();
    for (const auto* all : { &s.tracks, &s.buses }) for (const auto& t : *all) {
      bool drum = false;
      for (const auto& id : drumStrips (*t)) if (const auto* x = fx.host.desk().at (id); x && x->strip.solo) { out.push_back (id); drum = true; }
      if (t->strip.solo && ! drum) out.push_back (t->id);
    }
    return out;
  }
  int soloed() const {
    const auto on = solos(); if (on.empty()) return 0;
    if (! std::ranges::all_of (on, [&] (const auto& x) { return x == fx.strip || x == of; })) return -1;
    return on.size() > 1 ? 3 : on[0] == fx.strip ? 1 : 2;
  }
  void hear (int which) {
    std::vector<std::string> want; if (which & 1) want.push_back (fx.strip);
    if (which & 2) if (other()) want.push_back (of);
    const auto on = solos();
    fx.host.desk().turn ([&] (daw::edit::Song& s) {
      for (const auto& id : on) if (std::ranges::find (want, id) == want.end()) daw::edit::turnStrip (s, id, [] (daw::Strip& x) { x.solo = false; });
      for (const auto& id : want) if (std::ranges::find (on, id) == on.end()) daw::edit::turnStrip (s, id, [] (daw::Strip& x) { x.solo = true; });
    });
    sync();
  }

  Json learned; const Json nothing; std::string of; // the other track
  std::optional<daw::fx::Bleed> bleed; std::optional<daw::fx::BleedFilter> whole; daw::fx::BleedFilter used; std::array<double, 3> sought {}; std::vector<int> made;
  std::vector<std::vector<std::pair<double, double>>> path;
  Levels own = flat(), far = flat(), left = flat(); static Levels flat() { Levels x; x.fill (-200); return x; }
  Spectrum mine { G::inL, .75 }, theirs { G::earL, .75 }, rest { G::outL, .75 };
  int pick = 2; bool learning = false;
  Listener teach { "Learn", "Learn how the other microphone arrives here" }; Press gone { "Hear removed" };
  TrackChoice with; OneOf alone, compare; Rows above;
};

} // namespace

std::unique_ptr<Picture> bleedPicture (Subject& s) { return std::make_unique<BleedPicture> (s); }

} // namespace ui
