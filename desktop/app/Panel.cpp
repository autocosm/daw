#include "Panel.h"

namespace ui {

Panel::Panel (Host& h) : host (h) { high = h.settings().getIntValue ("panel", USUAL); }
void Panel::add (const juce::String& name, juce::Component& c) { tabs.push_back ({ name, &c }); addAndMakeVisible (c); }
void Panel::sync() { repaint (0, 0, getWidth(), GRIP + TABS); }
void Panel::size (int v) { high = std::clamp (v, LEAST, std::max (LEAST, most)); host.settings().setValue ("panel", high); if (moved) moved(); }
void Panel::mouseMove (const juce::MouseEvent& e) { setMouseCursor (e.y < GRIP ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor); }
void Panel::mouseDrag (const juce::MouseEvent& e) { if (was) size (was - (e.getScreenY() - e.getMouseDownScreenY())); }
void Panel::resized() { const auto r = getLocalBounds().withTrimmedTop (GRIP + TABS); for (size_t i = 0; i < tabs.size(); i++) { tabs[i].what->setVisible (i == open); tabs[i].what->setBounds (r); } }
void Panel::paint (juce::Graphics& g) {
  const auto& t = theme();
  g.fillAll (t.ground);
  g.setColour (t.line); g.fillRect (0, 0, getWidth(), 1);
  g.fillRoundedRectangle ((float) getWidth() / 2 - 18.5f, GRIP / 2.f - 1.f, 37, 3, 1.5f);
  const auto* track = host.desk().current();
  const bool own = track && ! track->bus;
  const auto f = font (13.5f, Weight::bold);
  float x = 12;
  for (size_t i = 0; i < tabs.size(); i++) {
    const juce::Rectangle<float> r (x, GRIP, std::max (144.f, textWidth (f, tabs[i].name) + 28), TABS);
    if (i == open) { juce::Path p; p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), 8, 8, true, true, false, false); g.setColour (own ? palette (track->color) : BUS); g.fillPath (p); }
    g.setColour (i == open ? own ? inkOn (track->color) : WHITE : t.ink); g.setFont (f);
    g.drawText (tabs[i].name, r, juce::Justification::centred, false);
    x += r.getWidth() + 2;
  }
}

} // namespace ui
