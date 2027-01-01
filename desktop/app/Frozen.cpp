#include "Frozen.h"
#include "../edit/Freeze.h"

#include <cmath>

namespace ui {

using namespace daw::edit;

namespace { constexpr int WIDE = 470, PAD = 14; }

FrozenCard::FrozenCard (Host& h) : host (h) {
  setTitle ("Frozen");
  for (auto* b : { &thaw, &accept }) addAndMakeVisible (*b);
  thaw.onClick = [this] { host.freeze (id); };
  accept.onClick = [this] { host.acceptFreeze (id); };
  setVisible (false);
}
void FrozenCard::sync (const Track* t) {
  const bool is = t && t->isFrozen();
  setVisible (is);
  if (! is) return;
  id = t->id;
  const auto now = juce::String::fromUTF8 (sizeText (weightOf (*t, host.desk().pool)).c_str());
  const auto c = findColour (on, true);
  thaw.ground = c; thaw.ink = findColour (off, true); thaw.setColour (edge, c);
  if (now != uses) uses = now;
  repaint();
}
juce::TextLayout FrozenCard::laid (int width) const {
  const auto c = findColour (on, true);
  const auto plain = font(), bold = font (13, Weight::bold);
  juce::AttributedString s;
  s.append ("Frozen. ", bold, c); s.append ("A recording plays in place of the notes, so the instruments rest. It uses " + uses + " of the disk.\n\n", plain, c);
  s.append ("Unfreeze  ", bold, c); s.append ("Go back to the notes, to edit them or change the instrument.\n", plain, c);
  s.append ("Accept  ", bold, c); s.append ("Keep the recording as audio blocks that you can cut and move. The notes leave the track.\n\n", plain, c);
  s.append ("Effects, pan and volume work as usual, frozen or not.", plain, c);
  s.setLineSpacing (2);
  juce::TextLayout l; l.createLayout (s, (float) width);
  return l;
}
void FrozenCard::place (juce::Rectangle<int> r) {
  const int w = std::min (WIDE, r.getWidth() - 16), text = (int) std::ceil (laid (w - 2 * PAD).getHeight()), h = text + 29 + 12 + 2 * PAD;
  setBounds (r.getCentreX() - w / 2, std::max (r.getY() + 4, r.getCentreY() - h / 2), w, h);
  int x = PAD;
  for (auto* b : { &thaw, &accept }) { const int wide = (int) textWidth (font(), b->getButtonText()) + 28; b->setBounds (x, PAD + text + 12, wide, 29); x += wide + 7; }
}
void FrozenCard::paint (juce::Graphics& g) {
  const auto r = getLocalBounds().toFloat();
  g.setColour (findColour (well, true)); g.fillRoundedRectangle (r, 9);
  laid (getWidth() - 2 * PAD).draw (g, r.reduced ((float) PAD));
}

} // namespace ui
