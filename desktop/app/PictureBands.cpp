/* The pictures of the multiband compressor and of the Noise Gate, as src/multiband-view.js and src/gate-view.js of the Chrome version. */
#include "Picture.h"

namespace ui {

using namespace pic;
using G = daw::Glass;

namespace {

struct Listener : Press { Listener (const juce::String& words, const juce::String& name_) : Press (words), plain (words) { size = 12.5f; name (name_); } void say (bool lit, const juce::String& now) { setToggleState (lit, juce::dontSendNotification); setButtonText (lit ? now : plain); } const juce::String plain; };
void to (juce::Path& p, double x, double y) { const juce::Point<float> at ((float) x, (float) y); trace (p, at); }

/* - Left, by frequency: the bands over the sound that comes in and goes out. A band's node moves it and sets its own gain, the bar above or below it is how far it
     may go (Range), and on the rail are its edges. Bands that touch share an edge. The white line is what all of them do to the sound right now.
   - Right, by level: the rule of the picked band, with a point for Threshold and one for Range and Ratio, and how loud the band is now.
   A double-click makes a band where there is none, and splits one where there is. */
class MultibandPicture : public Picture {
public:
  explicit MultibandPicture (Subject& s) : Picture (s, "The bands by frequency with their gain, and the rule of the picked band by level"),
    range ("Range", { "±6"_u, "±12"_u, "±24"_u }, [] { return wide == 6 ? 0 : wide == 12 ? 1 : 2; }, [this] (int i) { wide = 6 << i; range.sync(); drawn = false; place(); moved = true; }),
    keys ([this] { return faces(); }, [this] (int i) { if (there (i + 1)) choose (i + 1); else spare(); }) {
    std::vector<Point> p;
    for (int n = 1; n <= COUNT; n++) {
      const auto hue = HUES[n - 1]; const auto band = "Band " + juce::String (n); const auto here = [this, n] { return there (n); };
      p.push_back ({ band, hue, Point::Look::badge, {}, id ("gain", n), [this, n] { return std::pair (middle (n) * F, yOf (v ("gain", n))); }, [this, n] (double x, double y) { auto c = shift (n, fOf (x / F) / fOf (middle (n))); c.emplace_back (id ("gain", n), dbOf (y)); return c; }, here });
      p.back().face = juce::String (n); p.back().band = n;
      p.push_back ({ band + " range", hue, Point::Look::cap, {}, id ("range", n), [this, n] { return std::pair (middle (n) * F, yOf (v ("gain", n) + v ("range", n))); }, [this, n] (double, double y) { return Changes { { id ("range", n), dbOf (y) - v ("gain", n) } }; }, here });
      p.push_back ({ band + " low edge", hue, Point::Look::ring, id ("low", n), {}, [this, n] { return std::pair (std::clamp (xOf (ends (n).first) * F, .008, F - .008), RAIL); }, [this, n] (double x, double) { return edge (n, false, x <= .009 ? LOW : fOf (x / F)); }, [this, n] { return there (n) && ! beside_ (n).low; } });
      p.back().both = [this, n] (const Changes& c) { return edge (n, false, c[0].second.get<double>()); };
      p.push_back ({ band + " high edge", hue, Point::Look::ring, id ("high", n), {}, [this, n] { return std::pair (std::clamp (xOf (ends (n).second) * F, .008, F - .008), RAIL); }, [this, n] (double x, double) { return edge (n, true, x >= F - .009 ? HIGH : fOf (x / F)); }, here });
      p.back().both = [this, n] (const Changes& c) { return edge (n, true, c[0].second.get<double>()); };
    }
    for (auto& x : p) if (x.band < 0) x.band = 10 + x.name.substring (5, 6).getIntValue(); // those beside the node
    const auto some = [this] { return there (pick); }; const auto apart = [this] { return there (pick) && ! fx.is (mine ("hears").c_str(), "band"); };
    first = p.size();
    p.push_back ({ "Threshold", WHITE, Point::Look::dot, {}, {}, [this] { const double T = now ("threshold"); const auto law = rule(); return std::pair (inX (T), inY (T + (law ? law->out (T) : 0) + now ("gain"))); }, [this] (double x, double) { return Changes { { mine ("threshold"), backX (x) } }; }, some });
    p.push_back ({ "Range and ratio", Colour (0xffffd84d), Point::Look::dot, {}, {}, [this] { const auto [L, R] = corner(); return std::pair (std::clamp (inX (L), X0, X1), std::clamp (inY (L + R + now ("gain")), Y0, Y1)); }, [this] (double x, double y) {
      const double T = now ("threshold"), L = backX (x), R = std::clamp (backY (y) - L - now ("gain"), -30., 30.), steep = std::abs (R) / std::max (1., std::abs (L - T));
      Changes c { { mine ("range"), std::abs (R) < .3 ? 0 : R } };
      if (std::abs (R) >= .3) c.emplace_back (mine ("ratio"), std::clamp (fx.is (mine ("mode").c_str(), "compress") ? 1 / (1 - std::min (.95, steep)) : 1 + steep, 1., 20.));
      return c; }, some });
    p.push_back ({ "Reacts from", WHITE, Point::Look::ring, {}, {}, [this] { return std::pair (std::clamp (xOf (now ("from")) * F, .008, F - .008), BASE - .05); }, [this] (double x, double) { return Changes { { mine ("from"), x <= .009 ? LOW : fOf (x / F) } }; }, apart });
    p.push_back ({ "Reacts up to", WHITE, Point::Look::ring, {}, {}, [this] { return std::pair (std::clamp (xOf (now ("to")) * F, .008, F - .008), BASE - .05); }, [this] (double x, double) { return Changes { { mine ("to"), x >= F - .009 ? HIGH : fOf (x / F) } }; }, apart });
    for (size_t i = first; i < p.size(); i++) p[i].band = -1;
    points (std::move (p));
    addAndMakeVisible (range); range.setColour (on, GREY); range.setColour (edge_, GREY.withAlpha (.5f));
    above.row ({ { &keys, 0 } }); above.row ({ { &learn, 118 }, { &match, 100 }, { &hear, 62 } });
    learn.onClick = [this] { thresholds(); }; match.onClick = [this] { loudness(); };
    hear.onClick = [this] { listen (fx.listening() == heardAs() ? std::string() : heardAs()); };
    solo ({ [this] { return there (pick) ? (pick - 1) * 4 : -1; }, [this] { return fx.listening() == std::to_string (pick); }, [this] (bool b) { listen (b ? std::to_string (pick) : std::string()); }, [this] { return "band " + juce::String (pick); },
      [this] (double dx, const std::string& k) { put (shift (pick, fOf (middle (pick) + dx / F) / fOf (middle (pick))), k); sync(); } });
    for (int n = COUNT; n >= 1; n--) if (there (n)) pick = n;
    sync();
  }
  bool shows (const Field& f) const override { return ! f.group.starts_with ("Band ") || f.group == "Band " + std::to_string (pick); }
  juce::Component* head() override { return &above; }
  int headTall (int) override { return above.tall(); }
  void told() override { learn.say (finding && finding->kind == 1, share()); match.say (finding && finding->kind == 2, share()); }
  void synced() override {
    if (! there (pick)) for (int n = COUNT; n >= 1; n--) if (there (n)) pick = n;
    for (size_t i = first; i < list.size(); i++) { auto& p = list[i]; const size_t k = i - first; p.across = mine (k == 0 ? "threshold" : k == 1 ? "ratio" : k == 2 ? "from" : "to"); p.up = k == 1 ? mine ("range") : std::string(); }
    keys.sync(); drawn = false;
    hear.setToggleState (! fx.listening().empty() && fx.listening() == heardAs(), juce::dontSendNotification); hear.setEnabled (there (pick));
  }
  void resized() override { const int w = std::min (range.wide(), (int) (getWidth() * F) - 12); range.setBounds ((int) (getWidth() * F) - 6 - w, 5, w, 22); drawn = false; place(); }
  void measure (double ms) override { came.tick (scope, ms); went.tick (scope, ms); }

  void chosen (int i) override { if (const int b = list[(size_t) i].band; b > 0) choose (b > 10 ? b - 10 : b); }
  void drag (int i, double dx, double dy, const juce::ModifierKeys& m, const std::string& k) override { alt = m.isAltDown(); Picture::drag (i, dx, dy, m, k); }
  bool key (int i, const juce::KeyPress& k) override {
    alt = k.getModifiers().isAltDown();
    const int b = list[(size_t) i].band;
    if (b < 1 || ! (k.isKeyCode (juce::KeyPress::deleteKey) || k.isKeyCode (juce::KeyPress::backspaceKey))) return false;
    remove (b > 10 ? b - 10 : b); return true;
  }
  void mouseDown (const juce::MouseEvent& e) override { const double x = e.position.x / (float) getWidth(), y = e.position.y / (float) getHeight(), f = fOf (x / F); if (x < F && y < BASE) for (int n = 1; n <= COUNT; n++) if (there (n) && f >= ends (n).first && f <= ends (n).second) { choose (n); return; } }
  void mouseDoubleClick (const juce::MouseEvent& e) override { const double x = e.position.x / (float) getWidth(); if (x < F && e.position.y < BASE * getHeight()) add (fOf (x / F)); }
  void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { // how wide the band is
    if (e.getEventRelativeTo (this).position.x > F * getWidth() || ! there (pick)) return;
    const auto [low, high] = ends (pick); const double by = std::exp ((std::abs (w.deltaY) > 0 ? -w.deltaY : w.deltaX) * (e.mods.isShiftDown() ? .05 : .25));
    alt = false;
    if (high < HIGH) put (edge (pick, true, high * by), "wheel");
    if (low > LOW) put (edge (pick, false, low / by), "wheel");
    sync();
  }
  bool off (const Point& p) const override { return p.band > 0 && ! fx.is (id ("on", p.band > 10 ? p.band - 10 : p.band).c_str(), "on"); }
  bool picked (const Point& p) const override { return p.band == pick; }
  float pale (const Point& p) const override { return p.look != Point::Look::badge || fx.listening().empty() || p.band == pick ? 1.f : .4f; }

  void draw (Pen& d) override {
    const double W = d.W, H = d.H, w = std::round (W * F), base = std::round (BASE * H), amount = fx["amount"];
    constexpr double STEP = 3;
    std::array<double, 7> still {}, far {}, live {}, held {};
    for (int n = 1; n <= COUNT; n++) if (there (n) && isOn (n)) { const auto i = (size_t) n; held[i] = scope.value (2 * (n - 1)); still[i] = v ("gain", n); live[i] = still[i] + held[i]; far[i] = still[i] + v ("range", n) * amount; }
    const auto path = [&] (const std::array<double, 7>& gains) { juce::Path p; for (size_t i = 0; i < places; i++) to (p, (double) i * STEP, yOf (answer (gains, i)) * H); return p; };
    if (! drawn) { // only when something was turned
      drawn = true; places = (size_t) (w / STEP) + 2;
      std::vector<double> f; for (size_t i = 0; i < places; i++) f.push_back (fOf ((double) i * STEP / w));
      answer = daw::fx::bandsCurve (fx.p, fx.rate(), f); rest = path (still);
      for (int n = 1; n <= COUNT; n++) { only[(size_t) n].clear(); if (! there (n) || ! isOn (n)) continue; auto g = still; g[(size_t) n] = far[(size_t) n]; auto p = path (g); for (size_t i = places; i-- > 0;) p.lineTo ((float) ((double) i * STEP), (float) (yOf (answer (still, i)) * H)); p.closeSubPath(); only[(size_t) n] = p; }
    }
    {
      juce::Graphics::ScopedSaveState keep (d.g); d.g.reduceClipRegion (0, 0, (int) w, (int) H);
      for (int n = 1; n <= COUNT; n++) if (there (n)) { const auto [low, high] = ends (n); const double a = low <= LOW ? 0 : xOf (low) * w, b = high >= HIGH ? w : xOf (high) * w; d.box (faint (HUES[n - 1], isOn (n) ? n == pick ? 0x2b : 0x14 : 0x08), a, 0, b - a, base); }
      d.fill (SOUND, d.spectrum (came, fx.rate(), 0, 0, w, base)); d.fill (white (0x24), d.spectrum (went, fx.rate(), 0, 0, w, base));
      constexpr int LINES[] { 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
      for (const int f : LINES) d.box (white (0x17), std::round (xOf (f) * w), 0, 1, base);
      for (const double x : { -1., -.5, 0., .5, 1. }) { const double y = std::round (yOf (x * wide) * H); d.box (white (x != 0 ? 0x14 : 0x50), 0, y, w, 1); if (std::abs (x) == .5) d.words ((x > 0 ? juce::String ("+") : "−"_u) + juce::String (wide / 2), 5, y - 4, GREY); }
      for (int n = 1; n <= COUNT; n++) if (! only[(size_t) n].isEmpty()) d.fill (faint (HUES[n - 1], n == pick ? 0x55 : 0x2e), only[(size_t) n]);
      d.line (white (0x80), 1.2, rest, { 4, 4 }); d.line (WHITE, 2.5, path (live));
      d.box (white (0x30), 0, base, w, 1); d.box (white (0x1c), 0, RAIL * H - 1, w, 2);
      bool any = false;
      for (int n = 1; n <= COUNT; n++) if (there (n)) {
        any = true; const auto [low, high] = ends (n); const double a = xOf (low) * w, b = xOf (high) * w; const auto hue = HUES[n - 1];
        d.box (hue, a, RAIL * H - 1.5, b - a, 3); if (low > LOW) d.box (faint (hue, 0x90), std::round (a), 0, 1, RAIL * H); if (high < HIGH) d.box (faint (hue, 0x90), std::round (b), 0, 1, RAIL * H);
      }
      for (const int f : LINES) d.words (hertz (f), xOf (f) * w + 4, base - 5, GREY);
      if (there (pick) && ! fx.is (mine ("hears").c_str(), "band")) { const double a = xOf (std::min (now ("from"), now ("to"))) * w, b = xOf (std::max (now ("from"), now ("to"))) * w, y = (BASE - .05) * H; d.box (white (0xa0), a, y - 1, b - a, 2); d.words ("Reacts to", (a + b) / 2, y - 7, WHITE, Pen::middle); }
      if (! any) d.words ("Double-click to make a band", w / 2, H * .3, WHITE, Pen::middle);
    }
    // the rule
    d.box (white (0x0b), w, 0, W - w, H); d.box (white (0x30), w, 0, 1, H);
    if (! there (pick)) return;
    const auto law = isOn (pick) ? daw::fx::bandLaw (fx.p, pick) : std::nullopt; const auto hue = HUES[pick - 1];
    const double fixed = now ("gain"), L = heard (pick);
    const auto X = [&] (double db) { return inX (db) * W; }; const auto Y = [&] (double db) { return inY (db) * H; }; const auto out = [&] (double l) { return l + fixed + (law ? law->out (l) : 0); };
    {
      juce::Graphics::ScopedSaveState keep (d.g); d.g.reduceClipRegion (juce::Rectangle<double> (X (SOFT), Y (0), X (0) - X (SOFT), Y (SOFT) - Y (0)).toNearestInt());
      for (const int db : { -60, -40, -20 }) { d.box (white (0x17), std::round (X (db)), 0, 1, H); d.box (white (0x17), w, std::round (Y (db)), W, 1); }
      d.line (white (0x50), 1, X (SOFT), Y (SOFT), X (0), Y (0));
      if (L > SOFT) d.box (faint (hue, 0x30), X (SOFT), 0, X (L) - X (SOFT), H);
      juce::Path p; for (double db = SOFT; db <= 0; db += .5) to (p, X (db), Y (out (db)));
      auto area = p; area.lineTo ((float) X (0), (float) Y (0)); area.lineTo ((float) X (SOFT), (float) Y (SOFT)); area.closeSubPath();
      d.fill (faint (hue, 0x55), area); d.line (WHITE, 2.5, p);
      d.box (white (0x70), std::round (X (now ("threshold"))), Y (now ("threshold")), 1, H);
      if (L > SOFT) d.dot (hue, X (L), Y (L + fixed + held[(size_t) pick]), 5);
    }
    d.g.setColour (white (0x30)); d.g.drawRect (juce::Rectangle<double> (X (SOFT), Y (0), X (0) - X (SOFT), Y (SOFT) - Y (0)).toFloat(), 1);
    for (const int db : { -60, -40, -20 }) d.words (number (db, 0), X (db), H - 8, GREY, Pen::middle);
    const bool up = now ("range") > 0, compress = fx.is (mine ("mode").c_str(), "compress");
    d.words ("Band " + juce::String (pick) + ": " + (compress ? up ? "Quiet parts up" : "Loud parts down" : up ? "Loud parts up" : "Quiet parts down"), X (SOFT) + 6, Y (0) + 16, hue);
  }

private:
  static constexpr int COUNT = 6, edge_ = ui::edge;
  static constexpr double F = .7, MID = .44, TALL = .36, BASE = .86, RAIL = .93, LEAST = 1.12, X0 = F + .035, X1 = .975, Y0 = .08, Y1 = .9, SOFT = -80; // of the picture; how narrow a band may get; the rule's square and its lowest level
  static inline const Colour HUES[] { Colour (0xffff8f7a), Colour (0xffffc24d), Colour (0xffa5e36a), Colour (0xff55dcc7), Colour (0xff8fb8ff), Colour (0xffe09bff) };
  static inline int wide = 12; // kept while the app is open
  static double yOf (double db) { return MID - db / wide * TALL; }
  static double dbOf (double y) { const double x = (MID - y) / TALL * wide; return std::abs (x) < wide * .012 ? 0 : x; }
  static double inX (double db) { return X0 + (db - SOFT) / -SOFT * (X1 - X0); }
  static double inY (double db) { return Y1 - (db - SOFT) / -SOFT * (Y1 - Y0); }
  static double backX (double x) { return SOFT - (x - X0) / (X1 - X0) * SOFT; }
  static double backY (double y) { return SOFT - (Y1 - y) / (Y1 - Y0) * SOFT; }
  static std::string id (const char* k, int n) { return k + std::to_string (n); }
  std::string mine (const char* k) const { return id (k, pick); }
  double v (const char* k, int n) const { return fx[id (k, n)]; }
  double now (const char* k) const { return v (k, pick); }
  bool there (int n) const { return ! fx.is (id ("on", n).c_str(), "none"); }
  bool isOn (int n) const { return fx.is (id ("on", n).c_str(), "on"); }
  std::pair<double, double> ends (int n) const { const double a = v ("low", n), b = v ("high", n); return { std::min (a, b), std::max (a, b) }; }
  double middle (int n) const { const auto [a, b] = ends (n); return (xOf (a) + xOf (b)) / 2; }
  /* How loud what a band reacts to is now. */
  double heard (int n) const { return 20 * std::log10 (std::max (1e-6, (double) scope.value (2 * (n - 1) + 1))); }
  std::optional<daw::fx::Law> rule() const { auto p = fx.p; p.set ("amount", 1); return daw::fx::bandLaw (p, pick); }
  /* The level where the picked band has gone as far as Range lets it, and that gain. */
  std::pair<double, double> corner() const { const double R = now ("range"), r = now ("ratio"); const bool down = fx.is (mine ("mode").c_str(), "compress"); const double s = std::max (.02, down ? 1 - 1 / r : r - 1); return { now ("threshold") + (down == (R < 0) ? 1 : -1) * std::abs (R) / s, R }; }

  std::vector<int> inOrder() const { std::vector<int> out; for (int n = 1; n <= COUNT; n++) if (there (n)) out.push_back (n); std::ranges::stable_sort (out, {}, [this] (int n) { return ends (n).first; }); return out; }
  /* The bands next to a band, or 0, and whether they touch it. */
  struct Beside { int below = 0, above = 0; bool low = false, high = false; };
  Beside beside_ (int n) const {
    const auto all = inOrder(); const auto it = std::ranges::find (all, n); Beside b;
    const auto near = [] (double x, double y) { return std::abs (std::log (x / y)) < .004; };
    if (it == all.end()) return b;
    if (it != all.begin()) { b.below = *(it - 1); b.low = near (ends (b.below).second, ends (n).first); }
    if (it + 1 != all.end()) { b.above = *(it + 1); b.high = near (ends (b.above).first, ends (n).second); }
    return b;
  }
  /* What moving an edge of a band to a frequency changes. With Alt, a band that touches stays where it is. */
  Changes edge (int n, bool up, double f) const {
    const auto [low, high] = ends (n); const auto next = beside_ (n); const int other = up ? next.above : next.below; const bool touching = (up ? next.high : next.low) && ! alt;
    if (up) { const double most = ! other ? HIGH : touching ? ends (other).second / LEAST : ends (other).first; f = std::clamp (f, low * LEAST, std::max (low * LEAST, most)); if (other && ! touching && f > most / 1.03) f = most; if (! other && f > 19500) f = HIGH; }
    else { const double least = ! other ? LOW : touching ? ends (other).first * LEAST : ends (other).second; f = std::clamp (f, std::min (least, high / LEAST), high / LEAST); if (other && ! touching && f < least * 1.03) f = least; if (! other && f < 20.6) f = LOW; }
    Changes c { { id ("low", n), up ? low : f }, { id ("high", n), up ? f : high } };
    if (touching) { c.emplace_back (id ("low", other), up ? f : ends (other).first); c.emplace_back (id ("high", other), up ? ends (other).second : f); }
    return c;
  }
  /* Moves all of a band by a factor, and the edges it shares. */
  Changes shift (int n, double by) const {
    const auto [low, high] = ends (n); const auto b = beside_ (n); const bool openLow = low <= LOW, openHigh = high >= HIGH;
    const double least = b.below ? b.low ? ends (b.below).first * LEAST : ends (b.below).second : LOW, most = b.above ? b.high ? ends (b.above).second / LEAST : ends (b.above).first : HIGH;
    const double from = openLow ? openHigh ? 1 : LOW * LEAST / high : least / low, till = openHigh ? openLow ? 1 : HIGH / LEAST / low : most / high;
    by = std::max (from, std::min (by, std::max (from, till)));
    const double l = openLow ? LOW : low * by, h = openHigh ? HIGH : high * by;
    Changes c { { id ("low", n), l }, { id ("high", n), h } };
    if (b.low) { c.emplace_back (id ("high", b.below), l); c.emplace_back (id ("low", b.below), ends (b.below).first); }
    if (b.high) { c.emplace_back (id ("low", b.above), h); c.emplace_back (id ("high", b.above), ends (b.above).second); }
    return c;
  }
  /* A new band as it is by itself, or as another band is. */
  Changes fresh (int n, int like, double low, double high) const {
    Changes c; const auto own = std::to_string (n);
    for (const auto& s : fx.p.schema->all) if (s.id.ends_with (own)) { const auto& x = like ? fx.p.at (s.id.substr (0, s.id.size() - 1) + std::to_string (like)) : s.standard; c.emplace_back (s.id, x.text.empty() ? Json (x.number) : Json (x.text)); }
    for (auto& [k, x] : c) { if (k == id ("on", n)) x = "on"; else if (k == id ("low", n)) x = low; else if (k == id ("high", n)) x = high; else if (k == id ("steep", n)) x = like ? daw::edit::valueOf (fx.type, fx.data(), id ("steep", like)) : daw::edit::valueOf (fx.type, {}, k); }
    return c;
  }
  void add (double f) {
    int n = 0; for (int i = COUNT; i >= 1; i--) if (! there (i)) n = i;
    if (! n) { fx.host.say ("All six bands are in use. Remove one first, or add a second Multiband to the chain."); return; }
    const auto all = inOrder(); Changes c;
    const auto in = std::ranges::find_if (all, [&] (int b) { return f > ends (b).first && f < ends (b).second; });
    if (in != all.end()) {
      const auto [low, high] = ends (*in);
      if (high / low < LEAST * LEAST) { fx.host.say ("This band is too narrow to split."); return; }
      f = std::clamp (f, low * LEAST, high / LEAST);
      c = fresh (n, *in, f, high); c.emplace_back (id ("low", *in), low); c.emplace_back (id ("high", *in), f);
    } else {
      double below = LOW, above_ = HIGH; for (const int b : all) { if (ends (b).second <= f) below = std::max (below, ends (b).second); if (ends (b).first >= f) above_ = std::min (above_, ends (b).first); }
      double low = all.empty() ? f / 2 : f / below < 3 ? below : f / 2; const double high = all.empty() ? std::min (HIGH, f * 2) : above_ / f < 3 ? above_ : f * 2;
      if (low < 25) low = LOW;
      c = fresh (n, 0, low, high);
    }
    pick = n; put (c, once ("add")); sync(); if (picking) picking();
  }
  /* Adds one where there is the most room. */
  void spare() {
    const auto all = inOrder(); std::pair<double, double> best { 0, 0 }; double at = LOW;
    const auto see = [&] (double a, double b, double least) { if (b / a > least && (best.first == 0 || b / a > best.second / best.first)) best = { a, b }; };
    for (const int n : all) { see (at, ends (n).first, 1.3); at = std::max (at, ends (n).second); }
    see (at, HIGH, 1.3);
    if (best.first == 0) for (const int n : all) see (ends (n).first, ends (n).second, 1);
    add (std::sqrt (best.first * best.second));
  }
  void remove (int n) {
    const auto all = inOrder(); const auto it = std::ranges::find (all, n);
    if (it == all.end()) return;
    if (! fx.listening().empty()) listen ({});
    pick = it + 1 != all.end() ? *(it + 1) : it != all.begin() ? *(it - 1) : 1;
    put ({ { id ("on", n), "none" } }, once ("remove")); sync(); if (picking) picking();
  }
  void choose (int n) {
    if (n == pick) return;
    const bool key_ = fx.listening().ends_with ("key"), any = ! fx.listening().empty();
    pick = n; if (any) fx.listen (std::to_string (n) + (key_ ? " key" : ""));
    sync(); if (picking) picking();
  }
  std::string heardAs() const { return std::to_string (pick) + (fx.is (mine ("hears").c_str(), "band") ? "" : " key"); } // what Listen plays: what the band reacts to, which may be the band itself
  void listen (const std::string& what) { fx.listen (what); sync(); }
  std::vector<Keys::Key> faces() { std::vector<Keys::Key> out; for (int n = 1; n <= COUNT; n++) out.push_back ({ there (n) ? juce::String (n) : juce::String ("+"), nullptr, HUES[n - 1], there (n) && isOn (n), there (n) && n == pick, ! there (n), false, there (n) ? "Band " + juce::String (n) : juce::String ("Add a band") }); return out; }

  // ---------- listening to set something
  void thresholds() {
    auto got = std::make_shared<std::array<std::vector<double>, 7>>();
    find ({ 1, 0, 0, [this, got] (double) { for (int n = 1; n <= COUNT; n++) if (there (n)) if (const double l = heard (n); l > -76) (*got)[(size_t) n].push_back (l); return sounds() > 1e-8; }, [this, got] {
      Changes c;
      for (int n = 1; n <= COUNT; n++) {
        auto& l = (*got)[(size_t) n]; const double R = std::abs (v ("range", n)), r = v ("ratio", n); const bool down = fx.is (id ("mode", n).c_str(), "compress"); const double s = down ? 1 - 1 / r : r - 1;
        if (l.size() < 10 || R < .05 || s < .002) continue;
        std::ranges::sort (l);
        const double loud = l[(size_t) ((double) l.size() * .95)], quiet = l[(size_t) ((double) l.size() * .25)], half = std::min (18., R / 2 / s); // at its loud or its quiet moments a band goes half of the way
        c.emplace_back (id ("threshold", n), std::clamp (std::round ((down == (v ("range", n) < 0) ? loud - half : quiet + half) * 2) / 2, -80., 0.));
      }
      if (! c.empty()) { put (c, once ("learn")); sync(); }
      fx.host.say (c.empty() ? juce::String ("The bands were too quiet, or have no range to work with.") : "Set the threshold of " + (c.size() == 1 ? juce::String ("one band") : juce::String (c.size()) + " bands") + " to what was just heard. Undo brings the old ones back.");
    } });
  }
  double sounds() const { const int n = std::max (64, scope.fresh()); return (scope.power (G::inL, n) + scope.power (G::inR, n)) / 2; }
  void loudness() {
    auto sum = std::make_shared<std::pair<double, double>>();
    find ({ 2, 0, 0, [this, sum] (double) { const double in = sounds(); const int n = std::max (64, scope.fresh()); if (in < 1e-8) return false; sum->first += in * n; sum->second += (scope.power (G::outL, n) + scope.power (G::outR, n)) / 2 * n; return true; }, [this, sum] {
      if (sum->second < 1e-8) return;
      const double to_ = std::clamp (std::round ((fx["output"] + 10 * std::log10 (sum->first / sum->second)) * 10) / 10, -24., 24.);
      put ({ { "output", to_ } }, once ("match")); sync();
      fx.host.say ("Output is now " + fx.say ("output", to_) + ", so that it is as loud as without the effect.");
    } });
  }

  int pick = 1; bool alt = false, drawn = false; size_t first = 0, places = 0;
  std::function<double (const std::array<double, 7>&, size_t)> answer; juce::Path rest; std::array<juce::Path, 7> only;
  Spectrum came { G::inL }, went { G::outL };
  OneOf range; Keys keys;
  Listener learn { "Set thresholds", "Listen, and set the threshold of every band to the sound" }, match { "Match level", "Listen, and set Output so that it is as loud as before" };
  Press hear { "Listen" };
  Rows above;
};

/* - Left, the last seconds: what comes in, dark, and what is left of it, bright, with a line for Threshold and one for the level it closes at. The strip at the
     top is lit while it is open.
   - Right on top, one opening and closing: Attack, Hold, Release, and Range as its floor. For the expander, its rule by level.
   - Right below, by frequency: what it reacts to, between two edges. The S plays only that. */
class GatePicture : public Picture {
public:
  explicit GatePicture (Subject& s) : Picture (s, "The level over the last seconds, how the gate opens and closes, and what it reacts to") {
    const auto gate = [this] { return switches(); }; const auto rule = [this] { return ! switches(); };
    points ({
      { "Threshold", OVER, Point::Look::slim, {}, "threshold", [this] { return std::pair (F - .02, yOf (fx["threshold"])); }, [] (double, double y) { return Changes { { "threshold", lOf (y) } }; } },
      { "Closes at", UNDER, Point::Look::slim, {}, "close", [this] { return std::pair (F - .055, yOf (fx["threshold"] - fx["close"])); }, [this] (double, double y) { return Changes { { "close", fx["threshold"] - lOf (y) } }; }, gate, false, true },
      { "Attack", TIME, Point::Look::dot, "attack", {}, [this] { return std::pair (times()[1], up()); }, [this] (double x, double) { return Changes { { "attack", thin (0, x - times()[0]) } }; }, gate },
      { "Hold", TIME, Point::Look::dot, "hold", {}, [this] { return std::pair (times()[2], up()); }, [this] (double x, double) { return Changes { { "hold", thin (1, x - times()[1]) } }; }, gate },
      { "Release", TIME, Point::Look::dot, "release", {}, [this] { return std::pair (times()[3], down()); }, [this] (double x, double) { return Changes { { "release", thin (2, x - times()[2]) } }; }, gate },
      { "Range", SHUT, Point::Look::slim, {}, "range", [this] { return duck() ? std::pair ((times()[1] + times()[2]) / 2, depth (fx["range"]) + .055) : std::pair (X0 + .025 * WIDE, depth (fx["range"])); }, [this] (double, double y) { return Changes { { "range", (y - (duck() ? .055 : 0) - U0) / (U1 - U0) * SILENT } }; }, gate, false, true },
      { "Threshold by level", OVER, Point::Look::dot, "threshold", {}, [this] { const double T = fx["threshold"]; const auto law = daw::fx::gateLaw (fx.p); return std::pair (inX (T), inY (T + (law ? law->out (T) : 0))); }, [] (double x, double) { return Changes { { "threshold", backX (x) } }; }, rule },
      { "Ratio and range", SHUT, Point::Look::dot, "ratio", "range", [this] { const auto [L, out] = corner(); return std::pair (std::clamp (inX (L), X0, X1), inY (out)); }, [this] (double x, double y) {
        const double T = fx["threshold"], L = std::clamp (backX (x), FLOOR, std::max (FLOOR, T - .5)), out = (y - U0) / (U1 - U0) * FLOOR, R = std::clamp (L - out, 0., SILENT), by = std::max (.5, T - L);
        if (out < FLOOR + 1) return Changes { { "ratio", std::clamp ((T - FLOOR) / by, 1.05, 20.) }, { "range", std::max (fx["range"], L - FLOOR) } }; // along the bottom only the ratio
        Changes c { { "range", R } }; if (R > .3) c.emplace_back ("ratio", std::clamp (1 + R / by, 1.05, 20.)); return c; }, rule, false, true },
      { "Reacts from", EAR, Point::Look::ring, "low", {}, [this] { return std::pair (mark (fx["low"]), RAIL); }, [this] (double x, double) { return Changes { { "low", x <= X0 + .002 ? LOW : std::min (fOf ((x - X0) / WIDE), fx["high"] / 1.1) } }; } },
      { "Reacts up to", EAR, Point::Look::ring, "high", {}, [this] { return std::pair (mark (fx["high"]), RAIL); }, [this] (double x, double) { return Changes { { "high", x >= X1 - .002 ? HIGH : std::max (fOf ((x - X0) / WIDE), fx["low"] * 1.1) } }; } },
    });
    solo ({ [this] { return ear; }, [this] { return fx.listening() == "key"; }, [this] (bool v) { listen (v ? "key" : ""); }, [] { return juce::String ("what the gate reacts to"); }, [this] (double dx, const std::string& k) {
      const double low = fx["low"], high = fx["high"]; const bool openLow = low <= LOW, openHigh = high >= HIGH;
      const double by = std::clamp (std::exp (dx / WIDE * SPAN), openLow ? 1e-9 : LOW / low, openHigh ? 1e9 : HIGH / high); Changes c;
      if (! openLow) c.emplace_back ("low", std::min (low * by, high / 1.1));
      if (! openHigh) c.emplace_back ("high", std::max (high * by, low * 1.1));
      put (c, k); sync(); } });
    set.onClick = [this] { threshold(); }; rest.size = 12.5f; rest.onClick = [this] { listen (fx.listening() == "taken" ? "" : "taken"); };
    above.row ({ { &set, 118 }, { &rest, 108 } });
    sync();
  }
  juce::Component* head() override { return &above; }
  int headTall (int) override { return above.tall(); }
  void told() override { set.say (finding.has_value(), share()); }
  void synced() override { rest.setToggleState (fx.listening() == "taken", juce::dontSendNotification); }
  void chosen (int i) override { if (i >= 8) { ear = i; place(); } }
  void measure (double ms) override {
    const auto top = [&] (G::Side s) { return std::max (FLOOR - 10, dB (std::max (scope.peak (s, 2048), scope.peak ((G::Side) (s + 1), 2048)))); };
    came = top (G::inL); gone = top (G::outL); seen = own() ? came : top (G::earL); turned = std::min (scope.value (0), scope.value (1)); reacts.tick (scope, ms);
    // it stands still when nothing plays, so that the last seconds can be looked at
    still = std::max (came, seen) > FLOOR ? 0 : still + ms;
    for (clock += ms; clock >= 1000 / 60.; clock -= 1000 / 60.) if (still < 650) past.push_back ({ came, gone, seen, turned });
    if (past.size() > 3000) past.erase (past.begin(), past.begin() + 1000);
  }
  void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { // over the history the threshold, over the upper right the range
    const auto at = e.getEventRelativeTo (this).position; const double x = at.x / (float) getWidth(), y = at.y / (float) getHeight(), by = (std::abs (w.deltaY) > 0 ? w.deltaY : -w.deltaX) * (e.mods.isShiftDown() ? 1.3 : 8);
    if (x <= F) put ({ { "threshold", std::clamp (fx["threshold"] + by, -80., 0.) } }, "wheel"); else if (y <= .5) put ({ { "range", std::clamp (fx["range"] - by, 0., SILENT) } }, "wheel range"); else return;
    sync();
  }
  void mouseDoubleClick (const juce::MouseEvent& e) override { if (e.position.x < F * getWidth()) { put ({ { "threshold", std::round (std::clamp (lOf (e.position.y / (float) getHeight()), -80., 0.) * 2) / 2 } }, once ("set")); sync(); } }

  void draw (Pen& d) override {
    const double W = d.W, H = d.H, w = std::round (W * F), base = BASE * H, T = fx["threshold"], range = fx["range"];
    const auto* other = fx.track (fx.data().value ("key", std::string()));
    const auto Y = [&] (double L) { return yOf (L) * H; };
    const int size = (int) past.size(), from = std::max (0, size - (int) (w / 2) - 1);
    const auto X = [&] (int i) { return w - (size - 1 - i) * 2; };
    {
      juce::Graphics::ScopedSaveState keep (d.g); d.g.reduceClipRegion (0, 0, (int) w, (int) H);
      for (const int L : { -20, -40, -60 }) d.box (white (0x14), 0, std::round (Y (L)), w, 1);
      if (size) {
        const auto run = [&] (double Past::* what, bool close) { juce::Path p; for (int i = from; i < size; i++) to (p, X (i), Y (past[(size_t) i].*what)); if (close) { p.lineTo ((float) w, (float) base); p.lineTo ((float) X (from), (float) base); p.closeSubPath(); } return p; };
        d.fill (SOUND, run (&Past::in, true)); d.fill (faint (OPEN, 0xa0), run (&Past::out, true));
        if (! own()) d.line (EAR, 1.5, run (&Past::ear, false));
        for (int i = from; i < size; i++) { const double part = range > .05 ? std::clamp (-past[(size_t) i].down / range, 0., 1.) : 0; d.box ((part < .5 ? OPEN : SHUT).withMultipliedAlpha ((float) (.35 + .65 * std::abs (part - .5) * 2)), X (i) - 2, 0, 2.5, 4); }
      }
      const double C = T - fx["close"];
      d.line (OVER, 1.5, 0, Y (T), w, Y (T)); if (switches()) d.line (UNDER, 1.5, 0, Y (C), w, Y (C), { 5, 4 });
      for (const int L : { -20, -40, -60 }) d.words (number (L, 0), 6, Y (L) - 4, GREY);
      d.words ((duck() ? "Ducks over " : switches() ? "Opens at " : "Threshold ") + fx.say ("threshold"), 40, Y (T) - 6 < 20 ? Y (T) + 15 : Y (T) - 6, OVER);
      if (switches() && Y (C) - Y (T) > 3 && Y (C) < base - 2) d.words ((duck() ? "Until " : "Closes at ") + fx.say ("threshold", C), 40, Y (C) + 14, UNDER);
      if (! size) d.words ("Press Play to see the sound here", w / 2, H * .3, WHITE, Pen::middle);
    }
    d.words (turned > -.05 ? juce::String ("0 dB") : turned <= -SILENT + .4 ? juce::String ("Silent") : number (turned) + " dB", w - 8, H - 6, turned > -.05 ? OPEN : WHITE, Pen::right);
    d.words (own() ? juce::String ("In and out") : other ? "In, out, and " + str (other->name) : juce::String ("In, out, and what it reacts to"), 6, H - 6, GREY);

    // one opening and closing, or the rule
    d.box (white (0x0b), w, 0, W - w, H); d.box (white (0x30), w, 0, 1, H); d.box (white (0x30), w, std::round (H * .5), W - w, 1);
    const double x0 = X0 * W, x1 = X1 * W, u0 = U0 * H, u1 = U1 * H;
    if (switches()) {
      const auto t = times(); const double a = t[0] * W, b = t[1] * W, c = t[2] * W, e = t[3] * W, hi = up() * H, lo = down() * H;
      for (const int R : { 0, 20, 40, 60, 80 }) d.box (white (0x14), x0, std::round (depth (R) * H), x1 - x0, 1);
      juce::Path p; to (p, x0, lo); to (p, a, lo); to (p, b, hi); to (p, c, hi); to (p, e, lo); to (p, std::max (x1, e), lo);
      auto area = p; to (area, std::max (x1, e), u1); to (area, x0, u1); area.closeSubPath();
      d.fill (faint (OPEN, 0x38), area); d.box (faint (TIME, 0x18), b, u0, c - b, u1 - u0); d.line (WHITE, 2.5, p);
      const double y = depth (-turned) * H; juce::Path arrow; arrow.addTriangle ((float) x1 + 1, (float) y, (float) x1 + 8, (float) y - 5, (float) x1 + 8, (float) y + 5); d.fill (turned > -.05 ? OPEN : SHUT, arrow);
      d.words ("Attack " + fx.say ("attack"), x0, 16, TIME); d.words ("Hold " + fx.say ("hold"), (x0 + x1) / 2, 16, TIME, Pen::middle); d.words ("Release " + fx.say ("release"), x1, 16, TIME, Pen::right);
      d.words ("Range " + fx.say ("range"), x1 - 2, std::min (H * .5 - 6, depth (range) * H + 14), SHUT, Pen::right);
    } else {
      const auto law = daw::fx::gateLaw (fx.p); const auto out = [&] (double L) { return L + (law ? law->out (L) : 0); };
      const auto x = [&] (double L) { return inX (L) * W; };
      for (const int L : { -60, -40, -20 }) { d.box (white (0x17), std::round (x (L)), u0, 1, u1 - u0); d.box (white (0x17), x0, std::round (inY (L) * H), x1 - x0, 1); }
      d.line (white (0x50), 1, x0, u1, x1, u0);
      {
        juce::Graphics::ScopedSaveState keep (d.g); d.g.reduceClipRegion (juce::Rectangle<double> (x0, u0 - 2, x1 - x0, u1 - u0 + 3).toNearestInt());
        juce::Path p; for (double L = FLOOR; L <= 0; L += .5) to (p, x (L), u0 + out (L) / FLOOR * (u1 - u0));
        auto area = p; to (area, x1, u0); to (area, x0, u1); area.closeSubPath(); d.fill (faint (SHUT, 0x30), area); d.line (WHITE, 2.5, p);
      }
      if (seen > FLOOR) d.dot (OPEN, x (std::min (0., seen)), inY (seen + turned) * H, 5);
      d.words ("Ratio " + fx.say ("ratio"), x0, 16, SHUT); d.words ("Range " + fx.say ("range"), x1, 16, SHUT, Pen::right);
    }

    // what it reacts to
    const double l0 = L0 * H, l1 = L1 * H, wide = x1 - x0, fa = std::min (fx["low"], fx["high"]), fb = std::max (fx["low"], fx["high"]), a = mark (fa) * W, b = mark (fb) * W;
    for (const int f : { 100, 1000, 10000 }) d.box (white (0x17), std::round (x0 + xOf (f) * wide), l0, 1, l1 - l0);
    d.fill (faint (EAR, 0x50), d.spectrum (reacts, fx.rate(), x0, l0, wide, l1 - l0));
    d.box (Colour (0xa017161c), x0, l0, a - x0, l1 - l0); d.box (Colour (0xa017161c), b, l0, x1 - b, l1 - l0);
    if (fa > LOW) d.box (EAR, a, l0, 1, l1 - l0);
    if (fb < HIGH) d.box (EAR, b, l0, 1, l1 - l0);
    d.box (white (0x1c), x0, l1 - 1, wide, 2); d.box (EAR, a, l1 - 1.5, b - a, 3);
    for (const int f : { 100, 1000, 10000 }) d.words (hertz (f), x0 + xOf (f) * wide, H - 4, GREY, Pen::middle);
    d.words ("Reacts to " + (other ? str (other->name) : juce::String ("itself")) + (fa <= LOW && fb >= HIGH ? juce::String() : fa <= LOW ? ", up to " + fx.say ("high", fb) : fb >= HIGH ? ", from " + fx.say ("low", fa) : ", " + fx.say ("low", fa) + " to " + fx.say ("low", fb)), x0, H * .5 + 16, EAR);
  }

private:
  static constexpr double F = .56, TOP = .1, BASE = .93, X0 = F + .03, X1 = .978, WIDE = X1 - X0, U0 = .13, U1 = .43, L0 = .56, L1 = .9, RAIL = .9, FLOOR = -80, SILENT = 80; // of the picture: the history up to F, then the upper and the lower part; the lowest level
  static constexpr double PARTS[3][2] { { .03, .28 }, { 0, .24 }, { .04, .36 } }; // the least width of Attack, Hold and Release, and how much more there is with the knob all the way up
  static constexpr const char* TIMES[3] { "attack", "hold", "release" };
  static inline const Colour OPEN { 0xff8fe3a4 }, SHUT { 0xffff8a8a }, OVER { 0xffffd84d }, UNDER { 0xffffa552 }, TIME { 0xffd9a2ff }, EAR { 0xff6fd3ff };
  static double yOf (double L) { return TOP + std::clamp (L / FLOOR, 0., 1.) * (BASE - TOP); }
  static double lOf (double y) { return (y - TOP) / (BASE - TOP) * FLOOR; }
  static double inX (double L) { return X0 + (1 - L / FLOOR) * WIDE; }
  static double backX (double x) { return (1 - (x - X0) / WIDE) * FLOOR; }
  static double inY (double L) { return U0 + std::clamp (L / FLOOR, 0., 1.) * (U1 - U0); }
  static double depth (double R) { return U0 + std::clamp (R / SILENT, 0., 1.) * (U1 - U0); }
  static double mark (double f) { return std::clamp (X0 + xOf (f) * WIDE, X0, X1); }
  bool switches() const { return ! fx.is ("mode", "expand"); }
  bool duck() const { return fx.is ("mode", "duck"); }
  bool own() const { return ! fx.track (fx.data().value ("key", std::string())) && std::min (fx["low"], fx["high"]) <= LOW && std::max (fx["low"], fx["high"]) >= HIGH; }
  double up() const { return duck() ? depth (fx["range"]) : U0; } // the levels an open and a closed gate are drawn at. A ducker is the other way round
  double down() const { return duck() ? U0 : depth (fx["range"]); }
  /* Where it starts to open, is open, starts to close, and is closed. */
  std::array<double, 4> times() const { std::array<double, 4> t { X0 + .04 * WIDE }; for (size_t i = 0; i < 3; i++) { const auto& s = fx.dial (TIMES[i]); t[i + 1] = t[i] + (PARTS[i][0] + PARTS[i][1] * s.position (fx[TIMES[i]])) * WIDE; } return t; }
  double thin (size_t i, double w) const { return fx.dial (TIMES[i]).value (std::clamp ((w / WIDE - PARTS[i][0]) / PARTS[i][1], 0., 1.)); }
  /* Where the expander's line has gone as far as Range lets it, or leaves the picture before that: a level, and what comes out. */
  std::pair<double, double> corner() const { const double T = fx["threshold"], R = fx["range"], r = fx["ratio"], L = T - R / (r - 1); return L - R >= FLOOR ? std::pair (L, L - R) : std::pair ((FLOOR + T * (r - 1)) / r, FLOOR); }
  void listen (const std::string& what) { fx.listen (what); sync(); }
  void threshold() {
    auto got = std::make_shared<std::vector<double>>();
    find ({ 1, 0, 0, [this, got] (double) { if (seen < -76 && got->empty()) return false; got->push_back (std::max (-90., seen)); return true; }, [this, got] {
      // the level that parts the quiet from the loud best: where the means of the two are the furthest apart, weighed by how often each comes
      std::ranges::sort (*got);
      const double n = (double) got->size(); double sum = 0, best = 0, quiet = 0, loud = 0, low = 0;
      for (const double x : *got) sum += x;
      for (size_t i = 0; i < got->size(); i++) { if (i) { const double a = low / (double) i, b = (sum - low) / (n - (double) i), apart = (double) i * (n - (double) i) * (b - a) * (b - a); if (apart > best) { best = apart; quiet = a; loud = b; } } low += (*got)[i]; }
      if (loud - quiet < 8) { fx.host.say ("Nothing here is much quieter than the rest, so there is no gap to close."); return; }
      put ({ { "threshold", std::round ((quiet + (loud - quiet) * .6) * 2) / 2 } }, once ("learn")); sync();
      fx.host.say ("Threshold is now " + fx.say ("threshold") + ", between the quiet at about " + number (quiet, 0) + " dB and the loud at " + number (loud, 0) + " dB.");
    } });
  }
  struct Past { double in, out, ear, down; };
  std::vector<Past> past; double came = -90, gone = -90, seen = -90, turned = 0, still = 1e9, clock = 0;
  int ear = 8; // the edge that the S stands beside
  Spectrum reacts { G::earL };
  Listener set { "Set threshold", "Listen, and set the threshold between the quiet and the loud" };
  Press rest { "Hear removed" };
  Rows above;
};

} // namespace

std::unique_ptr<Picture> multibandPicture (Subject& s) { return std::make_unique<MultibandPicture> (s); }
std::unique_ptr<Picture> gatePicture (Subject& s) { return std::make_unique<GatePicture> (s); }

} // namespace ui
