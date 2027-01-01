/* The picture of Width, as src/width-view.js of the Chrome version. */
#include "Picture.h"

namespace ui {

using namespace pic;
using G = daw::Glass;

namespace {

juce::Point<float> at (double x, double y) { return { (float) x, (float) y }; }
double ten (double db) { return std::pow (10., db / 10); }

/* - Left, by frequency, with the left side on top and the right side at the bottom: a slab for each band, as tall as it is wide. Its numbered node sets the width
     and moves the band, the handle under it adds Spread, the ring on its middle line is Pan. On the rail are the borders between the bands, and Mono below. Behind
     them is where the sound that comes out really is: mono is a thin line in the middle.
   - Right, the scope: every moment as a dot, straight up when both sides are the same. Outside the two slanted lines they work against each other. Beside it is
     how alike they are, from +1 to -1, below it which side is louder, and what it was over the last seconds.
   A double-click splits a band in two. */
class WidthPicture : public Picture {
public:
  explicit WidthPicture (Subject& s) : Picture (s, "The width of each band by frequency, and a scope of the left and right side"),
    scopes ("Scope", { "Dots", "Rays", "X/Y" }, [] { return look; }, [this] (int i) { look = i; scopes.sync(); trail = {}; rays.fill (0); moved = true; }),
    keys ([this] { return faces(); }, [this] (int i) { if (i < count()) choose (i + 1); else spare(); }) {
    std::vector<Point> p;
    for (int n = 1; n <= MOST; n++) {
      const auto band = "Band " + juce::String (n); const auto hue = HUES[n - 1]; const auto here = [this, n] { return n <= count(); };
      p.push_back ({ band, hue, Point::Look::badge, {}, id ("width", n), [this, n] { return std::pair (middle (n) * F, line (n) - half (n)); }, [this, n] (double x, double y) { auto c = shift (n, x / F); c.emplace_back (id ("width", n), round (snug (std::clamp ((line (n) - y) / REACH * 2, 0., 2.), 1, .025))); return c; }, here });
      p.back().face = juce::String (n); p.back().band = n;
      p.push_back ({ band + " spread", hue, Point::Look::cap, {}, id ("spread", n), [this, n] { return std::pair (middle (n) * F, under (n) + v ("spread", n) * EXTRA); }, [this, n] (double, double y) { return Changes { { id ("spread", n), round (std::clamp ((y - under (n)) / EXTRA, 0., 1.)) } }; }, here, false, true });
      p.back().band = 10 + n;
      p.push_back ({ band + " pan", hue, Point::Look::ring, {}, id ("pan", n), [this, n] { const auto b = band_ (n); return std::pair ((xOf (b.low) * .76 + xOf (b.high) * .24) * F, line (n)); }, [n] (double, double y) { return Changes { { id ("pan", n), round (snug (std::clamp ((y - MID) / REACH, -1., 1.), 0, .04)) } }; }, here, false, true });
      p.back().band = 10 + n;
    }
    for (int i = 1; i < MOST; i++) {
      p.push_back ({ "Border " + juce::String (i), WHITE, Point::Look::ring, id ("split", i), {}, [this, i] { return std::pair (xOf (band_ (i).high) * F, RAIL); }, [this, i] (double x, double) { return border (i, fOf (x / F)); }, [this, i] { return i < count(); } });
      p.back().both = [this, i] (const Changes& c) { return border (i, c[0].second.get<double>()); };
    }
    p.push_back ({ "Mono below", COOL, Point::Look::dot, "under", {}, [this] { return std::pair (std::max (.016, xOf (fx["under"]) * F), RAIL); }, [] (double x, double) { return Changes { { "under", x <= .017 ? LOW : std::clamp (fOf (x / F), LOW, 500.) } }; } });
    points (std::move (p));
    addAndMakeVisible (scopes); scopes.setColour (on, GREY); scopes.setColour (edge, GREY.withAlpha (.5f));
    above.row ({ { &keys, 0 } }); above.row ({ { &learn, 104 }, { &safe, 128 } }); above.row ({ { &hear, 62 }, { &mono, 108 } });
    learn.onClick = [this] { borders(); }; safe.onClick = [this] { narrow(); };
    hear.onClick = [this] { listen (only() ? 0 : pick, inMono()); }; mono.size = 12.5f; mono.onClick = [this] { listen (only(), ! inMono()); };
    solo ({ [this] { return (pick - 1) * 3; }, [this] { return only() > 0; }, [this] (bool b) { listen (b ? pick : 0, inMono()); }, [this] { return "band " + juce::String (pick); },
      [this] (double dx, const std::string& k) { put (shift (pick, middle (pick) + dx / F), k); sync(); } });
    pick = std::min (2, count());
    sync();
  }
  bool shows (const Field& f) const override { return f.group != "Bands" && (! f.group.starts_with ("Band ") || f.group == "Band " + std::to_string (pick)); } // the borders are in the picture
  juce::Component* head() override { return &above; }
  int headTall (int) override { return above.tall(); }
  void told() override { learn.say (finding && finding->kind == 1, share()); safe.say (finding && finding->kind == 2, share()); }
  void synced() override {
    if (pick > count()) { pick = count(); if (only()) fx.listen (""); if (picking) juce::MessageManager::callAsync ([self = juce::Component::SafePointer<WidthPicture> (this)] { if (self && self->picking) self->picking(); }); }
    keys.sync(); scopes.sync();
    hear.setToggleState (only() > 0, juce::dontSendNotification); mono.setToggleState (inMono(), juce::dontSendNotification);
  }
  void resized() override { const int w = std::min (scopes.wide(), (int) (getWidth() * (1 - F)) - 12); scopes.setBounds ((int) (getWidth() * F) + 6, 5, w, 22); place(); }

  void chosen (int i) override { if (const int b = list[(size_t) i].band; b > 0) choose (b > 10 ? b - 10 : b); }
  bool key (int i, const juce::KeyPress& k) override {
    const int b = list[(size_t) i].band;
    if (b < 1 || ! (k.isKeyCode (juce::KeyPress::deleteKey) || k.isKeyCode (juce::KeyPress::backspaceKey))) return false;
    remove (b > 10 ? b - 10 : b); return true;
  }
  void mouseDown (const juce::MouseEvent& e) override { const double x = e.position.x / (double) getWidth(); if (x < F && e.position.y < BASE * getHeight()) choose (bandAt (fOf (x / F))); }
  void mouseDoubleClick (const juce::MouseEvent& e) override { const double x = e.position.x / (double) getWidth(); if (x < F && e.position.y < BASE * getHeight()) add (fOf (x / F)); }
  void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override {
    if (e.getEventRelativeTo (this).position.x > F * getWidth()) return;
    put ({ { id ("width", pick), std::clamp (v ("width", pick) + (std::abs (w.deltaY) > 0 ? w.deltaY : -w.deltaX) * (e.mods.isShiftDown() ? .05 : .25), 0., 2.) } }, "wheel"); sync();
  }
  bool off (const Point& p) const override { return p.band > 0 && p.band < 10 && ! isOn (p.band); }
  bool picked (const Point& p) const override { return p.band == pick; }

  void measure (double ms) override {
    M.tick (scope, ms, .5, .5); S.tick (scope, ms, .5, -.5); L.tick (scope, ms, 1, 0); R.tick (scope, ms, 0, 1);
    const double keep = std::exp (-std::min (500., ms) / 900), hz = fx.rate() / Spectrum::WIDE; const int all = count();
    std::array<std::pair<double, double>, 5> sums {}; int n = 1;
    for (int i = 1; i < HALF; i++) { while (n < all && i * hz > band_ (n).high) n++; sums[(size_t) n].first += ten (M.bin (i)); sums[(size_t) n].second += ten (S.bin (i)); }
    for (size_t i = 1; i <= MOST; i++) { heard[i].first = heard[i].first * keep + sums[i].first * (1 - keep); heard[i].second = heard[i].second * keep + sums[i].second * (1 - keep); }
    const auto *a = scope.last (G::outL, 4096), *b = scope.last (G::outR, 4096); double ll = 0, rr = 0, lr = 0;
    for (int i = 0; i < 4096; i++) { ll += (double) a[i] * a[i]; rr += (double) b[i] * b[i]; lr += (double) a[i] * b[i]; }
    if (ll + rr <= 1e-7) alike.reset();
    else { const double c = ll * rr > 1e-14 ? lr / std::sqrt (ll * rr) : 0, k = 1 - std::pow (.85, ms / (1000 / 60.)), x = std::sqrt (rr), y = std::sqrt (ll); alike = alike ? *alike + (c - *alike) * k : c; lean += ((x - y) / (x + y) - lean) * k; }
    if ((noted += ms) > 60) { noted = std::fmod (noted, 60); past.push_back (alike); if (past.size() > 170) past.erase (past.begin()); }
    passed += ms;
  }
  void draw (Pen& d) override { const double w = std::round (d.W * F); field (d, w); drawScope (d, w); passed = 0; }

private:
  static constexpr int MOST = 4, HALF = Spectrum::WIDE / 2;
  static constexpr double F = .68, MID = .44, REACH = .275, EXTRA = .07, GAP = .035, BASE = .89, RAIL = .95; // of the picture: F for the left part, REACH for 200%, EXTRA for all of Spread, GAP what its handle keeps from the slab
  static constexpr double LEAST = 1.2, LOWEST = 30, HIGHEST = 16000; // how narrow a band may get, and where borders can be
  static inline const Colour HUES[] { Colour (0xffff8f7a), Colour (0xffffc24d), Colour (0xffa5e36a), Colour (0xff55dcc7) }, COOL { 0xff6fd3ff }, HOT_ { 0xffff8a8a }, GOOD { 0xff8fe3a4 }, DIM { 0xffa8a3bf };
  static inline int look = 0; // kept while the app is open
  static std::string id (const char* k, int n) { return k + std::to_string (n); }
  static double snug (double v, double to, double by) { return std::abs (v - to) < by ? to : v; } // near a round value it holds on to that
  static double round (double v) { return std::round (v * 100) / 100; }
  static juce::String part (double v) { return juce::String (juce::roundToInt (v * 100)) + "%"; }
  double v (const char* k, int n) const { return fx[id (k, n)]; }
  int count() const { return std::clamp ((int) fx["bands"] > 0 ? (int) fx["bands"] : juce::String (fx.p.text ("bands")).getIntValue(), 1, MOST); }
  bool isOn (int n) const { return ! fx.is (id ("on", n).c_str(), "off"); }
  daw::fx::WideBand band_ (int n) const { return daw::fx::wideBand (fx.p, n); }
  double middle (int n) const { const auto b = band_ (n); return (xOf (b.low) + xOf (b.high)) / 2; }
  double line (int n) const { return MID + v ("pan", n) * REACH; }
  double half (int n) const { return v ("width", n) / 2 * REACH; }
  double under (int n) const { return line (n) + std::max (half (n) + GAP, .1); } // where the handle of Spread begins, clear of the one for the width
  int bandAt (double f) const { for (int n = 1; n < count(); n++) if (f <= band_ (n).high) return n; return count(); }

  // ---------- the bands beside each other
  /* What moving border i to a frequency changes. It stays between its neighbors. */
  Changes border (int i, double f) const { return { { id ("split", i), std::clamp (f, i > 1 ? band_ (i).low * LEAST : LOWEST, std::max (i > 1 ? band_ (i).low * LEAST : LOWEST, i < count() - 1 ? band_ (i + 1).high / LEAST : HIGHEST)) } }; }
  /* Moves band n by moving both of its borders. */
  Changes shift (int n, double to) const {
    const int last = count(); const double from = middle (n);
    if (last == 1 || std::abs (to - from) < 1e-6) return {};
    const double by = std::exp ((to - from) * SPAN * (n == 1 || n == last ? 2 : 1)); const auto b = band_ (n); // the band at either end has only one
    Changes c;
    if (n > 1) c = border (n - 1, std::clamp (b.low * by, 0., b.high / LEAST));
    if (n < last) for (auto& x : border (n, std::max (b.high * by, b.low * LEAST))) c.push_back (x);
    return c;
  }
  void like (Changes& c, int to, int from) const { for (const auto* k : { "width", "spread", "pan", "on" }) c.emplace_back (id (k, to), daw::edit::valueOf (fx.type, fx.data(), id (k, from))); }
  Json bands (int n) const { return daw::edit::valueOf (fx.type, fx.data(), "bands").is_string() ? Json (std::to_string (n)) : Json (n); }
  void add (double f) {
    const int all = count();
    if (all == MOST) { fx.host.say ("All four bands are in use. Remove one first."); return; }
    const int n = bandAt (f); const double low = std::max (LOWEST, band_ (n).low * (n > 1 ? LEAST : 1)), high = std::min (HIGHEST, band_ (n).high / (n < all ? LEAST : 1));
    if (low >= high) { fx.host.say ("This band is too narrow to split."); return; }
    Changes c { { "bands", bands (all + 1) } };
    for (int i = all; i >= n; i--) { like (c, i + 1, i); if (i < all) c.emplace_back (id ("split", i + 1), v ("split", i)); }
    c.emplace_back (id ("split", n), std::clamp (f, low, high));
    pick = n + 1; put (c, once ("add")); sync(); if (picking) picking();
  }
  /* Splits the widest band. */
  void spare() { int best = 1; for (int n = 2; n <= count(); n++) if (band_ (n).high / band_ (n).low > band_ (best).high / band_ (best).low) best = n; add (std::sqrt (band_ (best).low * band_ (best).high)); }
  /* The band below takes its place, or the one above when it is the lowest. */
  void remove (int n) {
    const int all = count();
    if (all < 2) return;
    if (only()) listen (0, inMono());
    Changes c { { "bands", bands (all - 1) } };
    for (int i = n; i < all; i++) like (c, i, i + 1);
    for (int i = std::max (1, n - 1); i < all - 1; i++) c.emplace_back (id ("split", i), v ("split", i + 1));
    pick = std::max (1, n - 1); put (c, once ("remove")); sync(); if (picking) picking();
  }
  void choose (int n) { if (n == pick) return; pick = n; if (only()) listen (n, inMono()); sync(); if (picking) picking(); }
  std::vector<Keys::Key> faces() { std::vector<Keys::Key> out; for (int n = 1; n <= MOST; n++) { const bool has = n <= count(); out.push_back ({ has ? juce::String (n) : juce::String ("+"), nullptr, HUES[n - 1], has && isOn (n), has && n == pick, ! has, false, has ? "Band " + juce::String (n) : juce::String ("Add a band") }); } return out; }

  // ---------- what is heard: all, one band, or what is left of it in mono
  int only() const { return std::atoi (fx.listening().c_str()); }
  bool inMono() const { return fx.listening().ends_with ("mono"); }
  void listen (int n, bool one) { fx.listen ((n ? std::to_string (n) : std::string()) + (one ? n ? " mono" : "mono" : "")); sync(); moved = true; }

  // ---------- listening to set something
  static constexpr int STEPS = 54; // from 40 Hz to 14 kHz, a sixth of an octave each or so
  static double stepOf (double f) { return std::log (f / 40) / std::log (350.) * STEPS; }
  struct Heard { std::array<double, STEPS> power {}; std::array<std::pair<double, double>, 5> bands {}; int looks = 0; };
  void listenFor (int kind, std::function<void (const Heard&)> done) {
    auto got = std::make_shared<Heard>();
    find ({ kind, 0, 0, [this, got] (double) {
      const double hz = fx.rate() / Spectrum::WIDE; double sum = 0; int n = 1;
      for (int i = 1; i < HALF; i++) {
        const double f = i * hz, m = ten (M.bin (i)), s = ten (S.bin (i)); const int k = (int) std::floor (stepOf (f));
        while (n < count() && f >= band_ (n).high) n++;
        sum += m + s; if (k >= 0 && k < STEPS) got->power[(size_t) k] += m + s; got->bands[(size_t) n].first += m; got->bands[(size_t) n].second += s;
      }
      if (sum < 1e-8) return false;
      got->looks++; return true;
    }, [got, done] { done (*got); } });
  }
  void borders() {
    if (count() < 2) { fx.host.say ("There is only one band, so no border. Add a band with +."); return; }
    listenFor (1, [this] (const Heard& h) {
      std::array<double, STEPS> db {}, soft {}; for (size_t i = 0; i < STEPS; i++) db[i] = 10 * std::log10 (h.power[i] / std::max (1, h.looks) + 1e-14);
      double avg = 0, tilt = 0, across = 0; constexpr double mean = (STEPS - 1) / 2.;
      for (size_t i = 0; i < STEPS; i++) { double sum = 0; int many = 0; for (size_t k = i ? i - 1 : 0; k < std::min<size_t> (STEPS, i + 2); k++) { sum += db[k]; many++; } soft[i] = sum / many; avg += soft[i] / STEPS; }
      for (size_t i = 0; i < STEPS; i++) { tilt += ((double) i - mean) * (soft[i] - avg); across += ((double) i - mean) * ((double) i - mean); }
      const auto rest = [&] (int i) { return soft[(size_t) i] - avg - tilt / across * (i - mean); }; // what is left when an even fall toward the highs is taken out
      static const std::vector<std::pair<double, double>> around[] { { { 90, 2500 } }, { { 80, 450 }, { 1500, 8000 } }, { { 70, 260 }, { 400, 2000 }, { 3000, 9000 } } };
      Changes c; juce::StringArray said; int n = 0;
      for (const auto& [a, b] : around[count() - 2]) { int best = (int) std::ceil (stepOf (a)); for (int k = best; k <= stepOf (b); k++) if (rest (k) < rest (best)) best = k; const double f = std::round (40 * std::pow (350., (best + .5) / STEPS)); c.emplace_back (id ("split", ++n), f); said.add (fx.say (id ("split", n), f)); }
      put (c, once ("learn")); sync();
      fx.host.say (juce::String (n == 1 ? "Put the border at " : "Put the borders at ") + said.joinIntoString (", ") + ", where the sound has the least. Undo brings the old " + (n == 1 ? "one" : "ones") + " back.");
    });
  }
  void narrow() {
    listenFor (2, [this] (const Heard& h) {
      Changes c; juce::StringArray said; double most = 0;
      for (int n = 1; n <= count(); n++) {
        const auto [m, s] = h.bands[(size_t) n]; const auto b = band_ (n); const double limit = b.high <= 260 ? .06 : .5; // how strong the sides may be against the middle: next to nothing in the lows
        most = std::max (most, 10 * std::log10 ((m + s) / std::max (m, 1e-20)));
        if (! (m + s > 1e-9) || s <= m * limit || (b.width == 0 && b.spread == 0)) continue;
        const double k = std::sqrt (m * limit / s), width = std::floor ((isOn (n) ? v ("width", n) : 1) * k * 100) / 100;
        c.emplace_back (id ("width", n), width); c.emplace_back (id ("spread", n), std::floor ((isOn (n) ? v ("spread", n) : 0) * k * 100) / 100); c.emplace_back (id ("on", n), "on"); said.add ("band " + juce::String (n) + " to " + part (width));
      }
      if (c.empty()) { fx.host.say ("It is safe already. The most a band loses in mono is " + number (most) + " dB."); return; }
      put (c, once ("safe")); sync();
      const auto last = said[said.size() - 1]; said.remove (said.size() - 1);
      fx.host.say ("Narrowed " + (said.isEmpty() ? last : said.joinIntoString (", ") + " and " + last) + ", so that little is lost in mono. Undo brings the old width back.");
    });
  }

  // ---------- drawing
  void field (Pen& d, double w) {
    const double H = d.H, base = BASE * H; const int all = count();
    juce::Graphics::ScopedSaveState keep (d.g); d.g.reduceClipRegion (0, 0, (int) w, (int) H);
    for (const int f : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 }) d.box (white (0x12), std::round (xOf (f) * w), 0, 1, base);
    const auto ends = [&] (int n) { const auto b = band_ (n); return std::pair (n == 1 ? 0. : xOf (b.low) * w, n == all ? w : xOf (b.high) * w); };
    for (int n = 1; n <= all; n++) { // the slabs
      const auto [a, b] = ends (n); const bool faded = ! isOn (n) || (only() && only() != n); const double c = line (n) * H, tall = half (n) * H, much = v ("spread", n) * EXTRA * H; const auto hue = HUES[n - 1];
      const auto f = [&] (int alpha) { return faint (hue, alpha).withMultipliedAlpha (faded ? .3f : 1.f); };
      d.box (f (n == pick ? 0x16 : 0x0a), a, 0, b - a, base); d.box (f (n == pick ? 0x4a : 0x30), a + 1, c - std::max (1., tall), b - a - 2, std::max (2., tall * 2));
      if (much > .5) { for (const double y : { c - tall - much, c + tall }) d.box (f (0x26), a + 1, y, b - a - 2, much); for (double x = a + 3; x < b - 3; x += 7) { d.box (f (0x90), x, c - tall - much, 3.5, 1); d.box (f (0x90), x, c + tall + much, 3.5, 1); } }
      if (fx["all"] != 1 && isOn (n)) { const double real = std::clamp (band_ (n).width / 2, 0., 1.) * REACH * H; for (const double y : { c - real, c + real }) d.line (f (0xa0), 1, a + 1.5, y, b - 1.5, y, { 3, 3 }); } // with All
      d.box (f (0xff), a + 1, c - tall - 1, b - a - 2, 2); d.box (f (0xff), a + 1, c + tall - 1, b - a - 2, 2);
    }
    // where the sound is
    const double hz = fx.rate() / Spectrum::WIDE;
    for (double x = 0; x < w; x += 3) {
      const int from = std::max (1, (int) (fOf (x / w) / hz)), to = std::min (HALF, std::max (from + 1, (int) (fOf ((x + 3) / w) / hz))); double m = 0, s = 0, l = 0, r = 0;
      for (int i = from; i < to; i++) { m += ten (M.bin (i)); s += ten (S.bin (i)); l += ten (L.bin (i)); r += ten (R.bin (i)); }
      const double level = std::clamp ((10 * std::log10 ((m + s) / (to - from) + 1e-20) + 92 + 9 * x / w) / 58, 0., 1.);
      if (level < .02) continue;
      l = std::sqrt (l); r = std::sqrt (r);
      const double far = std::min (1.3, std::atan2 (std::sqrt (s), std::sqrt (m)) / (std::numbers::pi / 4)) * REACH * H * .8, c = MID * H + std::clamp ((r - l) / std::max (l + r, 1e-12), -1., 1.) * REACH * H * .8;
      d.box ((s > m * 1.05 ? HOT_ : COOL).withAlpha ((float) (.1 + level * .75)), x, c - std::max (.75, far), 2.2, std::max (1.5, far * 2));
    }
    d.box (white (0x70), 0, std::round (MID * H), w, 1);
    for (const double k : { -1., -.5, .5, 1. }) d.box (white (0x22), 0, std::round ((MID + k * REACH) * H), w, 1);
    d.words ("L", 6, (MID - REACH) * H + 13, GREY); d.words ("200%", 18, (MID - REACH) * H + 13, DIM); d.words ("R", 6, (MID + REACH) * H - 5, GREY);
    if (fx["under"] > 20.5) { // mono below
      const double x = xOf (fx["under"]) * w;
      d.box (faint (DARK, 0xb0), 0, 0, x, base);
      { juce::Graphics::ScopedSaveState in (d.g); d.g.reduceClipRegion (0, 0, (int) std::ceil (x), (int) base); juce::Path p; for (double k = -base; k < x; k += 9) { p.startNewSubPath (at (k, base)); p.lineTo (at (k + base, 0)); } d.line (faint (COOL, 0x40), 1, p); }
      d.box (COOL, 0, MID * H - 1, x, 2); d.box (COOL, x - .5, 0, 1, RAIL * H); if (x > 40) d.words ("Mono", x / 2, MID * H - 8, WHITE, Pen::middle);
    }
    bool flat = true, opens = true; // what comes out is mono, and the bands would be wide if it were not
    for (int n = 1; n <= all; n++) { // the numbers
      const auto [a, b] = ends (n); const double x = middle (n) * w, wide = b - a; const auto [m, s] = heard[(size_t) n]; const auto hue = n == pick ? WHITE : HUES[n - 1];
      flat = flat && s <= m * 1e-5; opens = opens && band_ (n).width > 0;
      if (wide > 78) d.words (isOn (n) ? part (v ("width", n)) : juce::String ("Off"), x + (n == pick ? 32 : 17), std::clamp ((line (n) - half (n)) * H + 4, 14., H), hue);
      if (wide > 78 && isOn (n) && v ("spread", n) > 0) d.words ("+" + part (v ("spread", n)), x + 19, (under (n) + v ("spread", n) * EXTRA) * H + 4, hue);
      if (wide > 62 && m + s > 1e-9) { const double lost = 10 * std::log10 (m / (m + s) + 1e-6); d.words ((wide > 104 ? "In mono " : "") + (std::abs (lost) < .05 ? juce::String ("0") : number (lost)) + " dB", x, base - 5, lost < -3 ? HOT_ : GREY, Pen::middle); }
    }
    if (inMono()) d.words ("You hear it in mono", 8, 30, WHITE);
    else if (alike && flat && opens) d.words ("This sound is mono. Width has nothing to widen, Spread has.", w / 2, 30, WHITE, Pen::middle);
    d.box (white (0x30), 0, base, w, 1); // the rail
    for (int n = 1; n <= all; n++) { const auto [a, b] = ends (n); d.box (HUES[n - 1], a, RAIL * H - 1.5, b - a, 3); if (n > 1) d.box (white (0x80), std::round (a), 0, 1, RAIL * H); }
    for (const int f : { 100, 1000, 10000 }) d.words (hertz (f), xOf (f) * w + 4, 13, DIM);
  }
  void drawScope (Pen& d, double x0) {
    const double W = d.W, H = d.H, top = 34, strip = H > 210 ? 34 : 0, foot = H - strip - 25, wide = W - x0 - 40; const bool xy = look == 2;
    const double Z = std::max (20., xy ? std::min (wide / 2, (foot - top) / 2) : std::min (wide / 2, foot - top)), cx = x0 + 10 + wide / 2, cy = xy ? (top + foot) / 2 : foot - std::max (0., (foot - top - Z) / 2), D = Z * std::numbers::sqrt2 / 2;
    d.box (white (0x0b), x0, 0, W - x0, H); d.box (white (0x30), x0, 0, 1, H);
    juce::Path net; const auto go = [&] (double a, double b, double c, double e) { net.startNewSubPath (at (cx + a * Z, cy + b * Z)); net.lineTo (at (cx + c * Z, cy + e * Z)); };
    if (xy) { go (-1, 0, 0, -1); go (0, -1, 1, 0); go (1, 0, 0, 1); go (0, 1, -1, 0); go (0, -1, 0, 1); go (-1, 0, 1, 0); go (-.5, -.5, .5, .5); go (.5, -.5, -.5, .5); }
    else { constexpr float Q = juce::MathConstants<float>::halfPi; for (const double r : { Z, Z / 2 }) net.addCentredArc ((float) cx, (float) cy, (float) r, (float) r, 0, -Q, Q, true); go (-1, 0, 1, 0); go (0, 0, 0, -1); }
    d.line (white (0x38), 1, net);
    if (! xy) { for (const int k : { -1, 1 }) d.line (white (0x80), 1, cx, cy, cx + k * D, cy - D, { 3, 3 }); d.words ("L", cx - D - 5, cy - D - 3, GREY, Pen::right); d.words ("R", cx + D + 5, cy - D - 3, GREY); }
    else { d.words ("L", cx - Z / 2 - 8, cy - Z / 2 - 4, GREY, Pen::right); d.words ("R", cx + Z / 2 + 8, cy - Z / 2 - 4, GREY); }
    // the sound
    const auto *a = scope.last (G::outL, 2192), *b = scope.last (G::outR, 2192); double peak = 0; const double frames = passed / (1000 / 60.);
    for (int i = 0; i < 2192; i += 2) peak = std::max ({ peak, (double) std::abs (a[i]), (double) std::abs (b[i]) });
    loud = std::max (.004, peak > loud ? loud + (peak - loud) * (1 - std::pow (.7, frames)) : loud * std::pow (.994, frames));
    if (look != 1) {
      const double k = std::clamp ((double) d.g.getInternalContext().getPhysicalPixelScaleFactor(), 1., 3.), rk = Z * k; const int broad = (int) std::ceil (2 * rk) + 2, tall = (int) std::ceil ((xy ? 2 : 1) * rk) + 2;
      if (trail.getWidth() != broad || trail.getHeight() != tall) trail = juce::Image (juce::Image::ARGB, broad, tall, true);
      if (passed > 0) {
        trail.multiplyAllAlphas ((float) std::pow (.82, frames));
        juce::Graphics g (trail); const double o = rk + 1, dot = std::max (1.2, 1.3 * k);
        for (const bool out : { false, true }) {
          juce::RectangleList<float> dots;
          for (int i = 1400; i < 2192; i += 2) {
            const double m = (a[i] + b[i]) / 2 / loud, s = (a[i] - b[i]) / 2 / loud, r = std::hypot (m, s);
            if (r < .03 || (std::abs (s) > std::abs (m)) != out) continue;
            const double reach = std::pow (std::min (1., r), .7) / r * rk * (! xy && m < 0 ? -1 : 1);
            dots.addWithoutMerging ({ (float) (o - s * reach - dot / 2), (float) (o - m * reach - dot / 2), (float) dot, (float) dot });
          }
          g.setColour ((out ? HOT_ : COOL).withAlpha (.8f)); g.fillRectList (dots);
        }
      }
      d.g.setOpacity (d.bright); d.g.drawImageTransformed (trail, juce::AffineTransform::scale ((float) (1 / k)).translated ((float) (cx - Z - 1 / k), (float) (cy - Z - 1 / k)));
    } else {
      for (auto& x : rays) x *= std::pow (.9, frames);
      if (passed > 0) for (int i = 500; i < 2192; i += 2) { const double m = (a[i] + b[i]) / 2 / loud, s = (a[i] - b[i]) / 2 / loud, turn = std::atan2 (-s * (m < 0 ? -1 : 1), std::abs (m)); rays[(size_t) std::clamp (juce::roundToInt ((turn / std::numbers::pi + .5) * (RAYS - 1)), 0, (int) RAYS - 1)] += (m * m + s * s) / 850 * std::min (3., frames); }
      const double most = std::max (.02, *std::ranges::max_element (rays));
      for (size_t i = 0; i < RAYS; i++) { const double turn = ((double) i / (RAYS - 1) - .5) * std::numbers::pi, r = std::sqrt (rays[i] / most) * Z * std::min (1., std::sqrt (most / .05)); if (r >= 2) d.line (std::abs (turn) > std::numbers::pi / 4 + .03 ? HOT_ : COOL, 2.5, cx, cy, cx + std::sin (turn) * r, cy - std::cos (turn) * r); }
    }
    // how alike the sides are
    const double bx = W - 17; const auto by = [&] (double x) { return top + (1 - x) / 2 * (foot - top); };
    d.box (white (0x1a), bx, top, 7, foot - top); d.box (faint (HOT_, 0x40), bx, by (0), 7, foot - by (0));
    d.words ("+1", bx - 3, top + 9, DIM, Pen::right); d.words ("0", bx - 3, by (0) + 4, DIM, Pen::right); d.words (number (-1, 0), bx - 3, foot, DIM, Pen::right);
    if (alike) d.box (*alike < 0 ? HOT_ : GOOD, bx - 2, by (*alike) - 1.5, 11, 3);
    // which side is louder
    const double y = foot + 10, bl = x0 + 24, bw = W - x0 - 48;
    d.words ("L", x0 + 10, y + 5, DIM); d.words ("R", W - 10, y + 5, DIM, Pen::right);
    d.box (white (0x1a), bl, y - 2, bw, 5); d.box (white (0x60), bl + bw / 2, y - 4, 1, 9);
    if (alike) d.box (WHITE, bl + bw / 2 + std::clamp (lean, -1., 1.) * bw / 2 - 1.5, y - 4, 4, 9);
    if (strip > 0) { // the last ten seconds
      const double y0 = H - strip + 1, y1 = H - 6, dx = (W - x0 - 20) / 170; const auto ty = [&] (double x) { return y0 + (1 - x) / 2 * (y1 - y0); };
      d.box (white (0x10), x0 + 10, y0, W - x0 - 20, y1 - y0); d.box (white (0x40), x0 + 10, std::round (ty (0)), W - x0 - 20, 1);
      for (size_t i = 0; i < past.size(); i++) if (past[i]) { const double to = ty (*past[i]); d.box (*past[i] < 0 ? HOT_ : GOOD, x0 + 10 + (double) (170 - past.size() + i) * dx, std::min (to, ty (0)), std::max (1., dx - .3), std::max (1.5, std::abs (to - ty (0)))); }
    }
    if (alike) d.words ("Alike " + number (*alike, 2), x0 + 10, strip > 0 ? H - strip + 12 : top - 2, *alike < 0 ? HOT_ : WHITE);
  }

  int pick = 1;
  static constexpr size_t RAYS = 61;
  Spectrum M { G::outL, .75 }, S { G::outL, .75 }, L { G::outL, .75 }, R { G::outL, .75 };
  std::array<std::pair<double, double>, 5> heard {}; std::array<double, RAYS> rays {}; // the middle and the sides of each band, and energy by direction
  std::vector<std::optional<double>> past; std::optional<double> alike; double lean = 0, noted = 0, passed = 0, loud = .05;
  juce::Image trail;
  OneOf scopes; Keys keys;
  Listener learn { "Set borders", "Listen, and put the borders where the sound has gaps" }, safe { "Make mono-safe", "Listen, and narrow the bands that would lose too much in mono" };
  Press hear { "Listen" }, mono { "Hear in mono" };
  Rows above;
};

} // namespace

std::unique_ptr<Picture> widthPicture (Subject& s) { return std::make_unique<WidthPicture> (s); }

} // namespace ui
