#pragma once
/* The panel below the Tracks view: a line to drag it higher or lower by, a tab for each thing that it can show, and one of them. It stands on
   the color of the selected track. */
#include "Host.h"

namespace ui {

class Panel : public juce::Component {
public:
  explicit Panel (Host&);
  void add (const juce::String& name, juce::Component&);
  void sync();
  int tall() const { return high; }
  static constexpr int LEAST = 90 + 35;
  std::function<void()> moved; // it is higher or lower now
  int most = 2000;             // and no higher than this
  void resized() override;
  void paint (juce::Graphics&) override;
  void mouseMove (const juce::MouseEvent&) override;
  void mouseDown (const juce::MouseEvent& e) override { was = e.y < GRIP ? high : 0; }
  void mouseDrag (const juce::MouseEvent&) override;
  void mouseDoubleClick (const juce::MouseEvent& e) override { if (e.y < GRIP) size (USUAL); }
private:
  static constexpr int GRIP = 8, TABS = 27, USUAL = 300;
  void size (int);
  struct Tab { juce::String name; juce::Component* what; };
  std::vector<Tab> tabs;
  Host& host;
  size_t open = 0;
  int high = USUAL, was = 0;
};

} // namespace ui
