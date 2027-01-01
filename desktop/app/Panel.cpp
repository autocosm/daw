#include "Panel.h"
#include "Shell.h"

namespace ui {

using namespace daw::edit;

struct Panel::Tab : juce::Component {
  Tab (Panel& p, View v, const juce::String& n, std::string i = {}) : panel (p), what (v), id (std::move (i)), name (n) {
    setTitle (n); setWantsKeyboardFocus (true); setMouseClickGrabsKeyboardFocus (false); setRepaintsOnMouseActivity (true);
  }
  bool now() const { return panel.view == what && (what != View::effects || (id.empty() ? panel.plus() : ! panel.plus() && panel.effects_.shown() == id)); }
  int least() const { return (int) std::ceil (textWidth (type(), name)) + (id.empty() ? 24 : 38); }
  static juce::Font type() { return font (13.5f, Weight::bold); }
  void call (const juce::String& n) { if (n != name) { name = n; setTitle (n); repaint(); } }
  void open() { if (! id.empty()) panel.showEffect (panel.strip(), id); else if (what == View::effects) { panel.adding = true; panel.view = what; panel.turned(); } else panel.show (what); }
  void paint (juce::Graphics& g) override {
    const auto r = getLocalBounds().toFloat();
    const bool dark = theme().dark, open_ = now();
    juce::Path p; p.addRoundedRectangle (0, 0, r.getWidth(), r.getHeight(), 8, 8, true, true, false, false);
    g.setColour (open_ ? panel.paper : dark ? Colour (0xff33353e) : Colour (0xffc9cad1)); g.fillPath (p);
    const auto c = open_ ? panel.ink : theme().soft;
    if (isMouseOver() && ! open_) { g.setColour (c.withAlpha (.1f)); g.fillPath (p); }
    if (what == View::effects && id.empty()) drawIcon (g, Icon::add, r.withSizeKeepingCentre (17, 17), c);
    else {
      int left = 12;
      if (! id.empty()) {
        const juce::Rectangle<float> dot (10, r.getHeight() / 2 - 4.5f, 9, 9);
        g.setColour (c); if (lit) g.fillEllipse (dot); else g.drawEllipse (dot.reduced (.75f), 1.5f);
        left = 26;
      }
      const auto f = type();
      const auto text = getLocalBounds().withTrimmedLeft (left).withTrimmedRight (10);
      g.setColour (c); g.setFont (f); g.drawText (name, text, juce::Justification::centredLeft, true);
      if (! lit) g.fillRect ((float) text.getX(), r.getHeight() / 2, std::min (textWidth (f, name), (float) text.getWidth()), 1.4f);
    }
    if (hasKeyboardFocus (false)) { g.setColour (c); g.drawRoundedRectangle (r.reduced (3), 5, 1.2f); }
  }
  void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu() && ! id.empty()) panel.host.routing().effectMenu (panel.strip(), id); }
  void mouseDrag (const juce::MouseEvent& e) override;
  void mouseUp (const juce::MouseEvent& e) override {
    const bool was = std::exchange (panel.given, false);
    if (e.mods.isPopupMenu()) return;
    if (panel.carry.on()) { const auto to = panel.carry.at(); panel.place (*this, to); return; }
    if (was || ! getLocalBounds().contains (e.getPosition())) return;
    if (! id.empty() && e.getMouseDownX() < 23) panel.host.routing().flip (panel.strip(), id); else open();
  }
  void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
  bool keyPressed (const juce::KeyPress& k) override { // the same by keyboard: Alt and an arrow moves it
    const int by = k.isKeyCode (juce::KeyPress::leftKey) ? -1 : k.isKeyCode (juce::KeyPress::rightKey) ? 1 : 0;
    if (by && k.getModifiers().isAltDown() && ! id.empty()) { panel.focus = id; panel.host.routing().shift (panel.strip(), id, by); return true; }
    if (k.isKeyCode (juce::KeyPress::returnKey)) { open(); return true; }
    if (k.isKeyCode (juce::KeyPress::spaceKey)) { if (id.empty()) open(); else panel.host.routing().flip (panel.strip(), id); return true; }
    return false;
  }
  void focusGained (FocusChangeType) override { repaint(); }
  void focusLost (FocusChangeType) override { repaint(); }
  Panel& panel;
  const View what;
  const std::string id;
  juce::String name;
  bool lit = true;
};
/* The tabs of the effects, which scroll when there are more than fit in. */
struct Panel::Chain : juce::Viewport {
  explicit Chain (Panel& p) : panel (p) { setScrollBarsShown (false, false, false, true); setViewedComponent (&inside, false); setWantsKeyboardFocus (false); }
  void visibleAreaChanged (const juce::Rectangle<int>&) override { panel.repaint (getBounds()); }
  void turn (const juce::MouseWheelDetails& w) { const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY; setViewPosition (getViewPositionX() - juce::roundToInt (d * 300 * (w.isReversed ? -1 : 1)), 0); }
  void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { turn (w); }
  Panel& panel;
  juce::Component inside;
};
void Panel::Tab::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) { if (! id.empty()) panel.chain->turn (w); }
void Panel::Tab::mouseDrag (const juce::MouseEvent& e) {
  auto& c = panel.carry;
  if (e.mods.isPopupMenu() || id.empty() || panel.given || panel.tabs.size() < 2 || (! c.on() && (e.getMouseDownX() < 23 || e.getDistanceFromDragStart() < 5))) return;
  auto& in = panel.chain->inside;
  if (! c.on()) {
    std::vector<juce::Component*> all;
    size_t at = 0;
    for (const auto& t : panel.tabs) { if (t.get() == this) at = all.size(); all.push_back (t.get()); }
    c.take (all, at, GAP, e.getEventRelativeTo (&in).getMouseDownX());
    beginDragAutoRepeat (40); // the row scrolls while the mouse stays at its end
  }
  const auto p = e.getEventRelativeTo (panel.chain.get()).getPosition();
  panel.chain->autoScroll (p.x, panel.chain->getHeight() / 2, 24, 8);
  c.move (e.getEventRelativeTo (&in).x);
}

Panel::Panel (Host& h, juce::Component& s, juce::Component& n, Effects& e, Mixer& m) : host (h), sound_ (s), notes_ (n), effects_ (e), desk (m) {
  auto& set = h.settings();
  high = set.getIntValue ("panel", USUAL); tallMixer = set.getIntValue ("mixer"); console = set.getBoolValue ("mixing"); away = set.getBoolValue ("hidden");
  sound = std::make_unique<Tab> (*this, View::sound, "Sound"); notes = std::make_unique<Tab> (*this, View::notes, "Piano roll"); add = std::make_unique<Tab> (*this, View::effects, "Add an effect");
  chain = std::make_unique<Chain> (*this);
  for (auto* b : { &rack, &mixer }) { addAndMakeVisible (*b); b->weight = Weight::bold; }
  for (juce::Component* c : std::initializer_list<juce::Component*> { sound.get(), notes.get(), add.get(), chain.get(), &many, &fold }) addAndMakeVisible (c);
  for (juce::Component* c : std::initializer_list<juce::Component*> { &sound_, &notes_, &effects_, &desk }) addChildComponent (c);
  fold.iconSize = 18; many.arrow = true;
  rack.onClick = [this] { showMixer (false); }; mixer.onClick = [this] { showMixer (true); };
  fold.onClick = [this] { hide (! away); };
  many.onClick = [this] { list(); };
}
Panel::~Panel() = default;
const std::vector<Fx>& Panel::effects() const { static const std::vector<Fx> none; return main || ! track.empty() ? chainOf (host.desk().song(), strip()) : none; }

void Panel::show (View v) { main = adding = false; console = away = false; view = v; turned(); }
void Panel::showEffect (const std::string& s, const std::string& effect) {
  main = s.empty(); adding = console = away = false; view = View::effects;
  if (! main) track = s;
  effects_.choose (s, effect);
  turned();
}
void Panel::showMixer (bool yes) { if (yes == console && ! away) return; console = yes; away = false; turned(); }
void Panel::hide (bool yes) { if (yes == away) return; away = yes; turned(); }
void Panel::say (const juce::String& t) { if (t == line) return; line = t; if (away) repaint (0, 0, getWidth(), GRIP + TABS); }
bool Panel::drop() { if (! carry.on()) return false; carry.end(); given = true; resized(); return true; }
void Panel::place (Tab& t, size_t to) {
  const bool same = carry.was() == to;
  carry.end();
  effects_.choose (strip(), t.id);
  if (same) { resized(); sync(); } else host.routing().move (strip(), t.id, strip(), (int) to);
}
/* All effects by name, for when their tabs do not fit in. */
void Panel::list() {
  const auto& all = effects();
  const auto names = effectNames (all);
  juce::PopupMenu m;
  for (size_t i = 0; i < all.size(); i++) item (m, juce::String (i + 1) + ". " + str (names[i]) + (all[i].on ? "" : " (off)"), {}, true, [this, id = all[i].id] { showEffect (strip(), id); }, ! plus() && view == View::effects && effects_.shown() == all[i].id);
  host.open (m, 170, &many);
}
void Panel::sync() {
  const auto& d = host.desk();
  const auto& song = d.song();
  if (const auto now = d.track(); now != track) { track = now; if (main) view = View::effects; main = adding = false; }
  const auto* t = main ? nullptr : song.strip (track);
  if (t && t->bus && view == View::notes) view = View::sound;
  if (main) view = View::effects; else if (! t && view == View::effects) view = View::sound;
  paper = main ? MASTER : t ? paperOf (*t) : BUS;
  if (main) { tint (*this, MASTER); } else if (t) tint (*this, *t); else tint (*this, BUS);
  ink = findColour (on); untint (*this);

  const auto& all = effects();
  if (adding && all.empty()) adding = false; // it is open by itself
  const auto names = effectNames (all);
  if (! std::ranges::equal (tabs, all, {}, [] (const auto& x) { return std::string_view (x->id); }, [] (const auto& x) { return std::string_view (x.id); })) {
    if (carry.on()) { carry.end(); given = true; }
    std::vector<std::unique_ptr<Tab>> next;
    for (size_t i = 0; i < all.size(); i++) {
      const auto had = std::ranges::find_if (tabs, [&] (const auto& x) { return x && x->id == all[i].id; });
      if (had != tabs.end()) next.push_back (std::move (*had)); else { next.push_back (std::make_unique<Tab> (*this, View::effects, str (names[i]), all[i].id)); chain->inside.addAndMakeVisible (*next.back()); }
    }
    tabs = std::move (next);
  }
  for (size_t i = 0; i < all.size(); i++) { auto& x = *tabs[i]; x.call (str (names[i])); if (x.lit != all[i].on) x.lit = all[i].on; x.repaint(); }
  sound->call (t && t->bus ? "Bus" : "Sound");
  rack.setToggleState (! console && ! away, juce::dontSendNotification); mixer.setToggleState (console && ! away, juce::dontSendNotification);
  fold.icon = away ? Icon::unfold : Icon::fold; fold.name (away ? "Show the lower panel" : "Hide the lower panel");
  effects_.show (strip(), plus());
  if (! carry.on()) resized();
  effects_.sync();
  for (auto* x : { sound.get(), notes.get(), add.get() }) x->repaint();
  if (const auto now = plus() || view != View::effects ? std::string() : effects_.shown(); now != seen) {
    seen = now;
    if (auto* x = now.empty() ? nullptr : find (now)) { const auto v = chain->getViewArea(); if (x->getX() < v.getX() + 20) chain->setViewPosition (std::max (0, x->getX() - 24), 0); else if (x->getRight() > v.getRight() - 20) chain->setViewPosition (x->getRight() + 24 - v.getWidth(), 0); }
  }
  if (! focus.empty()) { if (auto* x = find (focus)) x->grabKeyboardFocus(); focus.clear(); }
  repaint (0, 0, getWidth(), GRIP + TABS);
}
juce::Component* Panel::find (const std::string& id) const { if (id.empty()) return add.get(); for (const auto& t : tabs) if (t->id == id) return t.get(); return nullptr; }

int Panel::tall (int window) const { return away ? GRIP + TABS : console ? tallMixer > 0 ? tallMixer : std::clamp (window - 336, 290, 420) + GRIP + TABS : high; }
void Panel::size (int v) {
  v = std::clamp (v, least(), std::max (least(), most));
  (console ? tallMixer : high) = v;
  host.settings().setValue (console ? "mixer" : "panel", v);
  if (moved) moved();
}
void Panel::mouseMove (const juce::MouseEvent& e) { setMouseCursor (e.y < GRIP && ! away ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor); }
void Panel::mouseDrag (const juce::MouseEvent& e) { if (was) size (was - (e.getEventRelativeTo (getParentComponent()).y - from)); }
void Panel::mouseDoubleClick (const juce::MouseEvent& e) {
  if (e.y >= GRIP || away) return;
  if (! console) { size (USUAL); return; }
  tallMixer = 0; host.settings().removeValue ("mixer");
  if (moved) moved();
}
void Panel::resized() {
  auto r = getLocalBounds().withTrimmedTop (GRIP);
  auto top = r.removeFromTop (TABS).withTrimmedLeft (12).withTrimmedRight (12);
  join ({ &rack, &mixer }, top.removeFromLeft (132).withTrimmedBottom (3), { 64, 68 });
  top.removeFromLeft (12);
  fold.setBounds (top.removeFromRight (27).withTrimmedBottom (5)); top.removeFromRight (12);
  const bool tabs_ = ! console && ! away;
  const auto* t = main ? nullptr : host.desk().song().strip (track);
  sound->setVisible (tabs_ && ! main); notes->setVisible (tabs_ && ! main && ! (t && t->bus)); add->setVisible (tabs_ && (main || t)); chain->setVisible (tabs_ && ! tabs.empty());
  if (tabs_) {
    if (main) top.removeFromLeft ((int) std::ceil (textWidth (font (13.5f, Weight::bold), "Master")) + 14);
    std::vector<Tab*> row;
    for (auto* x : { sound.get(), notes.get() }) if (x->isVisible()) row.push_back (x);
    const size_t fixed = row.size();
    for (const auto& x : tabs) row.push_back (x.get());
    /* All are equally wide, as long as they fit in. Then the longest give way, down to their names, and then the effects scroll. */
    const auto need = [&] (int w) { int sum = 34; for (auto* x : row) sum += (w == WIDE ? WIDE : std::max (w, std::min (WIDE, x->least()))) + GAP; return sum; };
    int w = WIDE;
    while (w > 40 && need (w) > top.getWidth()) w--;
    const auto wide = [&] (Tab* x) { return w == WIDE ? WIDE : std::max (w, std::min (WIDE, x->least())); };
    tight = need (w) > top.getWidth();
    for (size_t i = 0; i < fixed; i++) { row[i]->setBounds (top.removeFromLeft (wide (row[i]))); top.removeFromLeft (GAP); }
    int all = 0;
    for (const auto& x : tabs) all += wide (x.get()) + GAP;
    if (tight) {
      many.say ("All " + juce::String (tabs.size()));
      auto end = top.removeFromRight (34 + 8 + 66);
      many.setBounds (end.removeFromRight (66).withTrimmedBottom (5)); end.removeFromRight (8);
      add->setBounds (end);
      chain->setBounds (top.withTrimmedRight (GAP));
    } else { chain->setBounds (top.removeFromLeft (std::max (0, all - GAP))); if (all) top.removeFromLeft (GAP); add->setBounds (top.removeFromLeft (34)); }
    chain->inside.setSize (std::max (0, all - GAP), TABS);
    int x = 0;
    for (const auto& one : tabs) { const int n = wide (one.get()); one->setBounds (x, 0, n, TABS); x += n + GAP; }
  } else tight = false;
  many.setVisible (tight);
  for (auto [c, yes] : { std::pair { &sound_, tabs_ && view == View::sound }, { &notes_, tabs_ && view == View::notes }, { static_cast<juce::Component*> (&effects_), tabs_ && view == View::effects }, { static_cast<juce::Component*> (&desk), console && ! away } }) { if (! away) c->setBounds (r); c->setVisible (yes); }
}
/* The keyboard would go to whatever comes first when what had it is hidden, and then the space bar would press that. */
void Panel::turned() {
  if (auto* f = getCurrentlyFocusedComponent(); f && isParentOf (f)) if (auto* p = getParentComponent()) p->grabKeyboardFocus();
  auto& s = host.settings();
  s.setValue ("mixing", console); s.setValue ("hidden", away);
  if (moved) moved();
}
void Panel::paint (juce::Graphics& g) {
  const auto& t = theme();
  g.fillAll (t.ground);
  g.setColour (t.line); g.fillRect (0, 0, getWidth(), 1);
  if (! away) g.fillRoundedRectangle ((float) getWidth() / 2 - 18.5f, GRIP / 2.f - 1.f, 37, 3, 1.5f);
  const auto row = juce::Rectangle<int> (mixer.getRight() + 12, GRIP, fold.getX() - mixer.getRight() - 24, TABS - 3);
  g.setColour (t.ink);
  if (away) { g.setFont (font (12)); g.drawText (line, row, juce::Justification::centredRight, true); }
  else if (main && ! console) { g.setFont (font (13.5f, Weight::bold)); g.drawText ("Master", row, juce::Justification::centredLeft, false); }
}
void Panel::paintOverChildren (juce::Graphics& g) { // the ends of a row that goes on
  if (! tight || ! chain->isVisible()) return;
  const auto r = chain->getBounds().toFloat();
  const auto v = chain->getViewArea();
  const auto c = theme().ground;
  if (v.getX() > 0) { g.setGradientFill ({ c, r.getX(), 0, c.withAlpha (0.f), r.getX() + 24, 0, false }); g.fillRect (r.withWidth (24)); }
  if (v.getRight() < chain->inside.getWidth()) { g.setGradientFill ({ c.withAlpha (0.f), r.getRight() - 24, 0, c, r.getRight(), 0, false }); g.fillRect (r.withLeft (r.getRight() - 24)); }
}

} // namespace ui
