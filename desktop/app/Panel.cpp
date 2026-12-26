#include "Panel.h"

namespace ui {

Panel::Panel (Host& h) : host (h) {
  auto& s = h.settings();
  high = s.getIntValue ("panel", USUAL); tallMixer = s.getIntValue ("mixer"); console = s.getBoolValue ("mixing");
  for (auto* b : { &details, &mixer }) { addAndMakeVisible (*b); b->weight = Weight::bold; }
  details.onClick = [this] { showMixer (false); }; mixer.onClick = [this] { showMixer (true); };
}
void Panel::add (const juce::String& name, juce::Component& c) {
  auto t = std::make_unique<Tab> (*this, name, c);
  t->onClick = [this, i = tabs.size()] { show (i); };
  addAndMakeVisible (*t); addChildComponent (c);
  tabs.push_back (std::move (t));
}
void Panel::setMixer (juce::Component& c) { desk = &c; addChildComponent (c); }
void Panel::show (size_t i) {
  if (i >= tabs.size() || (i == open && ! console)) return;
  open = i; console = false;
  host.settings().setValue ("mixing", console);
  turned();
}
void Panel::showMixer (bool on_) { if (on_ == console) return; console = on_; host.settings().setValue ("mixing", console); turned(); }
void Panel::offer (size_t i, bool yes, const juce::String& name) {
  auto& t = *tabs[i];
  if (t.offered == yes && (name.isEmpty() || name == t.getButtonText())) return;
  t.offered = yes;
  if (name.isNotEmpty()) t.setButtonText (name);
  if (! yes && open == i) open = 0;
  resized();
}
void Panel::sync() {
  const auto* track = host.desk().current();
  paper = track ? paperOf (*track) : BUS;
  if (track) { tint (*this, *track); ink = findColour (on); untint (*this); } else ink = WHITE;
  details.setToggleState (! console, juce::dontSendNotification); mixer.setToggleState (console, juce::dontSendNotification);
  repaint (0, 0, getWidth(), GRIP + TABS);
}
int Panel::tall (int window) const { return console ? tallMixer > 0 ? tallMixer : std::clamp (window - 336, 290, 420) + GRIP + TABS : high; }
void Panel::size (int v) {
  v = std::clamp (v, LEAST, std::max (LEAST, most));
  (console ? tallMixer : high) = v;
  host.settings().setValue (console ? "mixer" : "panel", v);
  if (moved) moved();
}
void Panel::mouseMove (const juce::MouseEvent& e) { setMouseCursor (e.y < GRIP ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor); }
void Panel::mouseDrag (const juce::MouseEvent& e) { if (was) size (was - (e.getScreenY() - e.getMouseDownScreenY())); }
void Panel::mouseDoubleClick (const juce::MouseEvent& e) {
  if (e.y >= GRIP) return;
  if (! console) { size (USUAL); return; }
  tallMixer = 0; host.settings().removeValue ("mixer");
  if (moved) moved();
}
void Panel::resized() {
  auto r = getLocalBounds().withTrimmedTop (GRIP);
  auto top = r.removeFromTop (TABS).withTrimmedLeft (12);
  const auto f = font (13.5f, Weight::bold);
  join ({ &details, &mixer }, top.removeFromLeft (150).withTrimmedBottom (3), { 77, 73 }); top.removeFromLeft (12);
  for (size_t i = 0; i < tabs.size(); i++) {
    auto& t = *tabs[i];
    const int wide = std::max (112, (int) textWidth (f, t.getButtonText()) + 28);
    t.setVisible (t.offered && ! console);
    if (t.isVisible()) { t.setBounds (top.removeFromLeft (wide)); top.removeFromLeft (2); }
    t.what.setBounds (r); t.what.setVisible (i == open && ! console);
  }
  if (desk) { desk->setBounds (r); desk->setVisible (console); }
}
/* The keyboard would go to whatever comes first when what had it is hidden, and then the space bar would press that. */
void Panel::turned() {
  if (auto* f = getCurrentlyFocusedComponent(); f && isParentOf (f)) if (auto* p = getParentComponent()) p->grabKeyboardFocus();
  resized();
  if (moved) moved();
}
void Panel::paint (juce::Graphics& g) {
  const auto& t = theme();
  g.fillAll (t.ground);
  g.setColour (t.line); g.fillRect (0, 0, getWidth(), 1);
  g.fillRoundedRectangle ((float) getWidth() / 2 - 18.5f, GRIP / 2.f - 1.f, 37, 3, 1.5f);
}
void Panel::Tab::paintButton (juce::Graphics& g, bool over, bool) {
  const auto r = getLocalBounds().toFloat();
  const bool now = &panel.tabs[panel.open]->what == &what;
  juce::Path p; p.addRoundedRectangle (0, 0, r.getWidth(), r.getHeight(), 8, 8, true, true, false, false);
  const bool master = getButtonText() == "Master effects";
  if (now || over) { g.setColour (now ? master ? MASTER : panel.paper : theme().line.withAlpha (.4f)); g.fillPath (p); }
  const auto c = now ? master ? INK : panel.ink : theme().ink;
  g.setColour (c); g.setFont (font (13.5f, Weight::bold));
  g.drawText (getButtonText(), r, juce::Justification::centred, false);
  if (hasKeyboardFocus (false)) g.drawRoundedRectangle (r.reduced (3), 5, 1.2f);
}

} // namespace ui
