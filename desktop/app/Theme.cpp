#include "Theme.h"
#if DAW_EXCON
 #include "DawFonts.h"
#endif

#include <cmath>
#include <map>
#include <numbers>

namespace ui {

namespace {
  const Theme LIGHT { false, Colour (0xffdcdde1), Colour (0xff18191f), Colour (0xff53555f), Colour (0xffa9abb5), WHITE, Colour (0xffeeeef1), Colour (0xffbfc1ca), Colour (0xffdfe0e5), Colour (0xffcbccd3),
                      Colour (0xff2f6fed), WHITE, Colour (0xffd3222a), Colour (0xffc4161c), Colour (0xffb9bbc4), Colour (0xff83858f) };
  const Theme DARK { true, Colour (0xff24252b), Colour (0xfff0f0f3), Colour (0xffb3b5bf), Colour (0xff4b4d58), Colour (0xff33353e), Colour (0xff1a1b20), Colour (0xff3d3f49), Colour (0xff26272e), Colour (0xff1a1b20),
                     Colour (0xff8ab4ff), INK, Colour (0xffff6b6b), Colour (0xffff6b6b), Colour (0xff111217), Colour (0xff85878f) };
  bool isDark = true;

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

  struct Drawn { const char* path; float width; bool filled; };
  Drawn drawn (Icon i) {
    switch (i) {
      case Icon::loop: return { "M7 8h9a4 4 0 0 1 0 8H8a4 4 0 0 1-4-4M10 4.5 6.5 8l3.5 3.5", 1.9f, false };
      case Icon::click: return { "M8.5 4h7l3.5 16H5zM12 15.5 17.5 6.5M7 15.5h10", 1.9f, false };
      case Icon::snap: return { "M5 4v8a7 7 0 0 0 14 0V4h-4.5v8a2.5 2.5 0 0 1-5 0V4zM5 8.5h4.5M14.5 8.5H19", 1.9f, false };
      case Icon::undo: return { "M9 5 4.5 9.5 9 14M5 9.5h9a5 5 0 0 1 0 10h-4", 1.9f, false };
      case Icon::redo: return { "M15 5l4.5 4.5L15 14M19 9.5h-9a5 5 0 0 0 0 10h4", 1.9f, false };
      case Icon::cut: return { "M7.5 8.5 19 18M7.5 15.5 19 6M8.2 6.5a2.5 2.5 0 1 1-5 0 2.5 2.5 0 0 1 5 0zM8.2 17.5a2.5 2.5 0 1 1-5 0 2.5 2.5 0 0 1 5 0z", 1.9f, false };
      case Icon::copy: return { "M9 9h11v11H9zM15 9V4H4v11h5", 1.9f, false };
      case Icon::paste: return { "M8 5.5H5V20h14V5.5h-3M9 3.5h6v4H9zM12 10.5v6M9 13.5h6", 1.9f, false };
      case Icon::trash: return { "M4.5 7h15M9.5 7V4h5v3M6.5 7l1 13h9l1-13M10.5 11v5.5M13.5 11v5.5", 1.9f, false };
      case Icon::add: return { "M12 5v14M5 12h14", 1.9f, false };
      case Icon::close: return { "M6 6l12 12M18 6 6 18", 1.9f, false };
      case Icon::fit: return { "M4 9V4h5M15 4h5v5M20 15v5h-5M9 20H4v-5", 1.9f, false };
      case Icon::mono: return { "M18.5 12a6.5 6.5 0 1 1-13 0 6.5 6.5 0 0 1 13 0z", 1.9f, false };
      case Icon::stereo: return { "M15.5 12a6.5 6.5 0 1 1-13 0 6.5 6.5 0 0 1 13 0zM21.5 12a6.5 6.5 0 1 1-13 0 6.5 6.5 0 0 1 13 0z", 1.9f, false };
      case Icon::split: return { "M12 4v16M8.5 12a3.5 3.5 0 1 1-7 0 3.5 3.5 0 0 1 7 0zM22.5 12a3.5 3.5 0 1 1-7 0 3.5 3.5 0 0 1 7 0z", 1.9f, false };
      case Icon::wait: return { "M12 4a8 8 0 1 1-8 8", 2.2f, false };
      case Icon::ice: return { "M12 3v18M4.2 7.5l15.6 9M19.8 7.5l-15.6 9M9.5 4.5 12 7l2.5-2.5M9.5 19.5 12 17l2.5 2.5", 1.9f, false };
      case Icon::pointer: return { "M6 3.5 18.5 13l-6 .8-3 5.7z", 1.9f, false };
      case Icon::marquee: return { "M4 8V5h3M10.5 5h3M17 5h3v3M20 10.5v3M20 16v3h-3M13.5 19h-3M7 19H4v-3M4 13.5v-3", 1.9f, false };
      case Icon::fold: return { "M7 10l5 5 5-5", 1.9f, false };
      case Icon::lanes: return { "M3 17l5-9 5 6 3-4 5-5M3 21h18", 1.9f, false };
      case Icon::wide: return { "M3 12h18M7 8l-4 4 4 4M17 8l4 4-4 4", 1.9f, false };
      case Icon::high: return { "M12 3v18M8 7l4-4 4 4M8 17l4 4 4-4", 1.9f, false };
      case Icon::tape: return { "M10.5 12a3.5 3.5 0 1 1-7 0 3.5 3.5 0 0 1 7 0zM20.5 12a3.5 3.5 0 1 1-7 0 3.5 3.5 0 0 1 7 0zM7 15.5h10", 1.9f, false };
      case Icon::sun: return { "M16 12a4 4 0 1 1-8 0 4 4 0 0 1 8 0zM12 2.5v2M12 19.5v2M2.5 12h2M19.5 12h2M5.3 5.3l1.4 1.4M17.3 17.3l1.4 1.4M5.3 18.7l1.4-1.4M17.3 6.7l1.4-1.4", 1.9f, false };
      case Icon::moon: return { "M20 14.5A8.5 8.5 0 0 1 9.5 4a8.5 8.5 0 1 0 10.5 10.5z", 1.9f, false };
      case Icon::play: return { "M6 3.5v17L21 12z", 0, true };
      case Icon::pause: return { "M5 4h5v16H5zM14 4h5v16h-5z", 0, true };
      case Icon::stop: return { "M4.5 4.5h15v15h-15z", 0, true };
      case Icon::record: return { "M20 12a8 8 0 1 1-16 0 8 8 0 0 1 16 0z", 0, true };
      case Icon::write: return { "M3 18l6-9 6 6 6-10M11.6 9a2.6 2.6 0 1 1-5.2 0 2.6 2.6 0 0 1 5.2 0zM17.6 15a2.6 2.6 0 1 1-5.2 0 2.6 2.6 0 0 1 5.2 0z", 1.9f, false };
      case Icon::pencil: return { "M4.5 19.5l1-4L16 5l3 3L8.5 18.5zM14 7l3 3", 1.9f, false };
      case Icon::eraser: return { "M8.5 19.5 4 15 14 4.5l6 6-8.5 9zM9 9.8l6 6M8.5 19.5H20", 1.9f, false };
      case Icon::glue: return { "M8.5 10.5h7l1.5 10H7zM10 10.5V7.5l2-4 2 4v3", 1.9f, false };
      case Icon::hush: return { "M4 9.5h3.5L12 5.5v13l-4.5-4H4zM15.5 9.5l5 5M20.5 9.5l-5 5", 1.9f, false };
      case Icon::fade: return { "M3.5 19 20.5 5v14z", 1.9f, false };
      case Icon::slip: return { "M4 5v14M20 5v14M8 12h8M10.5 9 7.5 12l3 3M13.5 9l3 3-3 3", 1.9f, false };
      case Icon::closed: return { "M10 7l5 5-5 5", 1.9f, false };
      case Icon::unfold: return { "M7 14l5-5 5 5", 1.9f, false };
      case Icon::none: break;
    }
    return { "", 0, false };
  }
  constexpr float ROUND = 7, LINE = 1.5f;
}

const Theme& theme() { return isDark ? DARK : LIGHT; }
void setDark (bool d) { isDark = d; }

Colour palette (int n) {
  static const auto all = [] {
    struct Row { double l, chroma; };
    std::vector<Colour> out;
    for (const Row row : { Row { .87, .1 }, Row { .76, .15 }, Row { .64, .18 }, Row { .49, .18 } }) for (int i = 0; i < HUES; i++) out.push_back (oklch (row.l, row.chroma, 25 + 20 * i));
    return out;
  }();
  return all[(size_t) std::clamp (n, 0, HUES * ROWS - 1)];
}
Colour inkOn (int n) { return n >= 3 * HUES ? WHITE : INK; }
juce::String colorName (int n) {
  static const char* const names[] { "Red", "Orange", "Amber", "Gold", "Yellow", "Lime", "Green", "Emerald", "Teal", "Cyan", "Sky", "Azure", "Blue", "Indigo", "Violet", "Purple", "Magenta", "Pink" };
  static const char* const rows[] { "light", "bright", "medium", "dark" };
  return juce::String (names[n % HUES]) + ", " + rows[n / HUES % ROWS];
}
Colour partInk (int i, int color) {
  static const auto set = [] (Colour first, double l, double c) { std::vector<Colour> out { first }; for (const int h : { 25, 258, 155, 300, 62, 210, 345 }) out.push_back (oklch (l, c, h)); return out; };
  static const auto deep = set (INK, .4, .16), deeper = set (INK, .33, .14), pale = set (WHITE, .88, .11);
  const auto& all = color / HUES == 3 ? pale : color / HUES == 2 ? deeper : deep;
  return all[(size_t) i % all.size()];
}

juce::Font font (float size, Weight w) {
 #if DAW_EXCON
  static const juce::Typeface::Ptr faces[] { juce::Typeface::createSystemTypefaceFor (DawFonts::ExconRegular_otf, DawFonts::ExconRegular_otfSize), juce::Typeface::createSystemTypefaceFor (DawFonts::ExconMedium_otf, DawFonts::ExconMedium_otfSize), juce::Typeface::createSystemTypefaceFor (DawFonts::ExconBold_otf, DawFonts::ExconBold_otfSize) };
  return juce::Font (juce::FontOptions (faces[w == Weight::normal ? 0 : size < 16 ? 1 : 2]).withPointHeight (size));
 #elif JUCE_MAC
  return juce::Font (juce::FontOptions ("Helvetica Neue", w == Weight::normal ? "Regular" : size < 16 ? "Medium" : "Bold", size).withPointHeight (size));
 #elif JUCE_WINDOWS
  return juce::Font (juce::FontOptions ("Segoe UI", w == Weight::bold ? "Bold" : "Regular", size).withPointHeight (size));
 #else
  return juce::Font (juce::FontOptions (size, w == Weight::bold ? juce::Font::bold : juce::Font::plain).withPointHeight (size * .92f));
 #endif
}
float textWidth (const juce::Font& f, const juce::String& s) { return juce::GlyphArrangement::getStringWidth (f, s); }

const juce::Path& iconPath (Icon i) {
  static std::map<Icon, juce::Path> all;
  auto& p = all[i];
  if (p.isEmpty()) p = juce::Drawable::parseSVGPath (drawn (i).path);
  return p;
}
void drawIcon (juce::Graphics& g, Icon i, juce::Rectangle<float> r, Colour c) {
  if (i == Icon::none) return;
  const auto& p = iconPath (i);
  const auto d = drawn (i);
  const float size = std::min (r.getWidth(), r.getHeight()), k = size / 24;
  const auto to = juce::AffineTransform::scale (k).translated (r.getCentreX() - size / 2, r.getCentreY() - size / 2);
  g.setColour (c);
  if (d.filled) g.fillPath (p, to);
  else g.strokePath (p, juce::PathStrokeType (d.width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), to);
}

void tint (juce::Component& c, int n) {
  const bool white = inkOn (n) == WHITE;
  c.setColour (on, inkOn (n)); c.setColour (off, white ? INK : WHITE); c.setColour (well, white ? INK.withAlpha (.3f) : WHITE.withAlpha (.35f)); c.setColour (edge, inkOn (n));
}
void tint (juce::Component& c, const Colour& paper) {
  const bool pale = paper == MASTER;
  c.setColour (on, pale ? INK : WHITE); c.setColour (off, pale ? WHITE : Colour (0xff2b2d35)); c.setColour (well, pale ? WHITE.withAlpha (.35f) : INK.withAlpha (.3f)); c.setColour (edge, pale ? INK : WHITE);
}
void untint (juce::Component& c) { for (const int id : { on, off, well, edge }) c.removeColour (id); }

// ---------- what JUCE draws itself
void Look::refresh() {
  const auto& t = theme();
  setColourScheme ({ t.ground, t.key, t.key, t.line, t.ink, t.key, t.ground, t.ink, t.ink });
  setColour (on, t.ink); setColour (off, t.ground); setColour (well, t.key); setColour (edge, t.line);
  setColour (juce::TextEditor::textColourId, t.ink); setColour (juce::TextEditor::highlightColourId, t.loop.withAlpha (.4f)); setColour (juce::TextEditor::highlightedTextColourId, t.ink);
  setColour (juce::CaretComponent::caretColourId, t.ink); setColour (juce::ResizableWindow::backgroundColourId, t.ground);
  setColour (juce::PopupMenu::backgroundColourId, t.key); setColour (juce::ListBox::backgroundColourId, t.key);
}
void Look::drawPopupMenuBackgroundWithOptions (juce::Graphics& g, int w, int h, const juce::PopupMenu::Options&) {
  const auto& t = theme();
  g.fillAll (t.key);
  g.setColour (t.line); g.drawRect (0, 0, w, h, 1);
}
void Look::getIdealPopupMenuItemSize (const juce::String& text, bool separator, int, int& w, int& h) {
  if (separator) { w = 40; h = 9; return; }
  w = (int) textWidth (font(), text) + 54; h = 25;
}
void Look::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool separator, bool active, bool lit, bool ticked, bool sub, const juce::String& text, const juce::String& keys, const juce::Drawable* picture, const Colour*) {
  const auto& t = theme();
  auto r = area.reduced (6, 0);
  if (separator) { g.setColour (t.line); g.fillRect (r.withSizeKeepingCentre (r.getWidth(), 1)); return; }
  const bool now = lit && active;
  if (now) { g.setColour (t.ink); g.fillRoundedRectangle (r.toFloat(), 5); }
  const auto ink = (now ? t.ground : t.ink).withMultipliedAlpha (active ? 1.f : .45f);
  g.setColour (ink); g.setFont (font());
  auto x = r.reduced (8, 0);
  if (ticked) { juce::Path p; const auto c = x.removeFromLeft (14).toFloat().getCentre(); p.startNewSubPath (c.x - 5, c.y); p.lineTo (c.x - 2, c.y + 4); p.lineTo (c.x + 4, c.y - 4); g.strokePath (p, juce::PathStrokeType (1.8f)); } else x.removeFromLeft (14);
  if (const auto* p = dynamic_cast<const juce::DrawablePath*> (picture)) { // an icon, in the ink of its line
    const auto c = x.removeFromLeft (22).toFloat().getCentre();
    g.strokePath (p->getPath(), juce::PathStrokeType (1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::scale (17 / 24.f).translated (c.x - 8.5f - 2, c.y - 8.5f));
  }
  if (sub) { juce::Path p; const auto c = x.removeFromRight (10).toFloat().getCentre(); p.startNewSubPath (c.x - 2, c.y - 4); p.lineTo (c.x + 2, c.y); p.lineTo (c.x - 2, c.y + 4); g.strokePath (p, juce::PathStrokeType (1.6f)); }
  if (keys.isNotEmpty()) { g.setFont (font (12)); g.drawText (keys, x, juce::Justification::centredRight, true); g.setFont (font()); }
  g.drawText (text, x, juce::Justification::centredLeft, true);
}
void Look::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& b) {
  const auto c = b.findColour (on, true).withMultipliedAlpha (b.isEnabled() ? 1.f : .5f);
  const auto r = juce::Rectangle<int> (w, h).toFloat().reduced (LINE / 2);
  g.setColour (b.findColour (well, true)); g.fillRoundedRectangle (r, std::min (ROUND, (float) h / 4));
  g.setColour (b.hasKeyboardFocus (true) ? c : b.findColour (edge, true)); g.drawRoundedRectangle (r, std::min (ROUND, (float) h / 4), LINE);
  juce::Path p;
  const float x = (float) w - 11, y = (float) h / 2 - 2;
  p.startNewSubPath (x - 4, y); p.lineTo (x, y + 4); p.lineTo (x + 4, y);
  g.setColour (c); g.strokePath (p, juce::PathStrokeType (1.6f));
  b.setColour (juce::ComboBox::textColourId, c);
}
void Look::positionComboBoxText (juce::ComboBox& b, juce::Label& l) {
  l.setBounds (3, 1, b.getWidth() - 20, b.getHeight() - 2);
  l.setFont (font (b.getHeight() < 25 ? 12.f : 13.f)); l.setMinimumHorizontalScale (.85f); l.setBorderSize ({ 0, 4, 0, 0 });
}
void Look::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor& e) { g.setColour (e.findColour (well, true)); g.fillRoundedRectangle (juce::Rectangle<int> (w, h).toFloat().reduced (LINE / 2), std::min (ROUND, (float) h / 4)); }
void Look::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& e) { g.setColour (e.findColour (e.hasKeyboardFocus (true) ? on : edge, true)); g.drawRoundedRectangle (juce::Rectangle<int> (w, h).toFloat().reduced (LINE / 2), std::min (ROUND, (float) h / 4), LINE); }
void Look::drawScrollbar (juce::Graphics& g, juce::ScrollBar& b, int x, int y, int w, int h, bool vertical, int at, int size, bool over, bool down) {
  if (size <= 0) return;
  const auto r = vertical ? juce::Rectangle<int> (x, at, w, size) : juce::Rectangle<int> (at, y, size, h);
  g.setColour (b.findColour (on, true).withAlpha (down ? .7f : over ? .55f : .35f));
  g.fillRoundedRectangle (r.toFloat().reduced (3), 3);
}

void Look::drawCallOutBoxBackground (juce::CallOutBox&, juce::Graphics& g, const juce::Path& shape, juce::Image&) {
  juce::DropShadow (juce::Colours::black.withAlpha (.35f), 10, { 0, 3 }).drawForPath (g, shape);
  g.setColour (theme().key); g.fillPath (shape);
  g.setColour (theme().ink); g.strokePath (shape, juce::PathStrokeType (1.5f));
}

} // namespace ui
