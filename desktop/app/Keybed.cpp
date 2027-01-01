#include "Keybed.h"

#include <cmath>

namespace ui {

using namespace daw::edit;

namespace {
  constexpr const char* FACES = "AWSEDFTGYHUJKOLP;'"; // from the C on, a semitone each
  constexpr int ROW = 45, GAP = 5;
  bool isBlack (int n) { n %= 12; return n == 1 || n == 3 || n == 6 || n == 8 || n == 10; }
  int whites (int i) { int n = 0; for (int k = 0; k < i; k++) n += ! isBlack (k); return n; }
}

// ---------- the piano
juce::Rectangle<float> Keybed::Piano::key (int i) const {
  const float each = (float) getWidth() / (float) whites (many());
  const float x = (float) whites (i) * each;
  if (! isBlack (i)) return { x, 0, each, (float) getHeight() };
  return { x - each * .31f, 0, each * .62f, (float) getHeight() * .62f };
}
int Keybed::Piano::under (juce::Point<float> p) const {
  if (p.y < 0 || p.y > (float) getHeight()) return -1;
  for (const bool black : { true, false }) for (int i = 0; i < many(); i++) if (isBlack (i) == black && bed.base() + i < 128 && key (i).contains (p)) return i;
  return -1;
}
void Keybed::Piano::paint (juce::Graphics& g) {
  const auto held = bed.host.touch().down();
  const auto* t = bed.host.desk().current();
  const auto paint_ = t && t->color >= 0 ? palette (t->color) : BUS;
  const auto ink = t && t->color >= 0 ? inkOn (t->color) : WHITE;
  g.setFont (font (11.5f));
  for (const bool black : { false, true }) for (int i = 0; i < many() && bed.base() + i < 128; i++) if (isBlack (i) == black) {
    const auto r = key (i);
    const int n = bed.base() + i;
    const bool on_ = held.contains (n);
    juce::Path p;
    const float round = black ? 4 : 6;
    p.addRoundedRectangle (r.getX() + (black ? 0.f : .5f), r.getY() + (black ? 0.f : .5f), r.getWidth() - (black ? 0.f : 1.f), r.getHeight() - (black ? 0.f : 1.f), round, round, false, false, true, true);
    g.setColour (on_ ? paint_ : black ? INK : WHITE); g.fillPath (p);
    if (! black || on_) { g.setColour (black ? INK : Colour (0xff6d6f7a)); g.strokePath (p, juce::PathStrokeType (black ? 2.f : 1.f)); }
    g.setColour (on_ ? ink : black ? WHITE : INK);
    auto words = r.withTrimmedBottom (4);
    if (i % 12 == 0) g.drawText (str (noteName (n)), words.removeFromBottom (14), juce::Justification::centred, false);
    if (bed.on_ && i < (int) std::strlen (FACES)) { g.setFont (font (11.5f, Weight::bold)); g.drawText (juce::String::charToString ((juce::juce_wchar) FACES[i]), words.removeFromBottom (14), juce::Justification::centred, false); g.setFont (font (11.5f)); }
  }
}
void Keybed::Piano::mouseDrag (const juce::MouseEvent& e) {
  const int i = under (e.position);
  if (i < 0 || i == at) return;
  at = i;
  bed.host.touch().press ("mouse", bed.base() + i, bed.velocity);
}
void Keybed::Piano::mouseUp (const juce::MouseEvent&) { at = -1; bed.host.touch().release ("mouse"); }

// ---------- the wheels
double Keybed::Wheel::place() const { const double v = bed.host.touch().value (kind); return kind == Steering::bend ? v / bed.host.touch().range : v; }
void Keybed::Wheel::put (double v) { const bool two = kind == Steering::bend; bed.host.touch().turn (kind, std::clamp (v, two ? -1. : 0., 1.) * (two ? bed.host.touch().range : 1)); }
void Keybed::Wheel::paint (juce::Graphics& g) {
  const auto r = getLocalBounds().toFloat();
  g.setColour (DISPLAY); g.fillRoundedRectangle (r, 6);
  g.setColour (WHITE.withAlpha (.13f));
  for (float y = 4; y < r.getHeight() - 3; y += 5) g.fillRect (3.f, y, r.getWidth() - 6, 1.f);
  const double low = kind == Steering::bend ? -1 : 0, x = (place() - low) / (1 - low);
  g.setColour (WHITE); g.fillRoundedRectangle (5, (float) (5 + (1 - x) * (r.getHeight() - 24)), r.getWidth() - 10, 4, 2);
  g.setFont (font (11.5f)); g.drawText (bed.on_ ? juce::String (kind == Steering::bend ? "1 2" : "3-8") : juce::String (kind == Steering::bend ? "Bend" : "Mod"), r.withTop (r.getBottom() - 18), juce::Justification::centred, false);
}
void Keybed::Wheel::mouseDown (const juce::MouseEvent& e) {
  if (e.mods.isPopupMenu()) {
    if (kind != Steering::bend) return;
    juce::PopupMenu m;
    m.addSectionHeader ("Pitch bend range");
    for (const int n : { 1, 2, 3, 5, 7, 12, 24 }) { juce::PopupMenu::Item i ("Bend up to " + juce::String (n) + (n == 1 ? " semitone" : " semitones")); i.itemID = n; i.isTicked = bed.host.touch().range == n; i.action = [this, n] { bed.host.touch().range = n; bed.host.settings().setValue ("bend", n); repaint(); }; m.addItem (std::move (i)); }
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withParentComponent (getTopLevelComponent()));
    return;
  }
  held = true; was = place();
  bed.stopTimer();
}
void Keybed::Wheel::mouseDrag (const juce::MouseEvent& e) { if (held) put (was - e.getDistanceFromDragStartY() / 44. * (kind == Steering::bend ? 2 : 1)); }
void Keybed::Wheel::mouseUp (const juce::MouseEvent&) { if (std::exchange (held, false) && kind == Steering::bend) bed.bend (0); }

void Keybed::Switch::paintButton (juce::Graphics& g, bool over, bool) {
  const auto& t = theme();
  const bool down = getToggleState();
  const auto r = getLocalBounds().toFloat().reduced (.75f);
  g.setColour (down ? t.ink : over ? t.key : t.key.withAlpha (.6f)); g.fillRoundedRectangle (r, 7);
  g.setColour (t.ink); g.drawRoundedRectangle (r, 7, 1.5f);
  const auto lamp = juce::Rectangle<float> (10, r.getCentreY() - 9.5f, 32, 19);
  g.setColour (down ? paint_ : t.soft.withAlpha (.5f)); g.fillRoundedRectangle (lamp, 9.5f);
  g.setColour (down ? INK : WHITE); g.fillEllipse (lamp.getX() + (down ? 15.f : 3.f), lamp.getY() + 2.5f, 14, 14);
  g.setColour (down ? t.ground : t.ink); g.setFont (font (13, Weight::bold)); g.drawText (getButtonText(), getLocalBounds().withTrimmedLeft (50), juce::Justification::centredLeft, false);
}

// ---------- all of it
Keybed::Keybed (Host& h) : host (h) {
  setTitle ("Keyboard");
  auto& s = h.settings();
  octave = std::clamp (s.getIntValue ("octave", 4), 0, 8); velocity = std::clamp (s.getDoubleValue ("velocity", 100), 10., 127.);
  h.touch().range = std::clamp (s.getDoubleValue ("bend", 2), 1., 24.);
  for (juce::Component* c : std::initializer_list<juce::Component*> { &typing_, &lower, &higher, &softer, &louder, &pedal, &piano, &bender, &modder }) addAndMakeVisible (c);
  lower.name ("Octave down"); higher.name ("Octave up"); softer.name ("Velocity down"); louder.name ("Velocity up");
  for (auto* b : { &lower, &higher, &softer, &louder }) b->size = 16;
  lower.onClick = [this] { setOctave (octave - 1); }; higher.onClick = [this] { setOctave (octave + 1); };
  softer.onClick = [this] { setVelocity (velocity - 10); }; louder.onClick = [this] { setVelocity (velocity + 10); };
  typing_.onClick = [this] { setTyping (typing_.getToggleState()); };
  pedal.onClick = [this] { host.touch().turn (Steering::sustain, host.touch().value (Steering::sustain) > 0 ? 0 : 1); };
  words();
}
void Keybed::words() { from = "From " + str (noteName (base())); loud = "Velocity " + juce::String (juce::roundToInt (velocity)); }
void Keybed::setOctave (int o) { octave = std::clamp (o, 0, 8); host.settings().setValue ("octave", octave); words(); repaint(); piano.repaint(); }
void Keybed::setVelocity (double v) { velocity = std::clamp (v, 10., 127.); host.settings().setValue ("velocity", velocity); words(); repaint(); }
void Keybed::setTyping (bool b) {
  if (! b) lift (true);
  on_ = b; typing_.setToggleState (b, juce::dontSendNotification);
  pedal.setButtonText (b ? "Tab" : "Sustain");
  sync(); piano.repaint(); bender.repaint(); modder.repaint();
}
void Keybed::sync() {
  const auto* t = host.desk().current();
  typing_.paint_ = t && t->color >= 0 ? palette (t->color) : BUS;
  for (auto* b : { &lower, &higher, &softer, &louder }) b->ground = theme().key;
  pedal.ground = WHITE; pedal.ink = INK; pedal.fill = typing_.paint_; pedal.fillInk = t && t->color >= 0 ? inkOn (t->color) : WHITE;
  typing_.repaint();
  if (const int now = t ? t->color : -2; now != shown) { shown = now; piano.repaint(); }
}
void Keybed::light() { piano.repaint(); bender.repaint(); modder.repaint(); pedal.setToggleState (host.touch().value (Steering::sustain) > 0, juce::dontSendNotification); }
void Keybed::say (const juce::String& a, const juce::String& b) { if (a == line && b == aside) return; line = a; aside = b; repaint (0, 0, getWidth(), ROW); }
void Keybed::midi (const juce::StringArray& all) { gear = all.isEmpty() ? juce::String ("Plug in a MIDI keyboard") : "MIDI: " + all.joinIntoString (", "); repaint(); }

void Keybed::resized() {
  auto r = getLocalBounds().reduced (12, 0);
  auto a = r.removeFromTop (ROW).withSizeKeepingCentre (r.getWidth(), 29);
  typing_.setBounds (a.removeFromLeft ((int) textWidth (font (13, Weight::bold), typing_.getButtonText()) + 62)); a.removeFromLeft (12);
  lower.setBounds (a.removeFromLeft (34)); a.removeFromLeft (76); higher.setBounds (a.removeFromLeft (34)); a.removeFromLeft (12);
  softer.setBounds (a.removeFromLeft (34)); a.removeFromLeft (90); louder.setBounds (a.removeFromLeft (34));
  auto b = r.removeFromTop (56);
  pedal.setBounds (b.removeFromLeft (58)); b.removeFromLeft (GAP);
  bender.setBounds (b.removeFromLeft (36)); b.removeFromLeft (GAP);
  modder.setBounds (b.removeFromLeft (36)); b.removeFromLeft (GAP + 4);
  piano.setBounds (b);
  for (juce::Component* c : std::initializer_list<juce::Component*> { &pedal, &bender, &modder, &piano }) c->setVisible (keys);
}
void Keybed::paint (juce::Graphics& g) {
  const auto& t = theme();
  g.setColour (t.line); g.fillRect (0, 0, getWidth(), 1);
  g.setColour (t.ink); g.setFont (font (13));
  g.drawText (from, lower.getRight(), 0, higher.getX() - lower.getRight(), ROW, juce::Justification::centred, false);
  g.drawText (loud, softer.getRight(), 0, louder.getX() - softer.getRight(), ROW, juce::Justification::centred, false);
  auto r = juce::Rectangle<int> (louder.getRight() + 16, 0, getWidth() - louder.getRight() - 28, ROW);
  const auto f = font (12);
  g.setFont (f); g.setColour (t.soft);
  g.drawText (gear, r.removeFromLeft (std::min (r.getWidth() / 3, (int) textWidth (f, gear) + 3)), juce::Justification::centredLeft, true);
  r.removeFromLeft (16);
  if (aside.isNotEmpty()) { g.drawText (aside, r.removeFromRight ((int) textWidth (f, aside) + 3), juce::Justification::centredRight, false); r.removeFromRight (12); }
  g.setColour (t.ink); g.drawText (line, r, juce::Justification::centredRight, true);
}

// ---------- the computer's keyboard
bool Keybed::press (const juce::KeyPress& k) {
  if (! on_ || k.getModifiers().isAnyModifierKeyDown()) return false;
  const int code = k.getKeyCode();
  const auto c = juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) code);
  const auto* face = c > 0 && c < 128 ? std::strchr (FACES, (int) c) : nullptr;
  const bool again = fingers.contains (code); // the keyboard repeats it
  auto& touch = host.touch();
  if (face) { if (! again) { const auto id = "key" + std::to_string (code); fingers[code] = id; touch.press (id, base() + (int) (face - FACES), velocity); } return true; }
  if (c == 'Z' || c == 'X') { setOctave (octave + (c == 'X' ? 1 : -1)); return true; }
  if (c == 'C' || c == 'V') { setVelocity (velocity + (c == 'V' ? 10 : -10)); return true; }
  // 1 and 2 bend, 3 to 8 set the mod wheel from nothing to all, and Tab is the pedal
  if (c == '1' || c == '2') { if (! again) { fingers[code] = "bend"; bend (c == '1' ? -touch.range : touch.range); } return true; }
  if (c >= '3' && c <= '8') { touch.turn (Steering::mod, (c - '3') / 5.); return true; }
  if (code == juce::KeyPress::tabKey) { if (! again) { fingers[code] = "pedal"; touch.turn (Steering::sustain, 1); } return true; }
  return false;
}
void Keybed::lift (bool all) {
  for (auto it = fingers.begin(); it != fingers.end(); ) {
    if (! all && juce::KeyPress::isKeyCurrentlyDown (it->first)) { ++it; continue; }
    const auto what = it->second;
    const int code = it->first;
    it = fingers.erase (it);
    if (what == "pedal") host.touch().turn (Steering::sustain, 0);
    else if (what == "bend") { const auto other = std::ranges::find_if (fingers, [] (const auto& x) { return x.second == "bend"; }); bend (other == fingers.end() ? 0 : other->first == '1' ? -host.touch().range : host.touch().range); juce::ignoreUnused (code); }
    else host.touch().release (what);
  }
}

} // namespace ui
