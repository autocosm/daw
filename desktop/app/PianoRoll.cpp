#include "PianoRoll.h"

#include <cmath>

namespace ui {

using namespace daw::edit;

namespace {
  constexpr double SLOWEST = 4, WIDEST = 1200, FLATTEST = 5, TALLEST = 30;
  constexpr int SHORT = 180; // milliseconds that a note sounds after it was drawn, or moved with a key
  bool isBlack (int n) { n %= 12; return n == 1 || n == 3 || n == 6 || n == 8 || n == 10; }
  bool snaps (const Host& h, const juce::ModifierKeys& m) { return const_cast<Host&> (h).desk().snap && ! m.isCommandDown(); }
}

/* The ruler, the keys and the notes. */
struct PianoRoll::Grid : juce::Component {
  explicit Grid (PianoRoll& r) : view (r), host (r.host) { setTitle ("Piano roll"); setOpaque (true); setBufferedToImage (true); }

  // ---------- drawing
  void paint (juce::Graphics& g) override {
    const auto& r = view.roll;
    const auto* k = r.clip();
    if (! k) return;
    const auto& track = *r.track();
    const int W = getWidth(), H = getHeight();
    const float key = (float) view.key;
    const auto ground = palette (view.color >= 0 ? view.color : track.color);
    const int mine = view.own();
    g.fillAll (ground.overlaidWith (WHITE.withAlpha (.25f)));
    const auto row = [&] (int n) { return (float) view.y (n); };
    const int highest = std::clamp (127 - (int) std::floor (view.top / view.key), 0, 127), lowest = std::clamp (127 - (int) std::ceil ((view.top + H) / view.key), 0, 127);
    for (int n = lowest; n <= highest; n++) {
      if (isBlack (n)) { g.setColour (INK.withAlpha (.09f)); g.fillRect ((float) KEYS, row (n), (float) W, key); }
      if (n % 12 == 0 || n % 12 == 5) { g.setColour (INK.withAlpha (n % 12 ? .11f : .33f)); g.fillRect (KEYS, juce::roundToInt (row (n) + key) - 1, W, 1); }
    }
    // the grid falls on the project's bars, wherever the block starts
    const auto bars = host.desk().song().bars();
    const double first = k->start + view.left / view.pps, last = std::min (first + W / view.pps, k->end());
    const auto at = [&] (double t) { return view.x (t - k->start + k->offset); };
    for (const auto& l : bars.lines (first, last, 10 / view.pps)) { g.setColour (INK.withAlpha (l.level == 2 ? .55f : l.level ? .25f : .12f)); g.fillRect (juce::roundToInt (at (l.t)), TOP, 1, H); }
    // notes, the chosen ones on top
    const auto seen = r.visible();
    const auto text = font (std::min (11.f, key - 2), Weight::bold);
    for (const bool chosen : { false, true }) for (const auto i : seen) if (r.isPicked (i) == chosen) {
      const auto& n = r.note (i);
      const auto b = view.box (n);
      if (b.getX() > (float) W || b.getRight() < KEYS || b.getY() > (float) H || b.getBottom() < TOP) continue;
      const auto it = std::ranges::find (view.parts, n.part, &Part::id);
      const auto ink = view.parts.empty() ? INK : partInk (it == view.parts.end() ? 0 : (int) (it - view.parts.begin()), 0);
      const juce::Rectangle<float> body (b.getX() + .5f, b.getY() + .5f, std::max (3.f, b.getWidth() - 1), b.getHeight() - 1);
      const float round = std::min (3.f, b.getHeight() / 3);
      const float pale = mine >= 0 && n.note != mine ? .22f : 1;
      g.setColour (chosen ? WHITE : ink.withAlpha (pale * (float) (.42 + .58 * n.vel / 127))); // softer notes are paler
      g.fillRoundedRectangle (body, round);
      if (chosen) { g.setColour (ink); g.drawRoundedRectangle (body, round, 2); }
      if (key >= 11 && b.getWidth() > 26) { g.setColour (chosen ? ink : WHITE); g.setFont (text); const float x = std::max (b.getX(), (float) KEYS) + 5; g.drawText (str (noteName (n.note)), juce::Rectangle<float> (x, b.getY(), std::max (0.f, b.getRight() - x), b.getHeight()), juce::Justification::centredLeft, false); }
    }
    if (const float end = (float) view.x (k->offset + k->length); end < (float) W) { g.setColour (INK.withAlpha (.35f)); g.fillRect (std::max (end, (float) KEYS), (float) TOP, (float) W, (float) H); } // past the end of the block
    if (box) { g.setColour (WHITE.withAlpha (.3f)); g.fillRect (*box); g.setColour (INK); g.drawRect (*box, 1.f); }
    // keys
    g.setColour (WHITE); g.fillRect (0, TOP, KEYS, H);
    for (int n = lowest; n <= highest; n++) {
      const float y = row (n);
      const bool down = view.sounding.note == n || lit.contains (n);
      if (down) { g.setColour (ground); g.fillRect (0.f, y, (float) KEYS, key); }
      if (isBlack (n)) { g.setColour (down ? ground : INK); g.fillRect (0.f, y, KEYS * .58f, key); if (down) { g.setColour (INK); g.drawRect (0.f, y, KEYS * .58f, key, 1.f); } }
      else if (n % 12 == 0 || n % 12 == 5) { g.setColour (INK.withAlpha (.4f)); g.fillRect (0, juce::roundToInt (y + key) - 1, KEYS, 1); }
      if (n % 12 == 0 && key >= 7) { g.setColour (INK); g.setFont (text); g.drawText (str (noteName (n)), juce::Rectangle<float> (0, y, KEYS - 4, key), juce::Justification::centredRight, false); }
    }
    g.setColour (INK); g.fillRect (KEYS - 1, TOP, 1, H);
    // ruler
    const auto& t = theme();
    g.setColour (t.ground); g.fillRect (0, 0, W, TOP);
    g.setColour (t.ink); g.setFont (font (11));
    for (const auto& l : bars.lines (first, last, 40 / view.pps)) {
      const float x = (float) at (l.t);
      if (x < KEYS - 1 || ! l.level) continue;
      const int from_ = l.level == 2 ? 4 : 10;
      g.fillRect (juce::roundToInt (x), from_, 1, TOP - from_);
      g.drawText (juce::String (l.bar + 1) + (l.level == 2 ? juce::String() : "." + juce::String (l.beat + 1)), juce::Rectangle<float> (x + 4, 0, 60, TOP), juce::Justification::centredLeft, false);
    }
  }

  // ---------- the mouse
  struct Spot { double t; int note; };
  Spot at (juce::Point<float> p) const { const auto* k = view.roll.clip(); return { (p.x - KEYS + view.left) / view.pps + k->offset, std::clamp (127 - (int) std::floor ((p.y - TOP + view.top) / view.key), 0, 127) }; }
  struct Hit { size_t note; bool end; };
  std::optional<Hit> hit (juce::Point<float> p) const {
    const auto all = view.roll.visible();
    for (auto i = all.rbegin(); i != all.rend(); ++i) if (const auto b = view.box (view.roll.note (*i)); b.contains (p)) return Hit { *i, p.x > b.getRight() - std::min (7.f, b.getWidth() / 3) };
    return {};
  }
  void seek (double t) { const auto* k = view.roll.clip(); host.desk().scrub (k->start + std::clamp (t - k->offset, 0., k->length)); }
  double snapped (double t, const juce::ModifierKeys& m, bool before = false) const { return snaps (host, m) ? view.roll.snap (t, view.least(), before) : t; }

  void mouseMove (const juce::MouseEvent& e) override {
    if (! view.roll.clip()) return;
    const auto h = e.position.y >= TOP && e.position.x >= KEYS ? hit (e.position) : std::nullopt;
    setMouseCursor (e.position.y < TOP ? juce::MouseCursor::IBeamCursor : e.position.x < KEYS ? juce::MouseCursor::PointingHandCursor : ! h ? juce::MouseCursor::NormalCursor : h->end ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::DraggingHandCursor);
  }
  void mouseDown (const juce::MouseEvent& e) override {
    auto& r = view.roll;
    if (! r.clip()) return;
    const auto p = e.position;
    const bool on = p.x >= KEYS && p.y >= TOP;
    const auto h = on ? hit (p) : std::nullopt;
    if (e.mods.isPopupMenu()) {
      if (h && ! r.isPicked (h->note)) r.pick ({ h->note });
      host.notesMenu (at (p).t);
      return;
    }
    const auto s = at (p);
    from = s; moved = false; low = s.note;
    const bool more = e.mods.isShiftDown() || e.mods.isCommandDown();
    if (p.y < TOP) { if (p.x >= KEYS) { act = Act::head; seek (s.t); } return; }
    if (p.x < KEYS) { act = Act::keys; view.sound (s.note, r.velocity, partNow (*r.track())); return; }
    if (! h) { act = Act::area; had = more ? r.picked() : Roll::Places(); return; }
    if (more) { auto all = r.picked(); if (std::erase (all, h->note) == 0) all.push_back (h->note); r.pick (all); }
    else if (! r.isPicked (h->note)) r.pick ({ h->note });
    if (! r.isPicked (h->note)) return;
    act = h->end ? Act::size : Act::move;
    held = h->note; own = r.note (held); alone = ! more; low = own.note;
    view.sound (own.note, own.vel, own.part);
  }
  void mouseDrag (const juce::MouseEvent& e) override {
    auto& r = view.roll;
    if (act == Act::none || ! r.clip()) return;
    const auto p = e.position;
    const auto s = at (p);
    if (act == Act::head) { seek (s.t); return; }
    if (act == Act::keys) { if (s.note != low) { low = s.note; view.sound (low, r.velocity, partNow (*r.track())); } return; }
    if (! moved && e.getDistanceFromDragStart() < (act == Act::area ? 4 : 3)) return;
    if (act != Act::area && ! moved) r.begin();
    moved = true;
    nudge (p);
    if (act == Act::area) {
      const auto to = at (p);
      const double a = std::min (from.t, to.t), b = std::max (from.t, to.t);
      const int n0 = std::min (from.note, to.note), n1 = std::max (from.note, to.note);
      auto all = had;
      for (const auto i : r.visible()) { const auto& n = r.note (i); if (n.t < b && n.t + n.d > a && n.note >= n0 && n.note <= n1) all.push_back (i); }
      box = juce::Rectangle<float> ((float) view.x (a), (float) view.y (n1), (float) ((b - a) * view.pps), (float) ((n1 - n0 + 1) * view.key));
      r.pick (all);
      repaint();
      return;
    }
    if (act == Act::size) { r.size (std::max (snapped (own.t + own.d + s.t - from.t, e.mods) - own.t, Roll::LEAST) - own.d); r.length = r.note (held).d; return; }
    r.move (snapped (own.t + s.t - from.t, e.mods) - own.t, s.note - from.note);
    if (const auto& n = r.note (held); n.note != low) { low = n.note; view.sound (n.note, n.vel, n.part); }
  }
  void mouseUp (const juce::MouseEvent&) override {
    const auto was = std::exchange (act, Act::none);
    box.reset();
    view.hush();
    if (was == Act::head) host.desk().endScrub();
    else if (was == Act::area) { if (! moved && had.empty()) view.roll.pick ({}); }
    else if ((was == Act::move || was == Act::size) && moved) host.desk().end();
    else if (was == Act::move && alone && view.roll.picked().size() > 1) view.roll.pick ({ held });
    repaint();
  }
  void mouseDoubleClick (const juce::MouseEvent& e) override {
    auto& r = view.roll;
    if (e.mods.isPopupMenu() || ! r.clip() || e.position.x < KEYS || e.position.y < TOP || hit (e.position)) return;
    const auto s = at (e.position);
    r.add (snapped (s.t, e.mods, true), view.own() >= 0 ? view.own() : s.note);
    if (r.picked().size() != 1) return;
    const auto n = r.note (r.picked()[0]);
    view.sound (n.note, n.vel, n.part);
    juce::Timer::callAfterDelay (SHORT, [safe = SafePointer<PianoRoll> (&view)] { if (safe) safe->hush(); });
  }
  /* While something is dragged past an edge. */
  void nudge (juce::Point<float> p) {
    const int W = getWidth(), H = getHeight();
    view.scrollTo (view.left + (p.x > (float) W - 10 ? 16 : p.x < KEYS + 6 ? -16 : 0), view.top + (p.y > (float) H - 10 ? 10 : p.y < TOP + 8 ? -10 : 0));
  }
  bool busy() const { return act != Act::none && moved; }

  PianoRoll& view;
  Host& host;
  enum class Act { none, head, keys, area, move, size } act = Act::none;
  Spot from {};
  Roll::Places had;
  size_t held = 0;
  Note own;
  int low = 0;
  bool moved = false, alone = false;
  std::optional<juce::Rectangle<float>> box;
  std::set<int> lit; // what is played by hand
};

PianoRoll::PianoRoll (Host& h) : roll (h.desk()), host (h), grid (std::make_unique<Grid> (*this)),
  part ("Instrument", {}, [this] (int i) { const int k = i - (part.getItemText (0) == "Several" ? 1 : 0); if (k >= 0 && k < (int) parts.size()) roll.setPart (parts[(size_t) k].id); }),
  loud ("Velocity", 1, 127, [this] { return roll.velocityShown(); }, [this] (double v) { roll.setVelocity (std::round (v)); sync(); }, [this] { if (host.desk().holding()) host.desk().end(); }),
  across ("Zoom notes horizontally", SLOWEST, WIDEST, [this] { return pps; }, [this] (double v) { zoom (v); }),
  tall ("Zoom notes vertically", FLATTEST, TALLEST, [this] { return key; }, [this] (double v) { setKey (v); }) {
  key = std::clamp (h.settings().getDoubleValue ("rollKey", 12), FLATTEST, TALLEST);
  for (juce::Component* c : std::initializer_list<juce::Component*> { grid.get(), &line, &part, &loud, &across, &tall, &create, &down, &along }) addAndMakeVisible (c);
  addChildComponent (cold);
  setTitle ("Notes"); setOpaque (true);
  create.onClick = [this] { host.newBlock(); };
  down.addListener (this); along.addListener (this);
  down.setAutoHide (false); along.setAutoHide (false);
}
PianoRoll::~PianoRoll() { down.removeListener (this); along.removeListener (this); }
bool PianoRoll::drop() {
  if (grid->act == Grid::Act::none) return false;
  grid->act = Grid::Act::none; grid->box.reset(); hush(); grid->repaint();
  if (host.desk().holding()) host.desk().giveUp();
  host.desk().endScrub();
  return true;
}
juce::Component& PianoRoll::sheet() { return *grid; }

// ---------- the block on show
/* The chosen block, or else one of the selected track's own: the one that was here before, or that is under the playhead. */
std::string PianoRoll::wanted() const {
  const auto& d = host.desk();
  const auto* t = d.current();
  if (! t || t->bus || t->isFrozen()) return {};
  std::vector<const Clip*> own;
  for (const auto& k : t->clips) if (! k.sound) own.push_back (&k);
  if (own.empty()) return {};
  std::ranges::stable_sort (own, {}, [] (const Clip* k) { return k->start; });
  const double at = d.player.position();
  const auto find = [&] (auto f) { const auto it = std::ranges::find_if (own, f); return it == own.end() ? nullptr : *it; };
  if (! d.blocks().empty()) if (const auto* k = find ([&] (const Clip* c) { return c->id == d.blocks().back(); })) return k->id;
  if (const auto* k = find ([&] (const Clip* c) { return c->id == roll.block(); })) return k->id;
  if (const auto* k = find ([&] (const Clip* c) { return at >= c->start && at < c->end(); })) return k->id;
  return own[0]->id;
}
int PianoRoll::own() const { const auto& d = host.desk(); const auto* p = d.drum().empty() || ! d.current() ? nullptr : d.current()->drum (d.drum()); return p ? p->value ("note", -1) : -1; }
void PianoRoll::sync() {
  const auto id = wanted();
  const bool fresh = id != roll.block();
  roll.show (id);
  const auto* k = roll.clip();
  const auto* t = host.desk().current();
  for (juce::Component* c : std::initializer_list<juce::Component*> { grid.get(), &loud, &across, &tall, &down, &along }) c->setVisible (k);
  if (! k) {
    line.setVisible (false); part.setVisible (false);
    const auto name = t ? str (t->name) : juce::String();
    const bool taking = t && host.take().track() == t->id;
    none = taking ? juce::String ("What you play shows here when you stop recording.") : ! t ? "Add a track to write notes on." : t->bus ? name + " is a bus, so it has no notes to show." : t->isFrozen() ? juce::String() : t->type == "audio" ? name + " plays audio files, so it has no notes to show." : name + " has no note blocks yet.";
    create.setVisible (t && ! taking && ! t->bus && ! t->isFrozen() && t->type != "audio");
    seen = {}; first = true; color = t && ! t->bus ? t->color : -1;
    if (t && t->isFrozen()) tint (*this, *t); else if (color >= 0) tint (*this, color); else untint (*this);
    cold.sync (t); resized(); repaint();
    return;
  }
  cold.sync (nullptr);
  create.setVisible (false); none.clear();
  const auto had = parts;
  parts = partsOf (*t);
  const auto* strip_ = host.desk().at (host.desk().strip());
  if (const int c = strip_ ? strip_->color : t->color; color != c || first) { color = c; tint (*this, color); first = true; }
  const auto was = title + owner + velocity;
  title = str (k->name); owner = str (t->name) + (own() < 0 ? juce::String() : ": " + str (strip_->name)); velocity = juce::String (juce::roundToInt (roll.velocityShown()));
  std::set<std::string> used;
  for (const auto i : roll.picked()) { const auto it = std::ranges::find (parts, roll.note (i).part, &Part::id); if (! parts.empty()) used.insert (it == parts.end() ? parts[0].id : it->id); }
  juce::StringArray list;
  if (used.size() > 1) list.add ("Several");
  for (const auto& p : parts) list.add (str (p.name));
  juce::StringArray there;
  for (int i = 0; i < part.getNumItems(); i++) there.add (part.getItemText (i));
  if (there != list) { part.clear (juce::dontSendNotification); part.addItemList (list, 1); }
  if (! parts.empty()) { const auto now = used.empty() ? partNow (*t) : *used.begin(); part.setSelectedItemIndex (used.size() > 1 ? 0 : (int) (std::ranges::find (parts, now, &Part::id) - parts.begin()), juce::dontSendNotification); }
  part.setVisible (! parts.empty());
  loud.sync();
  if (first || was != title + owner + velocity || had.size() != parts.size()) { resized(); repaint(); }
  first = false;
  if (fresh) fit(); else limits();
  grid->repaint();
  placeLine();
}

// ---------- geometry
double PianoRoll::x (double t) const { return KEYS + (t - roll.clip()->offset) * pps - left; }
juce::Rectangle<float> PianoRoll::box (const Note& n) const { const auto* k = roll.clip(); return { (float) x (n.t), (float) y (n.note), (float) std::max (4., std::min (n.d, k->offset + k->length - n.t) * pps), (float) key }; }
void PianoRoll::limits() {
  const auto* k = roll.clip();
  if (! k) return;
  const double sheetWide = k->length * pps + 24, sheetHigh = 128 * key, high = std::max (10, grid->getHeight() - TOP);
  left = std::clamp (left, 0., std::max (0., sheetWide - wide())); top = std::clamp (top, 0., std::max (0., sheetHigh - high));
  moving = true;
  along.setRangeLimits (0, std::max (sheetWide, wide())); along.setCurrentRange (left, wide());
  down.setRangeLimits (0, std::max (sheetHigh, high)); down.setCurrentRange (top, high);
  moving = false;
  across.sync(); tall.sync();
}
void PianoRoll::scrollTo (double l, double t) { const double a = left, b = top; left = l; top = t; limits(); if (a != left || b != top) { grid->repaint(); placeLine(); } }
void PianoRoll::scrollBarMoved (juce::ScrollBar* bar, double at) { if (! moving) { if (bar == &down) scrollTo (left, at); else scrollTo (at, top); } }
void PianoRoll::fit() {
  const auto* k = roll.clip();
  if (! k || getWidth() <= KEYS) return;
  int low = 127, high = 0;
  for (const auto i : roll.visible()) { low = std::min (low, roll.note (i).note); high = std::max (high, roll.note (i).note); }
  const double mid = high < low ? 60 : (low + high) / 2.;
  pps = std::clamp ((wide() - 24) / k->length, SLOWEST, WIDEST);
  left = 0; top = (127.5 - mid) * key - (grid->getHeight() - TOP) / 2.;
  limits(); grid->repaint();
}
void PianoRoll::zoom (double v, std::optional<double> at) {
  const double from = at.value_or (wide() / 2), t = (left + from) / pps;
  pps = std::clamp (v, SLOWEST, WIDEST);
  left = t * pps - from;
  limits(); grid->repaint(); placeLine();
}
void PianoRoll::setKey (double v, std::optional<double> at) {
  const double from = at.value_or ((grid->getHeight() - TOP) / 2.), n = (top + from) / key;
  key = std::clamp (v, FLATTEST, TALLEST);
  top = n * key - from;
  host.settings().setValue ("rollKey", key);
  limits(); grid->repaint();
}
void PianoRoll::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) {
  if (! roll.clip()) return;
  const auto p = e.getEventRelativeTo (grid.get()).position;
  if (e.mods.isCommandDown()) { zoom (pps * std::exp (w.deltaY * 1.6), p.x - KEYS); return; }
  if (e.mods.isAltDown()) { setKey (key * std::exp (w.deltaY * 1.2), p.y - TOP); return; }
  const bool side = e.mods.isShiftDown() && w.deltaX == 0;
  scrollTo (left - (side ? w.deltaY : w.deltaX) * 400, top - (side ? 0 : w.deltaY) * 400);
}
void PianoRoll::mouseMagnify (const juce::MouseEvent& e, float by) { if (roll.clip()) zoom (pps * by, e.getEventRelativeTo (grid.get()).position.x - KEYS); }

void PianoRoll::resized() {
  auto r = getLocalBounds();
  auto bar = r.removeFromTop (BAR).reduced (12, 0);
  down.setBounds (r.removeFromRight (12));
  along.setBounds (r.removeFromBottom (12).withTrimmedLeft (KEYS));
  grid->setBounds (r);
  bar.removeFromLeft ((int) (textWidth (font (17, Weight::bold), title) + textWidth (font (12), owner)) + 8 + 24);
  if (part.isVisible()) { bar.removeFromLeft ((int) textWidth (font (13), "Instrument") + 8); part.setBounds (bar.removeFromLeft (150).withSizeKeepingCentre (150, 26)); bar.removeFromLeft (20); }
  bar.removeFromLeft ((int) textWidth (font (13), "Velocity") + 8);
  loud.setBounds (bar.removeFromLeft (110).withSizeKeepingCentre (110, 20));
  tall.setBounds (bar.removeFromRight (64).withSizeKeepingCentre (64, 20)); bar.removeFromRight (24);
  across.setBounds (bar.removeFromRight (64).withSizeKeepingCentre (64, 20));
  create.setBounds (area().withSizeKeepingCentre ((int) textWidth (font (13), create.getButtonText()) + 28, 29).translated (0, 0));
  cold.place (getLocalBounds());
  limits(); placeLine();
}
void PianoRoll::paint (juce::Graphics& g) {
  const auto ink = findColour (on, true);
  if (const auto* t = host.desk().current(); cold.isVisible() && t) { g.fillAll (paperOf (*t)); return; }
  g.fillAll (color >= 0 ? palette (color) : BUS);
  g.setColour (color >= 0 ? ink : WHITE);
  if (none.isNotEmpty()) { g.setFont (font (15, Weight::bold)); g.drawText (none, area().withSizeKeepingCentre (getWidth() - 40, 24).translated (0, create.isVisible() ? -32 : -10), juce::Justification::centred, true); return; }
  auto bar = getLocalBounds().removeFromTop (BAR).reduced (12, 0);
  const auto big = font (17, Weight::bold), small = font (12);
  const float w = textWidth (big, title);
  g.setFont (big); g.drawText (title, bar.toFloat().withWidth (w + 2), juce::Justification::centredLeft, false);
  g.setFont (small); g.drawText (owner, bar.toFloat().withTrimmedLeft (w + 8).translated (0, 2), juce::Justification::centredLeft, false);
  g.setFont (font (13));
  if (part.isVisible()) g.drawText ("Instrument", bar.withRight (part.getX() - 8), juce::Justification::centredRight, false);
  g.drawText ("Velocity", bar.withRight (loud.getX() - 8), juce::Justification::centredRight, false);
  g.setFont (font (13, Weight::bold)); g.drawText (velocity, loud.getRight() + 8, 0, 34, BAR, juce::Justification::centredLeft, false);
  drawIcon (g, Icon::wide, juce::Rectangle<float> ((float) across.getX() - 18, BAR / 2.f - 7, 14, 14), ink); drawIcon (g, Icon::high, juce::Rectangle<float> ((float) tall.getX() - 18, BAR / 2.f - 7, 14, 14), ink);
  const juce::String tip ("Double-click to add a note, drag its end to change its length");
  if (const int room = across.getX() - 30 - loud.getRight() - 50; room > (int) textWidth (small, tip)) { g.setFont (small); g.drawText (tip, loud.getRight() + 50, 0, room, BAR, juce::Justification::centredRight, false); }
}

// ---------- while it plays
void PianoRoll::follow() {
  if (! isShowing()) return;
  if (auto lit = host.touch().down(); lit != grid->lit) { grid->lit = std::move (lit); grid->repaint (0, 0, KEYS, grid->getHeight()); }
  const auto* k = roll.clip();
  if (! k) return;
  const double at = host.desk().player.position() - k->start;
  const bool inside = at >= 0 && at <= k->length;
  if (host.desk().player.playing() && inside && ! grid->busy()) { // a page at a time
    const double p = at * pps - left;
    if (wasIn && p > wide()) scrollTo (left + wide() * .9, top); else if (wasIn && p < 0) scrollTo (at * pps - 12, top);
    const double now = at * pps - left;
    wasIn = now >= 0 && now <= wide();
  } else wasIn = inside;
  placeLine();
}
void PianoRoll::placeLine() {
  const auto* k = roll.clip();
  if (! k) return;
  const double at = host.desk().player.position() - k->start, p = KEYS + at * pps - left;
  line.setVisible (at >= 0 && at <= k->length && p >= KEYS - 1 && p < grid->getWidth());
  line.setBounds (juce::roundToInt (p) - 1, grid->getY(), 2, grid->getHeight());
}
void PianoRoll::sound (int note, double velocity_, const std::string& part_) {
  hush();
  const auto* t = roll.track();
  if (! t || t->isFrozen()) return;
  sounding = { t->id, part_, note };
  host.desk().player.hands.on (t->id, note, velocity_, part_);
  grid->repaint (0, 0, KEYS, grid->getHeight());
}
void PianoRoll::hush() {
  if (sounding.note < 0) return;
  host.desk().player.hands.off (sounding.track, sounding.note, sounding.part);
  sounding = {};
  grid->repaint (0, 0, KEYS, grid->getHeight());
}
bool PianoRoll::arrow (int side, int up, bool far) {
  if (! roll.arrow (side, up, far, least())) return false;
  if (roll.picked().empty()) return true;
  const auto n = roll.note (roll.picked()[0]);
  if (up) { sound (n.note, n.vel, n.part); juce::Timer::callAfterDelay (SHORT, [safe = SafePointer<PianoRoll> (this)] { if (safe) safe->hush(); }); }
  if (const auto b = box (n); b.getY() < TOP || b.getBottom() > (float) grid->getHeight()) scrollTo (left, top + b.getY() - grid->getHeight() / 2.);
  return true;
}

} // namespace ui
