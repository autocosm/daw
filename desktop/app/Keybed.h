#pragma once
/* The foot of the window: what plays notes by hand. A piano to click on, the pedal and the wheels beside it, and above them the switch that makes a
   piano of the computer's keyboard. As the footer of the Chrome version. */
#include "Host.h"

namespace ui {

class Keybed : public juce::Component, private juce::Timer {
public:
  explicit Keybed (Host&);
  bool keys = true; // or only the row above them, while the Mixer needs the room
  int tall() const { return keys ? 108 : 45; }

  void sync();   // another track, or its color
  void light();  // other notes are held
  void say (const juce::String&, const juce::String& aside);
  void midi (const juce::StringArray& keyboards);
  void resized() override;
  void paint (juce::Graphics&) override;
  void lookAndFeelChanged() override { sync(); repaint(); }

  // ----- the computer's keyboard as a piano
  bool typing() const { return on_; }
  void setTyping (bool);
  /* A key went down. False if it is none of the piano's. */
  bool press (const juce::KeyPress&);
  /* Lets go of what is no longer held down, or of all. */
  void lift (bool all = false);

  int octave = 4;
  double velocity = 100;
  int base() const { return (octave + 1) * 12; }

private:
  struct Piano : juce::Component {
    explicit Piano (Keybed& k) : bed (k) { setTitle ("Piano keys"); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) { at = -1; mouseDrag (e); } }
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    int many() const { return getWidth() < 560 ? 13 : 25; }
    juce::Rectangle<float> key (int i) const;
    int under (juce::Point<float>) const; // the key, or -1
    Keybed& bed;
    int at = -1;
  };
  struct Wheel : juce::Component {
    Wheel (Keybed& k, daw::edit::Steering::Kind which, const juce::String& name) : bed (k), kind (which) { setTitle (name); setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override { put (0); }
    double place() const; // from -1 or 0 to 1
    void put (double);
    Keybed& bed;
    const daw::edit::Steering::Kind kind;
    double was = 0;
    bool held = false;
  };
  struct Switch : juce::Button {
    Switch() : juce::Button ("Play from keyboard") { setMouseClickGrabsKeyboardFocus (false); setClickingTogglesState (true); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
    Colour paint_;
  };
  void setOctave (int);
  void setVelocity (double);
  void timerCallback() override { if (! host.touch().glide()) stopTimer(); }
  void bend (double to) { host.touch().bendTo (to); startTimer (12); }
  void words();
  Host& host;
  bool on_ = false;
  Switch typing_;
  Press lower { "\u2212"_u }, higher { "+" }, softer { "\u2212"_u }, louder { "+" };
  Press pedal { "Sustain" };
  Piano piano { *this };
  Wheel bender { *this, daw::edit::Steering::bend, "Pitch bend" }, modder { *this, daw::edit::Steering::mod, "Mod wheel" };
  juce::String from, loud, gear { "Plug in a MIDI keyboard" }, line, aside;
  int shown = 0;
  std::map<int, std::string> fingers; // the keys that are down: the code, and what plays
};

} // namespace ui
