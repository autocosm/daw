#include "Tracks.h"
#include "Routing.h"

#include <cmath>
#include <ranges>

namespace ui {

using namespace daw::edit;

namespace {
  constexpr int LABEL = 16, EDGE = 7; // the height of a block's name, and the width of the ends of the loop
  juce::String signText (const Sign& s) { return str (s.text()); }
  Colour inkFor (const Track& t) { return t.isFrozen() ? INK : t.bus ? WHITE : inkOn (t.color); }
}

// ---------- the controls of a track
Head::Head (Tracks& v, Host& h, std::string track_) : id (std::move (track_)), view (v), host (h),
  name ("Track name", [this] { const auto* t = track(); return t ? str (t->name) : juce::String(); }, [this] (juce::String s) { host.desk().change ([&] (Song& x) { if (auto* t = x.edit (id)) t->name = s.toStdString(); }); }),
  kind ("Sound source", [] { juce::StringArray a; for (const auto* k : KINDS) a.add (str (kindName (k))); return a; }(), [this] (int i) {
    const auto* t = track();
    if (! t || i < 0 || t->type == KINDS[i]) return;
    host.desk().show (id);
    host.desk().change ([&] (Song& s) { setKind (*s.edit (id), KINDS[i]); });
    host.say (str (track()->name + " now plays from " + kindName (KINDS[i]) + ". Undo changes it back."));
  }),
  pan (Dial::pan, handleOf (h, id, "pan")), volume (Dial::volume, handleOf (h, id, "volume")),
  sides ([this] { const auto* t = track(); return t ? std::pair { heard (host.desk(), *t, "left", t->strip.left), heard (host.desk(), *t, "right", t->strip.right) } : std::pair { -1., 1. }; },
         [this] (double l, double r) { for (const char* x : { "left", "right" }) if (! host.pen().may (id, x)) return; host.desk().turn ([&] (Song& s) { auto& x = s.edit (id)->strip; x.left = l; x.right = r; }); }) {
  for (juce::Component* c : std::initializer_list<juce::Component*> { &close, &name, &kind, &mute, &solo, &mode, &ice, &pan, &volume, &sides }) addAndMakeVisible (c);
  addChildComponent (fold); fold.framed = false; fold.iconSize = 16; fold.onClick = [this] { host.routing().fold (id); };
  close.framed = false; close.iconSize = 12;
  for (auto* b : { &mute, &solo }) { b->weight = Weight::bold; b->round = 5; }
  mode.round = ice.round = 5; mode.iconSize = 16; ice.iconSize = 14;
  solo.fill = SOLO; solo.fillInk = INK; ice.fill = ICE; ice.fillInk = INK;
  mute.name ("Mute"); solo.name ("Solo");
  sides.locked = [this] { return ! host.pen().could (id, "left") || ! host.pen().could (id, "right"); }; sides.refused = [this] { host.say ("The pan of " + str (track()->name) + " follows its automation."); };
  close.onClick = [this] { host.removeTracks ({ id }); };
  mute.onClick = [this] { host.desk().turn ([&] (Song& s) { auto& x = s.edit (id)->strip; x.mute = ! x.mute; }); };
  solo.onClick = [this] { host.desk().turn ([&] (Song& s) { auto& x = s.edit (id)->strip; x.solo = ! x.solo; }); };
  mode.onClick = [this] { host.desk().change ([&] (Song& s) { auto& t = *s.edit (id); setMode (t, modeOf (t.strip) == Mode::mono ? Mode::stereo : modeOf (t.strip) == Mode::stereo ? Mode::split : Mode::mono); }); };
  ice.onClick = [this] { host.freeze (id); };
  for (auto* c : getChildren()) c->addMouseListener (this, true); // so that what is pressed shows its track too, and a right-click opens its menu
}

void Head::sync() {
  const auto& d = host.desk();
  const auto p = d.song().place (id);
  if (p < 0) return;
  const auto& now = d.song().tracks[(size_t) p];
  const bool show = d.strip() == id, mark = d.isMarked (id), wait = host.freezer().making (id).has_value();
  if (! first && now.same (seen) && show == shown && mark == marked && wait == icing) return;
  const auto& t = *now;
  const bool look = first || show != shown || mark != marked || t.color != seen->color || t.isFrozen() != seen->isFrozen();
  seen = now; shown = show; marked = mark; icing = wait; first = false;
  setTitle (str (t.name));
  name.sync();
  kind.setText (str (kindName (t.type)), juce::dontSendNotification);
  kind.setEnabled (! t.isFrozen());
  kind.setColour (well, palette (t.color)); kind.setColour (on, inkOn (t.color)); kind.setColour (edge, theme().line);
  mute.setToggleState (t.strip.mute, juce::dontSendNotification); solo.setToggleState (t.strip.solo, juce::dontSendNotification);
  const auto m = modeOf (t.strip);
  const auto icon = m == Mode::mono ? Icon::mono : m == Mode::stereo ? Icon::stereo : Icon::split;
  if (mode.icon != icon) { mode.icon = icon; mode.repaint(); }
  mode.name (m == Mode::mono ? "Mono" : m == Mode::stereo ? "Stereo" : "Stereo split");
  showFreeze (ice, host, t);
  if (const bool can = t.type != "audio" || t.isFrozen(); can != ice.isVisible()) { ice.setVisible (can); resized(); }
  if (const bool folds = t.type == "drums"; folds != fold.isVisible()) { fold.setVisible (folds); resized(); }
  if (fold.isVisible()) { const bool open = unfolded (t); const auto i = open ? Icon::fold : Icon::closed; if (fold.icon != i) { fold.icon = i; fold.repaint(); } fold.name ((open ? "Hide the drums of " : "Show the drums of ") + str (t.name)); }
  close.name ("Delete " + str (t.name));
  pan.setVisible (! t.strip.stereo); sides.setVisible (t.strip.stereo);
  pan.sync(); sides.sync(); volume.sync();
  if (look) repaint();
}
void Head::follow() {
  turnFreeze (ice);
  if (seen->lanes->is_array() && ! seen->lanes->empty()) { pan.sync(); sides.sync(); volume.sync(); }
  const auto [l, r] = host.peak (id);
  if (fall.tick (std::max (l, r))) repaint (meterArea());
}
juce::Rectangle<int> Head::meterArea() const { return { getWidth() - 15, 3, 7, getHeight() - 8 }; }
void Head::resized() {
  const int h = getHeight() - 2;
  if (slim()) {
    close.setBounds (11, (h - 18) / 2, 18, 18);
    volume.setBounds (289, (h - 25) / 2, 26, 25); pan.setBounds (260, (h - 25) / 2, 26, 25); sides.setBounds (260, (h - 27) / 2, 26, 27);
    volume.dial = pan.dial = 25; sides.dial = 26; volume.title = pan.title = sides.title = false;
    int x = 254;
    for (auto [b, w] : { std::pair { &mode, 24 }, { &solo, 24 }, { &mute, 24 }, { &ice, 24 } }) { if (b == &ice && ! ice.isVisible()) continue; b->setBounds (x - w, (h - 22) / 2, w, 22); x -= w + 3; }
    kind.setBounds (0, 0, 0, 0);
    const int from = fold.isVisible() ? 50 : 32;
    fold.setBounds (30, (h - 20) / 2, 20, 20);
    name.setBounds (from, (h - 24) / 2, x - from, 24);
    return;
  }
  const int tall = std::min (h, 86), y = (h - tall) / 2; // it stays together on a high row
  close.setBounds (11, 3, 18, 18); fold.setBounds (11, h - 23, 20, 20);
  const int line = std::max (0, (tall - 50) / 2) + y;
  name.setBounds (28, line, 90, 24); kind.setBounds (122, line + 1, 101, 22);
  int x = 33;
  for (auto [b, w] : { std::pair { &mute, 24 }, { &solo, 24 }, { &mode, 28 }, { &ice, 24 } }) { b->setBounds (x, line + 28, w, 22); x += w + 4; }
  const bool names = h >= 62;
  volume.dial = pan.dial = 34; sides.dial = 39; volume.title = pan.title = sides.title = names;
  const int knob = names ? 62 : 48, top = std::max (0, (h - knob) / 2);
  volume.setBounds (287, top, 53, knob + 2); pan.setBounds (226, top, 58, knob + 2); sides.setBounds (226, top, 58, knob + 2);
}
void Head::paint (juce::Graphics& g) {
  const auto& t = theme();
  const auto* track_ = track();
  if (! track_) return;
  g.fillAll (shown ? t.key : t.ground);
  g.setColour (t.line); g.fillRect (0, getHeight() - 1, getWidth(), 1); g.fillRect (getWidth() - 1, 0, 1, getHeight());
  g.setColour (palette (track_->color)); g.fillRect (0, 0, shown ? 10 : 8, getHeight() - 1);
  const auto m = meterArea().toFloat();
  g.setColour (t.level); g.fillRoundedRectangle (m, 3);
  if (fall.now > 0) { g.setColour (t.ink); g.fillRoundedRectangle (m.withTop (m.getBottom() - m.getHeight() * fall.now), std::min (3.f, m.getHeight() * fall.now / 2)); }
}
void Head::paintOverChildren (juce::Graphics& g) { if (marked) { g.setColour (theme().ink); g.drawRect (getLocalBounds().withTrimmedBottom (1).withTrimmedRight (1), 3); } }
void Head::mouseDown (const juce::MouseEvent& e) {
  dragging = false;
  const auto p = e.getEventRelativeTo (this).getPosition();
  const bool own = e.eventComponent == this || e.eventComponent == &name;
  auto& d = host.desk();
  if (e.mods.isPopupMenu()) { d.show (id); if (! d.isMarked (id)) d.mark (id); host.trackMenu (id); return; }
  if (own && e.eventComponent == this && p.x < 11) { d.show (id); host.colors (id, *this); return; }
  if (own && (e.mods.isCommandDown() || e.mods.isShiftDown())) { d.mark (id, true, e.mods.isShiftDown()); return; }
  d.show (id);
  if (own && ! d.isMarked (id)) d.mark (id);
  if (view.pressed) view.pressed (id);
}
void Head::mouseDrag (const juce::MouseEvent& e) {
  if (e.mods.isPopupMenu() || (e.eventComponent != this && e.eventComponent != &name) || ! host.desk().isMarked (id) || (! dragging && std::abs (e.getDistanceFromDragStartY()) < 5)) return;
  dragging = true;
  view.dragTracks (e.getEventRelativeTo (&view).y, false);
}
void Head::mouseUp (const juce::MouseEvent& e) {
  const bool own = e.eventComponent == this || e.eventComponent == &name;
  if (dragging) { dragging = false; view.dragTracks (e.getEventRelativeTo (&view).y, true); return; }
  if (own && ! e.mods.isAnyModifierKeyDown() && ! e.mouseWasDraggedSinceMouseDown() && host.desk().marked().size() > 1) host.desk().mark (id); // one of several was pressed, and not dragged
}

// ---------- the controls of a single drum
DrumHead::DrumHead (Tracks& v, Host& h, std::string strip) : id (std::move (strip)), view (v), host (h),
  name ("Drum name", [this] { const auto* t = drum(); return t ? str (t->name) : juce::String(); }, [this] (juce::String s) { host.desk().change ([&] (Song& x) { nameStrip (x, id, s.toStdString()); }); }),
  pan (Dial::pan, handleOf (h, id, "pan")), volume (Dial::volume, handleOf (h, id, "volume")) {
  for (juce::Component* c : std::initializer_list<juce::Component*> { &name, &mute, &solo, &pan, &volume }) addAndMakeVisible (c);
  for (auto* b : { &mute, &solo }) { b->weight = Weight::bold; b->round = 5; b->size = 12; }
  for (auto* k : { &pan, &volume }) { k->dial = 21; k->title = false; }
  solo.fill = SOLO; solo.fillInk = INK; name.size = 12.5f;
  mute.name ("Mute"); solo.name ("Solo");
  const auto turn = [this] (bool daw::Strip::* what) { host.desk().turn ([&] (Song& s) { turnStrip (s, id, [&] (daw::Strip& x) { x.*what = ! (x.*what); }); }); };
  mute.onClick = [turn] { turn (&daw::Strip::mute); }; solo.onClick = [turn] { turn (&daw::Strip::solo); };
  setWantsKeyboardFocus (true); setMouseClickGrabsKeyboardFocus (false);
  for (auto* c : getChildren()) c->addMouseListener (this, true);
}
void DrumHead::sync() {
  const auto* t = drum();
  if (! t) return;
  const auto& d = host.desk();
  setTitle (str (t->name)); name.sync(); pan.sync(); volume.sync();
  mute.setToggleState (t->strip.mute, juce::dontSendNotification); solo.setToggleState (t->strip.solo, juce::dontSendNotification);
  const auto paint_ = paperOf (*d.song().track (Place (id).track));
  const bool show = d.strip() == id, mark = d.isMarked (id), quiet = ! d.audible (id);
  if (quiet != silent) name.setAlpha (quiet ? .5f : 1.f);
  if (show != shown || mark != marked || quiet != silent || paint_ != group) repaint();
  shown = show; marked = mark; silent = quiet; group = paint_;
}
void DrumHead::follow() {
  if (const auto* t = drum(); t && t->lanes->is_array() && ! t->lanes->empty()) { pan.sync(); volume.sync(); }
  const auto [l, r] = host.peak (id);
  if (fall.tick (std::max (l, r))) repaint (meterArea());
}
void DrumHead::resized() {
  const int h = getHeight() - 1;
  volume.setBounds (289, (h - 23) / 2, 26, 23); pan.setBounds (260, (h - 23) / 2, 26, 23);
  solo.setBounds (230, (h - 20) / 2, 24, 20); mute.setBounds (203, (h - 20) / 2, 24, 20);
  name.setBounds (28, (h - 22) / 2, 171, 22);
}
void DrumHead::paint (juce::Graphics& g) {
  const auto& t = theme();
  const auto* d = drum();
  if (! d) return;
  g.fillAll (shown ? t.key : t.ground);
  g.setColour (t.line); g.fillRect (0, getHeight() - 1, getWidth(), 1); g.fillRect (getWidth() - 1, 0, 1, getHeight());
  g.setColour (group); g.fillRect (0, 0, 8, getHeight());
  g.setColour (palette (d->color)); g.fillRect (8, 0, shown ? 10 : 8, getHeight() - 1);
  const auto m = meterArea().toFloat();
  g.setColour (t.level); g.fillRoundedRectangle (m, 3);
  if (fall.now > 0) { g.setColour (t.ink); g.fillRoundedRectangle (m.withTop (m.getBottom() - m.getHeight() * fall.now), std::min (3.f, m.getHeight() * fall.now / 2)); }
}
void DrumHead::paintOverChildren (juce::Graphics& g) { if (marked) { g.setColour (theme().ink); g.drawRect (getLocalBounds().withTrimmedLeft (8).withTrimmedBottom (1).withTrimmedRight (1), 3); } else if (hasKeyboardFocus (false)) { g.setColour (theme().ink); g.drawRect (getLocalBounds().withTrimmedBottom (1), 1); } }
void DrumHead::mouseDown (const juce::MouseEvent& e) {
  dragging = false;
  auto& d = host.desk();
  const bool own = e.eventComponent == this || e.eventComponent == &name;
  if (e.mods.isPopupMenu()) { d.show (id); if (! d.isMarked (id)) d.mark (id); host.trackMenu (id); return; }
  if (e.eventComponent == this && e.x < 18) { d.show (id); host.colors (id, *this); return; }
  if (own && (e.mods.isCommandDown() || e.mods.isShiftDown())) { d.mark (id, true, e.mods.isShiftDown()); return; }
  d.show (id);
  if (own && ! d.isMarked (id)) d.mark (id);
  if (view.pressed) view.pressed (id);
}
void DrumHead::mouseDrag (const juce::MouseEvent& e) {
  if (e.mods.isPopupMenu() || (e.eventComponent != this && e.eventComponent != &name) || (! dragging && std::abs (e.getDistanceFromDragStartY()) < 5)) return;
  dragging = true;
  view.dragDrum (id, e.getEventRelativeTo (&view).y, false);
}
void DrumHead::mouseUp (const juce::MouseEvent& e) {
  if (std::exchange (dragging, false)) { view.dragDrum (id, e.getEventRelativeTo (&view).y, true); return; }
  const bool own = e.eventComponent == this || e.eventComponent == &name;
  if (own && ! e.mods.isAnyModifierKeyDown() && host.desk().marked().size() > 1) host.desk().mark (id);
}
bool DrumHead::keyPressed (const juce::KeyPress& k) { // the same by keyboard: Alt and an arrow moves it
  const int by = k.isKeyCode (juce::KeyPress::upKey) ? -1 : k.isKeyCode (juce::KeyPress::downKey) ? 1 : 0;
  if (! by || ! k.getModifiers().isAltDown()) return false;
  host.routing().shift (id, by);
  return true;
}

// ---------- the ruler
Ruler::Part Ruler::at (juce::Point<int> p) const {
  if (p.y >= View::STRIP) return Part::none;
  const auto& l = host.desk().song().loop;
  if (! l.has()) return Part::fresh;
  const double a = view.at.x (l.start), b = view.at.x (l.end);
  const double edge_ = std::min ((double) EDGE, (b - a) / 3);
  if (p.x >= a - 2 && p.x < a + edge_) return Part::start;
  if (p.x > b - edge_ && p.x <= b + 2) return Part::end;
  return p.x > a && p.x < b ? Part::body : Part::fresh;
}
void Ruler::paint (juce::Graphics& g) {
  const auto& t = theme();
  const auto& song = host.desk().song();
  const auto bars = song.bars();
  const int w = getWidth();
  g.fillAll (t.ground);
  g.setColour (t.loopGround); g.fillRect (0, 0, w, View::STRIP);
  const auto& l = song.loop;
  if (! l.has()) { g.setColour (t.soft); g.setFont (font (11.5f)); g.drawText ("Drag here to set a loop", 7, 0, w, View::STRIP, juce::Justification::centredLeft, false); }
  else {
    const auto r = juce::Rectangle<double>::leftTopRightBottom (view.at.x (l.start), 1, view.at.x (l.end), View::STRIP - 1).toFloat();
    g.setColour (l.on ? t.loop : t.dark ? Colour (0xff565864) : Colour (0xff9a9ca8)); g.fillRoundedRectangle (r, 4);
    const float x = std::max (0.f, r.getX());
    g.setColour (l.on ? t.loopInk : t.dark ? WHITE : INK); g.setFont (font (11.5f, Weight::bold));
    g.drawText ("Loop", juce::Rectangle<float> (x + 9, 0, std::max (0.f, r.getRight() - x - 12), View::STRIP - 1), juce::Justification::centredLeft, true);
  }
  // minutes and seconds
  const double first = view.at.left / view.at.pps, last = first + w / view.at.pps;
  double every = 3600;
  for (const double s : { .01, .02, .05, .1, .2, .5, 1., 2., 5., 10., 15., 30., 60., 120., 300., 600., 1800. }) if (s * view.at.pps >= 74) { every = s; break; }
  g.setFont (font (11));
  for (auto i = (int64_t) std::floor (first / every); (double) i * every <= last; i++) {
    const double s = (double) i * every;
    const int x = juce::roundToInt (view.at.x (s));
    const int places = every < .1 ? 2 : every < 1 ? 1 : 0;
    const auto rest = juce::String (std::fmod (s, 60.), places);
    g.setColour (t.ink); g.fillRect (x, View::STRIP, 1, 15);
    g.drawText (juce::String ((int64_t) (s + 1e-9) / 60) + ":" + rest.paddedLeft ('0', places ? places + 3 : 2), x + 4, View::STRIP, 80, 14, juce::Justification::centredLeft, false);
  }
  // bars
  g.setColour (t.soft);
  std::vector<Meter::Line> lines;
  for (const auto& x : bars.lines (first, last, 40 / view.at.pps)) if (x.level) lines.push_back (x);
  for (size_t i = 0; i < lines.size(); i++) {
    const auto& x = lines[i];
    const double at_ = view.at.x (x.t);
    g.fillRect (juce::roundToInt (at_), View::STRIP + (x.level == 2 ? 19 : 25), 1, 14);
    if (i + 1 < lines.size() && view.at.x (lines[i + 1].t) - at_ < 30) continue; // a new signature starts close by
    g.drawText (x.level == 2 ? juce::String (x.bar + 1) : juce::String (x.bar + 1) + "." + juce::String (x.beat + 1), juce::roundToInt (at_) + 4, View::STRIP + 18, 60, 15, juce::Justification::centredLeft, false);
  }
  g.setColour (t.line); g.fillRect (0, getHeight() - 1, w, 1);
  // where the ends of the loop are, while they are dragged
  if (held() != Part::none && l.has()) {
    g.setFont (font (11, Weight::bold));
    const auto flag = [&] (double s, bool after) {
      const auto text = str (bars.say (s));
      const float wide = textWidth (font (11, Weight::bold), text) + 10;
      const float x = (float) view.at.x (s);
      juce::Rectangle<float> r (after ? std::min (x, (float) w - wide) : std::max (0.f, x - wide), (float) View::STRIP, wide, 15);
      g.setColour (t.loop); g.fillRoundedRectangle (r, 3); g.setColour (t.loopInk); g.drawText (text, r, juce::Justification::centred, false);
    };
    if (part != Part::end) flag (l.start, false);
    if (part != Part::start) flag (l.end, true);
  }
}
void Ruler::mouseMove (const juce::MouseEvent& e) { const auto p = at (e.getPosition()); setMouseCursor (p == Part::start || p == Part::end ? juce::MouseCursor::LeftRightResizeCursor : p == Part::body ? juce::MouseCursor::DraggingHandCursor : p == Part::fresh ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor); }
void Ruler::mouseDown (const juce::MouseEvent& e) {
  if (e.mods.isPopupMenu()) return;
  moved = false; part = at (e.getPosition()); before = host.desk().song().loop;
  const double t = view.at.time (e.position.x);
  if (part == Part::none) { scrubbing = true; host.desk().scrub (t); return; }
  from = view.snap (t, e.mods); grab = t - before.start;
}
void Ruler::mouseDrag (const juce::MouseEvent& e) {
  if (e.mods.isPopupMenu() || (! moved && std::abs (e.getDistanceFromDragStartX()) < 3)) return;
  view.nudge (e.getEventRelativeTo (&view).x);
  const double raw = view.at.time (e.position.x), t = view.snap (raw, e.mods), least = .1;
  if (scrubbing) { host.desk().scrub (raw); return; }
  if (part == Part::none) return;
  moved = true;
  host.desk().turn ([&] (Song& s) {
    auto& l = s.loop;
    if (part == Part::fresh) l = { std::min (from, t), std::max (from, t), true };
    else if (part == Part::body) { l.start = view.snap (raw - grab, e.mods); l.end = l.start + before.end - before.start; }
    else if (part == Part::start) l.start = std::max (0., std::min (t, before.end - least));
    else l.end = std::max (t, before.start + least);
  });
  repaint();
}
void Ruler::mouseUp (const juce::MouseEvent&) {
  if (scrubbing) { scrubbing = false; host.desk().endScrub(); return; }
  const auto was = part;
  part = Part::none;
  if (! moved) { if (was == Part::body) host.desk().loopOn (! host.desk().song().loop.on); return; }
  moved = false;
  if (const auto& l = host.desk().song().loop; l.end - l.start < .1) host.desk().turn ([&] (Song& s) { s.loop = before; });
  repaint();
}

// ---------- time signatures
const Meter::Span* Signs::spanAt (const Meter& m, double x) const {
  for (const auto& s : m.spans) { // the name stays in view as long as its stretch does
    const double a = std::max (0., view.at.x (s.t)), b = view.at.x (s.end);
    if (x >= a && x < std::min (b, a + textWidth (font (13, Weight::bold), signText (s)) + 21)) return &s;
  }
  return nullptr;
}
void Signs::paint (juce::Graphics& g) {
  const auto& t = theme();
  g.fillAll (t.lane);
  g.setColour (t.line); g.fillRect (0, getHeight() - 1, getWidth(), 1);
  if (! view.signsOpen()) return;
  const auto m = host.desk().song().bars();
  for (const auto& s : m.spans) {
    const double a = view.at.x (s.t), b = std::min ((double) getWidth() + 10, view.at.x (s.end));
    if (b < 0 || a > getWidth()) continue;
    const auto r = juce::Rectangle<double>::leftTopRightBottom (a, 3, b, getHeight() - 4).toFloat();
    juce::Path p; p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), 5, 5, false, true, false, true);
    g.setColour (t.key); g.fillPath (p);
    g.setColour (t.ink); g.fillRect (r.withWidth (3));
    const auto name = signText (s);
    const float x = std::max (0.f, r.getX() + 2);
    if (s.id == picked && hasKeyboardFocus (false)) g.drawRoundedRectangle (x + 3, r.getY() + 2, textWidth (font (13, Weight::bold), name) + 15, r.getHeight() - 4, 4, 1.4f);
    g.saveState(); g.reduceClipRegion (r.toNearestInt());
    g.setFont (font (13, Weight::bold)); g.drawText (name, juce::Rectangle<float> (x + 8, r.getY(), 90, r.getHeight()), juce::Justification::centredLeft, false);
    g.restoreState();
  }
}
void Signs::mouseDown (const juce::MouseEvent& e) {
  if (e.mods.isPopupMenu() || ! view.signsOpen()) return;
  moved = false; picked.clear();
  const auto m = host.desk().song().bars();
  if (const auto* s = spanAt (m, e.position.x)) { picked = s->id; setWantsKeyboardFocus (true); grabKeyboardFocus(); }
  else host.desk().scrub (view.at.time (e.position.x));
  repaint();
}
void Signs::mouseDrag (const juce::MouseEvent& e) {
  if (e.mods.isPopupMenu() || ! view.signsOpen()) return;
  auto& d = host.desk();
  if (picked.empty()) { view.nudge (e.getEventRelativeTo (&view).x); d.scrub (view.at.time (e.position.x)); return; }
  const auto& all = d.song().meter;
  const auto it = std::ranges::find (all, picked, &Sign::id);
  if (it == all.end() || ! it->bar || (! moved && std::abs (e.getDistanceFromDragStartX()) < 4)) return; // the first one stays at bar 1
  if (! moved) { moved = true; d.begin(); }
  view.nudge (e.getEventRelativeTo (&view).x);
  auto rest = all;
  std::erase_if (rest, [&] (const auto& s) { return s.id == picked; });
  const int bar = std::max (1, Meter (rest, d.song().bpm).barNear (view.at.time (e.position.x))); // where the bar lines are without it
  if (std::ranges::any_of (rest, [&] (const auto& s) { return s.bar == bar; })) return;
  d.keep ([&] (Song& s) { for (auto& x : s.meter) if (x.id == picked) x.bar = bar; std::ranges::sort (s.meter, {}, &Sign::bar); });
}
void Signs::mouseUp (const juce::MouseEvent& e) {
  host.desk().endScrub();
  if (moved) { moved = false; host.desk().end(); return; }
  if (e.mods.isPopupMenu() || picked.empty() || e.getNumberOfClicks() > 1) return;
  const auto m = host.desk().song().bars();
  for (const auto& s : m.spans) if (s.id == picked) host.signature (picked, s.bar, localAreaToGlobal (juce::Rectangle<int> ((int) std::max (0., view.at.x (s.t)), 0, 40, getHeight())));
}
void Signs::mouseDoubleClick (const juce::MouseEvent& e) {
  const auto m = host.desk().song().bars();
  if (! view.signsOpen() || spanAt (m, e.position.x)) return;
  const int bar = m.where (view.at.time (e.position.x)).bar;
  host.signature ({}, bar, localAreaToGlobal (juce::Rectangle<int> ((int) view.at.x (m.timeOf (bar)), 0, 40, getHeight())));
}
bool Signs::keyPressed (const juce::KeyPress& k) {
  if (picked.empty() || k.getModifiers().isCommandDown()) return false;
  if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { remove (picked); return true; }
  const int by = k == juce::KeyPress::leftKey ? -1 : k == juce::KeyPress::rightKey ? 1 : 0;
  if (! by) return false;
  host.desk().change ([&] (Song& s) { for (const auto& m : s.meter) if (m.id == picked) { moveSign (s, picked, m.bar + by, by); break; } });
  return true;
}
void Signs::remove (const std::string& id) {
  int bar = -1;
  for (const auto& m : host.desk().song().meter) if (m.id == id) bar = m.bar;
  if (bar < 0) return;
  if (! bar) { host.say ("A song always has a signature at bar 1. Click it to choose another."); return; }
  host.desk().change ([&] (Song& s) { removeSign (s, id); });
  host.say ("Removed the change at bar " + juce::String (bar + 1) + ". Undo brings it back.");
}

// ---------- the blocks
const Track* Lanes::trackAt (int y) const { const auto r = y >= 0 ? view.rowAt (y + view.at.top) : std::nullopt; return r && r->track >= 0 && r->kind != Tracks::Row::Kind::drum ? host.desk().song().tracks[(size_t) r->track].get() : nullptr; }
std::string Lanes::drumAt (int y) const { const auto r = y >= 0 ? view.rowAt (y + view.at.top) : std::nullopt; return r && r->kind == Tracks::Row::Kind::drum ? r->strip : std::string(); }
const Clip* Lanes::clipAt (juce::Point<int> p) const {
  const auto* t = trackAt (p.y);
  if (! t) return nullptr;
  const Clip* out = nullptr;
  for (const auto& k : t->clips) { const double a = view.at.x (k.start), b = std::max (a + 4, view.at.x (k.end())); if (p.x >= a && p.x < b && (! out || k.start >= out->start)) out = &k; } // the later one lies on top
  return out;
}
void Lanes::mouseDown (const juce::MouseEvent& e) {
  const auto drum = drumAt (e.y);
  onDrum = ! drum.empty();
  if (! onDrum) { view.tools.press (e); return; }
  auto& d = host.desk();
  d.show (drum);
  if (e.mods.isPopupMenu()) { host.trackMenu (drum); return; }
  d.pick ({}); d.setArea ({}); d.show (drum);
  d.seek (view.at.time (e.position.x));
}
void Lanes::mouseDrag (const juce::MouseEvent& e) { if (! onDrum) view.tools.drag (e); }
void Lanes::mouseUp (const juce::MouseEvent& e) { if (! std::exchange (onDrum, false)) view.tools.release (e); view.tools.hover (e); }
void Lanes::mouseMove (const juce::MouseEvent& e) { view.tools.hover (e); }
void Lanes::mouseExit (const juce::MouseEvent&) { view.tools.leave(); }
void Lanes::mouseDoubleClick (const juce::MouseEvent& e) {
  const Place at (drumAt (e.y));
  if (at.drum.empty()) { view.tools.again (e); return; }
  const double t = view.at.time (e.position.x);
  const Clip* k = nullptr;
  for (const auto& x : host.desk().song().track (at.track)->clips) if (! x.sound && t >= x.start && t < x.end() && (! k || x.start >= k->start)) k = &x;
  if (k) host.openPattern (k->id);
}
void Lanes::paint (juce::Graphics& g) {
  g.fillAll (theme().lane);
  const auto clip = g.getClipBounds();
  const auto& all = host.desk().song().tracks;
  for (const auto& row : view.plan()) {
    const juce::Rectangle<int> r (0, row.y - view.at.top, getWidth(), row.high);
    if (r.getBottom() <= clip.getY()) continue;
    if (r.getY() > clip.getBottom()) break;
    if (row.kind == Tracks::Row::Kind::track) drawRow (g, *all[(size_t) row.track], r); else if (row.kind == Tracks::Row::Kind::drum) drawDrum (g, *all[(size_t) row.track], row.strip, r);
  }
}
/* A tick for each hit, as tall as it is loud. Blocks in which the drum does not play are pale. */
void Lanes::drawDrum (juce::Graphics& g, const Track& track, const std::string& strip, juce::Rectangle<int> r) {
  const auto& t = theme();
  const auto& d = host.desk();
  const auto* drum = d.at (strip);
  const auto* pad = track.drum (Place (strip).drum);
  if (! drum || ! pad) return;
  const int note = pad->value ("note", 0);
  const auto area = r.withTrimmedBottom (1);
  g.saveState(); g.reduceClipRegion (area);
  for (const auto& l : d.song().bars().lines (view.at.left / view.at.pps, (view.at.left + r.getWidth()) / view.at.pps, 14 / view.at.pps)) { g.setColour (l.level == 2 ? t.bar : t.beat); g.fillRect (juce::roundToInt (view.at.x (l.t)), r.getY(), 1, r.getHeight()); }
  const auto paint = paperOf (*drum), ink = drum->isFrozen() ? INK : inkOn (drum->color);
  const float top = (float) area.getY() + 2, high = (float) area.getHeight() - 4, full = d.audible (strip) ? 1.f : .45f;
  for (const auto& k : track.clips) if (! k.sound && view.at.x (k.end()) > 0 && view.at.x (k.start) < r.getWidth()) {
    const float x = (float) view.at.x (k.start), w = std::max (3.f, (float) (k.length * view.at.pps) - 1);
    juce::RectangleList<float> hits;
    for (const auto& n : *k.notes) if (n.note == note && n.t >= k.offset - 1e-6 && n.t < k.offset + k.length - 1e-6) {
      const float tall = 3 + (high - 7) * (float) n.vel / 127, wide = std::min (2.5f, std::max (1.f, (float) (n.d * view.at.pps) - 1)), at = x + (float) ((n.t - k.offset) * view.at.pps) + 1;
      if (at + wide > 0 && at < (float) r.getWidth()) hits.addWithoutMerging ({ at, top + high - 2 - tall, wide, tall }); else if (hits.isEmpty()) hits.addWithoutMerging ({ -10, top, 1, 1 });
    }
    const float alpha = full * (k.mute ? .35f : 1) * (hits.isEmpty() ? .22f : 1);
    const float a = std::max (x, -20.f), b = std::min (x + w, (float) r.getWidth() + 20);
    g.setColour (paint.withMultipliedAlpha (alpha)); g.fillRoundedRectangle (a, top, b - a, high, std::min (4.f, w / 3));
    g.setColour (ink.withMultipliedAlpha (alpha)); g.fillRectList (hits);
  }
  g.restoreState();
  g.setColour (t.line); g.fillRect (0, r.getBottom() - 1, r.getWidth(), 1);
}
void Lanes::drawRow (juce::Graphics& g, const Track& track, juce::Rectangle<int> r) {
  const auto& t = theme();
  const auto& d = host.desk();
  const auto area = r.withTrimmedBottom (1);
  g.saveState();
  g.reduceClipRegion (area);
  for (const auto& l : d.song().bars().lines (view.at.left / view.at.pps, (view.at.left + r.getWidth()) / view.at.pps, 14 / view.at.pps)) { g.setColour (l.level == 2 ? t.bar : t.beat); g.fillRect (juce::roundToInt (view.at.x (l.t)), r.getY(), 1, r.getHeight()); }
  if (const auto& l = d.song().loop; l.on && l.has()) { g.setColour (t.loop.withAlpha (.16f)); g.fillRect (juce::Rectangle<double>::leftTopRightBottom (view.at.x (l.start), r.getY(), view.at.x (l.end), r.getBottom()).toFloat()); }
  const bool quiet = ! d.audible (track.id);
  const auto paint = paperOf (track);
  std::vector<const Clip*> clips;
  for (const auto& k : track.clips) clips.push_back (&k);
  std::ranges::stable_sort (clips, {}, [] (const Clip* k) { return k->start; });
  for (const auto* k : clips) if (view.at.x (k->end()) > -8 && view.at.x (k->start) < r.getWidth()) {
    const float alpha = (quiet ? .45f : 1.f) * (k->mute ? .35f : 1.f);
    if (alpha < 1) g.beginTransparencyLayer (alpha);
    drawClip (g, track, *k, area, paint, d.isPicked (k->id));
    if (alpha < 1) g.endTransparencyLayer();
  }
  // where two blocks of sound lie over each other, both can be seen
  for (size_t i = 0; i < clips.size(); i++) if (clips[i]->sound) for (size_t j = i + 1; j < clips.size(); j++) {
    const auto &a = *clips[i], &b = *clips[j];
    if (b.start >= a.end()) break;
    if (! b.sound) continue;
    const float from = std::max (0.f, (float) view.at.x (b.start)), to = std::min ((float) r.getWidth(), (float) view.at.x (std::min (a.end(), b.end())));
    if (to - from < 1) continue;
    const float top = (float) area.getY() + 3, high = (float) area.getHeight() - 6;
    g.saveState();
    g.reduceClipRegion (juce::Rectangle<float> (from, top, to - from, high).getSmallestIntegerContainer());
    g.setColour (paint); g.fillRect (from, top, to - from, high); g.setColour (INK.withAlpha (.14f)); g.fillRect (from, top, to - from, high);
    for (const auto* k : { &a, &b }) if (! k->mute) {
      const float x0 = (float) view.at.x (k->start);
      g.setColour (inkFor (track).withAlpha (.55f)); drawWave (g, *k, x0, from, to, top + LABEL, high - LABEL - 2, track.strip.stereo);
      g.setColour (inkFor (track)); drawFades (g, *k, x0, top, high, false);
    }
    g.setColour (inkFor (track)); drawName (g, b, std::max (0.f, (float) view.at.x (b.start)), std::min ((float) getWidth(), (float) view.at.x (b.end())), top);
    g.restoreState();
  }
  // the frames of the chosen ones, over everything
  for (const auto* k : clips) if (d.isPicked (k->id)) {
    const float a = std::max ((float) view.at.x (k->start), -20.f), b = std::min ((float) (view.at.x (k->start) + std::max (4., k->length * view.at.pps)), (float) r.getWidth() + 20);
    if (b <= a) continue;
    g.setColour (t.dark ? WHITE : INK);
    g.drawRoundedRectangle (juce::Rectangle<float> (a, (float) area.getY() + 3, b - a, (float) area.getHeight() - 6).reduced (1.5f), std::max (1.f, std::min (6.f, (b - a) / 3) - 1), 3);
  }
  drawTake (g, track, area);
  g.restoreState();
  g.setColour (t.line); g.fillRect (0, r.getBottom() - 1, r.getWidth(), 1);
}
void Lanes::drawClip (juce::Graphics& g, const Track& track, const Clip& k, juce::Rectangle<int> row, Colour paint, bool picked) {
  const float x0 = (float) view.at.x (k.start), w = std::max (4.f, (float) (k.length * view.at.pps)), a = std::max (0.f, x0), b = std::min ((float) getWidth(), x0 + w);
  if (b <= a) return;
  const float top = (float) row.getY() + 3, high = (float) row.getHeight() - 6;
  const auto ink = inkFor (track);
  g.saveState();
  // far away ends are left off, as shapes of many thousand pixels cost time
  const float l = std::max (x0, -20.f), r = std::min (x0 + w, (float) getWidth() + 20);
  const juce::Rectangle<float> box (l, top, r - l, high);
  const float round = std::min (6.f, w / 3);
  g.setColour (paint); g.fillRoundedRectangle (box, round);
  g.reduceClipRegion (box.getSmallestIntegerContainer().getIntersection (getLocalBounds()));
  g.setColour (ink);
  if (k.sound) { drawWave (g, k, x0, a, b, top + LABEL, high - LABEL - 2, track.strip.stereo); g.setColour (ink); drawFades (g, k, x0, top, high, true); if (! track.isFrozen() && ! view.moves.open()) drawGain (g, k, x0, a, b, top, high); }
  else drawNotes (g, track, k, x0, a, b, top + LABEL + 2, high - LABEL - 7);
  g.setColour (ink);
  drawName (g, k, a, b, top);
  if (! picked) { g.setColour (INK.withAlpha (.25f)); g.drawRoundedRectangle (box.reduced (.75f), round, 1.5f); }
  g.restoreState();
}
void Lanes::drawTake (juce::Graphics& g, const Track& track, juce::Rectangle<int> row) {
  const auto& take = host.take();
  if (take.track() != track.id) return;
  const auto now = take.shown();
  if (! now) return;
  Clip k;
  k.start = now->start; k.length = std::max (.001, now->far - now->start);
  auto& notes = k.notes.edit();
  notes = now->notes;
  for (auto& n : notes) n.t -= now->start;
  drawClip (g, track, k, row, Colour (0xffff6b6b), false);
}
void Lanes::drawName (juce::Graphics& g, const Clip& k, float a, float b, float top) { if (b - a > 18) { g.setFont (font (11.5f)); g.drawText (str (k.name), juce::Rectangle<float> (a + 8, top + 1, b - a - 12, 14), juce::Justification::centredLeft, true); } }
void Lanes::drawFades (juce::Graphics& g, const Clip& k, float x0, float top, float high, bool shade) {
  const auto rise = [] (double x, double bend) { return x <= 0 ? 0. : x >= 1 ? 1. : bend != 0 ? std::pow (x, std::exp2 (-2 * bend)) : x; };
  for (const bool up : { true, false }) {
    const double wide = (up ? k.fadeIn : k.fadeOut) * view.at.pps, bend = up ? k.bendIn : k.bendOut;
    if (wide <= 0) continue;
    const double from = up ? x0 : x0 + k.length * view.at.pps - wide;
    const int n = std::clamp ((int) std::ceil (wide / 3), 2, 80);
    juce::Path line_;
    for (int i = 0; i <= n; i++) {
      const auto x = (float) (from + wide * i / n), y = (float) (top + high * (1 - rise (up ? (double) i / n : 1 - (double) i / n, bend)));
      if (i) line_.lineTo (x, y); else line_.startNewSubPath (x, y);
    }
    if (shade) { auto area = line_; area.lineTo ((float) (from + wide), top); area.lineTo ((float) from, top); area.closeSubPath(); const juce::Graphics::ScopedSaveState s (g); g.setColour (INK.withAlpha (.25f)); g.fillPath (area); }
    g.strokePath (line_, juce::PathStrokeType (1.5f));
  }
}
/* The gain line of a block with its points, white with a dark rim, so that it can be seen on any color and over any wave. */
void Lanes::drawGain (juce::Graphics& g, const Clip& k, float x0, float a, float b, float top, float high) {
  const double pps = view.at.pps, wide = k.length * pps;
  if (wide < LINED) return;
  const auto all = daw::edit::blocks::corners (k);
  const bool flat = k.curve.empty();
  const auto y = [&] (double dB) { return top + gainY (dB, high); };
  juce::Path line, dots;
  if (! flat) for (size_t i = 0; i < all.size(); i++) { const juce::Point<float> p (x0 + (float) ((all[i].t - k.offset) * pps), y (all[i].dB)); if (i) line.lineTo (p); else line.startNewSubPath (p); }
  const auto spots = [&] (float r) { juce::Path p; if (wide >= CORNERED) for (const auto& c : all) { const double x = cornerX (k, c, pps); if (x0 + x > a - 6 && x0 + x < b + 6) p.addEllipse (x0 + (float) x - r, y (flat ? all[0].dB : daw::edit::blocks::dbAt (k, x / pps)) - r, 2 * r, 2 * r); } return p; };
  const float strong = k.gain == 0 && flat ? .75f : 1;
  for (const auto& [color, thick, r] : { std::tuple { INK, 3.5f, 4.7f }, { WHITE, 1.5f, 3.2f } }) {
    g.setColour (color.withAlpha (strong));
    if (flat) g.fillRect (juce::Rectangle<float> (a, y (all[0].dB) - thick / 2, b - a, thick)); else g.strokePath (line, { thick, juce::PathStrokeType::curved });
    g.fillPath (spots (r));
  }
}
void Lanes::drawNotes (juce::Graphics& g, const Track& track, const Clip& k, float x0, float a, float b, float top, float high) {
  int lo = 127, hi = 0;
  for (const auto& n : *k.notes) if (n.t < k.offset + k.length && n.t + n.d > k.offset) { lo = std::min (lo, n.note); hi = std::max (hi, n.note); }
  if (hi < lo) return;
  const double pad = std::max (0, 11 - (hi - lo)) / 2.; // at least an octave, so that one note does not fill the block
  lo -= (int) std::ceil (pad); hi += (int) std::floor (pad);
  const float each = high / (float) (hi - lo + 1), tall = std::max (2.f, std::min (each - .5f, 9.f));
  std::vector<std::string> parts;
  if (track.type == "midi") if (const auto* s = track.source ("midi"); s && s->is_object()) if (const auto it = s->find ("parts"); it != s->end() && it->is_array() && it->size() > 1) for (const auto& p : *it) parts.push_back (p.is_object() ? p.value ("id", std::string()) : std::string());
  juce::RectangleList<float> plain;
  for (const auto& n : *k.notes) {
    if (n.t >= k.offset + k.length || n.t + n.d <= k.offset) continue;
    const double from = std::max (n.t, k.offset);
    const float x = x0 + (float) ((from - k.offset) * view.at.pps), w = (float) ((std::min (n.t + n.d, k.offset + k.length) - from) * view.at.pps);
    if (x + w < a || x > b) continue;
    const juce::Rectangle<float> r (x, top + (float) (hi - n.note) * each + (each - tall) / 2, std::max (2.f, w - 1), tall);
    if (parts.empty()) plain.addWithoutMerging (r);
    else { const auto it = std::ranges::find (parts, n.part); g.setColour (partInk (it == parts.end() ? 0 : (int) (it - parts.begin()), track.isFrozen() ? 0 : track.color)); g.fillRect (r); }
  }
  if (! plain.isEmpty()) g.fillRectList (plain);
}
void Lanes::drawWave (juce::Graphics& g, const Clip& k, float x0, float a, float b, float top, float high, bool stereo) {
  const auto* f = host.desk().pool.get (k.fileId);
  if (! f || ! f->peaks) {
    g.setFont (font (12)); g.drawText (! f || f->missing ? "This file is missing. Import it again." : "Loading\u2026"_u, juce::Rectangle<float> (std::max (x0, 0.f) + 8, top, std::max (0.f, b - std::max (x0, 0.f) - 8), high), juce::Justification::centredLeft, true);
    return;
  }
  const auto& p = *f->peaks;
  const double scale = juce::Component::getApproximateScaleFactorForComponent (this) * (double) g.getInternalContext().getPhysicalPixelScaleFactor();
  const float px = (float) (1 / std::max (1., scale));
  const double per = p.rate / view.at.pps, step = Peaks::STEP;
  const auto shape = daw::edit::blocks::shapeOf (k);
  const bool shaped = ! shape.plain();
  const bool fine = per * px < step && f->sound && ! f->sound->streamed; // close enough to see single samples, which are there for a short sound
  const bool two = stereo && p.sides > 1;
  const float from = std::max ({ a, x0, (float) g.getClipBounds().getX() - 1 }), to = std::min (b, (float) g.getClipBounds().getRight() + 1);
  for (int lane = 0; lane < (two ? 2 : 1); lane++) {
    const float each = high / (two ? 2.f : 1.f), mid = top + each * ((float) lane + .5f), amp = each * .48f;
    juce::RectangleList<float> bars;
    bars.ensureStorageAllocated ((int) ((to - from) / px) + 2);
    const int c0 = two ? lane : 0, c1 = two ? lane + 1 : p.sides;
    for (float x = x0 + std::floor ((from - x0) / px) * px; x < to; x += px) {
      const double t = (x - x0) / view.at.pps, s0 = (k.offset + t) * p.rate, s1 = s0 + per * px;
      if (s0 >= (double) p.length) break;
      if (t < 0) continue;
      float lo = 1, hi = -1;
      for (int c = c0; c < c1; c++) {
        if (fine) {
          const double r = f->sound->rate / p.rate;
          const auto i0 = (int64_t) (s0 * r), i1 = std::min (f->sound->length, std::max (i0 + 2, (int64_t) std::ceil (s1 * r)));
          for (auto i = i0; i < i1; i++) if (const auto* piece = f->sound->at ((int) (i >> daw::Sound::BITS))) { const float v = piece->side (c)[i & (daw::Sound::SIZE - 1)]; lo = std::min (lo, v); hi = std::max (hi, v); }
        } else {
          const auto& side = p.side[c];
          for (auto i = (size_t) (s0 / step); i < std::min (side.size(), std::max ((size_t) (s0 / step) + 1, (size_t) std::ceil (s1 / step))); i++) { lo = std::min (lo, side[i].lo); hi = std::max (hi, side[i].hi); }
        }
      }
      if (hi < lo) lo = hi = 0;
      if (shaped) { const auto by = (float) shape.level (t); lo *= by; hi *= by; }
      hi = std::clamp (hi, -1.f, 1.f); lo = std::clamp (lo, -1.f, 1.f);
      bars.addWithoutMerging ({ x, mid - hi * amp - .4f, px, std::max (.8f, (hi - lo) * amp + .8f) });
    }
    g.fillRectList (bars);
  }
}

// ---------- the whole
Tracks::Tracks (Host& h) : ruler (*this, h), signs (*this, h), lanes (*this, h), tools (*this, h), moves (*this, h, left), host (h),
  wide ("Zoom horizontally", 2, 1500, [this] { return at.pps; }, [this] (double v) { zoom (v); }), high ("Zoom vertically", 34, 260, [this] { return (double) at.row; }, [this] (double v) { zoomRows (v); }) {
  auto& s = host.settings();
  at.pps = std::clamp (s.getDoubleValue ("pps", 40), 1., View::WIDEST); at.row = std::clamp (s.getIntValue ("row", 66), 34, 260); open = s.getBoolValue ("signs", true);
  addAndMakeVisible (left);
  for (juce::Component* c : std::initializer_list<juce::Component*> { &ruler, &signs, &lanes, &tools, &moves, &add, &noMute, &noSolo, &auto_, &wide, &high, &fit, &fold, &more, &down, &along, &line }) addAndMakeVisible (c);
  addChildComponent (example); addChildComponent (merge); addChildComponent (gather);
  noMute.weight = noSolo.weight = Weight::bold; noSolo.fill = SOLO; noSolo.fillInk = INK;
  fold.framed = more.framed = false; fold.iconSize = 15;
  auto_.onClick = [this] { showMoves (! moves.open()); };
  add.onClick = [this] { host.addTrack(); };
  fit.onClick = [this] { fitAll(); };
  for (auto* b : { &merge, &gather }) { b->setToggleState (true, juce::dontSendNotification); b->size = 12; }
  merge.onClick = [this] { if (sides) host.joinSides(); else host.consolidate(); };
  gather.onClick = [this] { host.routing().newBus (host.routing().several()); };
  fold.onClick = [this] { showSigns (! open); };
  more.onClick = [this] { auto& d = host.desk(); const auto m = d.song().bars(); const int bar = m.where (d.player.position()).bar; const double t = m.timeOf (bar);
    if (at.x (t) < 0 || at.x (t) > rows().getWidth() - 40) scrollTo (t * at.pps - 40, at.top);
    std::string id; for (const auto& x : d.song().meter) if (x.bar == bar) id = x.id;
    host.signature (id, bar, signs.localAreaToGlobal (juce::Rectangle<int> ((int) at.x (t), 0, 40, signs.getHeight()))); };
  example.ground = theme().ink; example.ink = theme().ground;
  example.onClick = [this] { host.openProject(); };
  const auto off_ = [this] (bool solo) {
    auto& d = host.desk();
    int n = 0;
    d.change ([&] (Step& x) { x.flag = solo ? Step::Flag::solo : Step::Flag::mute; }, [&] (Song& x) { for (auto* list : { &x.tracks, &x.buses }) for (auto& t : *list) {
      if (solo ? t->strip.solo : t->strip.mute) { (solo ? t.edit().strip.solo : t.edit().strip.mute) = false; n++; }
      for (const auto& id : drumStrips (*t)) if (auto* p = x.editDrum (id); p && p->value (solo ? "solo" : "mute", false)) { (*p)[solo ? "solo" : "mute"] = false; n++; }
    } });
    if (n) host.say (juce::String (n) + (solo ? n == 1 ? " solo is" : " solos are" : n == 1 ? " mute is" : " mutes are") + " off. Undo brings " + (n == 1 ? "it" : "them") + " back.");
  };
  noMute.onClick = [off_] { off_ (false); }; noSolo.onClick = [off_] { off_ (true); };
  down.addListener (this); along.addListener (this); down.setAutoHide (false); along.setAutoHide (false);
  sync();
}
Tracks::~Tracks() { auto& s = host.settings(); s.setValue ("pps", at.pps); s.setValue ("row", at.row); s.setValue ("signs", open); }

juce::Rectangle<int> Tracks::rows() const { return getLocalBounds().withTrimmedLeft (View::GUTTER).withTrimmedTop (above()).withTrimmedRight (12).withTrimmedBottom (12); }
std::vector<Tracks::Row> Tracks::plan() const {
  std::vector<Row> out;
  int y = 0, i = 0;
  for (const auto& t : host.desk().song().tracks) {
    out.push_back ({ i, {}, y, at.row }); y += at.row;
    if (unfolded (*t)) for (auto& d : drumStrips (*t)) { out.push_back ({ i, std::move (d), y, View::SLIM, Row::Kind::drum }); y += View::SLIM; }
    if (moves.open()) {
      for (size_t k = moves.rowsOf (t->id).size(); k-- > 0; y += Moves::HIGH) out.push_back ({ i, t->id, y, Moves::HIGH, Row::Kind::lane });
      out.push_back ({ i, t->id, y, Moves::MORE, Row::Kind::more }); y += Moves::MORE;
    }
    i++;
  }
  if (moves.open()) {
    y += Moves::BREAK;
    const auto last = [&] (const std::string& id) {
      out.push_back ({ -1, id, y, Moves::MORE, Row::Kind::more }); y += Moves::MORE;
      for (size_t k = moves.rowsOf (id).size(); k-- > 0; y += Moves::HIGH) out.push_back ({ -1, id, y, Moves::HIGH, Row::Kind::lane });
    };
    for (const auto& b : host.desk().song().buses) last (b->id);
    last ({});
  }
  return out;
}
int Tracks::rowsTall() const { const auto all = plan(); return all.empty() ? 0 : all.back().y + all.back().high; }
int Tracks::yOf (int track) const { const auto all = plan(); for (const auto& r : all) if (r.track == track) return r.y; int end = 0; for (const auto& r : all) if (r.track >= 0) end = r.y + r.high; return end; }
std::optional<Tracks::Row> Tracks::rowAt (int y) const { for (auto& r : plan()) if (y >= r.y && y < r.y + r.high) return r; return {}; }
void Tracks::placeHeads() {
  size_t t = 0, d = 0;
  for (const auto& r : plan()) {
    const juce::Rectangle<int> b (0, r.y - at.top, View::GUTTER, r.high);
    if (r.kind == Row::Kind::track) { if (t < heads.size()) heads[t++]->setBounds (b); } else if (r.kind == Row::Kind::drum && d < drums.size()) drums[d++]->setBounds (b);
  }
  moves.place();
}
double Tracks::position() const { return host.desk().player.position(); }
double Tracks::span() const { const auto& s = host.desk().song(); return std::max ({ s.end() + 30, s.loop.end + 5, 60., position() + 10, rows().getWidth() / at.pps }); }
double Tracks::snap (double t, const juce::ModifierKeys& m) const { return host.desk().snap && ! m.isCommandDown() && ! m.isCtrlDown() ? std::max (0., host.desk().song().bars().snap (t, 10 / at.pps)) : std::max (0., t); }

void Tracks::sync() {
  const auto& song = host.desk().song();
  const bool other = first || ! (seen == song) || seen.id != song.id || picks != host.desk().blocks();
  if (seen.id != song.id) { heads.clear(); drums.clear(); scrollTo (0, 0); }
  // a head for each track, in their order
  std::vector<std::unique_ptr<Head>> now;
  for (const auto& t : song.tracks) {
    const auto it = std::ranges::find_if (heads, [&] (const auto& h) { return h && h->id == t->id; });
    if (it != heads.end()) now.push_back (std::move (*it)); else { now.push_back (std::make_unique<Head> (*this, host, t->id)); left.addAndMakeVisible (*now.back()); }
  }
  heads = std::move (now);
  std::vector<std::unique_ptr<DrumHead>> slim;
  for (const auto& t : song.tracks) if (unfolded (*t)) for (const auto& id : drumStrips (*t)) {
    const auto it = std::ranges::find_if (drums, [&] (const auto& h) { return h && h->id == id; });
    if (it != drums.end()) slim.push_back (std::move (*it)); else { slim.push_back (std::make_unique<DrumHead> (*this, host, id)); left.addAndMakeVisible (*slim.back()); }
  }
  drums = std::move (slim);
  moves.sync();
  auto_.setToggleState (moves.open(), juce::dontSendNotification); auto_.name (moves.open() ? "Hide automation" : "Show automation");
  limits(); placeHeads();
  for (auto& h : heads) h->sync();
  for (auto& h : drums) h->sync();
  int mutes = 0, solos = 0;
  for (const auto* list : { &song.tracks, &song.buses }) for (const auto& t : *list) { mutes += t->strip.mute; solos += t->strip.solo; for (const auto& p : t->drums()) { mutes += p.value ("mute", false); solos += p.value ("solo", false); } }
  for (auto [b, n, name] : { std::tuple { &noMute, mutes, "mute" }, { &noSolo, solos, "solo" } }) { b->setEnabled (n > 0); b->setToggleState (n > 0, juce::dontSendNotification); b->name ("Turn off every " + juce::String (name) + (n ? ", " + juce::String (n) + " on" : juce::String())); }
  const auto many = host.routing().several();
  const bool marking = ! many.empty() && std::ranges::all_of (many, [&] (const auto& id) { return song.track (id) != nullptr; });
  sides = marking && many.size() == 2 && std::ranges::all_of (many, [&] (const auto& id) { return song.track (id)->type == "audio"; });
  for (auto* b : { &merge, &gather }) b->setVisible (marking);
  for (juce::Component* c : std::initializer_list<juce::Component*> { &wide, &high, &fit }) c->setVisible (! marking);
  repaint (0, 0, View::GUTTER, View::RULER);
  if (marking) { merge.setButtonText (sides ? juce::String ("Join as L and R") : "Consolidate " + str (count (many.size(), "track"))); gather.setButtonText ("Bus " + str (count (many.size(), "track"))); corner(); }
  example.setVisible (song.clips() == 0 && lanes.isVisible());
  seen = song; first = false; picks = host.desk().blocks();
  const bool loading = host.desk().loading();
  if (other || loading || reading) redraw();
  tools.sync();
  reading = loading;
  follow();
}
void Tracks::follow() {
  for (auto& h : heads) if (h->getBottom() > 0 && h->getY() < left.getHeight()) h->follow();
  for (auto& h : drums) if (h->getBottom() > 0 && h->getY() < left.getHeight()) h->follow();
  moves.follow();
  const auto& d = host.desk();
  if (const auto& on_ = host.take().track(); ! on_.empty() || ! taking.empty()) {
    if (const int i = d.song().place (on_.empty() ? taking : on_); i >= 0) lanes.repaint (0, yOf (i) - at.top, lanes.getWidth(), at.row);
    taking = on_;
  }
  const double x = at.x (position());
  const int wide_ = rows().getWidth();
  if (d.player.playing() && ! d.player.counting()) {
    if (wasIn && x > wide_) scrollTo (at.left + wide_ * .9, at.top); // turn the page
    else if (wasIn && x < 0) scrollTo (position() * at.pps - 24, at.top); // the loop went round
  }
  const double now = at.x (position());
  wasIn = now >= 0 && now <= wide_;
  placeLine();
}
void Tracks::placeLine() {
  const double x = at.x (position());
  line.setVisible (x >= -.5 && x <= rows().getWidth());
  line.setBounds (View::GUTTER + juce::roundToInt (x) - 9, 32, 17, std::max (0, (lanes.isVisible() ? getHeight() - 12 : above()) - 32));
}
void Tracks::Line::paint (juce::Graphics& g) {
  g.setColour (theme().playhead);
  g.fillRect (8, 0, 2, getHeight());
  juce::Path p; p.startNewSubPath (1.5f, 0); p.lineTo (16.5f, 0); p.lineTo (16.5f, 9.4f); p.lineTo (9, 17); p.lineTo (1.5f, 9.4f); p.closeSubPath();
  g.fillPath (p);
}
bool Tracks::Line::hitTest (int, int y) { return y < 17; }
void Tracks::Line::mouseDrag (const juce::MouseEvent& e) { const auto p = e.getEventRelativeTo (&view.ruler); view.nudge (e.getEventRelativeTo (&view).x); view.host.desk().scrub (view.at.time (p.position.x)); }
void Tracks::Line::mouseUp (const juce::MouseEvent&) { view.host.desk().endScrub(); }

void Tracks::limits() {
  const auto r = rows();
  const double all = span() * at.pps;
  at.left = std::clamp (at.left, 0., std::max (0., all - r.getWidth()));
  at.top = std::clamp (at.top, 0, std::max (0, rowsTall() + 40 - r.getHeight()));
  moving = true;
  along.setRangeLimits (0, std::max (all, (double) r.getWidth()), juce::dontSendNotification); along.setCurrentRange (at.left, r.getWidth(), juce::dontSendNotification);
  down.setRangeLimits (0, std::max (rowsTall() + 40, r.getHeight()), juce::dontSendNotification); down.setCurrentRange (at.top, r.getHeight(), juce::dontSendNotification);
  moving = false;
}
void Tracks::scrollBarMoved (juce::ScrollBar* b, double v) { if (moving) return; if (b == &along) scrollTo (v, at.top); else scrollTo (at.left, (int) v); }
void Tracks::scrollTo (double l, int t) {
  const auto was = at;
  at.left = l; at.top = t;
  limits();
  if (at.top != was.top) placeHeads();
  if (at.left != was.left) { ruler.repaint(); signs.repaint(); }
  if (at.left != was.left || at.top != was.top) { lanes.repaint(); tools.repaint(); }
  if (at.left != was.left) moves.redraw();
  placeLine();
}
void Tracks::nudge (int x) { if (x > getWidth() - 24) scrollTo (at.left + 24, at.top); else if (x < View::GUTTER + 12) scrollTo (at.left - 24, at.top); }
void Tracks::zoom (double pps, std::optional<double> x) {
  const double w = rows().getWidth();
  if (! x) { const double p = at.x (position()); x = p >= 0 && p <= w ? p : w / 2; }
  const double t = at.time (*x);
  at.pps = std::clamp (pps, 1., View::WIDEST);
  at.left = t * at.pps - *x;
  limits(); wide.sync(); redraw(); placeLine();
}
void Tracks::zoomRows (double row, std::optional<int> y) {
  const int from = y.value_or (rows().getHeight() / 2);
  const auto was = plan();
  const auto under = std::ranges::find_if (was, [&] (const Row& r) { return at.top + from >= r.y && at.top + from < r.y + r.high; });
  const double into = under != was.end() ? (double) (at.top + from - under->y) / under->high : 0;
  at.row = juce::roundToInt (std::clamp (row, 34., 260.));
  if (under != was.end()) { const auto r = plan()[(size_t) (under - was.begin())]; at.top = r.y + juce::roundToInt (into * r.high) - from; }
  limits(); placeHeads();
  high.sync(); lanes.repaint(); tools.repaint(); left.repaint();
}
void Tracks::fitAll() {
  const auto& s = host.desk().song();
  const int n = std::max (1, (int) s.tracks.size());
  zoomRows ((double) (rows().getHeight() - (rowsTall() - n * at.row)) / n);
  at.left = 0; at.top = 0;
  zoom (rows().getWidth() / std::max (s.end() * 1.04, 8.), 0.);
  scrollTo (0, 0);
}
void Tracks::reveal (const std::string& id) {
  const Place p (id);
  const int i = host.desk().song().place (p.track), h = rows().getHeight();
  for (const auto& r : plan()) if (r.track == i && r.kind == (p.drum.empty() ? Row::Kind::track : Row::Kind::drum) && (p.drum.empty() || r.strip == id)) { if (r.y < at.top) scrollTo (at.left, r.y); else if (r.y + r.high > at.top + h) scrollTo (at.left, r.y + r.high - h); return; }
}
void Tracks::rename (const std::string& id) { reveal (id); for (auto& h : heads) if (h->id == id) h->rename(); for (auto& h : drums) if (h->id == id) h->rename(); }
void Tracks::bring (int y, int tall) { y += at.top; const int h = rows().getHeight(); if (y < at.top) scrollTo (at.left, y); else if (y + tall > at.top + h) scrollTo (at.left, y + tall - h); }
void Tracks::showMoves (bool b) { moves.show (b); first = true; sync(); }
void Tracks::cover (juce::Component* c) { over_ = c; if (c) addChildComponent (*c); resized(); }
void Tracks::covered (bool b) {
  if (! over_ || over_->isVisible() == b) return;
  over_->setVisible (b);
  for (juce::Component* c : std::initializer_list<juce::Component*> { &lanes, &tools, &moves }) c->setVisible (! b);
  example.setVisible (! b && host.desk().song().clips() == 0);
  placeLine();
}
void Tracks::showSigns (bool b) { open = b; fold.name (b ? "Fold the project away" : "Show the project"); resized(); redraw(); }

void Tracks::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) {
  const auto p = e.getEventRelativeTo (this).position;
  const double dx = w.deltaX, dy = w.deltaY;
  if (e.mods.isCommandDown() || e.mods.isCtrlDown()) { zoom (at.pps * std::exp (dy * 2), std::max (0., (double) p.x - View::GUTTER)); return; }
  if (e.mods.isAltDown()) { if (std::abs (dy) >= std::abs (dx)) zoomRows (at.row * std::exp (dy * 1.5), (int) p.y - above()); else zoom (at.pps * std::exp (-dx * 2), std::max (0., (double) p.x - View::GUTTER)); return; }
  const bool side = e.mods.isShiftDown();
  scrollTo (at.left - (dx + (side ? dy : 0)) * 500, at.top - juce::roundToInt ((side ? 0 : dy) * 300));
}
void Tracks::mouseMagnify (const juce::MouseEvent& e, float k) { zoom (at.pps * k, std::max (0., (double) e.getEventRelativeTo (this).position.x - View::GUTTER)); }

void Tracks::dragTracks (int y, bool done) {
  const int n = (int) heads.size(), in = y - above() + at.top;
  int to = 0;
  for (int i = 0; i < n; i++) to += in > (yOf (i) + yOf (i + 1)) / 2; // an open group goes with its drums
  if (! done) { if (y < above() + 14) scrollTo (at.left, at.top - 8); else if (y > getHeight() - 26) scrollTo (at.left, at.top + 8); dropAt = yOf (to); repaint(); return; }
  dropAt = -1; repaint();
  auto& d = host.desk();
  auto ids = d.marked();
  std::erase_if (ids, [] (const auto& x) { return ! Place (x).drum.empty(); }); // single drums have their places in the group
  const auto who = ids.size() == 1 ? str (d.song().stripName (ids[0])) : str (count (ids.size(), "track"));
  if (d.change ([&] (Song& s) { moveTracks (s, ids, to); })) host.say ("Moved " + who + ". Undo puts " + (ids.size() == 1 ? "it" : "them") + " back.");
}
void Tracks::dragDrum (const std::string& strip, int y, bool done) {
  const auto peers = peersOf (host.desk().song(), strip);
  const int in = y - above() + at.top;
  int to = 0, was = 0, n = 0;
  dropAt = -1;
  for (const auto& r : plan()) if (r.kind == Row::Kind::drum && std::ranges::find (peers, r.strip) != peers.end()) {
    const bool past = in > r.y + r.high / 2;
    if (r.strip == strip) was = n;
    if (! n) dropAt = r.y;
    if (past) { to = n + 1; dropAt = r.y + r.high; }
    n++;
  }
  if (! done) { if (y < above() + 14) scrollTo (at.left, at.top - 8); else if (y > getHeight() - 26) scrollTo (at.left, at.top + 8); repaint(); return; }
  dropAt = -1; repaint();
  if (to > was) to--;
  if (to != was) host.routing().place (strip, to);
}
void Tracks::filesDropped (const juce::StringArray& f, int x, int y) {
  over = false; repaint();
  const auto* t = lanes.trackAt (y - above());
  if (dropped) dropped (f, t ? t->id : std::string(), t && x > View::GUTTER ? snap (at.time (x - View::GUTTER), {}) : 0);
}

void Tracks::resized() {
  auto r = getLocalBounds();
  auto top = r.removeFromTop (View::RULER);
  auto corner_ = top.removeFromLeft (View::GUTTER).reduced (7, 0);
  ruler.setBounds (top);
  const auto place = [&] (juce::Component& c, int w, int h = 26) { c.setBounds (corner_.removeFromLeft (w).withSizeKeepingCentre (w, h)); corner_.removeFromLeft (5); };
  place (add, 33); place (noMute, 27); place (noSolo, 27); place (auto_, 33);
  marks = corner_;
  auto right = corner_;
  fit.setBounds (right.removeFromRight (33).withSizeKeepingCentre (33, 26)); right.removeFromRight (7);
  high.setBounds (right.removeFromRight (60).withSizeKeepingCentre (60, 18)); right.removeFromRight (16);
  right.removeFromRight (7);
  wide.setBounds (right.removeFromRight (60).withSizeKeepingCentre (60, 18));
  auto line_ = r.removeFromTop (31);
  auto name = line_.removeFromLeft (View::GUTTER);
  fold.setBounds (name.withWidth (26).withTrimmedLeft (6)); more.setBounds (name.withLeft (name.getRight() - 34).withTrimmedRight (8)); more.setVisible (open);
  signs.setBounds (line_);
  along.setBounds (r.removeFromBottom (12).withTrimmedLeft (View::GUTTER).withTrimmedRight (12));
  down.setBounds (r.removeFromRight (12));
  left.setBounds (r.removeFromLeft (View::GUTTER));
  lanes.setBounds (r); tools.setBounds (r); moves.setBounds (r); moves.place(); if (over_) over_->setBounds (r);
  example.setBounds (lanes.getBounds().withSizeKeepingCentre (158, 31).translated (0, 16));
  corner(); limits(); placeLine(); wide.sync(); high.sync();
}
void Tracks::corner() {
  auto r = marks;
  for (auto* b : { &gather, &merge }) { const int w = (int) std::ceil (textWidth (font (12), b->getButtonText())) + 16; b->setBounds (r.removeFromRight (w).withSizeKeepingCentre (w, 26)); r.removeFromRight (5); }
}
void Tracks::paint (juce::Graphics& g) {
  const auto& t = theme();
  g.fillAll (t.ground);
  g.setColour (t.line);
  g.fillRect (View::GUTTER - 1, 0, 1, getHeight()); g.fillRect (0, View::RULER - 1, View::GUTTER, 1); g.fillRect (0, above() - 1, View::GUTTER, 1); g.fillRect (0, getHeight() - 12, getWidth(), 1);
  // the small pictures beside the sliders
  if (wide.isVisible()) for (const auto& [icon, z] : { std::pair { Icon::wide, &wide }, { Icon::high, &high } }) drawIcon (g, icon, juce::Rectangle<int> (z->getX() - 16, z->getY() + 2, 14, 14).toFloat(), t.ink);
  const int y = View::RULER;
  g.setColour (t.ink); g.setFont (font (13, Weight::bold)); g.drawText ("Project", 31, y, 60, 30, juce::Justification::centredLeft, false);
  const auto& m = host.desk().song().meter;
  const int n = (int) m.size() - 1;
  g.setColour (t.soft); g.setFont (font());
  g.drawText (open ? juce::String ("Time signature") : signText (m.front()) + (n ? ", then " + juce::String (n) + (n == 1 ? " change" : " changes") : juce::String (" throughout")), 31 + (int) textWidth (font (13, Weight::bold), "Project") + 12, y, 200, 30, juce::Justification::centredLeft, true);
  if (host.desk().song().tracks.empty()) { g.setColour (t.soft); g.drawText ("There are no tracks yet. Press + to add one.", View::GUTTER / 2 - 150, above() + 16, 300, 20, juce::Justification::centred, true); }
}

void Tracks::paintOverChildren (juce::Graphics& g) {
  g.setColour (theme().ink);
  if (dropAt >= 0) g.fillRect (0, above() + dropAt - at.top - 2, View::GUTTER, 3);
  if (over) g.drawRect (getLocalBounds().reduced (4), 3);
}
void Tracks::lookAndFeelChanged() { example.ground = theme().ink; example.ink = theme().ground; first = true; for (auto& h : heads) h->lookAndFeelChanged(); for (auto& h : drums) h->repaint(); redraw(); }

} // namespace ui
