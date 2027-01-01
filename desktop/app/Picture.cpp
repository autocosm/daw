#include "Picture.h"
#include "Effects.h"

namespace ui {

using namespace daw::edit;
using daw::Json;
using namespace pic;

// ---------- the effect
Subject::Subject (Host& h, std::string s, std::string i) : host (h), strip (std::move (s)), id (std::move (i)), type ([&] { const auto* e = effectOf (h.desk().song(), strip, id); return e ? e->type : std::string(); }()), p (daw::Schema::effect (type)), bands (daw::fx::flatBands()) { refresh(); }
Subject::Subject (Host& h, std::string s, const std::string& kind, const daw::Schema& all) : host (h), strip (std::move (s)), type (kind), p (all), bands (daw::fx::flatBands()) {}
const Dial& Subject::dial (const std::string& f) const { const auto it = dials.find (f); return it != dials.end() ? it->second : dials.emplace (f, dialOf (type, f)).first->second; }
double Subject::value (const std::string& f) const {
  if (const auto v = moving (host.desk(), strip, "fx." + id + "." + f, dial (f))) return *v;
  const auto v = valueOf (type, *had, f);
  return v.is_number() ? v.get<double>() : dial (f).standard;
}
juce::String Subject::say (const std::string& f) const { return say (f, value (f)); }
bool Subject::refresh() {
  const auto& song = host.desk().song();
  const auto* e = effectOf (song, strip, id);
  if (! e) return false;
  const auto* t = strip.empty() ? nullptr : song.strip (strip);
  const auto& lanes = t ? t->lanes : song.lanes;
  const auto mine = "fx." + id + ".";
  bool led = false;
  if (lanes->is_array()) for (const auto& l : *lanes) led = led || (l.is_object() && l.value ("id", std::string()).starts_with (mine));
  if (known && e->data.same (had) && e->on == lit && ! led) return false;
  known = true; had = e->data; lit = e->on;
  const bool eq = type == "eq";
  if (eq) { bands = daw::fx::readBands (*had); gain = had->value ("gain", 0.); }
  else { p = daw::Settings (daw::Schema::effect (type)); if (had->is_object() && had->contains ("params")) p.read ((*had)["params"]); }
  if (led) for (const auto& l : *lanes) if (l.is_object()) if (const auto lane = l.value ("id", std::string()); lane.starts_with (mine)) {
    const auto f = lane.substr (mine.size());
    if (f == "on") continue;
    const auto v = moving (host.desk(), strip, lane, dial (f));
    if (! v) continue;
    if (! eq) { if (p.has (f) && p.at (f).text.empty()) p.set (f, *v); continue; }
    if (f == "gain") { gain = *v; continue; }
    const auto dot = f.find ('.');
    const int i = f.size() > 1 ? std::atoi (f.c_str() + 1) : -1;
    if (dot == std::string::npos || i < 0 || i >= daw::fx::BANDS) continue;
    auto& b = bands[(size_t) i]; const auto what = f.substr (dot + 1);
    for (const auto& [name, to] : std::initializer_list<std::pair<const char*, double*>> { { "freq", &b.freq }, { "gain", &b.gain }, { "q", &b.q }, { "duck", &b.duck }, { "threshold", &b.threshold } }) if (what == name) *to = *v;
  }
  return true;
}
void Subject::turn (const Changes& all, const std::string& key) {
  Changes free;
  for (const auto& c : all) {
    if (moving (host.desk(), strip, "fx." + id + "." + c.first, dial (c.first))) { host.say (str (dial (c.first).label) + " follows its automation."); continue; }
    if (valueOf (type, *had, c.first) != c.second) free.push_back (c);
  }
  if (free.empty()) return;
  host.desk().adjust (id + "." + key, [&] (Song& s) { if (auto* e = effectOf (s, strip, id)) for (const auto& [f, v] : free) setField (type, e->data.edit(), f, v); });
  refresh();
}

// ---------- the sound
void Scope::pull (double ms, double rate) {
  using G = daw::Glass;
  const auto in = [&] (int part, int first, int last, int64_t& from, int64_t to, double& rest) {
    if (from < 0 || to < from) from = to;
    int n = (int) std::min<int64_t> (to - from, LONG);
    if (n > 0) rest = 0; else rest += ms;
    const bool none = n == 0 && rest > 80; // nothing comes any more
    if (none) n = std::min (LONG, (int) (ms / 1000 * rate));
    for (int s = first; s < last; s++) {
      auto* d = sound[(size_t) s].data();
      for (int i = 0, h = head[part]; i < n; i++) { d[h] = d[h + LONG] = none ? 0.f : glass.at ((Side) s, to - n + i); if (++h == LONG) h = 0; }
    }
    head[part] = (head[part] + n) % LONG;
    if (part == 0) {
      added = n;
      if (none) { now.fill (0); most.fill (0); }
      else if (n > 0) for (int k = 0; k < G::MANY; k++) {
        float far = 0, v = 0;
        for (auto q = to - n; q < to; q += G::STEP) { v = glass.value (k, q); if (std::abs (v) > std::abs (far)) far = v; }
        now[(size_t) k] = v; most[(size_t) k] = far;
      }
    }
    from = to;
  };
  in (0, 0, G::otherL, at, glass.count(), still);
  in (1, G::otherL, G::SIDES, beside, glass.others(), stillBeside);
  float top = 0;
  if (added) for (const auto s : { G::inL, G::inR, G::outL, G::outR }) top = std::max (top, peak (s, added));
  if (top > 1e-5f) quiet = 0; else quiet += ms;
}
float Scope::peak (Side s, int n) const { const auto r = juce::FloatVectorOperations::findMinAndMax (last (s, std::clamp (n, 1, LONG)), std::clamp (n, 1, LONG)); return std::max (-r.getStart(), r.getEnd()); }
double Scope::power (Side s, int n) const { n = std::clamp (n, 1, LONG); const auto* x = last (s, n); double sum = 0; for (int i = 0; i < n; i++) sum += (double) x[i] * x[i]; return sum / n; }

void Spectrum::tick (const Scope& s, double ms, double l, double r) {
  static const auto window = [] { std::vector<float> w ((size_t) WIDE); for (size_t i = 0; i < w.size(); i++) { const double x = 2 * juce::MathConstants<double>::pi * (double) i / WIDE; w[i] = (float) (.42 - .5 * std::cos (x) + .08 * std::cos (2 * x)); } return w; }();
  const auto& fft = daw::audio::Fft::of (WIDE);
  static const float scale = [&] { // so that a full wave is half as high as it is, whatever the transform makes of it
    std::vector<float> x ((size_t) WIDE), w ((size_t) WIDE * 2); for (size_t i = 0; i < x.size(); i++) x[i] = (float) std::cos (2 * juce::MathConstants<double>::pi * 64 * (double) i / WIDE);
    daw::audio::Bins b (WIDE); fft.forward (x.data(), b, w);
    return .5f / std::hypot (b.re[64], b.im[64]);
  }();
  const auto *a = s.last (side, WIDE), *b = s.last ((Scope::Side) (side + 1), WIDE);
  for (size_t i = 0; i < wave.size(); i++) wave[i] = window[i] * (float) (a[i] * l + b[i] * r);
  fft.forward (wave.data(), bins, work);
  const float k = (float) std::pow (smooth, std::clamp (ms, 1., 200.) / (1000 / 60.));
  bins.im[0] = 0;
  for (size_t i = 0; i < size.size(); i++) size[i] = size[i] * k + (1 - k) * scale * std::hypot (bins.re[i], bins.im[i]);
}
double Spectrum::level (double f, double to, double rate) const {
  const double hz = rate / WIDE, a = f / hz, b = to / hz;
  const int n = (int) size.size();
  const auto at = [&] (int j) { return 20 * std::log10 (std::max (1e-10, (double) size[(size_t) std::clamp (j, 0, n - 1)])); };
  if (b - a < 1) { const int j = std::min (n - 2, (int) a); const double t = a - j; return at (j) * (1 - t) + at (j + 1) * t; }
  double most = -200;
  for (int j = (int) a; j < std::min ((double) n, b); j++) most = std::max (most, at (j));
  return most;
}

// ---------- drawing
juce::String pic::number (double v, int digits) { const auto s = digits > 0 ? juce::String (std::abs (v), digits) : juce::String (juce::roundToInt (std::abs (v))); return (v < 0 && s.containsAnyOf ("123456789") ? "−"_u : juce::String()) + s; }
juce::String pic::hertz (double f) { return f >= 1000 ? juce::String (juce::roundToInt (f / 1000)) + "k" : juce::String (juce::roundToInt (f)); }
void Pen::line (Colour c, double wide, const juce::Path& p, std::initializer_list<float> dash) const {
  g.setColour (c.withMultipliedAlpha (bright));
  const juce::PathStrokeType stroke ((float) wide, juce::PathStrokeType::curved);
  if (dash.size() == 0) { g.strokePath (p, stroke); return; }
  juce::Path out; stroke.createDashedStroke (out, p, std::data (dash), (int) dash.size()); g.fillPath (out);
}
void Pen::words (const juce::String& s, double x, double y, Colour c, Side side) const {
  struct Drawn { juce::Path letters, around; float wide; };
  static std::map<juce::String, Drawn> known;
  if (known.size() > 500) known.clear();
  auto it = known.find (s);
  if (it == known.end()) {
    const auto f = font (11.5f, Weight::bold);
    juce::GlyphArrangement a; a.addLineOfText (f, s, 0, 0);
    Drawn d; a.createPath (d.letters); d.wide = textWidth (f, s);
    juce::PathStrokeType (4, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (d.around, d.letters);
    it = known.emplace (s, std::move (d)).first;
  }
  const auto to = juce::AffineTransform::translation ((float) x - (side == middle ? it->second.wide / 2 : side == right ? it->second.wide : 0), (float) y);
  g.setColour (DARK); g.fillPath (it->second.around, to);
  g.setColour (c.withMultipliedAlpha (bright)); g.fillPath (it->second.letters, to);
}
juce::Path Pen::spectrum (const Spectrum& s, double rate, double x0, double y0, double w, double h) const {
  juce::Path p; p.startNewSubPath ((float) x0, (float) (y0 + h));
  for (double x = 0; x <= w; x += 2) {
    const double f = fOf (x / w), db = s.level (f, fOf ((x + 2) / w), rate) + 3 * std::log2 (f / 1000);
    p.lineTo ((float) (x0 + x), (float) (y0 + h * std::clamp ((-12 - db) / 78, 0., 1.)));
  }
  p.lineTo ((float) (x0 + w), (float) (y0 + h)); p.closeSubPath();
  return p;
}

// ---------- points
struct Picture::Node : juce::Component {
  Node (Picture& p, int i) : on (p), index (i) { setWantsKeyboardFocus (true); setMouseClickGrabsKeyboardFocus (true); setRepaintsOnMouseActivity (true); setTitle (me().name);
    setMouseCursor (me().look == Point::Look::cap || me().look == Point::Look::slim ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::DraggingHandCursor); }
  const Point& me() const { return on.list[(size_t) index]; }
  juce::Point<float> size() const { switch (me().look) { case Point::Look::cap: return { 28, 14 }; case Point::Look::slim: return { 22, 12 }; case Point::Look::badge: return { me().face.length() > 1 ? 32.f : 22.f, 22 }; default: return { 18, 18 }; } }
  bool hitTest (int x, int y) override { return getLocalBounds().toFloat().withSizeKeepingCentre (size().x + 4, size().y + 4).contains ((float) x, (float) y); }
  void paint (juce::Graphics& g) override {
    const auto r = getLocalBounds().toFloat().withSizeKeepingCentre (size().x, size().y);
    const auto hue = on.fx.on() ? me().hue : Colour::greyLevel (me().hue.getPerceivedBrightness());
    const bool now = hasKeyboardFocus (false) || isMouseOverOrDragging(), badge = me().look == Point::Look::badge, off = on.off (me()), pick = on.picked (me());
    const float a = (off && ! pick ? .7f : 1.f) * on.pale (me());
    const auto ring = [&] (Colour c, float by, float wide, float round) { g.setColour (c.withMultipliedAlpha (a)); g.drawRoundedRectangle (r.expanded (by + wide / 2), round + by, wide); };
    if (me().look == Point::Look::cap || me().look == Point::Look::slim) {
      g.setColour (hue.withMultipliedAlpha (a)); g.fillRoundedRectangle (r, 4); g.setColour (INK); g.fillRect (r.withSizeKeepingCentre (r.getWidth(), r.getHeight() * .2f)); g.drawRoundedRectangle (r.reduced (1), 3, 2);
      ring (now ? WHITE : WHITE.withAlpha (.69f), 0, now ? 2.5f : 1.5f, 4);
      return;
    }
    const float round = r.getHeight() / 2;
    if (me().look == Point::Look::ring) {
      g.setColour (DARK.withAlpha (.5f)); g.fillEllipse (r); g.setColour (hue.withMultipliedAlpha (a)); g.drawEllipse (r.reduced (1.25f), 2.5f);
      ring (now ? WHITE : DARK, 0, now ? 2.5f : 1.5f, round);
      return;
    }
    g.setColour (DARK); g.fillRoundedRectangle (r, round);
    g.setColour (hue.withMultipliedAlpha (a)); if (off) g.drawRoundedRectangle (r.reduced (1.25f), round - 1, 2.5f); else g.fillRoundedRectangle (r.reduced (2.5f), round - 2.5f);
    if (! badge) { ring (now ? WHITE : WHITE.withAlpha (.69f), 0, now ? 2.5f : 1.5f, round); return; }
    const auto ink = (off ? hue : INK).withMultipliedAlpha (a);
    if (me().sign) sign (g, me().sign, r.withSizeKeepingCentre (14, 14), ink); else { g.setColour (ink); g.setFont (font (me().face.length() > 1 ? 11.f : 12.f, Weight::bold)); g.drawText (me().face, r.expanded (2), juce::Justification::centred, false); }
    if (pick) ring (WHITE, 0, 2.5f, round);
    if (hasKeyboardFocus (false)) ring (WHITE, pick ? 4.f : 1.f, 1.5f, round);
  }
  static void sign (juce::Graphics& g, const char* what, juce::Rectangle<float> r, Colour c) { auto p = juce::Drawable::parseSVGPath (what); p.applyTransform (juce::AffineTransform::scale (r.getWidth() / 24).translated (r.getX(), r.getY())); g.setColour (c); g.strokePath (p, juce::PathStrokeType (1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
  void mouseDown (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) on.grab (index, e); }
  void mouseDrag (const juce::MouseEvent& e) override { on.pull (index, e); }
  void mouseUp (const juce::MouseEvent&) override { on.grip.point = -1; }
  void mouseDoubleClick (const juce::MouseEvent&) override { on.reset (index); }
  bool keyPressed (const juce::KeyPress& k) override { return on.press (index, k); }
  void focusGained (FocusChangeType) override { on.chosen (index); repaint(); }
  void focusLost (FocusChangeType) override { repaint(); }
  Picture& on;
  const int index;
};

/* See `soloMark` in src/modulation-view.js. A click keeps the band alone until the next click. Held, it plays only that long, and moving it sideways
   meanwhile moves the band. */
struct Picture::Solo : juce::Button {
  Solo (Picture& p, Alone a) : juce::Button ("S"), on (p), what (std::move (a)) { setRepaintsOnMouseActivity (true); setSize (20, 20); setMouseClickGrabsKeyboardFocus (false); }
  void paintButton (juce::Graphics& g, bool over, bool) override {
    const bool lit = what.on();
    const auto r = getLocalBounds().toFloat().reduced (1.75f);
    g.setColour (lit ? SOLO : DARK.withAlpha (.88f)); g.fillRoundedRectangle (r, 5);
    g.setColour (lit ? SOLO : over || hasKeyboardFocus (false) ? WHITE : WHITE.withAlpha (.69f)); g.drawRoundedRectangle (r, 5, 1.5f);
    g.setColour (lit ? INK : WHITE); g.setFont (font (11, Weight::bold)); g.drawText ("S", getLocalBounds(), juce::Justification::centred, false);
  }
  void mouseDown (const juce::MouseEvent& e) override {
    if (e.mods.isPopupMenu()) return;
    held = true; drifted = false; was = what.on(); since = juce::Time::getMillisecondCounter(); x = e.getEventRelativeTo (&on).position.x; key = on.once ("slide");
    if (! was) { what.set (true); place(); }
  }
  void mouseDrag (const juce::MouseEvent& e) override {
    if (! held || ! what.slide) return;
    const float to = e.getEventRelativeTo (&on).position.x, dx = to - x;
    if (! drifted && std::abs (dx) < 4) return;
    drifted = true; x = to;
    what.slide (dx * (e.mods.isShiftDown() ? .15 : 1) / std::max (1, on.getWidth()), key); place();
  }
  void mouseUp (const juce::MouseEvent&) override {
    if (! std::exchange (held, false)) return;
    if (was ? ! drifted : drifted || juce::Time::getMillisecondCounter() - since > 350) what.set (false);
    place();
  }
  void clicked() override { what.set (! what.on()); place(); } // from the keyboard
  /* At the point's side, or wherever there is room around it. */
  void place() {
    const int i = what.at();
    const auto* n = i < 0 ? nullptr : on.nodes[(size_t) i].get();
    setVisible (n && n->isVisible() && on.getWidth() > 0);
    if (! isVisible()) return;
    const float W = (float) on.getWidth(), H = (float) on.getHeight(), far = n->size().x / 2 + 14;
    const auto at = n->getBounds().toFloat().getCentre();
    const std::array<juce::Point<float>, 7> spots { { { far, 0 }, { -far, 0 }, { far * .75f, -far * .85f }, { -far * .75f, -far * .85f }, { far * .75f, far * .85f }, { -far * .75f, far * .85f }, { 0, -far - 2 } } };
    const auto fits = [&] (size_t k) {
      const auto p = at + spots[k];
      if (p.x < 10 || p.x > W - 10 || p.y < 10 || p.y > H - 10) return false;
      for (const auto& o : on.nodes) if (o.get() != n && o->isVisible()) { const auto c = o->getBounds().toFloat().getCentre(); if (std::abs (c.x - p.x) < o->size().x / 2 + 9 && std::abs (c.y - p.y) < o->size().y / 2 + 9) return false; }
      return true;
    };
    if (! held && ! (spot < spots.size() && fits (spot))) { spot = at.x > W / 2 ? 1 : 0; for (size_t k = 0; k < spots.size(); k++) if (fits (k)) { spot = k; break; } }
    const auto p = at + spots[std::min (spot, spots.size() - 1)];
    setCentrePosition (juce::roundToInt (std::clamp (p.x, 9.f, W - 9)), juce::roundToInt (std::clamp (p.y, 9.f, H - 9)));
    setTitle ("Solo " + what.name()); repaint();
  }
  Picture& on;
  Alone what;
  bool held = false, drifted = false, was = false;
  juce::uint32 since = 0;
  float x = 0;
  size_t spot = 99;
  std::string key;
};

// ---------- the picture
Picture::Picture (Subject& s, const juce::String& what) : fx (s), scope (s.host.desk().player.glass) { setTitle (what); setOpaque (false); before = juce::Time::getMillisecondCounterHiRes(); tint (*this, BUS); setColour (ui::off, INK); }
Picture::~Picture() { if (! fx.listening().empty()) fx.listen ({}); }
void Picture::points (std::vector<Point> p) {
  nodes.clear(); list = std::move (p);
  for (size_t i = 0; i < list.size(); i++) { nodes.push_back (std::make_unique<Node> (*this, (int) i)); addChildComponent (*nodes.back()); }
}
void Picture::solo (Alone a) { mark = std::make_unique<Solo> (*this, std::move (a)); addChildComponent (*mark); }
juce::Component* Picture::node (const juce::String& name) const {
  if (name == "S") return mark.get();
  for (const auto& n : nodes) if (n->me().name == name) return n.get();
  return nullptr;
}
void Picture::sync() { fx.refresh(); synced(); place(); moved = true; }
void Picture::place() {
  const float W = (float) getWidth(), H = (float) getHeight();
  for (size_t i = 0; i < nodes.size(); i++) {
    auto& n = *nodes[i]; const auto& p = list[i];
    const bool there = (! p.when || p.when()) && W > 0;
    if (n.isVisible() != there) n.setVisible (there);
    if (! there) continue;
    const auto [x, y] = p.at();
    const auto at = juce::Point<double> (std::clamp (x, 0., 1.) * W + aside ((int) i), std::clamp (y, .04, .96) * H);
    const int w = (int) n.size().x + 14, h = (int) n.size().y + 14;
    const auto r = juce::Rectangle<int> (juce::roundToInt (at.x - w / 2.), juce::roundToInt (at.y - h / 2.), w, h);
    if (r != n.getBounds()) n.setBounds (r);
    if (picked (p) && nodes.size() > 1 && getIndexOfChildComponent (&n) < getNumChildComponents() - 2) { n.toFront (false); if (mark) mark->toFront (false); }
    juce::StringArray said; for (const auto* k : { &p.across, &p.up }) if (! k->empty()) said.add (str (fx.dial (*k).label) + " " + fx.say (*k));
    n.setDescription (said.joinIntoString (", "));
    n.repaint();
  }
  if (mark) mark->place();
}
void Picture::focus (int i) { if (nodes[(size_t) i]->isShowing()) nodes[(size_t) i]->grabKeyboardFocus(); }
void Picture::follow() {
  const double t = juce::Time::getMillisecondCounterHiRes(), ms = std::clamp (t - before, 1., 500.);
  before = t;
  if (fx.refresh()) { synced(); place(); moved = true; }
  if (deaf) { if (std::exchange (moved, false)) repaint(); return; }
  scope.pull (ms, fx.rate());
  measure (ms);
  if (finding) {
    if (finding->hear (ms)) finding->heard += std::min (ms, 100.); else finding->since += ms;
    if (finding->heard <= 0 && finding->since > 8000) { finding.reset(); fx.host.say ("Nothing to hear yet. Press Play first."); }
    else if (finding->heard >= finding->needs) { const auto done = std::move (finding->done); finding.reset(); done(); }
    told();
  }
  if (moved || scope.lively() || fx.host.desk().player.playing()) { moved = false; repaint(); }
}
void Picture::find (Finding f) { if (finding && finding->kind == f.kind) finding.reset(); else finding = std::move (f); told(); }
void Picture::paint (juce::Graphics& g) {
  juce::Path shape; shape.addRoundedRectangle (getLocalBounds().toFloat(), 8);
  g.setColour (DARK); g.fillPath (shape);
  juce::Graphics::ScopedSaveState keep (g);
  g.reduceClipRegion (getLocalBounds().reduced (1));
  Pen pen { g, (float) getWidth(), (float) getHeight(), fx.on() ? 1.f : .35f };
  if (getWidth() > 20 && getHeight() > 20) draw (pen);
}
void Picture::grab (int i, const juce::MouseEvent& e) {
  const auto [x, y] = list[(size_t) i].at();
  grip = { i, e.getEventRelativeTo (this).position, x, y, false, once ("point") };
  chosen (i);
}
void Picture::pull (int i, const juce::MouseEvent& e) {
  if (grip.point != i) return;
  const auto to = e.getEventRelativeTo (this).position, by = to - grip.last;
  if (! grip.moving && by.getDistanceFromOrigin() < 3) return;
  grip.moving = true; grip.last = to;
  const double fine = e.mods.isShiftDown() ? .15 : 1;
  drag (i, by.x / std::max (1.f, (float) getWidth()) * fine, by.y / std::max (1.f, (float) getHeight()) * fine, e.mods, grip.key);
}
void Picture::drag (int i, double dx, double dy, const juce::ModifierKeys&, const std::string& k) {
  grip.x += dx; grip.y += dy;
  put (list[(size_t) i].to (grip.x, grip.y), k);
  place(); moved = true;
}
void Picture::reset (int i) {
  Changes c;
  for (const auto* k : { &list[(size_t) i].across, &list[(size_t) i].up }) if (! k->empty()) c.emplace_back (*k, fx.dial (*k).standard);
  put (c, once ("reset")); place(); moved = true;
}
bool Picture::press (int i, const juce::KeyPress& k) {
  if (key (i, k)) { place(); moved = true; return true; }
  if (k.getModifiers().isCommandDown() || k.getModifiers().isAltDown()) return false;
  const auto& p = list[(size_t) i];
  const bool side = k.isKeyCode (juce::KeyPress::rightKey) || k.isKeyCode (juce::KeyPress::leftKey), up = k.isKeyCode (juce::KeyPress::upKey) || k.isKeyCode (juce::KeyPress::downKey);
  if (! side && ! up) return false;
  const auto& id = side ? p.across : p.up;
  if (id.empty()) return true;
  const int way = (k.isKeyCode (juce::KeyPress::rightKey) || k.isKeyCode (juce::KeyPress::upKey) ? 1 : -1) * ((side ? p.back : p.over) ? -1 : 1);
  const auto& d = fx.dial (id);
  const double v = fx.value (id);
  Changes c { { id, d.step > 0 ? v + way * d.step : d.value (d.position (v) + way * (k.getModifiers().isShiftDown() ? .003 : .015)) } };
  put (p.both ? p.both (c) : c, "key" + std::to_string (i));
  place(); moved = true;
  return true;
}

// ---------- beside the picture
struct Keys::One : juce::Button {
  One() : juce::Button ("") { setMouseClickGrabsKeyboardFocus (false); }
  void paintButton (juce::Graphics& g, bool over, bool) override {
    const auto r = getLocalBounds().toFloat().reduced (3);
    const auto c = findColour (ui::on, true);
    const auto ink = k.on ? k.hue : c;
    const float a = k.far ? .35f : 1.f;
    if (k.on) { g.setColour (INK.withMultipliedAlpha (a)); g.fillRoundedRectangle (r, 5); }
    else { juce::Path p; p.addRoundedRectangle (r.reduced (.75f), 5); g.setColour (c.withMultipliedAlpha (a)); if (k.empty) { juce::Path o; const float dash[] { 3, 3 }; juce::PathStrokeType (1.3f).createDashedStroke (o, p, dash, 2); g.fillPath (o); } else g.strokePath (p, juce::PathStrokeType (1.3f)); }
    if (k.sign) { auto p = juce::Drawable::parseSVGPath (k.sign); const auto b = r.withSizeKeepingCentre (14, 14); p.applyTransform (juce::AffineTransform::scale (b.getWidth() / 24).translated (b.getX(), b.getY())); g.setColour (ink.withMultipliedAlpha (a)); g.strokePath (p, juce::PathStrokeType (1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
    else { g.setColour (ink.withMultipliedAlpha (a)); g.setFont (font (12.5f, Weight::bold)); g.drawText (k.face, r, juce::Justification::centred, false); }
    if (k.picked || over || hasKeyboardFocus (false)) { g.setColour (c.withAlpha (k.picked ? 1.f : .6f)); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1), 6.5f, 2); }
  }
  Key k {};
};
Keys::Keys (std::function<std::vector<Key>()> g, std::function<void (int)> p) : get (std::move (g)), pick (std::move (p)) { sync(); }
Keys::~Keys() = default;
void Keys::sync() {
  const auto now = get();
  while (all.size() > now.size()) all.pop_back();
  while (all.size() < now.size()) { auto b = std::make_unique<One>(); b->onClick = [this, i = (int) all.size()] { pick (i); }; addAndMakeVisible (*b); all.push_back (std::move (b)); }
  for (size_t i = 0; i < now.size(); i++) { all[i]->k = now[i]; all[i]->setTitle (now[i].name); all[i]->setToggleState (now[i].picked, juce::dontSendNotification); all[i]->repaint(); }
  resized();
}
void Keys::resized() { const float w = (float) getWidth() / (float) std::max<size_t> (1, all.size()); for (size_t i = 0; i < all.size(); i++) all[i]->setBounds (juce::roundToInt ((float) i * w), 0, juce::roundToInt ((float) (i + 1) * w) - juce::roundToInt ((float) i * w), getHeight()); }

TrackChoice::TrackChoice (Subject& s, const juce::String& title, const juce::String& none, std::function<void (const std::string&)> f) : Choice (title, { none }, [this] (int i) { if (i >= 0 && i < (int) ids.size()) take (ids[(size_t) i]); }), fx (s), alone (none), take (std::move (f)), ids { "" } {}
void TrackChoice::sync (const std::string& now) {
  std::vector<std::string> all { "" }; juce::StringArray names { alone };
  const auto& s = fx.host.desk().song();
  for (const auto* list : { &s.tracks, &s.buses }) for (const auto& t : *list) if (t->id != fx.strip) { all.push_back (t->id); names.add (str (t->name)); }
  juce::StringArray had; for (int i = 0; i < getNumItems(); i++) had.add (getItemText (i));
  if (all != ids || names != had) { ids = all; clear (juce::dontSendNotification); addItemList (names, 1); }
  const auto it = std::ranges::find (ids, now);
  setSelectedItemIndex (it == ids.end() ? 0 : (int) (it - ids.begin()), juce::dontSendNotification);
  setVisible (ids.size() > 1);
}

void Numbers::show (const juce::String& name, Colour c, const std::vector<std::string>& ids) {
  if (ids == now && name == title) { sync(); return; }
  now = ids; title = name; hue = c; parts.clear();
  for (const auto& id : ids) {
    if (! fx.p.has (id)) continue;
    Part p { id, {}, {}, daw::edit::optionsOf (fx.type, id) };
    if (p.options.empty()) {
      p.number = std::make_unique<Readout> (fx.dial (id), Handle { [this, id] { return fx[id]; }, [this, id] (double v) { put ({ { id, v } }, id); }, {}, {} });
      p.number->setColour (ui::on, WHITE); addAndMakeVisible (*p.number);
      if (str (fx.dial (id).label).endsWith ("Q") || id.find ('Q') != std::string::npos || id[0] == 'q') p.q = 13;
    } else {
      juce::StringArray names; for (const auto& o : p.options) names.add (str (o.label));
      p.list = std::make_unique<Choice> (str (fx.dial (id).label), names, [this, id, options = p.options] (int i) { if (i >= 0 && i < (int) options.size()) put ({ { id, options[(size_t) i].value } }, id); });
      p.list->setColour (ui::on, GREY); p.list->setColour (ui::edge, GREY.withAlpha (.5f)); addAndMakeVisible (*p.list);
    }
    parts.push_back (std::move (p));
  }
  arrange (getX(), getY()); sync(); repaint();
}
void Numbers::sync() { for (auto& p : parts) if (p.number) p.number->sync(); else for (size_t i = 0; i < p.options.size(); i++) if (daw::edit::valueOf (fx.type, fx.data(), p.id) == p.options[i].value) p.list->setSelectedItemIndex ((int) i, juce::dontSendNotification); }
void Numbers::arrange (int left, int y) {
  int x = 20 + (title.isEmpty() ? 0 : (int) textWidth (font (11.5f, Weight::bold), title) + 4);
  for (auto& p : parts) {
    x += p.q;
    const int w = p.list ? 84 : p.q ? 30 : 56;
    if (p.list) p.list->setBounds (x + 2, 0, w, 22); else p.number->setBounds (x, 0, w, 22);
    x += w + 2;
  }
  setBounds (left, y, x + 4, 22);
}
void Numbers::paint (juce::Graphics& g) {
  g.setColour (DARK.withAlpha (.8f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 6);
  g.setColour (hue); g.fillEllipse (6, 6, 10, 10);
  g.setColour (WHITE); g.setFont (font (11.5f, Weight::bold)); g.drawText (title, 20, 0, 200, 22, juce::Justification::centredLeft, false);
  g.setColour (GREY); for (const auto& p : parts) if (p.q) g.drawText ("Q", p.number->getX() - p.q, 0, p.q, 22, juce::Justification::centredRight, false);
}

void Rows::row (std::vector<std::pair<juce::Component*, int>> r) { for (auto& [c, w] : r) addAndMakeVisible (*c); rows.push_back (std::move (r)); }
int Rows::tall() const { int h = 0; for (const auto& r : rows) if (std::ranges::any_of (r, [] (const auto& x) { return x.first->isVisible(); })) h += OneOf::TALL + 6; return h; }
void Rows::resized() {
  int y = 0;
  for (const auto& r : rows) {
    int fixed = 0, loose = 0, count = 0;
    for (const auto& [c, w] : r) if (c->isVisible()) { count++; if (w) fixed += w; else loose++; }
    if (! count) continue;
    const int room = getWidth() - 6 * (count - 1);
    const double k = loose == 0 && fixed > room ? (double) room / fixed : 1;
    int x = 0;
    for (const auto& [c, w] : r) if (c->isVisible()) { const int wide = w ? (int) (w * k) : std::max (20, (room - fixed) / loose); c->setBounds (x, y, std::min (wide, getWidth() - x), OneOf::TALL); x += wide + 6; }
    y += OneOf::TALL + 6;
  }
}

} // namespace ui
