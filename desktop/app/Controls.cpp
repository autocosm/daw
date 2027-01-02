#include "Controls.h"

#include <map>

#include <cmath>
#include <numbers>

namespace ui {

namespace {
  constexpr float LINE = 1.5f;
  constexpr double PI = std::numbers::pi;
  /* The dial goes over 270 degrees. JUCE counts angles from the top. */
  float turn (double x) { return (float) ((x * 270 - 135) * PI / 180); }
  void arc (juce::Graphics& g, juce::Rectangle<float> face, double from, double to, Colour c, float thick = 4, bool dashed = false) {
    if (from > to) std::swap (from, to);
    if (to - from < .002) return;
    juce::Path p;
    const float r = face.getWidth() * 23 / 56;
    p.addCentredArc (face.getCentreX(), face.getCentreY(), r, r, 0, turn (from), turn (to), true);
    const float w = face.getWidth() * thick / 56;
    juce::PathStrokeType s (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    if (dashed) { const float d[] { w * .75f, w * 1.5f }; s.createDashedStroke (p, p, d, 2); g.setColour (c); g.fillPath (p); return; }
    g.setColour (c); g.strokePath (p, s);
  }
}

juce::String plain (double v) { return juce::String (v, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd ("."); }
juce::String str (const std::string& s) { return juce::String::fromUTF8 (s.data(), (int) s.size()); }

// ---------- buttons
void Press::paintButton (juce::Graphics& g, bool over, bool down) {
  const auto r = getLocalBounds().toFloat().reduced (LINE / 2);
  const bool lit = getToggleState(), can = isEnabled() || faint;
  const auto c = findColour (on, true);
  const bool l = isConnectedOnLeft(), t = isConnectedOnRight();
  juce::Path shape;
  shape.addRoundedRectangle (r.getX() - (l ? LINE / 2 : 0), r.getY(), r.getWidth() + (l ? LINE / 2 : 0) + (t ? LINE / 2 : 0), r.getHeight(), round, round, ! l, ! t, ! l, ! t);
  const auto ground_ = lit ? (fill.isTransparent() ? c : fill) : ground;
  if (! ground_.isTransparent()) { g.setColour (ground_.withMultipliedAlpha (can ? 1.f : .5f)); g.fillPath (shape); }
  if (isEnabled() && (over || down) && ! lit) { g.setColour (c.withMultipliedAlpha (down ? .2f : .09f)); g.fillPath (shape); }
  if (framed) { g.setColour (lit && fill.isTransparent() ? c : lit ? fill : findColour (edge, true).withMultipliedAlpha (can ? 1.f : .6f)); g.strokePath (shape, juce::PathStrokeType (LINE)); }
  auto words = lit ? (fillInk.isTransparent() ? findColour (off, true) : fillInk) : ink.isTransparent() ? c : ink;
  if (! isEnabled()) words = faint ? theme().faint : words.withMultipliedAlpha (.4f);
  if (icon != Icon::none && prefix.isNotEmpty()) {
    const auto f = font (11);
    const float w = textWidth (f, prefix);
    auto both = r.withSizeKeepingCentre (w + 4 + iconSize, iconSize);
    g.setColour (words); g.setFont (f); g.drawText (prefix, both.removeFromLeft (w + 2), juce::Justification::centredLeft, false);
    drawIcon (g, icon, both.removeFromRight (iconSize), words);
  } else if (icon != Icon::none) {
    const juce::Graphics::ScopedSaveState state (g);
    if (turn != 0) g.addTransform (juce::AffineTransform::rotation (turn, r.getCentreX(), r.getCentreY()));
    drawIcon (g, icon, r.withSizeKeepingCentre (iconSize, iconSize), words);
  }
  else {
    g.setColour (words); g.setFont (font (size, weight));
    g.drawFittedText (getButtonText(), getLocalBounds().reduced (3, 1), juce::Justification::centred, 1, .85f);
  }
  if (hasKeyboardFocus (true)) { g.setColour (lit ? findColour (off, true) : c); g.drawRoundedRectangle (r.reduced (3), std::max (1.f, round - 3), 1.2f); }
}
void join (std::initializer_list<juce::Button*> all, juce::Rectangle<int> r, std::initializer_list<int> widths) {
  const int n = (int) all.size();
  int i = 0;
  auto w = widths.begin();
  for (auto* b : all) {
    b->setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < n - 1 ? juce::Button::ConnectedOnRight : 0));
    b->setBounds (w != widths.end() ? r.removeFromLeft (*w++) : r.removeFromLeft (r.getWidth() / (n - i)));
    i++;
  }
}

// ---------- knobs
Knob::Knob (daw::edit::Dial d, Handle h) : what (std::move (d)), handle (std::move (h)) { setTitle (str (what.label)); setWantsKeyboardFocus (true); setMouseClickGrabsKeyboardFocus (false); }
void Knob::sync() { if (const double v = handle.get(); v != shown) { shown = v; repaint(); if (auto* a = getAccessibilityHandler()) a->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged); } }
juce::Rectangle<int> Knob::face() const { return getLocalBounds().removeFromTop (dial).withSizeKeepingCentre (dial, dial); }
juce::Rectangle<int> Knob::words() const { return getLocalBounds().withTrimmedTop (dial + (title ? (int) (size * 1.2f) : 0)).withHeight ((int) (size * 1.35f)); }
void Knob::paint (juce::Graphics& g) {
  const auto f = face().toFloat();
  const auto ink = findColour (on, true);
  const double v = shown < -1e8 ? handle.get() : shown, x = what.position (v);
  const float k = f.getWidth() / 56, thick = plain ? 8 : 4;
  arc (g, f, 0, 1, findColour (edge, true).withMultipliedAlpha (findColour (edge, true) == ink ? .2f : 1.f), thick);
  arc (g, f, what.bipolar ? what.position (0) : 0, x, ink, thick);
  g.setColour (ink); if (! plain) g.fillEllipse (f.withSizeKeepingCentre (34 * k, 34 * k));
  const auto c = f.getCentre();
  if (letter.isNotEmpty()) { g.setColour (plain ? ink : findColour (off, true)); g.setFont (font (9.5f, Weight::bold)); g.drawText (letter, plain ? f : f.translated (0, 3.5f * k), juce::Justification::centred, false); }
  if (letter.isEmpty() || ! plain) {
    juce::Path hand; hand.startNewSubPath (0, -15 * k); hand.lineTo (0, (letter.isEmpty() ? plain ? -2 : -7 : -12) * k);
    g.setColour (findColour (plain ? on : off, true)); g.strokePath (hand, juce::PathStrokeType ((plain ? 8.f : 3.5f) * k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::rotation (turn (x)).translated (c.x, c.y));
  }
  if (hasKeyboardFocus (false)) { g.setColour (ink); g.drawEllipse (f.reduced (.6f), 1.2f); }
  g.setColour (ink);
  if (title) { g.setFont (font (size)); g.drawFittedText (str (what.shorter.empty() ? what.label : what.shorter), getLocalBounds().withTrimmedTop (dial).withHeight ((int) (size * 1.3f)), juce::Justification::centred, 1, .8f); }
  if (! typing.busy() && ! plain) { g.setFont (font (size, Weight::bold)); g.drawFittedText (str (what.say (v)), words(), juce::Justification::centred, 1, .75f); }
}
void Knob::put (double v) { if (v != handle.get()) { handle.set (v); sync(); } }
void Knob::mouseDown (const juce::MouseEvent& e) {
  if (e.mods.isPopupMenu() || ! face().contains (e.getPosition())) return;
  if (handle.locked && handle.locked()) { if (handle.refused) handle.refused(); return; }
  turning = true; place = what.position (handle.get()); last = e.position;
}
void Knob::mouseDrag (const juce::MouseEvent& e) {
  if (! turning) return;
  place = std::clamp (place + (last.y - e.position.y + e.position.x - last.x) / (e.mods.isShiftDown() ? 1200. : 180.), 0., 1.);
  last = e.position;
  put (what.value (place));
}
void Knob::mouseUp (const juce::MouseEvent&) { turning = false; }
void Knob::mouseDoubleClick (const juce::MouseEvent& e) {
  if (handle.locked && handle.locked()) return;
  if (face().contains (e.getPosition())) { turning = false; put (what.standard); return; }
  if (! plain && words().expanded (0, 2).contains (e.getPosition()) && what.unit != "note") typing.open (*this, words().expanded (0, 2).withWidth (getWidth()).withX (0), size, what, handle.get(), [this] (double v) { put (v); });
}
bool Knob::keyPressed (const juce::KeyPress& k) {
  if (handle.locked && handle.locked()) return false;
  const auto v = stepped (what, handle.get(), k);
  if (v) put (*v);
  return v.has_value();
}
std::unique_ptr<juce::AccessibilityHandler> Knob::createAccessibilityHandler() { return asSlider (*this, what, handle, [this] (double v) { put (v); }); }

void Typing::open (juce::Component& owner, juce::Rectangle<int> r, float size, const daw::edit::Dial& what, double now, std::function<void (double)> put) {
  box = std::make_unique<juce::TextEditor>();
  auto& t = *box;
  owner.addAndMakeVisible (t);
  t.setBounds (r);
  t.setFont (font (size, Weight::bold)); t.setJustification (juce::Justification::centred); t.setBorder ({ 0, 1, 0, 1 }); t.setIndents (1, 1);
  t.setColour (well, WHITE); t.setColour (on, INK); t.setColour (edge, INK); t.setColour (juce::TextEditor::textColourId, INK); t.setColour (juce::CaretComponent::caretColourId, INK); t.setColour (juce::TextEditor::highlightedTextColourId, INK);
  t.setText (str (what.say (now)), false); t.selectAll();
  const auto end = [this, &owner, what, put = std::move (put)] (bool keep) {
    if (! box) return;
    const auto text = box->getText().toStdString();
    juce::MessageManager::callAsync ([gone = std::shared_ptr<juce::TextEditor> (box.release())] {}); // it is still at work
    if (keep) if (const auto v = what.read (text)) put (*v);
    owner.repaint();
  };
  t.onReturnKey = [end] { end (true); }; t.onFocusLost = [end] { end (true); }; t.onEscapeKey = [end] { end (false); };
  t.grabKeyboardFocus();
  owner.repaint();
}
std::optional<double> stepped (const daw::edit::Dial& what, double v, const juce::KeyPress& k) {
  if (k.getModifiers().isCommandDown()) return {};
  const int c = k.getKeyCode();
  const int by = c == juce::KeyPress::upKey || c == juce::KeyPress::rightKey ? 1 : c == juce::KeyPress::downKey || c == juce::KeyPress::leftKey ? -1 : c == juce::KeyPress::pageUpKey ? 10 : c == juce::KeyPress::pageDownKey ? -10 : 0;
  if (by) return what.step > 0 ? std::clamp (v + by * what.step, what.min, what.max) : what.value (what.position (v) + by * .02);
  if (c == juce::KeyPress::homeKey) return what.min;
  if (c == juce::KeyPress::endKey) return what.max;
  return {};
}
std::unique_ptr<juce::AccessibilityHandler> asSlider (juce::Component& c, const daw::edit::Dial& d, const Handle& h, std::function<void (double)> put) {
  struct Value : juce::AccessibilityValueInterface {
    Value (const daw::edit::Dial& d_, const Handle& h_, std::function<void (double)> p) : what (d_), handle (h_), put_ (std::move (p)) {}
    bool isReadOnly() const override { return handle.locked && handle.locked(); }
    double getCurrentValue() const override { return handle.get(); }
    void setValue (double v) override { put_ (std::clamp (v, what.min, what.max)); }
    juce::String getCurrentValueAsString() const override { return str (what.say (handle.get())); }
    void setValueAsString (const juce::String& s) override { if (const auto v = what.read (s.toStdString())) put_ (*v); }
    AccessibleValueRange getRange() const override { return { { what.min, what.max }, what.step > 0 ? what.step : (what.max - what.min) / 100 }; }
    const daw::edit::Dial& what; const Handle& handle;
    std::function<void (double)> put_;
  };
  return std::make_unique<juce::AccessibilityHandler> (c, juce::AccessibilityRole::slider, juce::AccessibilityActions(), juce::AccessibilityHandler::Interfaces { std::make_unique<Value> (d, h, std::move (put)) });
}

// ---------- faders
Fader::Fader (daw::edit::Dial d, Handle h) : what (std::move (d)), handle (std::move (h)) { setTitle (str (what.label)); setWantsKeyboardFocus (true); setMouseClickGrabsKeyboardFocus (false); setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
void Fader::paint (juce::Graphics& g) {
  const float w = (float) getWidth(), h = (float) getHeight();
  g.setColour (INK); g.fillRoundedRectangle (w / 2 - 2, CAP / 2.f - 4, 4, h - CAP + 8, 2);
  const juce::Rectangle<float> cap (2, (1 - (float) what.position (shown < -1e8 ? handle.get() : shown)) * (h - CAP), w - 4, CAP);
  juce::Path shape; shape.addRoundedRectangle (cap, 5);
  juce::DropShadow (juce::Colours::black.withAlpha (.4f), 5, { 0, 3 }).drawForPath (g, shape);
  g.setColour (INK); g.fillPath (shape);
  g.setColour (Colour (0xff4a4756)); for (const float y : { 7.f, 11.f, 18.f, 22.f }) g.fillRect (cap.getX(), cap.getY() + y, cap.getWidth(), 1.f);
  g.setColour (WHITE); g.fillRect (cap.getX(), cap.getY() + 13.5f, cap.getWidth(), 3.f);
  if (hasKeyboardFocus (false)) { g.setColour (findColour (on, true)); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (.75f), 5, 1.5f); }
}
void Fader::mouseDown (const juce::MouseEvent& e) {
  if (e.mods.isPopupMenu()) return;
  if (handle.locked && handle.locked()) { if (handle.refused) handle.refused(); return; }
  held = true; last = e.position.y; place = what.position (handle.get());
}
void Fader::mouseDrag (const juce::MouseEvent& e) {
  if (! held) return;
  place += (last - e.position.y) / (float) std::max (40, getHeight() - CAP) * (e.mods.isShiftDown() ? .15 : 1); // the cap waits at an end until the mouse comes back
  last = e.position.y;
  put (what.value (place));
}
bool Fader::keyPressed (const juce::KeyPress& k) {
  if (handle.locked && handle.locked()) return false;
  const auto v = stepped (what, handle.get(), k);
  if (v) put (*v);
  return v.has_value();
}
void Readout::mouseDoubleClick (const juce::MouseEvent&) {
  if (handle.locked && handle.locked()) { if (handle.refused) handle.refused(); return; }
  typing.open (*this, getLocalBounds(), size, what, handle.get(), [this] (double v) { if (v != handle.get()) { handle.set (v); sync(); } });
}

void Opener::paintButton (juce::Graphics& g, bool over, bool down) {
  const auto r = getLocalBounds().toFloat().reduced (LINE / 2);
  const auto c = findColour (on, true).withMultipliedAlpha (isEnabled() ? 1.f : .5f);
  if (strong) { g.setColour (findColour (well, true)); g.fillRoundedRectangle (r, 4); }
  if (isEnabled() && (over || down)) { g.setColour (c.withMultipliedAlpha (down ? .2f : .1f)); g.fillRoundedRectangle (r, 4); }
  g.setColour (hasKeyboardFocus (true) || strong ? c : c.withMultipliedAlpha (.36f)); g.drawRoundedRectangle (r, 4, LINE);
  auto t = getLocalBounds().reduced (5, 0);
  g.setColour (c);
  if (arrow) { juce::Path p; const auto a = t.removeFromRight (9).toFloat().getCentre(); p.addTriangle (a.x - 3.5f, a.y - 2, a.x + 3.5f, a.y - 2, a.x, a.y + 2.5f); g.fillPath (p); }
  g.setFont (font (11.5f, Weight::bold)); g.drawText (getButtonText(), t, juce::Justification::centredLeft, true);
}

// ---------- the pan of two sides
juce::Rectangle<float> SidesKnob::face() const { return getLocalBounds().removeFromTop (dial).withSizeKeepingCentre (dial, dial).toFloat().translated (0, 1); }
juce::Point<float> SidesKnob::spot (double v) const { const auto f = face(); return f.getCentre().getPointOnCircumference (f.getWidth() * 23 / 56, (float) (v * 135 * PI / 180)); }
int SidesKnob::hit (juce::Point<float> p) const {
  const auto [l, r] = get();
  if (spot (r).getDistanceFrom (p) < 8.5f) return 2; // it lies over the other
  return spot (l).getDistanceFrom (p) < 8.5f ? 1 : 0;
}
double SidesKnob::angle (juce::Point<float> p) const { const auto c = face().getCentre(); return std::atan2 (p.y - c.y, p.x - c.x) * 180 / PI; }
void SidesKnob::sync() { if (const auto now = get(); now != shown) { shown = now; repaint(); } }
void SidesKnob::paint (juce::Graphics& g) {
  const auto f = face();
  const auto [l, r] = get();
  const auto ink = findColour (on, true), other = findColour (off, true);
  arc (g, f, 0, 1, findColour (edge, true).withMultipliedAlpha (findColour (edge, true) == ink ? .2f : 1.f));
  arc (g, f, (l + 1) / 2, (r + 1) / 2, ink, 4, l > r);
  g.setColour (ink); g.fillEllipse (f.withSizeKeepingCentre (f.getWidth() * 30 / 56, f.getWidth() * 30 / 56));
  const auto node = [&] (double v, const char* name, bool full) {
    const auto b = juce::Rectangle<float> (dial > 30 ? 13.f : 8.f, dial > 30 ? 13.f : 8.f).withCentre (spot (v));
    g.setColour (full ? ink : other); g.fillEllipse (b); g.setColour (ink); g.drawEllipse (b, dial > 30 ? LINE : 1.2f);
    if (dial > 30) { g.setColour (full ? other : ink); g.setFont (font (9.5f, Weight::bold)); g.drawText (name, b, juce::Justification::centred, false); }
  };
  node (l, "L", false); node (r, "R", true);
  g.setColour (ink);
  if (getHeight() < dial + 8) return; // there is no room for words
  if (title) { g.setFont (font (size)); g.drawText ("Pan", getLocalBounds().withTrimmedTop (dial - 3).withHeight ((int) (size * 1.3f)), juce::Justification::centred, false); }
  const auto say = [] (double v) { return std::abs (v) < .005 ? juce::String ("C") : juce::String (juce::roundToInt (std::abs (v) * 100)) + (v < 0 ? "L" : "R"); };
  g.setFont (font (size, Weight::bold));
  g.drawFittedText (say (l) + " " + say (r), getLocalBounds().withTrimmedTop (dial - 3 + (title ? (int) (size * 1.2f) : 0)).withHeight ((int) (size * 1.35f)), juce::Justification::centred, 1, .75f);
}
void SidesKnob::mouseDown (const juce::MouseEvent& e) {
  if (e.mods.isPopupMenu() || ! face().expanded (4).contains (e.position)) return;
  if (locked && locked()) { if (refused) refused(); return; }
  const auto [l, r] = get();
  key = hit (e.position); held = true;
  either = key && std::abs (l - r) < .1;
  at = angle (e.position); value = key == 1 ? l : r; last = e.position;
}
void SidesKnob::mouseDrag (const juce::MouseEvent& e) {
  if (! held) return;
  const double fine = e.mods.isShiftDown() ? .15 : 1;
  const auto snap = [] (double v) { v = std::clamp (v, -1., 1.); return std::abs (v) < .012 ? 0 : std::round (v * 1000) / 1000; };
  auto [l, r] = get();
  if (! key) {
    double d = (last.y - e.position.y + e.position.x - last.x) / 110 * fine;
    last = e.position;
    d = std::clamp (d, -1 - std::min (l, r), 1 - std::max (l, r));
    set (snap (l + d), snap (r + d)); sync();
    return;
  }
  const double a = angle (e.position);
  const double by = std::fmod (a - at + 540, 360) - 180; // the short way round
  if (either) { // both are in one place: the direction picks which one leaves
    if (std::abs (by) < 4) return;
    key = by < 0 ? 1 : 2; either = false; value = key == 1 ? l : r;
  }
  at = a;
  value += by / 135 * fine; // so that the node waits at an end until the pointer returns
  if (key == 1) l = snap (value); else r = snap (value);
  set (l, r); sync();
}
void SidesKnob::mouseDoubleClick (const juce::MouseEvent& e) {
  if ((locked && locked()) || ! face().expanded (4).contains (e.position)) return;
  const auto [l, r] = get();
  const int h = hit (e.position);
  held = false;
  set (h == 2 ? l : -1, h == 1 ? r : 1); sync();
}

// ---------- zoom
double ZoomSlider::place() const { return std::log (std::clamp (value(), least, most) / least) / std::log (most / least); }
static void drawSlider (juce::Graphics& g, const juce::Component& c, double place, bool middle = false) {
  const auto r = c.getLocalBounds().toFloat().reduced (7, 0);
  const float mid = r.getCentreY(), x = r.getX() + (float) place * r.getWidth();
  const auto ink = c.findColour (on, true);
  g.setColour (c.findColour (edge, true)); g.drawRoundedRectangle (r.getX() - 6, mid - 3.5f, r.getWidth() + 12, 7, 3.5f, 1);
  g.setColour (ink); if (middle) g.fillRect (std::min (x, r.getCentreX()), mid - 3.5f, std::abs (x - r.getCentreX()), 7.f); else g.fillRoundedRectangle (r.getX() - 6, mid - 3.5f, x - r.getX() + 6, 7, 3.5f); g.fillEllipse (x - 7, mid - 7, 14, 14);
}
void ZoomSlider::paint (juce::Graphics& g) { drawSlider (g, *this, place()); }
void Slide::paint (juce::Graphics& g) { drawSlider (g, *this, std::clamp ((value() - least) / (most - least), 0., 1.), middle); }
void Slide::mouseDrag (const juce::MouseEvent& e) { if (held) { change (least + (most - least) * std::clamp ((e.position.x - 7) / (getWidth() - 14.), 0., 1.)); sync(); } }
void ZoomSlider::mouseDrag (const juce::MouseEvent& e) { change (least * std::pow (most / least, std::clamp ((e.position.x - 7) / (getWidth() - 14.), 0., 1.))); sync(); }

// ---------- fields
void NameField::rename() {
  if (box) return;
  box = std::make_unique<juce::TextEditor>();
  addAndMakeVisible (*box);
  box->setBounds (getLocalBounds()); box->setFont (font (size, Weight::bold)); box->setInputRestrictions (40); box->setBorder ({ 0, 1, 0, 1 }); box->setIndents (3, 2); box->setTitle (getTitle());
  if (tape) { box->setColour (well, WHITE); box->setColour (on, INK); box->setColour (edge, INK); box->setColour (juce::TextEditor::textColourId, INK); box->setColour (juce::CaretComponent::caretColourId, INK); box->setColour (juce::TextEditor::highlightedTextColourId, INK); }
  box->setText (value(), false); box->selectAll();
  box->onReturnKey = [this] { end (true); }; box->onFocusLost = [this] { end (true); }; box->onEscapeKey = [this] { end (false); };
  box->grabKeyboardFocus();
}
void NameField::end (bool keep) {
  if (! box) return;
  const auto text = box->getText().trim();
  juce::MessageManager::callAsync ([gone = std::shared_ptr<juce::TextEditor> (box.release())] {});
  if (keep && text.isNotEmpty() && text != value()) change (text);
  sync(); repaint();
}
void NameField::paint (juce::Graphics& g) {
  if (box) return;
  if (tape) {
    g.setColour (Colour (0xfffbf7ea)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 2);
    g.setColour (INK); g.setFont (font (size, Weight::bold)); g.drawText (value(), getLocalBounds().reduced (3, 0), juce::Justification::centred, true);
    return;
  }
  g.setColour (findColour (on, true)); g.setFont (font (size, Weight::bold));
  g.drawText (value(), getLocalBounds().withTrimmedLeft (4), juce::Justification::centredLeft, true);
}

NumberField::NumberField (const juce::String& name, double min, double max, std::function<double()> get, std::function<void (double)> set) : juce::TextEditor (name), least (min), most (max), value (std::move (get)), change (std::move (set)) {
  setTitle (name); setSelectAllWhenFocused (true); setBorder ({ 0, 1, 0, 1 }); setIndents (6, 5); setInputRestrictions (8, "0123456789.,");
  onReturnKey = [this] { take(); if (auto* p = getParentComponent()) p->grabKeyboardFocus(); giveAwayKeyboardFocus(); };
  onFocusLost = [this] { take(); };
  onEscapeKey = [this] { setText (plain (value()), false); giveAwayKeyboardFocus(); };
  lookAndFeelChanged();
}
void NumberField::lookAndFeelChanged() { applyFontToAllText (font (size, Weight::bold)); applyColourToAllText (findColour (on, true)); juce::TextEditor::lookAndFeelChanged(); }
void NumberField::take() { const double v = getText().replaceCharacter (',', '.').getDoubleValue(); if (v > 0 && std::abs (v - value()) > 1e-9) change (std::clamp (std::round (v * 100) / 100, least, most)); sync(); }
void NumberField::sync() { if (hasKeyboardFocus (true)) return; if (const auto t = plain (value()); t != getText()) setText (t, false); }
bool NumberField::keyPressed (const juce::KeyPress& k) {
  const int by = k.getKeyCode() == juce::KeyPress::upKey ? 1 : k.getKeyCode() == juce::KeyPress::downKey ? -1 : 0;
  if (! by) return juce::TextEditor::keyPressed (k);
  take(); change (std::clamp (value() + by, least, most)); setText (plain (value()), false);
  return true;
}

Choice::Choice (const juce::String& name, const juce::StringArray& options, std::function<void (int)> chosen) : juce::ComboBox (name) {
  setTitle (name); addItemList (options, 1); setMouseClickGrabsKeyboardFocus (false);
  onChange = [this, chosen] { chosen (getSelectedItemIndex()); };
}

OneOf::OneOf (const juce::String& name, const juce::StringArray& options, std::function<int()> get, std::function<void (int)> set, int most) : value (std::move (get)), label (name) {
  setTitle (name);
  const auto f = font (12.5f);
  before = label.isEmpty() ? 0 : (int) textWidth (font (12), label) + 8;
  int all = 0, widest = 0;
  for (const auto& o : options) { const int w = std::max (28, (int) textWidth (f, o) + 16); widths.push_back (w); all += w; widest = std::max (widest, w); }
  if (all <= most && (options.size() < 8 || most > 1000)) {
    natural = before + all;
    for (int i = 0; i < options.size(); i++) {
      auto* b = buttons.add (new Press (options[i]));
      b->size = 12.5f; b->round = 6; b->name (label + ": " + options[i]);
      b->onClick = [set, i] { set (i); };
      addAndMakeVisible (b);
    }
  } else {
    widths.clear(); natural = before + std::clamp (widest + 18, 80, 220);
    list = std::make_unique<Choice> (name, options, set);
    addAndMakeVisible (*list);
  }
  sync();
}
void OneOf::sync() {
  const int now = value();
  for (int i = 0; i < buttons.size(); i++) buttons[i]->setToggleState (i == now, juce::dontSendNotification);
  if (list && list->getSelectedItemIndex() != now) list->setSelectedItemIndex (now, juce::dontSendNotification);
}
/* The line of each wave, on a grid of 44 by 28: SHAPE_PATHS in src/controls.js. */
static const std::map<std::string, const char*>& wavePaths() {
  static const std::map<std::string, const char*> all {
    { "sine", "M2 14C8 -4 16 -4 22 14S36 32 42 14" }, { "triangle", "M2 14L12 3L32 25L42 14" }, { "sawtooth", "M2 25L22 3V25L42 3V25" }, { "ramp", "M2 3V25L2 3L22 25V3L42 25" },
    { "square", "M2 25V3H22V25H42V3" }, { "pulse", "M2 25V3H10V25H22V3H30V25H42" }, { "steps", "M2 20H9V6H17V15H25V3H33V24H42" },
    { "white", "M2 14L4 5L6 21L8 9L10 24L12 3L14 17L16 6L18 25L20 11L22 20L24 4L26 23L28 8L30 18L32 3L34 24L36 10L38 20L40 7L42 14" }, { "pink", "M2 16L6 11L9 14L12 6L16 9L19 4L23 13L26 11L30 21L33 18L36 24L39 17L42 19" } };
  return all;
}
struct OneOf::Wave : Press {
  Wave (const juce::String& words, const std::string& kind, bool l) : Press (words), large (l) { path = juce::Drawable::parseSVGPath (wavePaths().at (kind)); setButtonText (large ? words : juce::String()); }
  void paintButton (juce::Graphics& g, bool over, bool down) override {
    const auto said = getButtonText(); setButtonText ({});
    Press::paintButton (g, over, down);
    setButtonText (said);
    auto r = getLocalBounds().toFloat();
    g.setColour (findColour (getToggleState() ? off : on, true));
    if (large) { g.setFont (font (11.5f)); g.drawText (said, r.removeFromBottom (19).withTrimmedBottom (4), juce::Justification::centred, false); r.removeFromTop (5); }
    const float s = large ? .72f : .48f;
    auto p = path; p.applyTransform (juce::AffineTransform::translation (-22, -14).scaled (s).translated (r.getCentreX(), r.getCentreY()));
    g.strokePath (p, juce::PathStrokeType (large ? 1.8f : 1.5f, juce::PathStrokeType::curved));
  }
  juce::Path path;
  const bool large;
};
bool OneOf::isWave (const std::string& s) { return wavePaths().contains (s); }
void OneOf::waves (const std::vector<std::string>& kinds, bool large) {
  juce::StringArray names;
  std::vector<std::function<void()>> acts;
  for (auto* b : buttons) { names.add (b->getButtonText()); acts.push_back (b->onClick); }
  if (buttons.size() != (int) kinds.size()) return;
  buttons.clear(); widths.assign (kinds.size(), large ? 69 : 31);
  for (size_t i = 0; i < kinds.size(); i++) {
    auto* b = buttons.add (new Wave (names[(int) i], kinds[i], large));
    b->round = large ? 7 : 6; b->name (label + ": " + names[(int) i]); b->onClick = acts[i];
    addAndMakeVisible (b);
  }
  rows = large ? 2 : 1; high = large ? 2 * 50 + 4 : TALL;
  if (large) before = 0;
  const int across = ((int) kinds.size() + rows - 1) / rows;
  natural = before + across * (large ? 69 + 4 : 31) - (large ? 4 : 0);
  sync(); resized();
}
void OneOf::resized() {
  auto r = getLocalBounds().withTrimmedLeft (before);
  if (list) { list->setBounds (r); return; }
  if (rows > 1) { const int across = (buttons.size() + rows - 1) / rows; for (int i = 0; i < buttons.size(); i++) buttons[i]->setBounds (i % across * 73, i / across * 54, 69, 50); return; }
  for (int i = 0; i < buttons.size(); i++) {
    buttons[i]->setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i + 1 < buttons.size() ? juce::Button::ConnectedOnRight : 0));
    buttons[i]->setBounds (r.removeFromLeft (widths[(size_t) i]));
  }
}
void OneOf::paint (juce::Graphics& g) { g.setColour (findColour (on, true)); g.setFont (font (12)); g.drawText (label, getLocalBounds().withWidth (before), juce::Justification::centredLeft, false); }

void Chip::paintButton (juce::Graphics& g, bool over, bool down) {
  const auto r = getLocalBounds().toFloat().reduced (LINE / 2);
  const auto c = findColour (on, true).withMultipliedAlpha (isEnabled() ? 1.f : .45f);
  const bool lit = getToggleState();
  if (lit || over || down) { g.setColour (lit ? c : c.withMultipliedAlpha (down ? .2f : .1f)); g.fillRoundedRectangle (r, 7); }
  g.setColour (lit ? c : findColour (edge, true)); g.drawRoundedRectangle (r, 7, LINE);
  auto t = getLocalBounds().reduced (9, 0);
  if (! dot.isTransparent()) { const auto d = t.removeFromLeft (12).withSizeKeepingCentre (12, 12).toFloat(); g.setColour (dot); g.fillRoundedRectangle (d, 4); g.setColour (WHITE.withAlpha (.7f)); g.drawRoundedRectangle (d, 4, 1.5f); t.removeFromLeft (8); }
  g.setColour (lit ? findColour (off, true) : c); g.setFont (font (13, Weight::bold)); g.drawText (getButtonText(), t, dot.isTransparent() ? juce::Justification::centred : juce::Justification::centredLeft, true);
  if (hasKeyboardFocus (true)) g.drawRoundedRectangle (r.reduced (3), 4, 1.2f);
}

float meterHeight (float peak) { return peak <= 0 ? 0 : std::clamp ((20 * std::log10 (peak) + 48) / 48, 0.f, 1.f); }
bool Fall::tick (float peak) {
  const float to = std::max (meterHeight (peak), now * .9f), was = now;
  if (peak >= 1) hot = 45; else if (hot > 0 && --hot == 0) { now = to; return true; }
  now = to < .002f ? 0 : to;
  return std::abs (now - was) > .001f;
}

} // namespace ui
