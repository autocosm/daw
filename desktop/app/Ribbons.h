#pragma once
/* The two ribbons at the top: a dark display with the project's name, the clock and the levels, and below it the controls. The clock and the
   transport stand in the middle, one above the other. */
#include "Tools.h"

namespace ui {

class Display : public juce::Component {
public:
  explicit Display (Host&);
  void sync();
  void follow();
  void resized() override;
  void paint (juce::Graphics&) override;
  juce::Component& menuButton() { return project; }
  juce::Component& loadButton() { return load; }
private:
  struct Project : juce::Button { // the name, and what the state of it is
    explicit Project (Host& h) : juce::Button ("Project"), host (h) { setMouseClickGrabsKeyboardFocus (false); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
    juce::String name, state;
    int wide() const;
    Host& host;
  };
  struct Load : juce::Button {
    Load() : juce::Button ("Load") { setMouseClickGrabsKeyboardFocus (false); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
    double load = 0;
    bool hot = false; // the sound dropped out a moment ago
  };
  struct Master : juce::Component { // the fader rides on its own meter
    explicit Master (Host& h) : host (h), handle (masterOf (h)) { setTitle ("Master volume"); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    double place() const;
    void put (double);
    Host& host;
    Handle handle;
    bool held = false;
    Fall fall;
    double seen = -1, at = 0;
    float last = 0;
  };
  juce::Rectangle<int> clockArea() const;
  Host& host;
  Project project;
  Load load;
  Master master;
  juce::String bar, beat, time;
  bool counting = false;
  int tick = 0;
};

class Controls : public juce::Component {
public:
  explicit Controls (Host&);
  void sync();
  void follow();
  void resized() override;
  void paint (juce::Graphics&) override;
  juce::Rectangle<int> signatureArea() const { return localAreaToGlobal (sign.getBounds()); }
  Press views[3] { Press { "Play" }, Press { "Arrange" }, Press { "Mix" } }; // what stands above the panel
  Press size { "AA" }; // of everything
  Press tool { Icon::pointer, "Tool" }, too { Icon::marquee, "Tool while a key is held" };
  void show (Tool first, Tool second);
  Press split { Icon::cut, "Split at the playhead" }, bring { "Import" }, out { "Export" };
  Press undo { Icon::undo, "Undo" }, redo { Icon::redo, "Redo" }, copy { Icon::copy, "Duplicate" }, paste { Icon::paste, "Paste" }, remove { Icon::trash, "Delete" };
private:
  Host& host;
  Press sign { "4/4" };
  NumberField tempo;
  Press play { Icon::play, "Play" }, stop { Icon::stop, "Stop" }, record { Icon::record, "Record notes" }, write { Icon::write, "Write automation" };
  Press loop { Icon::loop, "Loop" }, click { Icon::click, "Metronome click" }, count { "1234" }, snap { Icon::snap, "Snap to grid" };
  Press mode { Icon::sun, "Switch to light mode" };
  int signWide = 0;
  bool names = true, few = false; // the names of the fields, and no buttons for what the menus have as well
};

} // namespace ui
