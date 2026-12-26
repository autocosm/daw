#pragma once
/* What is below the Tracks view: a line to drag it higher or lower by, a switch between the details of the selected track and the Mixer, a tab for
   each of the details, and one of all that. The details stand on the color of the track. */
#include "Host.h"

namespace ui {

class Panel : public juce::Component {
public:
  explicit Panel (Host&);
  void add (const juce::String& name, juce::Component&);
  void setMixer (juce::Component&);
  void sync();
  /* Opens a tab, by its place, or the Mixer. */
  void show (size_t tab);
  void showMixer (bool);
  bool mixing() const { return console; }
  size_t shown() const { return open; }
  /* Whether a tab can be chosen at all, and what it is called. */
  void offer (size_t tab, bool, const juce::String& name = {});
  int tall (int window) const; // how high it would like to be
  static constexpr int LEAST = 90 + 35;
  std::function<void()> moved; // it is higher or lower now, or shows something else
  int most = 2000;             // and no higher than this
  void resized() override;
  void paint (juce::Graphics&) override;
  void mouseMove (const juce::MouseEvent&) override;
  void mouseDown (const juce::MouseEvent& e) override { was = e.y < GRIP ? getHeight() : 0; }
  void mouseDrag (const juce::MouseEvent&) override;
  void mouseDoubleClick (const juce::MouseEvent& e) override;
private:
  static constexpr int GRIP = 8, TABS = 27, USUAL = 300;
  void size (int);
  void turned();
  struct Tab : juce::Button {
    Tab (Panel& p, const juce::String& n, juce::Component& c) : juce::Button (n), panel (p), what (c) { setMouseClickGrabsKeyboardFocus (false); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
    Panel& panel;
    juce::Component& what;
    bool offered = true;
  };
  std::vector<std::unique_ptr<Tab>> tabs;
  Press details { "Details" }, mixer { "Mixer" };
  juce::Component* desk = nullptr;
  Host& host;
  size_t open = 0;
  bool console = false;
  int high = 0, tallMixer = 0, was = 0; // 0 as long as nobody has dragged it
  Colour paper, ink;
};

} // namespace ui
