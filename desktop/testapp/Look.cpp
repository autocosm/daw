#include "Look.h"

#include <cmath>
#include <numbers>

namespace look {

namespace {
  constexpr int HUES = 18;
  struct Rgb { double r, g, b; };
  Rgb linear (double l_, double chroma, double hue) {
    const double a = chroma * std::cos (hue * std::numbers::pi / 180), b = chroma * std::sin (hue * std::numbers::pi / 180);
    const double l = std::pow (l_ + .3963377774 * a + .2158037573 * b, 3), m = std::pow (l_ - .1055613458 * a - .0638541728 * b, 3), s = std::pow (l_ - .0894841775 * a - 1.291485548 * b, 3);
    return { 4.0767416621 * l - 3.3077115913 * m + .2309699292 * s, -1.2684380046 * l + 2.6097574011 * m - .3413193965 * s, -.0041960863 * l - .7034186147 * m + 1.7076147010 * s };
  }
  Colour oklch (double l, double chroma, double hue) {
    const auto fits = [&] (double c) { const auto x = linear (l, c, hue); return std::min ({ x.r, x.g, x.b }) > -.0005 && std::max ({ x.r, x.g, x.b }) < 1.0005; };
    double lo = 0, hi = chroma;
    if (fits (chroma)) lo = chroma; else for (int i = 0; i < 20; i++) { const double c = (lo + hi) / 2; if (fits (c)) lo = c; else hi = c; }
    const auto x = linear (l, lo, hue);
    const auto byte = [] (double v) { v = std::clamp (v, 0.0, 1.0); return (juce::uint8) std::lround (255 * (v <= .0031308 ? 12.92 * v : 1.055 * std::pow (v, 1 / 2.4) - .055)); };
    return Colour (byte (x.r), byte (x.g), byte (x.b));
  }
  constexpr float ROUND = 7, LINE = 1.5f;
}

Colour palette (int n) {
  static const auto all = [] {
    struct Row { double l, chroma; };
    std::vector<Colour> out;
    for (const Row row : { Row { .87, .1 }, Row { .76, .15 }, Row { .64, .18 }, Row { .49, .18 } }) for (int i = 0; i < HUES; i++) out.push_back (oklch (row.l, row.chroma, 25 + 20 * i));
    return out;
  }();
  return all[(size_t) n % all.size()];
}
Colour paint (int n) {
  static constexpr int order[] { 1, 2, 0, 3 }; // the rows
  return palette (order[n / HUES % 4] * HUES + n % HUES);
}
Colour inkOn (int n) { return n % (4 * HUES) >= 3 * HUES ? juce::Colours::white : black; }

juce::Font font (float size, bool strong) {
 #if JUCE_MAC
  return juce::Font (juce::FontOptions ("Helvetica Neue", strong ? "Bold" : "Medium", size * 1.2f));
 #elif JUCE_WINDOWS
  return juce::Font (juce::FontOptions ("Segoe UI", strong ? "Bold" : "Regular", size * 1.33f));
 #else
  return juce::Font (juce::FontOptions (size * 1.2f, strong ? juce::Font::bold : juce::Font::plain));
 #endif
}

void tint (juce::Component& c, int n) {
  const bool white = inkOn (n) == juce::Colours::white;
  c.setColour (on, inkOn (n)); c.setColour (off, white ? black : juce::Colours::white); c.setColour (well, white ? black.withAlpha (.3f) : juce::Colours::white.withAlpha (.35f));
}
void untint (juce::Component& c) { c.setColour (on, ink); c.setColour (off, ground); c.setColour (well, key); }

Look::Look() : LookAndFeel_V4 ({ ground, key, dark, line, ink, key, ground, ink, ink }) {
  setColour (on, ink); setColour (off, ground); setColour (well, key);
  setColour (juce::PopupMenu::backgroundColourId, key); setColour (juce::PopupMenu::textColourId, ink);
  setColour (juce::PopupMenu::highlightedBackgroundColourId, ink); setColour (juce::PopupMenu::highlightedTextColourId, ground);
  setColour (juce::TextEditor::backgroundColourId, dark); setColour (juce::TextEditor::textColourId, ink); setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
  setColour (juce::ResizableWindow::backgroundColourId, ground);
}
void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const Colour&, bool over, bool down) {
  const auto r = b.getLocalBounds().toFloat().reduced (LINE / 2);
  const auto c = b.findColour (on, true).withMultipliedAlpha (b.isEnabled() ? 1.f : .4f);
  if (b.getToggleState()) { g.setColour (c); g.fillRoundedRectangle (r, ROUND); }
  else if (over || down) { g.setColour (c.withMultipliedAlpha (down ? .2f : .1f)); g.fillRoundedRectangle (r, ROUND); }
  g.setColour (c); g.drawRoundedRectangle (r, ROUND, LINE);
  if (b.hasKeyboardFocus (true)) { g.setColour (c); g.drawRoundedRectangle (r.reduced (3), ROUND - 3, 1); }
}
void Look::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) {
  g.setFont (font());
  g.setColour (b.findColour (b.getToggleState() ? off : on, true).withMultipliedAlpha (b.isEnabled() ? 1.f : .4f));
  g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (8, 2), juce::Justification::centred, 1, .85f);
}
void Look::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& b) {
  const auto c = b.findColour (on, true).withMultipliedAlpha (b.isEnabled() ? 1.f : .4f);
  const auto r = juce::Rectangle<int> (w, h).toFloat().reduced (LINE / 2);
  g.setColour (b.findColour (well, true)); g.fillRoundedRectangle (r, ROUND);
  g.setColour (c); g.drawRoundedRectangle (r, ROUND, LINE);
  juce::Path p;
  const float x = (float) w - 15, y = (float) h / 2 - 1.5f;
  p.startNewSubPath (x - 4, y); p.lineTo (x, y + 4); p.lineTo (x + 4, y);
  g.strokePath (p, juce::PathStrokeType (LINE));
  b.setColour (juce::ComboBox::textColourId, c);
}
void Look::positionComboBoxText (juce::ComboBox& b, juce::Label& l) {
  l.setBounds (4, 1, b.getWidth() - 28, b.getHeight() - 2);
  l.setFont (font()); l.setMinimumHorizontalScale (.8f);
  l.setColour (juce::Label::textColourId, b.findColour (on, true));
}
void Look::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float at, float, float, juce::Slider::SliderStyle, juce::Slider& s) {
  const auto c = s.findColour (on, true);
  const float mid = (float) y + (float) h / 2;
  g.setColour (c.withMultipliedAlpha (.3f)); g.fillRoundedRectangle ((float) x, mid - 2, (float) w, 4, 2);
  g.setColour (c); g.fillRoundedRectangle ((float) x, mid - 2, at - (float) x, 4, 2); g.fillEllipse (at - 7, mid - 7, 14, 14);
}

IconButton::IconButton (Icon i, const juce::String& name) : juce::Button (name), icon (i) { setTitle (name); }
void IconButton::paintButton (juce::Graphics& g, bool over, bool down) {
  getLookAndFeel().drawButtonBackground (g, *this, {}, over, down);
  g.setColour (icon == record && ! getToggleState() ? (findColour (on, true) == black ? red : lamp) : findColour (getToggleState() ? off : on, true).withMultipliedAlpha (isEnabled() ? 1.f : .4f));
  const auto r = getLocalBounds().toFloat().withSizeKeepingCentre (14, 14);
  juce::Path p;
  if (icon == play) p.addTriangle (r.getX() + 1, r.getY(), r.getRight(), r.getCentreY(), r.getX() + 1, r.getBottom());
  else if (icon == stop) p.addRoundedRectangle (r.reduced (1), 1.5f);
  else if (icon == record) p.addEllipse (r);
  else { p.addRectangle (r.getX(), r.getY(), 2.5f, r.getHeight()); p.addTriangle (r.getRight(), r.getY(), r.getX() + 3.5f, r.getCentreY(), r.getRight(), r.getBottom()); }
  g.fillPath (p);
}

juce::AttributedString Text::laidOut (Colour c) const {
  juce::AttributedString s;
  s.append (text, face, c);
  s.setLineSpacing (2);
  return s;
}
void Text::set (const juce::String& t) { if (t != text) { text = t; repaint(); if (auto* p = getParentComponent()) p->resized(); } }
int Text::heightFor (int width) const {
  if (text.isEmpty()) return 0;
  juce::TextLayout l;
  l.createLayout (laidOut (black), (float) width);
  return (int) std::ceil (l.getHeight()) + 2;
}
void Text::paint (juce::Graphics& g) { laidOut (findColour (on, true).withMultipliedAlpha (faint ? .75f : 1.f)).draw (g, getLocalBounds().toFloat()); }

void Meter::set (float left, float right) {
  const float in[2] { left, right };
  const auto t = juce::Time::getMillisecondCounter();
  for (int i = 0; i < 2; i++) {
    now[i] = std::max (in[i], now[i] * .86f);
    if (in[i] >= held[i] || t - since[i] > 1500) { held[i] = in[i]; since[i] = t; }
  }
  repaint();
}
void Meter::paint (juce::Graphics& g) {
  const auto place = [&] (float x) { return juce::jlimit (0.f, 1.f, 1 + 20 * std::log10 (std::max (x, 1e-6f)) / 60) * (float) getWidth(); };
  const float h = ((float) getHeight() - 2) / 2;
  for (int i = 0; i < 2; i++) {
    const float y = (float) i * (h + 2);
    g.setColour (black.withAlpha (.75f)); g.fillRoundedRectangle (0, y, (float) getWidth(), h, 2);
    g.setColour (now[i] >= 1 ? lamp : now[i] > .5f ? Colour (0xfff6c945) : Colour (0xff7fd88a)); g.fillRoundedRectangle (0, y, place (now[i]), h, 2);
    if (held[i] > .001f) { g.setColour (held[i] >= 1 ? lamp : juce::Colours::white); g.fillRect (std::max (0.f, place (held[i]) - 2), y, 2.f, h); }
  }
}

} // namespace look
