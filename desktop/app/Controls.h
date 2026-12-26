#pragma once
/* Buttons, knobs, sliders and fields. They hold nothing: each asks for its value when it is told to `sync`, and hands on what somebody does. */
#include "../edit/Dial.h"
#include "../engine/Units.h"
#include "Theme.h"

#include <functional>

namespace ui {

juce::String str (const std::string&);
juce::String plain (double); // no more digits than it needs, and at most two after the point

/* A button with a word or an icon. A right-click goes to `menu`, if there is one. */
class Press : public juce::Button {
public:
  explicit Press (const juce::String& words) : juce::Button (words) { setButtonText (words); start(); }
  Press (Icon i, const juce::String& name) : juce::Button (name), icon (i) { start(); }
  Icon icon = Icon::none;
  float iconSize = 17, size = 13, round = 7;
  Weight weight = Weight::normal;
  bool framed = true, faint = false; // `faint`: it does nothing now, but should not look broken
  Colour fill, fillInk, ink;         // while it is on, and of its icon, where they are special
  Colour ground;                     // while it is off
  juce::String prefix;               // before its icon
  void name (const juce::String& n) { setTitle (n); setName (n); }
  std::function<void()> menu;
  void paintButton (juce::Graphics&, bool over, bool down) override;
  void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) { if (menu) menu(); return; } juce::Button::mouseDown (e); }
  void mouseUp (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) juce::Button::mouseUp (e); }
private:
  void start() { setTitle (getName()); setMouseClickGrabsKeyboardFocus (false); setTriggeredOnMouseDown (false); }
};
/* Puts buttons side by side as one. */
void join (std::initializer_list<juce::Button*>, juce::Rectangle<int>, std::initializer_list<int> widths = {});

/* What a knob or a slider shows, and what somebody does to it. */
struct Handle {
  std::function<double()> get;
  std::function<void (double)> set;
  std::function<bool()> locked; // it follows its automation, and `refused` says so when it is taken
  std::function<void()> refused;
};

/* Drag up and down, or left and right, with Shift finely. Double-click resets, and on the value it lets one type. */
class Knob : public juce::Component {
public:
  Knob (daw::edit::Dial, Handle);
  void sync();
  int dial = 34;       // its size
  float size = 11.5f;  // of the text
  bool title = true;   // whether its name stands under it
  void paint (juce::Graphics&) override;
  void mouseDown (const juce::MouseEvent&) override;
  void mouseDrag (const juce::MouseEvent&) override;
  void mouseUp (const juce::MouseEvent&) override;
  void mouseDoubleClick (const juce::MouseEvent&) override;
  bool keyPressed (const juce::KeyPress&) override;
  void focusGained (FocusChangeType) override { repaint(); }
  void focusLost (FocusChangeType) override { repaint(); }
  std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
  const daw::edit::Dial what;
private:
  juce::Rectangle<int> face() const, words() const;
  void put (double);
  Handle handle;
  double shown = -1e9, place = 0;
  juce::Point<float> last;
  bool turning = false;
  std::unique_ptr<juce::TextEditor> typing;
};

/* The pan of something stereo: a node for each side. Drag one round the dial, or the middle to turn both. */
class SidesKnob : public juce::Component {
public:
  using Get = std::function<std::pair<double, double>()>;
  using Set = std::function<void (double, double)>;
  SidesKnob (Get g, Set s) : get (std::move (g)), set (std::move (s)) { setTitle ("Pan"); setMouseClickGrabsKeyboardFocus (false); }
  void sync();
  int dial = 39;
  float size = 11.5f;
  bool title = true;
  std::function<bool()> locked;
  std::function<void()> refused;
  void paint (juce::Graphics&) override;
  void mouseDown (const juce::MouseEvent&) override;
  void mouseDrag (const juce::MouseEvent&) override;
  void mouseUp (const juce::MouseEvent&) override { key = 0; held = false; }
  void mouseDoubleClick (const juce::MouseEvent&) override;
private:
  juce::Rectangle<float> face() const;
  juce::Point<float> spot (double) const;
  int hit (juce::Point<float>) const; // 1 for left, 2 for right, 0 for neither
  double angle (juce::Point<float>) const;
  Get get; Set set;
  std::pair<double, double> shown { 9, 9 };
  int key = 0;
  bool either = false, held = false;
  double at = 0, value = 0;
  juce::Point<float> last;
};

/* A small slider for zooming: each step changes the size by the same proportion. */
class ZoomSlider : public juce::Component {
public:
  ZoomSlider (const juce::String& name, double min, double max, std::function<double()> get, std::function<void (double)> set) : least (min), most (max), value (std::move (get)), change (std::move (set)) { setTitle (name); setMouseClickGrabsKeyboardFocus (false); }
  void sync() { if (const double p = place(); std::abs (p - shown) > .001) { shown = p; repaint(); } }
  void paint (juce::Graphics&) override;
  void mouseDown (const juce::MouseEvent& e) override { mouseDrag (e); }
  void mouseDrag (const juce::MouseEvent&) override;
private:
  double place() const;
  double least, most, shown = -1;
  std::function<double()> value; std::function<void (double)> change;
};

/* A slider for a value that has even steps. `done` is told when it is let go of. */
class Slide : public juce::Component {
public:
  Slide (const juce::String& name, double min, double max, std::function<double()> get, std::function<void (double)> set, std::function<void()> done) : least (min), most (max), value (std::move (get)), change (std::move (set)), over (std::move (done)) { setTitle (name); setMouseClickGrabsKeyboardFocus (false); }
  void sync() { if (const double v = value(); v != shown) { shown = v; repaint(); } }
  void paint (juce::Graphics&) override;
  void mouseDown (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) { held = true; mouseDrag (e); } }
  void mouseDrag (const juce::MouseEvent&) override;
  void mouseUp (const juce::MouseEvent&) override { if (std::exchange (held, false)) over(); }
private:
  double least, most, shown = -1e9;
  bool held = false;
  std::function<double()> value; std::function<void (double)> change; std::function<void()> over;
};

/* A name that is part of what is around it until it is double-clicked. */
class NameField : public juce::Component {
public:
  NameField (const juce::String& label, std::function<juce::String()> get, std::function<void (juce::String)> set) : value (std::move (get)), change (std::move (set)) { setTitle (label); setMouseClickGrabsKeyboardFocus (false); }
  void sync() { if (const auto now = value(); now != shown) { shown = now; repaint(); } }
  void rename();
  void paint (juce::Graphics&) override;
  void resized() override { if (box) box->setBounds (getLocalBounds()); }
  void mouseDoubleClick (const juce::MouseEvent& e) override { if (! e.mods.isShiftDown() && ! e.mods.isCommandDown()) rename(); }
  float size = 13.5f;
private:
  void end (bool keep);
  std::function<juce::String()> value; std::function<void (juce::String)> change;
  juce::String shown;
  std::unique_ptr<juce::TextEditor> box;
};

/* A number that can always be typed. The arrow keys count up and down. */
class NumberField : public juce::TextEditor {
public:
  NumberField (const juce::String& name, double min, double max, std::function<double()> get, std::function<void (double)> set);
  void sync();
  bool keyPressed (const juce::KeyPress&) override;
  void lookAndFeelChanged() override;
  float size = 15;
private:
  void take();
  double least, most;
  std::function<double()> value; std::function<void (double)> change;
};

/* A list to choose from. */
class Choice : public juce::ComboBox {
public:
  Choice (const juce::String& name, const juce::StringArray& options, std::function<void (int)> chosen);
  void mouseDown (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) juce::ComboBox::mouseDown (e); }
};

/* How high a meter stands for a peak, from 0 to 1, as in the Chrome version. */
float meterHeight (float peak);
/* Falls slowly, for 60 pictures a second. */
struct Fall { float now = 0; int hot = 0; bool tick (float peak); }; // true if it has to be drawn

} // namespace ui
