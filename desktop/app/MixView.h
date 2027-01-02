#pragma once
/* Mix: the view for hearing and placing all tracks together. It lies over the blocks and leaves the heads of the tracks beside it, with a tab for each of its
   modules. The first is the Field. As src/mix-view.js of the Chrome version. */
#include "Field.h"

namespace ui {

/* Tabs that stand above something dark. The arrow keys go from one to the next. */
class DarkTabs : public juce::Component {
public:
  DarkTabs (const juce::String& name, const juce::StringArray& names, std::function<int()> get, std::function<void (int)> set);
  void sync();
  static constexpr int TALL = 31;
  void resized() override;
  void paint (juce::Graphics&) override;
  bool keyPressed (const juce::KeyPress&) override;
  ~DarkTabs() override;
  Colour color { 0xffdcdde1 }; // of the open one
private:
  struct One;
  std::function<int()> now;
  std::function<void (int)> pick;
  std::vector<std::unique_ptr<One>> tabs;
};

class MixView : public juce::Component {
public:
  explicit MixView (Host&);
  void sync();
  void follow(); // while it is in view
  void visibilityChanged() override;
  void resized() override;
  /* A head of a track was pressed. */
  void chose (const std::string& track) { if (isVisible()) { seen = track; field.setFocus (track); } }
  SoundField field;
private:
  Host& host;
  DarkTabs tabs;
  std::string seen;
};

} // namespace ui
