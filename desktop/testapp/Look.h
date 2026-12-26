#pragma once
/* The DAW's colors and controls, as in styles.css and src/colors.js. */
#include <juce_gui_basics/juce_gui_basics.h>

namespace look {

using juce::Colour;

inline const Colour ground { 0xff24252b }, ink { 0xfff0f0f3 }, soft { 0xffb3b5bf }, line { 0xff4b4d58 }, key { 0xff33353e }, dark { 0xff1c1a26 }, black { 0xff17161c }, red { 0xffd3222a }, lamp { 0xffff6b6b };

/* A track's color as projects keep it, 18 times the row plus the hue. */
Colour palette (int);
/* The color of the nth new track: 18 hues, first the bright ones, then medium, light and dark. */
Colour paint (int n);
/* What can be read on such a color. */
Colour inkOn (int n);

juce::Font font (float size = 13, bool strong = false);

/* What controls are drawn in. A panel sets them, and everything in it takes them on. */
enum ColourIds { on = 0x7da0001, off = 0x7da0002, well = 0x7da0003 };
void tint (juce::Component&, int n); // to be painted on in the nth color
void untint (juce::Component&);      // on the ground

class Look : public juce::LookAndFeel_V4 {
public:
  Look();
  void drawButtonBackground (juce::Graphics&, juce::Button&, const Colour&, bool over, bool down) override;
  void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
  void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
  void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
  juce::Font getComboBoxFont (juce::ComboBox&) override { return font(); }
  juce::Font getPopupMenuFont() override { return font(); }
  juce::Font getLabelFont (juce::Label&) override { return font(); }
  void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float at, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
};

/* A button with a picture: the shapes of the transport. */
class IconButton : public juce::Button {
public:
  enum Icon { play, stop, record, start };
  IconButton (Icon, const juce::String& name);
  void paintButton (juce::Graphics&, bool over, bool down) override;
private:
  const Icon icon;
};

/* Text over as many lines as it takes. */
class Text : public juce::Component {
public:
  explicit Text (float size = 13, bool strong = false) : face (font (size, strong)) { setInterceptsMouseClicks (false, false); }
  void set (const juce::String&);
  const juce::String& get() const { return text; }
  int heightFor (int width) const;
  void paint (juce::Graphics&) override;
  bool faint = false;
private:
  juce::AttributedString laidOut (Colour) const;
  juce::Font face;
  juce::String text;
};

/* Two bars that show how loud something is. */
class Meter : public juce::Component {
public:
  void set (float left, float right);
  void paint (juce::Graphics&) override;
private:
  float now[2] {}, held[2] {};
  juce::uint32 since[2] {};
};

} // namespace look
