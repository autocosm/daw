#pragma once
/* The window under Load: what the song asks of this computer, dropouts and why they happened, and which tracks are the heaviest. */
#include "../edit/Load.h"
#include "Controls.h"
#include "Host.h"

namespace ui {

class LoadBox : public juce::Component, private juce::Timer {
public:
  explicit LoadBox (Host&);
  void sync();
  void resized() override;
  void paint (juce::Graphics&) override;
private:
  struct Row : juce::Component {
    Row (Host&, std::string strip);
    void sync (double cost, double most);
    void resized() override { ice.setBounds (getWidth() - 24, 1, 24, 22); }
    void paint (juce::Graphics&) override;
    const std::string id;
    Host& host;
    juce::String name;
    Colour color;
    double cost = 0, most = 1;
    Press ice { Icon::ice, "Freeze" };
  };
  juce::TextLayout laid (const juce::String&, bool soft) const;
  void timerCallback() override;
  Host& host;
  std::vector<std::unique_ptr<Row>> rows;
  juce::String need, foot;
  Press card { "Sound card\u2026"_u };
  juce::uint32 drawn = 0;
};

} // namespace ui
