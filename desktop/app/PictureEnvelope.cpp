/* The picture of the Envelope Filter, as src/envelope-view.js of the Chrome version. */
#include "Picture.h"

namespace ui {

using namespace pic;
using G = daw::Glass;

namespace {

void to (juce::Path& p, double x, double y) { trace (p, { (float) x, (float) y }); }

/* - Left, by frequency: the sound, the filter as it is now, and faint where it is at rest and all the way. Rest and Peak are the two ends of its way; up and down is the resonance. The rail
     below is what it reacts to, between two edges. For Talk, a map of vowels takes the place of the curve.
   - Right on top, the last seconds: how loud it is, with a line for Start and one for Full, and in front how far the filter went.
   - Right below, either the envelope (Attack, Hold, Release, and how level becomes distance, with Bend and Dynamics) or the wave of Wobble. */
class EnvelopePicture : public Picture {
public:
  explicit EnvelopePicture (Subject& s) : Picture (s, "The filter by frequency, how far it went over the last seconds, and its envelope"),
    mode ("Moves with", words ("mode"), [this] { return which ("mode"); }, [this] (int i) { choose ("mode", i); }),
    type ("Filter", words ("type"), [this] { return which ("type"); }, [this] (int i) { choose ("type", i); }, 130),
    slope ("Slope", words ("slope"), [this] { return which ("slope"); }, [this] (int i) { choose ("slope", i); }),
    tabs ("Shows", { "Envelope", "Wobble" }, [this] { return waving() ? 1 : 0; }, [this] (int i) { wobbles = i == 1; sync(); }) {
    const auto tone = [this] { return ! talk(); }; const auto word = [this] { return talk(); }; const auto hears = [this] { return ! byHand(); }; const auto shape = [this] { return ! waving(); }; const auto hold = [this] { return ! waving() && switched(); };
    const auto x = [this] (const char* id) { return std::pair (at (fx[id]), yOf (level())); };
    const auto vowel = [this] (const char* across, const char* down) { return std::pair (vx (fx[across]), vy (fx[down])); };
    points ({
      { "Rest", REST, Point::Look::dot, "rest", "res", [x] { return x ("rest"); }, [this] (double x_, double y) { return Changes { { "rest", fOf (x_ / F) }, { "res", resOf (y) } }; }, tone },
      { "Peak", PEAK, Point::Look::dot, "open", "res", [x] { return x ("open"); }, [this] (double x_, double y) { return Changes { { "open", fOf (x_ / F) }, { "res", resOf (y) } }; }, tone },
      { "Rest vowel", REST, Point::Look::dot, "f2a", "f1a", [vowel] { return vowel ("f2a", "f1a"); }, [] (double x_, double y) { return Changes { { "f2a", fromX (x_) }, { "f1a", fromY (y) } }; }, word, false, true },
      { "Peak vowel", PEAK, Point::Look::dot, "f2b", "f1b", [vowel] { return vowel ("f2b", "f1b"); }, [] (double x_, double y) { return Changes { { "f2b", fromX (x_) }, { "f1b", fromY (y) } }; }, word, false, true },
      { "Pedal", PEDAL, Point::Look::dot, "pedal", {}, [this] { const auto [a, b] = way(); const double v = fx["pedal"]; return talk() ? std::pair (a.x + (b.x - a.x) * v, a.y + (b.y - a.y) * v + BELOW) : std::pair (wayX (v), low()); }, [this] (double x_, double y) { return pedal (x_, y); }, [this] { return byHand(); } },
      { "Start", EAR, Point::Look::slim, {}, "start", [this] { return std::pair (X1 - .012, levelY (fx["start"])); }, [this] (double, double y) { const double L = levelOf (y); Changes c { { "start", L } }; if (fills() && L > fx["full"] - 3) c.emplace_back ("full", L + 3); return c; }, hears },
      { "Full", FULL, Point::Look::slim, {}, "full", [this] { return std::pair (X1 - .045, levelY (fx["full"])); }, [this] (double, double y) { const double L = levelOf (y); Changes c { { "full", L } }; if (L < fx["start"] + 3) c.emplace_back ("start", L - 3); return c; }, [this] { return fills(); } },
      { "Attack", TIME, Point::Look::dot, "attack", {}, [this] { return std::pair (ends()[1], L0); }, [this] (double x_, double) { return Changes { { "attack", thin (0, x_ - ends()[0]) } }; }, shape },
      { "Hold", TIME, Point::Look::dot, "hold", {}, [this] { return std::pair (ends()[2], L0); }, [this] (double x_, double) { return Changes { { "hold", thin (1, x_ - ends()[1]) } }; }, hold },
      { "Release", TIME, Point::Look::dot, "release", {}, [this] { return std::pair (ends()[3], L1); }, [this] (double x_, double) { return Changes { { "release", thin (2, x_ - ends()[2]) } }; }, shape },
      { "Dynamics", FULL, Point::Look::slim, {}, "dyn", [this] { return std::pair (B0 + .012, far (1 - fx["dyn"])); }, [] (double, double y) { return Changes { { "dyn", (y - L0) / (L1 - L0) } }; }, hold, false, true },
      { "Bend", WAY, Point::Look::dot, {}, "bend", [this] { return std::pair ((B0 + X1) / 2, far (daw::fx::wahReach (fx.p, (fx["start"] + std::max (fx["full"], fx["start"] + 3)) / 2))); }, [this] (double, double y) {
        const double t = std::clamp ((L1 - y) / (L1 - L0), 0., 1.), v = switched() ? 1 - (1 - t) / std::max (.05, fx["dyn"]) : t;
        return Changes { { "bend", -std::log (std::log (std::clamp (v, .001, .999)) / std::log (.5)) / std::log (4.) } }; }, [this] { return ! waving() && fills(); } },
      { "Wobble", PEDAL, Point::Look::dot, "rate", "wobble", [this] { return std::pair (S0 + fx.dial (speed()).position (fx[speed()]) * (S1 - S0), far (fx["wobble"])); }, [this] (double x_, double y) { return Changes { { speed(), fx.dial (speed()).value (std::clamp ((x_ - S0) / (S1 - S0), 0., 1.)) }, { "wobble", (L1 - y) / (L1 - L0) } }; }, [this] { return waving(); } },
      { "Reacts from", EAR, Point::Look::ring, "low", {}, [this] { return std::pair (edge (fx["low"]), RAIL); }, [this] (double x_, double) { return Changes { { "low", x_ <= .01 ? LOW : std::min (fOf (x_ / F), fx["high"] / 1.1) } }; }, hears },
      { "Reacts up to", EAR, Point::Look::ring, "high", {}, [this] { return std::pair (edge (fx["high"]), RAIL); }, [this] (double x_, double) { return Changes { { "high", x_ >= F - .01 ? HIGH : std::max (fOf (x_ / F), fx["low"] * 1.1) } }; }, hears },
    });
    solo ({ [this] { return byHand() ? -1 : ear; }, [this] { return fx.listening() == "key"; }, [this] (bool v) { fx.listen (v ? "key" : ""); sync(); }, [] { return juce::String ("what the filter reacts to"); }, [this] (double dx, const std::string& k) {
      const double l = fx["low"], h = fx["high"]; const bool openLow = l <= LOW, openHigh = h >= HIGH;
      const double by = std::clamp (std::exp (dx / F * SPAN), openLow ? 1e-9 : LOW / l, openHigh ? 1e9 : HIGH / h); Changes c;
      if (! openLow) c.emplace_back ("low", std::min (l * by, h / 1.1));
      if (! openHigh) c.emplace_back ("high", std::max (h * by, l * 1.1));
      put (c, k); sync(); } });
    set.onClick = [this] { levels(); };
    above.row ({ { &mode, 0 } }); above.row ({ { &type, 0 }, { &slope, 0 } }); above.row ({ { &set, 104 }, { &tabs, 0 } });
    sync();
  }
  bool shows (const Field& f) const override { return f.id != "mode" && f.id != "type" && f.id != "slope" && f.id != "bend" && ! (f.id.size() == 3 && f.id[0] == 'f' && f.id[1] != 'u'); } // those are points, and the lists stand above
  juce::Component* head() override { return &above; }
  int headTall (int) override { return above.tall(); }
  void told() override { set.say (finding.has_value(), share()); }
  void synced() override {
    if (byHand() && fx.listening() == "key") fx.listen ({});
    for (auto& p : list) if (p.name == "Wobble") p.across = speed();
    const bool had = set.isVisible();
    set.setVisible (! byHand()); tabs.setVisible (! byHand()); tabs.sync(); mode.sync(); type.sync(); slope.sync();
    if (had != set.isVisible()) { above.resized(); if (picking) picking(); }
    filters = daw::fx::wahFilters (fx.p); stale = true;
  }
  void resized() override { stale = true; Picture::resized(); }
  void chosen (int i) override { if (i >= 13) { ear = i; place(); } }
  void measure (double ms) override {
    seen = std::max (FLOOR - 10, dB (std::max (scope.peak (G::earL, 2048), scope.peak (G::earR, 2048))));
    const double was = where[0];
    for (size_t i = 0; i < 2; i++) where[i] = scope.value ((int) i);
    if (! two()) where[1] = where[0];
    came.tick (scope, ms); reacts.tick (scope, ms);
    still = seen > FLOOR || std::abs (where[0] - was) > .002 ? 0 : still + ms;
    for (clock += ms; clock >= 1000 / 60.; clock -= 1000 / 60.) if (still < 650) past.push_back ({ seen, where[0], where[1] });
    if (past.size() > 3000) past.erase (past.begin(), past.begin() + 1000);
  }
  void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { // over the filter the pedal, or the resonance
    if (e.getEventRelativeTo (this).position.x > F * getWidth()) return;
    const double by = (std::abs (w.deltaY) > 0 ? w.deltaY : -w.deltaX) * (e.mods.isShiftDown() ? .1 : 1);
    if (byHand()) put ({ { "pedal", std::clamp (fx["pedal"] + by * .3, 0., 1.) } }, "wheel"); else put ({ { "res", std::clamp (fx["res"] + by * 6, 0., 30.) } }, "wheel");
    sync();
  }

  void draw (Pen& d) override {
    const double W = d.W, H = d.H, w = std::round (W * F), base = BASE * H;
    const bool pair = two(), hand = byHand();
    if (talk()) vowels (d, w, base); else curves (d, w, base);

    // the rail
    const double rail = RAIL * H;
    d.box (Colour (0x7017161c), 0, base, w, H - base);
    if (! hand) {
      const double fa = std::min (fx["low"], fx["high"]), fb = std::max (fx["low"], fx["high"]), a = xOf (fa) * w, b = xOf (fb) * w;
      { juce::Graphics::ScopedSaveState keep (d.g); d.g.reduceClipRegion (juce::Rectangle<double> (a, base, b - a, rail - base).toNearestInt()); d.fill (faint (EAR, 0x55), d.spectrum (reacts, fx.rate(), 0, base - (rail - base) * 1.4, w, (rail - base) * 2.4)); }
      d.box (white (0x1c), 0, rail - 1, w, 2); d.box (EAR, a, rail - 1.5, b - a, 3);
      const auto key = fx.data().value ("key", std::string()); const auto* other = fx.track (key);
      d.words ("Reacts to " + (other ? str (other->name) : juce::String ("itself")) + (fa <= LOW && fb >= HIGH ? juce::String() : fa <= LOW ? ", up to " + fx.say ("high", fb) : fb >= HIGH ? ", from " + fx.say ("low", fa) : ", " + fx.say ("low", fa) + " to " + fx.say ("low", fb)), w / 2, base + 13, EAR, Pen::middle);
    }
    if (! talk() || ! hand) for (const int f : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 }) if (w > 330 || juce::String (f)[0] == '1') d.words (hertz (f), xOf (f) * w, H - 4, GREY, Pen::middle);

    // the last seconds
    const double x0 = X0 * W, x1 = X1 * W, u0 = U0 * H, u1 = U1 * H;
    d.box (white (0x0b), w, 0, W - w, H); d.box (white (0x30), w, 0, 1, H); d.box (white (0x30), w, std::round (H * .465), W - w, 1);
    const int size = (int) past.size(), from = std::max (0, size - (int) ((x1 - x0) / PACE) - 1);
    {
      juce::Graphics::ScopedSaveState keep (d.g); d.g.reduceClipRegion (juce::Rectangle<double> (x0, 0, x1 - x0, H * .465).toNearestInt());
      const auto X = [&] (int i) { return x1 - (size - 1 - i) * PACE; };
      const auto up = [&] (double v) { return u1 - std::clamp (v, -.05, 1.1) * (u1 - u0); };
      const auto run = [&] (const std::function<double (const Past&)>& y, bool close) { juce::Path p; for (int i = from; i < size; i++) to (p, X (i), y (past[(size_t) i])); if (close && size) { to (p, X (size - 1), u1); to (p, X (from), u1); p.closeSubPath(); } return p; };
      if (size) {
        if (! hand) d.fill (Colour (0x668f8aa8), run ([&] (const Past& c) { return levelY (c.level) * H; }, true));
        d.fill (faint (WAY, 0x30), run ([&] (const Past& c) { return up (c.left); }, true));
        if (pair) d.line (RIGHT, 2, run ([&] (const Past& c) { return up (c.right); }, false));
        d.line (pair ? LEFT : WAY, 2, run ([&] (const Past& c) { return up (c.left); }, false));
      }
    }
    if (! hand) {
      const double ys = levelY (fx["start"]) * H, yf = levelY (fx["full"]) * H;
      d.line (EAR, 1.5, x0, ys, x1, ys); if (fills()) d.line (FULL, 1.5, x0, yf, x1, yf, { 5, 4 });
      d.words ((switched() ? "Opens over " : "Starts at ") + fx.say ("start"), x0 + 2, ys + 14 > H * .455 ? ys - 5 : ys + 14, EAR);
      if (fills()) d.words ("Full at " + fx.say ("full"), x0 + 2, yf < 20 ? yf + 14 : yf - 5, FULL);
    } else d.words ("Pedal " + fx.say ("pedal"), x0 + 2, 17, PEDAL);
    if (! size) d.words ("Press Play to see it move", (x0 + x1) / 2, (u0 + u1) / 2, WHITE, Pen::middle);

    // the envelope, or the wave
    const double l0 = L0 * H, l1 = L1 * H, tall = l1 - l0, head = H * .465 + 17;
    if (waving()) {
      const auto id = speed(); const auto& q = fx.dial (id); const double left = S0 * W, wide = (S1 - S0) * W;
      for (const double v : fx.is ("sync", "tempo") ? std::vector<double> { 0, 3, 5, 7, 10, 12 } : std::vector<double> { .1, 1, 10 }) { const double x = left + q.position (v) * wide; d.box (white (0x17), std::round (x), l0, 1, tall); d.words (fx.say (id, v), x, H - 4, GREY, Pen::middle); }
      const double mid = (l0 + l1) / 2, high = fx["wobble"] / 2 * tall, now = scope.value (2) - std::floor (scope.value (2));
      d.box (white (0x30), x0, std::round (mid), x1 - x0, 1);
      juce::Path p; for (double x = 0; x <= x1 - x0; x += 3) to (p, x0 + x, mid - daw::fx::sweepWave (fx.p, x / (x1 - x0)) * high);
      d.line (PEDAL, 2, p); d.dot (PEDAL, x0 + now * (x1 - x0), mid - daw::fx::sweepWave (fx.p, now) * high, 4);
      d.words ((hand ? "Wobble " : "") + fx.say ("wobble") + ", " + fx.say (id), x0, head, PEDAL);
      return;
    }
    const auto t = ends(); const double a = t[0] * W, b = t[1] * W, c = t[2] * W, e = t[3] * W, end = (MID - .012) * W;
    juce::Path line; to (line, x0, l1); to (line, a, l1); to (line, b, l0); to (line, c, l0); to (line, e, l1); to (line, std::max (end, e), l1);
    auto area = line; area.closeSubPath();
    d.fill (faint (WAY, 0x30), area); if (switched()) d.box (faint (TIME, 0x18), b, l0, c - b, tall);
    d.line (WHITE, 2.5, line);
    const bool small = (MID - X0) * W < 190;
    d.words ((small ? "" : "Attack ") + fx.say ("attack"), x0, H - 4, TIME); d.words ((small ? "" : "Release ") + fx.say ("release"), end, H - 4, TIME, Pen::right);
    if (switched()) { const double m = (b + c) / 2; d.words ("Hold " + fx.say ("hold"), m < x0 + 40 ? x0 : m, l0 + tall * .5, TIME, m < x0 + 40 ? Pen::left : Pen::middle); }
    // how level becomes distance
    const double m0 = B0 * W, m1 = X1 * W, first = fx["start"], top = std::max (fx["full"], first + 3);
    const auto y = [&] (double L) { return l1 - daw::fx::wahReach (fx.p, L) * tall; };
    d.box (white (0x0c), m0, l0, m1 - m0, tall);
    juce::Path p; for (int i = 0; i <= 40; i++) to (p, m0 + i / 40. * (m1 - m0), y (first + i / 40. * (top - first)));
    d.line (WAY, 2, p);
    if (seen > first) d.dot (WHITE, m0 + std::clamp ((seen - first) / (top - first), 0., 1.) * (m1 - m0), y (seen), 4);
    const bool thin_ = m1 - m0 < 90; d.words (thin_ ? "Quiet" : "Quiet to loud", m0, H - 4, GREY); if (thin_) d.words ("Loud", m1, H - 4, GREY, Pen::right);
  }

private:
  using Spot = juce::Point<double>;
  // of the picture: where the right part begins, the rail, and the foot of the curve; the right part, where its lower half is split, and its two halves; the lowest level; pixels for each picture of the screen
  static constexpr double F = .56, RAIL = .9, BASE = .83, X0 = F + .025, X1 = .982, MID = .8, U0 = .06, U1 = .42, L0 = .58, L1 = .92, FLOOR = -72, PACE = 2, BELOW = .11;
  static constexpr double HI = 27, DEEP = 57, B0 = MID + .015, WIDE = MID - .02 - X0, S0 = X0 + .02, S1 = X1 - .02;
  static constexpr double PARTS[3][2] { { .04, .26 }, { 0, .2 }, { .05, .36 } }; // the least width of Attack, Hold and Release, and how much more there is with the knob all the way up
  static constexpr const char* TIMES[3] { "attack", "hold", "release" };
  static inline const Colour REST { 0xff74bdff }, PEAK { 0xffffd84d }, PEDAL { 0xffff9ad5 }, TIME { 0xffd9a2ff }, EAR { 0xff55dcc7 }, FULL { 0xffffa552 }, WAY { 0xff8fe3a4 }, LEFT { 0xff6fd3ff }, RIGHT { 0xffff9a8f };
  static double yOf (double v) { return .02 + std::clamp ((HI - v) / DEEP, 0., 1.) * (BASE - .02); }
  static double at (double f) { return xOf (f) * F; }
  static double edge (double f) { return std::clamp (at (f), .008, F - .008); } // where its ring is all to be seen
  // the map of vowels
  static double over (double v, double a, double b) { return std::log (v / a) / std::log (b / a); }
  static double under (double x, double a, double b) { return a * std::pow (b / a, std::clamp (x, 0., 1.)); }
  static double vx (double f) { return F * (.06 + .88 * over (f, 600, 2600)); }
  static double vy (double f) { return .1 + .66 * over (f, 220, 900); }
  static double fromX (double x) { return under ((x / F - .06) / .88, 600, 2600); }
  static double fromY (double y) { return under ((y - .1) / .66, 220, 900); }
  static double levelY (double L) { return U0 + std::clamp (L / FLOOR, 0., 1.) * (U1 - U0); }
  static double levelOf (double y) { return (y - U0) / (U1 - U0) * FLOOR; }
  static double far (double t) { return L1 - t * (L1 - L0); }

  // the lists that stand above
  juce::StringArray words (const char* id) const { juce::StringArray a; for (const auto& o : daw::edit::optionsOf ("envelope", id)) a.add (str (o.label)); return a; }
  int which (const char* id) const { const auto all = daw::edit::optionsOf ("envelope", id); for (size_t i = 0; i < all.size(); i++) if (all[i].value.is_string() ? fx.is (id, all[i].value.get_ref<const std::string&>().c_str()) : fx[id] == all[i].value.get<double>()) return (int) i; return 0; }
  void choose (const char* id, int i) { put ({ { id, daw::edit::optionsOf ("envelope", id)[(size_t) i].value } }, once (id)); sync(); if (picking) picking(); }

  bool talk() const { return fx.is ("type", "talk"); }
  bool byHand() const { return fx.is ("mode", "pedal"); }
  bool switched() const { return ! byHand() && ! fx.is ("mode", "follow"); }
  bool waving() const { return byHand() || wobbles; }
  bool fills() const { return fx.is ("mode", "follow") || (switched() && fx["dyn"] > 0); } // whether Full does anything
  bool two() const { return fx.is ("link", "apart") || fx["spread"] > 0; }
  const char* speed() const { return fx.is ("sync", "tempo") ? "note" : "rate"; }
  /* The height of Rest and Peak: on top of the curve, where the resonance puts it. */
  std::pair<double, double> rise() const { return fx.is ("type", "band") ? std::pair (2., .42) : fx.is ("type", "notch") ? std::pair (-3., .5) : fx.is ("type", "peak") ? std::pair (0., .55) : std::pair (-3., .62); }
  double level() const { const auto [a, b] = rise(); return a + b * fx["res"]; }
  double resOf (double y) const { const auto [a, b] = rise(); return (HI - (y - .02) / (BASE - .02) * DEEP - a) / b; }
  double wayX (double t) const { return at (fx["rest"] * std::pow (fx["open"] / fx["rest"], t)); }
  double low() const { return std::clamp (yOf (level()) + .13, 0., .76); }
  /* The two vowels on the map. */
  std::pair<Spot, Spot> way() const { return { { vx (fx["f2a"]), vy (fx["f1a"]) }, { vx (fx["f2b"]), vy (fx["f1b"]) } }; }
  /* Along the way between the two ends. */
  Changes pedal (double x, double y) const {
    if (! talk()) { const double a = wayX (0), b = wayX (1); return std::abs (b - a) < .004 ? Changes() : Changes { { "pedal", std::clamp ((x - a) / (b - a), 0., 1.) } }; }
    const auto [a, b] = way(); const double dx = b.x - a.x, dy = (b.y - a.y) * .4, n = dx * dx + dy * dy;
    return n < 1e-5 ? Changes() : Changes { { "pedal", std::clamp (((x - a.x) * dx + ((y - BELOW) - a.y) * .4 * dy) / n, 0., 1.) } };
  }
  /* Where it leaves rest, is all the way, turns back, and is at rest. */
  std::array<double, 4> ends() const { const auto wide = [&] (size_t i) { return (PARTS[i][0] + PARTS[i][1] * fx.dial (TIMES[i]).position (fx[TIMES[i]])) * WIDE; }; const double a = X0 + .03 * WIDE, b = a + wide (0), c = b + (switched() ? wide (1) : .12 * WIDE); return { a, b, c, c + wide (2) }; }
  double thin (size_t i, double w) const { return fx.dial (TIMES[i]).value (std::clamp ((w / WIDE - PARTS[i][0]) / PARTS[i][1], 0., 1.)); }

  juce::Path curve (double place, int side, double w, double H) const {
    juce::Path p; const double octaves = two() ? (side - .5) * fx["spread"] : 0;
    for (double x = 0; x <= w; x += 2) to (p, x, yOf (daw::fx::wahDb (fx.p, filters, fOf (x / w), place, octaves, fx.rate())) * H);
    return p;
  }
  void curves (Pen& d, double w, double base) {
    const double W = d.W, H = d.H; const bool pair = two();
    {
      juce::Graphics::ScopedSaveState keep (d.g); d.g.reduceClipRegion (0, 0, (int) w, (int) base);
      for (const int f : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 }) d.box (white (0x17), std::round (xOf (f) * w), 0, 1, base);
      for (const int v : { 12, 0, -12, -24 }) d.box (white (v ? 0x14 : 0x3c), 0, std::round (yOf (v) * H), w, 1);
      d.fill (SOUND, d.spectrum (came, fx.rate(), 0, 0, w, base));
      const double ny = yOf (level()) * H, a = wayX (0) * W, b = wayX (1) * W;
      d.box (faint (WAY, 0x12), std::min (a, b), 0, std::abs (b - a), base);
      if (std::exchange (stale, false)) for (int i = 0; i < 2; i++) edges[(size_t) i] = curve (i, 0, w, H);
      d.line (faint (REST, 0x66), 1.5, edges[0]); d.line (faint (PEAK, 0x66), 1.5, edges[1]);
      d.line (pair ? LEFT : WHITE, 2.5, curve (where[0], 0, w, H)); if (pair) d.line (RIGHT, 2.5, curve (where[1], 1, w, H));
      d.line (white (0x70), 2, a, ny, b, ny, { 2, 5 }); // the way between the two ends
      if (byHand()) d.line (faint (PEDAL, 0x90), 4, a, low() * H, b, low() * H);
      d.dot (WAY, wayX (where[0]) * W, ny, 5); if (pair) d.dot (RIGHT, wayX (where[1]) * W, ny, 5);
    }
    for (const int v : { 12, 0, -12, -24 }) d.words ((v > 0 ? "+" : "") + number (v, 0), 6, yOf (v) * H - 4, GREY);
    d.words ("Rest " + fx.say ("rest"), 34, 16, REST); d.words ("Peak " + fx.say ("open"), w - 8, 16, PEAK, Pen::right);
  }
  void vowels (Pen& d, double w, double base) {
    const double W = d.W, H = d.H; const auto [a, b] = way(); const bool pair = two();
    for (const auto& p : { a, b }) { d.box (white (0x0a), 0, p.y * H, w, 1); d.box (white (0x0a), p.x * W, 0, 1, base); }
    static constexpr struct { const char* name; double f1, f2; } ALL[] { { "ee", 280, 2250 }, { "eh", 530, 1840 }, { "ah", 740, 1150 }, { "aw", 570, 850 }, { "oo", 300, 750 }, { "er", 470, 1300 } };
    d.g.setFont (font (std::clamp ((float) H * .1f, 16.f, 30.f), Weight::bold)); d.g.setColour (white (0x5c).withMultipliedAlpha (d.bright));
    for (const auto& v : ALL) d.g.drawText (v.name, juce::Rectangle<double> (vx (v.f2) * W - 40, vy (v.f1) * H - 20, 80, 40).toFloat(), juce::Justification::centred, false);
    const auto spot = [a = a, b = b, W, H] (double v) { return Spot ((a.x + (b.x - a.x) * v) * W, (a.y + (b.y - a.y) * v) * H); };
    d.line (white (0x60), 2, spot (0).x, spot (0).y, spot (1).x, spot (1).y, { 2, 5 });
    if (byHand()) d.line (faint (PEDAL, 0x90), 4, spot (0).x, spot (0).y + BELOW * H, spot (1).x, spot (1).y + BELOW * H);
    for (size_t i = 0; i < (pair ? 2u : 1u); i++) d.dot (i ? RIGHT : WAY, spot (where[i]).x, spot (where[i]).y, 6);
    d.words ("Mouth open wide", 8, base - 8, GREY); d.words ("Nearly closed", 8, 16, GREY); d.words ("Tongue forward", w - 8, 16, GREY, Pen::right);
  }
  void levels() {
    auto got = std::make_shared<std::vector<double>>();
    find ({ 1, 0, 0, [this, got] (double) { if (seen < -66 && got->empty()) return false; got->push_back (seen); return true; }, [this, got] {
      std::erase_if (*got, [] (double L) { return L <= -66; }); if (got->empty()) return;
      std::ranges::sort (*got);
      const auto part = [&] (double x) { return (*got)[(size_t) ((double) (got->size() - 1) * x)]; };
      const double full = std::round (std::clamp (part (.94), -57., 6.)), start = std::round (std::clamp (switched() ? full - 14 : std::clamp (part (.2), full - 30, full - 10), -70., -3.));
      put ({ { "start", start }, { "full", full } }, once ("learn")); sync();
      fx.host.say (switched() ? "It opens for anything over " + fx.say ("start") + ", as loud as the music gets now." : "The filter now moves between " + fx.say ("start") + " and " + fx.say ("full") + ", as loud as the music gets.");
    } });
  }
  struct Past { double level, left, right; };
  std::vector<Past> past; std::array<double, 2> where { 0, 0 }; double seen = -90, still = 1e9, clock = 0;
  std::vector<daw::fx::WahFilter> filters; std::array<juce::Path, 2> edges; bool stale = true, wobbles = false;
  int ear = 13; // the edge that the S stands beside
  Spectrum came { G::outL, .75 }, reacts { G::earL };
  Listener set { "Set levels", "Listen, and set Start and Full by how loud it is" };
  OneOf mode, type, slope, tabs;
  Rows above;
};

} // namespace

std::unique_ptr<Picture> envelopePicture (Subject& s) { return std::make_unique<EnvelopePicture> (s); }

} // namespace ui
