#pragma once
/* What a frozen track shows in place of its instruments and its notes. */
#include "Controls.h"
#include "Host.h"

namespace ui {

class FrozenCard : public juce::Component {
public:
  explicit FrozenCard (Host&);
  /* Shows itself for a frozen track, and hides for any other. */
  void sync (const daw::edit::Track*);
  /* In the middle of a view, or at its top if there is no room. */
  void place (juce::Rectangle<int>);
  void paint (juce::Graphics&) override;
  Press thaw { "Unfreeze" }, accept { "Accept the freeze" };
private:
  juce::TextLayout laid (int width) const;
  Host& host;
  std::string id;
  juce::String uses;
};

} // namespace ui
