#pragma once
/* The DAW's colors, type and icons, as in styles.css, src/colors.js and src/controls.js of the Chrome version, light and dark. */
#include <juce_gui_basics/juce_gui_basics.h>

namespace ui {

using juce::Colour;

/* Text with signs that ASCII has not. */
inline juce::String operator""_u (const char* s, size_t n) { return juce::String::fromUTF8 (s, (int) n); }

/* The casing follows light or dark. A track's color is the same in both, and so is the display at the top. */
struct Theme {
  bool dark;
  Colour ground, ink, soft, line, key;  // of the casing, and of what can be pressed on it
  Colour lane, bar, beat, loopGround;   // of the timeline
  Colour loop, loopInk, playhead, record, level, faint;
};
const Theme& theme();
void setDark (bool);

inline const Colour INK { 0xff17161c }, WHITE { 0xffffffff }, DISPLAY { 0xff1c1a26 }, BUS { 0xff5b5e69 }, MASTER { 0xffc3c6d1 }, SOLO { 0xffffd23f }, ICE { 0xffbfe3f5 }, HOT { 0xffff5a5f };

/* Track colors are kept as 18 times the row plus the hue. */
constexpr int HUES = 18, ROWS = 4;
Colour palette (int);
Colour inkOn (int color);
juce::String colorName (int);
/* On a track with several instruments, the notes of each have their own ink. */
Colour partInk (int part, int color);

/* Small text is never heavier than medium, as in the Chrome version: bold is for titles and the display. */
enum class Weight { normal, bold };
juce::Font font (float size = 13, Weight = Weight::normal);
float textWidth (const juce::Font&, const juce::String&);

/* The line icons, drawn on a grid of 24 by 24. */
enum class Icon { none, loop, click, snap, undo, redo, cut, copy, paste, trash, add, close, fit, mono, stereo, split, ice, pointer, marquee, fold, lanes, wide, high, tape, sun, moon, play, pause, stop, record, write, pencil, eraser, glue, hush, fade, slip, unfold, closed, wait };
const juce::Path& iconPath (Icon);
void drawIcon (juce::Graphics&, Icon, juce::Rectangle<float>, Colour);

/* What controls are drawn in: ink, what is written on ink, and the ground of a list. A panel sets them and everything in it takes them on. */
enum Inks { on = 0x7da0001, off = 0x7da0002, well = 0x7da0003, edge = 0x7da0004 };
void tint (juce::Component&, int color); // to stand on the color of a track
void tint (juce::Component&, const juce::Colour& paper); // or on that of a bus, or of the master
void untint (juce::Component&);          // on the casing

class Look : public juce::LookAndFeel_V4 {
public:
  Look() { refresh(); }
  void refresh(); // after `setDark`
  juce::Font getPopupMenuFont() override { return font(); }
  void drawPopupMenuBackgroundWithOptions (juce::Graphics&, int w, int h, const juce::PopupMenu::Options&) override;
  void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>&, bool separator, bool active, bool lit, bool ticked, bool sub, const juce::String& text, const juce::String& keys, const juce::Drawable*, const Colour*) override;
  void getIdealPopupMenuItemSize (const juce::String& text, bool separator, int standard, int& w, int& h) override;
  int getPopupMenuBorderSize() override { return 6; }
  juce::Font getComboBoxFont (juce::ComboBox&) override { return font(); }
  void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
  void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
  juce::Font getLabelFont (juce::Label& l) override { return l.getFont(); }
  void fillTextEditorBackground (juce::Graphics&, int w, int h, juce::TextEditor&) override;
  void drawTextEditorOutline (juce::Graphics&, int w, int h, juce::TextEditor&) override;
  void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int at, int size, bool over, bool down) override;
  void drawCallOutBoxBackground (juce::CallOutBox&, juce::Graphics&, const juce::Path&, juce::Image&) override;
  int getCallOutBoxBorderSize (const juce::CallOutBox&) override { return 14; }
  float getCallOutBoxCornerSize (const juce::CallOutBox&) override { return 9; }
  void drawResizableFrame (juce::Graphics&, int, int, const juce::BorderSize<int>&) override {} // which JUCE draws into menus
  int getDefaultScrollbarWidth() override { return 12; }
  int getMinimumScrollbarThumbSize (juce::ScrollBar&) override { return 28; }
};

} // namespace ui
