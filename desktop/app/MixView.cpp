#include "MixView.h"

namespace ui {

struct DarkTabs::One : juce::Button {
  explicit One (const juce::String& n) : juce::Button (n) { setMouseClickGrabsKeyboardFocus (false); setTriggeredOnMouseDown (true); }
  void paintButton (juce::Graphics& g, bool over, bool) override {
    const auto r = getLocalBounds().toFloat();
    if (getToggleState()) { juce::Path p; p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), 7, 7, true, true, false, false); g.setColour (static_cast<DarkTabs*> (getParentComponent())->color); g.fillPath (p); }
    g.setColour (getToggleState() ? INK : over ? WHITE : Colour (0xffc9c7d4)); g.setFont (font()); g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred, false);
    if (hasKeyboardFocus (false)) { g.setColour (getToggleState() ? INK : WHITE); g.drawRoundedRectangle (r.reduced (2), 5, 1.2f); }
  }
};
DarkTabs::DarkTabs (const juce::String& name, const juce::StringArray& names, std::function<int()> get, std::function<void (int)> set) : now (std::move (get)), pick (std::move (set)) {
  setTitle (name); setFocusContainerType (FocusContainerType::focusContainer);
  for (int i = 0; i < names.size(); i++) { auto& b = tabs.emplace_back (std::make_unique<One> (names[i])); addAndMakeVisible (*b); b->onClick = [this, i] { pick (i); sync(); }; }
  sync();
}
DarkTabs::~DarkTabs() = default;
void DarkTabs::sync() { for (size_t i = 0; i < tabs.size(); i++) tabs[i]->setToggleState ((int) i == now(), juce::dontSendNotification); }
void DarkTabs::resized() { int x = 8; for (auto& b : tabs) { const int w = (int) std::ceil (textWidth (font(), b->getButtonText())) + 26; b->setBounds (x, TALL - 27, w, 26); x += w + 2; } }
void DarkTabs::paint (juce::Graphics& g) { g.fillAll (DISPLAY); g.setColour (Colour (0xff3a3848)); g.fillRect (0, getHeight() - 1, getWidth(), 1); }
bool DarkTabs::keyPressed (const juce::KeyPress& k) {
  const int by = k.isKeyCode (juce::KeyPress::rightKey) ? 1 : k.isKeyCode (juce::KeyPress::leftKey) ? -1 : 0;
  if (! by || tabs.empty()) return false;
  const int to = (now() + by + (int) tabs.size()) % (int) tabs.size();
  pick (to); sync(); tabs[(size_t) to]->grabKeyboardFocus();
  return true;
}

MixView::MixView (Host& h) : field (h, false), host (h), tabs ("Mix", { "Field" }, [] { return 0; }, [] (int) {}) {
  setTitle ("Mix"); setOpaque (true);
  addAndMakeVisible (tabs); addAndMakeVisible (field);
}
void MixView::visibilityChanged() { if (isVisible()) { seen = host.desk().track(); return; } field.drop(); field.setFocus ({}); }
void MixView::sync() { if (! isVisible()) return; if (const auto& now = host.desk().track(); now != seen) { seen = now; field.setFocus (now); } } // chosen somewhere else
void MixView::follow() { if (isVisible()) field.follow(); }
void MixView::resized() { auto r = getLocalBounds(); tabs.setBounds (r.removeFromTop (DarkTabs::TALL)); field.setBounds (r); }

} // namespace ui
