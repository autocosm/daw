/* The picture of the EQ: a graph with a node for each band, as src/eq-view.js of the Chrome version. The cuts and shelves at either end show an icon. The
   bells and notches between them are numbered 1 to 4. A split one has two nodes, such as 2.L and 2.R. */
#include "Picture.h"

namespace ui {

using namespace pic;
using daw::fx::Band;
using daw::fx::BANDS;
using G = daw::Glass;

namespace {

constexpr int HALF = 6;
const Colour HUES[] { Colour (0xffff7b7b), Colour (0xffffa552), Colour (0xffffd84d), Colour (0xffa5e36a), Colour (0xff55dcc7), Colour (0xff74bdff), Colour (0xffbba5ff), Colour (0xffff97d3), Colour (0xffffd84d), Colour (0xffa5e36a), Colour (0xff55dcc7), Colour (0xff74bdff) };
const char* signOf (int i) { return i == 0 ? "M4 20C4.5 11 7 7 12 7h9" : i == 1 ? "M3 7h4c5 0 5 10 10 10h4" : i == 6 ? "M3 17h4c5 0 5-10 10-10h4" : i == 7 ? "M3 7h9c5 0 7.5 4 8 13" : nullptr; }
bool numbered (int i) { return i > 1 && i != 6 && i != 7; }
int whole (int i) { return i > 7 ? i - HALF : i; }
using Part = Band::Place;
const char* letter (Part p) { switch (p) { case Part::left: return "L"; case Part::right: return "R"; case Part::mid: return "M"; case Part::side: return "S"; default: return ""; } }
const char* nameOf (Part p) { switch (p) { case Part::left: return "left"; case Part::right: return "right"; case Part::mid: return "mid"; case Part::side: return "side"; default: return "both"; } }
Colour lineOf (Part p) { switch (p) { case Part::left: return Colour (0xff6fd3ff); case Part::right: return Colour (0xffff9a8f); case Part::mid: return Colour (0xfff4e9c8); case Part::side: return Colour (0xffd9a2ff); default: return WHITE; } }
double shareOf (Part place, Part part) { return part == Part::both ? (place == Part::left || place == Part::right ? .5 : place == Part::side ? 0 : 1) : place == Part::both || place == part ? 1 : 0; } // about how much of a band is heard in a part
struct { int analyzer = 2; int range = 12; } view; // kept while the app is open
double yOf (double db) { return .5 - db / view.range / 2 * .92; }

class EqPicture : public Picture {
public:
  explicit EqPicture (Subject& s) : Picture (s, "EQ curve and spectrum"),
    analyzer ("Analyzer", { "Off", "Before", "After" }, [] { return view.analyzer; }, [this] (int i) { view.analyzer = i; analyzer.sync(); moved = true; }),
    range ("Range", { "±6"_u, "±12"_u, "±24"_u }, [] { return view.range == 6 ? 0 : view.range == 12 ? 1 : 2; }, [this] (int i) { view.range = 6 << i; range.sync(); stale = true; place(); moved = true; }),
    part ("Part", { "All", "L", "R", "M", "S" }, [this] { return (int) look; }, [this] (int i) { see ((Part) i); }),
    keys ([this] { return faces(); }, [this] (int i) { if (whole (pick) != i) choose (i < 8 && halved (i) && ! heard (i) ? i + HALF : i); }),
    other (s, "Show track", "Show no other track", [this] (const std::string& id) { fx.turn ({ { "show", id } }, once ("show")); sync(); }) {
    std::vector<Point> p;
    for (int i = 0; i < BANDS; i++) { Point x { {}, HUES[i], Point::Look::badge, name (i, "freq"), name (i, "gain"), [this, i] { return std::pair (xOf (band (i).freq), std::clamp (yOf (band (i).hasGain() ? band (i).gain : 0), .03, .97)); }, {}, [this, i] { return exists (i); } }; x.band = i; x.sign = signOf (i); x.name = title (i); p.push_back (std::move (x)); }
    points (std::move (p));
    for (auto* c : { &analyzer, &range }) { addAndMakeVisible (*c); c->setColour (on, GREY); c->setColour (edge, GREY.withAlpha (.5f)); }
    above.row ({ { &keys, 0 } }); above.row ({ { &part, 190 }, { &other, 0 } });
    solo ({ [this] { return pick; }, [this] { return fx.listening() == std::to_string (pick); }, [this] (bool v) { fx.listen (v ? std::to_string (pick) : std::string()); moved = true; }, [this] { return title (pick); },
      [this] (double dx, const std::string& k) { change (pick, { { "freq", fOf (xOf (band (pick).freq) + dx) }, { "on", true } }, k); } });
    pick = 2; // a flat EQ opens on a bell
    for (int i = 0; i < BANDS; i++) if (const auto& b = band (i); exists (i) && b.on && (std::abs (b.gain) > .01 || b.dips())) { pick = i; break; }
    sync();
  }
  bool shows (const Field& f) const override { if (f.group.empty()) return true; const int i = std::atoi (f.id.c_str() + 1); return whole (i) == whole (pick); }
  juce::Component* head() override { return &above; }
  int headTall (int) override { return above.tall(); }
  std::string beside() const override { return fx.data().is_object() ? fx.data().value ("show", std::string()) : std::string(); }

  void synced() override {
    if (! exists (pick)) pick = whole (pick); // its node was made whole by an undo or a preset
    for (int i = 0; i < BANDS; i++) { auto& p = list[(size_t) i]; p.name = title (i); if (numbered (i)) p.face = juce::String (whole (i) - 1) + (halved (i) ? "." + juce::String (letter (band (i).place)) : juce::String()); }
    keys.sync(); part.sync(); other.sync (beside()); stale = true;
  }
  void resized() override { stale = true; analyzer.setBounds (6, 5, std::min (analyzer.wide(), getWidth() / 2 - 10), 22); range.setBounds (getWidth() - 6 - std::min (range.wide(), getWidth() / 2 - 10), 5, std::min (range.wide(), getWidth() / 2 - 10), 22); place(); }
  void measure (double ms) override {
    const double l[] { .5, 1, 0, .5, .5 }, r[] { .5, 0, 1, .5, -.5 };
    if (view.analyzer == 1) came.tick (scope, ms, l[(int) look], r[(int) look]); else if (view.analyzer == 2) went.tick (scope, ms, l[(int) look], r[(int) look]);
    if (! beside().empty()) theirs.tick (scope, ms);
  }

  // ---------- working on it
  void chosen (int i) override { choose (i); }
  void drag (int i, double dx, double dy, const juce::ModifierKeys& m, const std::string& k) override {
    if (k != dragged.key) dragged = { k, xOf (band (i).freq), band (i).gain, std::log (band (i).q), i };
    const auto& b = band (dragged.band);
    if (m.isAltDown() || ! b.hasGain()) dragged.q = std::clamp (dragged.q - dy * getHeight() * .02, std::log (.1), std::log (30.)); else dragged.gain -= dy * 2 * view.range / .92;
    if (! m.isAltDown()) dragged.at += dx;
    Changes c { { "freq", fOf (dragged.at) }, { "q", std::exp (dragged.q) }, { "on", true } };
    if (b.hasGain()) c.emplace_back ("gain", std::clamp (dragged.gain, -24., 24.));
    dragged.band = change (dragged.band, c, k);
  }
  void reset (int i) override { const auto& b = band (i); change (i, { b.cuts() ? std::pair<std::string, Json> ("q", .71) : b.hasGain() ? std::pair<std::string, Json> ("gain", 0) : std::pair<std::string, Json> ("q", 1) }, once ("reset")); }
  void mouseDoubleClick (const juce::MouseEvent& e) override { // the nearest band that is doing nothing moves here
    const double at = e.position.x / (float) getWidth(), up = (.5 - e.position.y / (float) getHeight()) * 2 * view.range / .92;
    int best = -1;
    for (int i = 2; i < 6; i++) if (free (i) && (best < 0 || std::abs (xOf (band (i).freq) - at) < std::abs (xOf (band (best).freq) - at))) best = i;
    if (best < 0) { fx.host.say ("All four numbered bands are in use. Add a second EQ to the chain for more."); return; }
    choose (best);
    focus (change (best, { { "type", "bell" }, { "freq", fOf (at) }, { "gain", std::clamp (up, -24., 24.) }, { "q", 1 }, { "duck", 0 }, { "key", "" }, { "on", true } }, once ("add")));
  }
  void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override {
    int i = pick; for (const auto& p : list) if (auto* n = node (p.name); n && n == e.eventComponent) i = p.band;
    const auto& b = band (i);
    if (b.type == Band::Type::lowshelf || b.type == Band::Type::highshelf) return; // shelves have one width
    choose (i);
    change (i, { { "q", b.q * std::exp (-(std::abs (w.deltaY) > 0 ? w.deltaY : w.deltaX) * (e.mods.isShiftDown() ? .15 : .8)) }, { "on", true } }, "wheel");
  }
  bool key (int i, const juce::KeyPress& k) override {
    using K = juce::KeyPress; const auto& b = band (i); const auto m = k.getModifiers();
    if (m.isCommandDown()) return false;
    const double fine = m.isShiftDown() ? .2 : 1;
    const int side = k.isKeyCode (K::rightKey) ? 1 : k.isKeyCode (K::leftKey) ? -1 : 0, up = k.isKeyCode (K::upKey) ? 1 : k.isKeyCode (K::downKey) ? -1 : 0;
    if (side) change (i, { { "freq", b.freq * std::pow (2, side * fine / 12) }, { "on", true } }, "key");
    else if (up) change (i, { m.isAltDown() || ! b.hasGain() ? std::pair<std::string, Json> ("q", b.q * std::pow (1.1, up * fine)) : std::pair<std::string, Json> ("gain", b.gain + up * .5 * fine), { "on", true } }, "key");
    else if (k.isKeyCode (K::deleteKey) || k.isKeyCode (K::backspaceKey)) change (i, { { "on", false } }, once ("off"));
    else if (k.isKeyCode (K::returnKey)) change (i, { { "on", ! b.on } }, once ("on"));
    else return false;
    return true;
  }
  bool off (const Point& p) const override { return ! band (p.band).on; }
  bool picked (const Point& p) const override { return p.band == pick; }
  float pale (const Point& p) const override { return (heard (p.band) ? 1.f : .32f) * (fx.listening().empty() || p.band == pick ? 1.f : .4f); }
  float aside (int i) const override { // two halves in one spot stand side by side
    if (! halved (i)) return 0;
    const int a = whole (i), b = a + HALF;
    const double x = (xOf (band (b).freq) - xOf (band (a).freq)) * getWidth(), y = std::abs (yOf (band (a).hasGain() ? band (a).gain : 0) - yOf (band (b).hasGain() ? band (b).gain : 0)) * getHeight();
    return (float) (y < 22 ? std::max (0., 32 - std::abs (x)) / 2 * ((i == a) == (x < 0) ? 1 : -1) : 0);
  }

  // ---------- drawing
  void draw (Pen& d) override {
    const double W = d.W, H = d.H, rate = fx.rate();
    if (stale) lines();
    const double full = d.bright; d.bright = 1;
    if (view.analyzer) d.fill (SOUND, d.spectrum (view.analyzer == 1 ? came : went, rate, 0, 0, W, H));
    const auto* t = fx.track (beside());
    const auto paint_ = t ? t->fx || t->bus ? Colour (0xffa3a6b3) : palette (t->color) : Colour();
    juce::Point<double> top (-1, 1e9);
    if (t) {
      juce::Path p; p.startNewSubPath (0, (float) H);
      hold.resize ((size_t) (W / 2) + 2, -200);
      for (size_t i = 0; (double) i * 2 <= W; i++) { const double x = (double) i * 2, db = hold[i] = std::max (theirs.level (fOf (x / W), fOf ((x + 2) / W), rate) + 3 * std::log2 (fOf (x / W) / 1000), hold[i] - .25), y = H * std::clamp ((-12 - db) / 78, 0., 1.); p.lineTo ((float) x, (float) y); if (db > -85 && y < top.y) top = { x, y }; }
      p.lineTo ((float) W, (float) H); p.closeSubPath(); d.fill (paint_.withAlpha (.19f), p); d.line (paint_, 1.5, p);
    }
    for (int ten = 10; ten <= 10000; ten *= 10) for (int k = 1; k < 10; k++) if (const int f = ten * k; f >= 30 && f <= 10000) d.box (white (k == 1 || k == 2 || k == 5 ? 0x26 : 0x12), std::round (xOf (f) * W), 0, 1, H);
    for (const int f : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 }) d.words (hertz (f), xOf (f) * W + 4, H - 6, GREY);
    for (int db = -view.range; db <= view.range; db += view.range / 2) { const double y = yOf (db) * H; d.box (white (db ? 0x1c : 0x66), 0, std::round (y), W, 1); if (std::abs (db) < view.range) d.words ((db > 0 ? "+" : "") + number (db, 0), 6, y - 4, GREY); }
    d.bright = (float) full;
    for (const auto& s : own) d.fill (faint (HUES[pick], 0x55), s);
    if (! also.isEmpty()) d.line (paint_, 2, also, { 7, 5 });
    // bands that duck: how far each may go, and the curve as it is right now
    std::array<double, BANDS> down {}; bool moving_ = false;
    for (int i = 0; i < BANDS; i++) if (const auto& b = band (i); exists (i) && b.on && b.dips() && fx.track (b.key)) {
      down[(size_t) i] = scope.value (i); moving_ = moving_ || (fx.on() && down[(size_t) i] < -.05);
      const double x = xOf (b.freq) * W, y = yOf (b.gain) * H, end = yOf (b.gain - b.duck) * H;
      d.box (faint (HUES[i], 0x66), x - 2, y, 4, end - y); d.box (faint (HUES[i], 0x66), x - 9, end - 1, 18, 3); d.dot (HUES[i], x, yOf (b.gain + down[(size_t) i]) * H, 5);
    }
    std::vector<double> ends;
    for (int i = 0; i < BANDS; i++) if (exists (i) && xOf (band (i).freq) * W > W - 40) ends.push_back (std::clamp (yOf (band (i).hasGain() ? band (i).gain : 0), .03, .97) * H);
    for (const auto& l : curves) {
      const bool still = moving_ && l.main; const auto c = lineOf (l.part);
      d.line (c.withMultipliedAlpha (l.main && ! still ? 1.f : .4f), still || ! l.main ? 1.5 : 2.5, l.path);
      if (still) d.line (c, 2.5, curve ([&] (double f) { return total (f, l.part, &down); }, 5));
      if (l.part == Part::both) continue;
      double y = std::clamp (yOf (total (HIGH, l.part)) * H, 38., std::max (38., H - 26)); // its name, near the right end, or where there is room beside another's
      while (std::ranges::any_of (ends, [&] (double e) { return std::abs (e - y) < 17; })) y += 17;
      ends.push_back (y);
      d.g.setColour (c.withMultipliedAlpha (d.bright * (l.main ? 1.f : .55f))); d.g.fillRoundedRectangle ((float) W - 24, (float) y - 8, 18, 16, 5);
      d.g.setColour (DARK); d.g.setFont (font (11, Weight::bold)); d.g.drawText (letter (l.part), juce::Rectangle<double> (W - 24, y - 8, 18, 16).toNearestInt(), juce::Justification::centred, false);
    }
    for (int i = 0; i < 8; i++) if (! numbered (i) && band (i).place != Part::both) d.words (letter (band (i).place), xOf (band (i).freq) * W + 13, std::clamp (yOf (band (i).hasGain() ? band (i).gain : 0), .03, .97) * H - 9, lineOf (band (i).place));
    if (top.x >= 0) { const bool right = top.x > W - 170; d.dot (paint_, top.x, top.y, 4); d.words (str (t->name) + " peak, " + fx.say ("b0.freq", fOf (top.x / W)), top.x + (right ? -9 : 9), std::max (40., top.y - 7), paint_, right ? Pen::right : Pen::left); }
  }

private:
  const Band& band (int i) const { return fx.bands[(size_t) i]; }
  static std::string name (int i, const std::string& what) { return "b" + std::to_string (i) + "." + what; }
  bool exists (int i) const { return i < 8 || band (i - HALF).place != Part::both; }
  bool halved (int i) const { return numbered (i) && band (whole (i)).place != Part::both; }
  bool free (int i) const { const auto& b = band (i); return i > 1 && i < 6 && b.place == Part::both && (! b.on || (b.type == Band::Type::bell && std::abs (b.gain) < .05 && ! b.dips())); }
  bool idle (int i) const { const auto& b = band (i); return ! b.on || (b.hasGain() && std::abs (b.gain) < .05 && ! b.dips()); }
  bool heard (int i) const { return look == Part::both || band (i).place == Part::both || band (i).place == look; } // whether the part that is looked at goes through it
  juce::String title (int i) const { constexpr const char* fixed[] { "Low cut", "Low shelf", "", "", "", "", "High shelf", "High cut" }; return numbered (i) ? "Band " + juce::String (whole (i) - 1) + (i > 7 || halved (i) ? "." + juce::String (i > 7 && ! halved (i) ? "2" : letter (band (i).place)) : juce::String()) : juce::String (fixed[i]); }
  std::vector<Keys::Key> faces() {
    std::vector<Keys::Key> out;
    for (int i = 0; i < 8; i++) { const int b = i + HALF; const bool two = halved (i); out.push_back ({ numbered (i) ? juce::String (i - 1) : juce::String(), signOf (i), HUES[i], band (i).on || (two && band (b).on), whole (pick) == i, false, ! (heard (i) || (two && heard (b))), title (i) }); }
    return out;
  }
  void choose (int i) {
    if (i == pick) return;
    const bool alone = ! fx.listening().empty();
    pick = i; if (alone) fx.listen (std::to_string (i));
    stale = moved = true; keys.sync(); place();
    if (picking) picking();
  }
  /* Looks at one part of the sound. */
  void see (Part p) {
    look = p;
    if (! heard (pick)) { int to = -1; for (int i = 0; i < BANDS && to < 0; i++) if (exists (i) && band (i).on && band (i).place == p) to = i; for (int i = 0; i < BANDS && to < 0; i++) if (exists (i) && band (i).on && heard (i)) to = i; choose (std::max (0, to)); }
    came.clear(); went.clear(); sync();
  }
  /* A band that was doing nothing joins the part that is looked at. Gives back the band that changed. */
  int change (int i, Changes c, const std::string& k) {
    const auto key_ = k + std::to_string (whole (i));
    if (look != Part::both) {
      if (free (i)) { // a numbered node splits, and its half for that part goes on
        fx.turn ({ { name (i, "split"), look == Part::left || look == Part::right ? "left" : "mid" } }, key_);
        const int half = i + (look == Part::right || look == Part::side ? HALF : 0);
        if (pick == i) pick = half;
        i = half;
      } else if (! numbered (i) && idle (i)) c.emplace_back ("place", nameOf (look));
    }
    for (auto& [id, v] : c) id = name (i, id);
    fx.turn (c, key_); sync();
    return i;
  }
  double total (double f, Part p, const std::array<double, BANDS>* add = nullptr) const {
    double db = fx.gain;
    for (int i = 0; i < BANDS; i++) if (const double s = shareOf (band (i).place, p); exists (i) && band (i).on && s > 0) db += s * daw::fx::bandDb (band (i), fx.rate(), f, add ? (*add)[(size_t) i] : 0);
    return db;
  }
  juce::Path curve (const std::function<double (double)>& db, double step = 2) const {
    juce::Path p; const double W = getWidth(), H = getHeight();
    for (double x = 0; x <= W + step; x += step) { const juce::Point<float> to ((float) x, (float) (std::clamp (yOf (db (fOf (x / W))), -.1, 1.1) * H)); trace (p, to); }
    return p;
  }
  bool splits (Part a, Part b) const { for (int i = 0; i < BANDS; i++) if (exists (i) && band (i).on && (band (i).place == a || band (i).place == b)) return true; return false; }
  /* One curve, or one for each part once bands treat them differently. */
  void lines() {
    stale = false; curves.clear(); own.clear(); also.clear();
    std::vector<Part> split, parts;
    if (splits (Part::left, Part::right)) split.insert (split.end(), { Part::left, Part::right });
    if (splits (Part::mid, Part::side)) split.insert (split.end(), { Part::mid, Part::side });
    const auto pair = [] (Part p) { return p == Part::left ? Part::right : p == Part::right ? Part::left : p == Part::mid ? Part::side : Part::mid; };
    if (look == Part::both) parts = split.empty() ? std::vector { Part::both } : split; else if (std::ranges::find (split, look) != split.end()) parts = { pair (look), look }; else parts = { look };
    for (const auto p : parts) curves.push_back ({ p, curve ([&] (double f) { return total (f, p); }), look == Part::both || p == look });
    const float zero = (float) (yOf (0) * getHeight());
    for (const int i : halved (pick) ? std::vector { whole (pick), whole (pick) + HALF } : std::vector { pick }) if (band (i).on) { auto p = curve ([&] (double f) { return daw::fx::bandDb (band (i), fx.rate(), f); }); p.lineTo ((float) getWidth() + 2, zero); p.lineTo (0, zero); p.closeSubPath(); own.push_back (std::move (p)); }
    if (const auto* t = fx.track (beside())) {
      std::vector<std::pair<daw::fx::Bands, double>> eqs;
      for (const auto& e : t->effects) if (e.type == "eq" && e.on && daw::edit::works (e)) eqs.emplace_back (daw::fx::readBands (*e.data), e.data->value ("gain", 0.));
      if (! eqs.empty()) also = curve ([&] (double f) { double db = 0; for (const auto& [b, g] : eqs) { db += g; for (size_t i = 0; i < b.size(); i++) if (b[i].on && (i < 8 || b[i - HALF].place != Part::both)) db += shareOf (b[i].place, Part::both) * daw::fx::bandDb (b[i], fx.rate(), f); } return db; });
    }
  }
  struct Line { Part part; juce::Path path; bool main; };
  std::vector<Line> curves; std::vector<juce::Path> own; juce::Path also;
  int pick = 2; Part look = Part::both; bool stale = true;
  struct { std::string key; double at, gain, q; int band; } dragged {};
  Spectrum came { G::inL, .82 }, went { G::outL, .82 }, theirs { G::otherL, .75 };
  std::vector<double> hold;
  OneOf analyzer, range, part; Keys keys; TrackChoice other; Rows above;
};

} // namespace

std::unique_ptr<Picture> eqPicture (Subject& s) { return std::make_unique<EqPicture> (s); }

} // namespace ui
