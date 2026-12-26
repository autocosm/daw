#pragma once
/* The effects of the selected track or bus, or of the master: on the left the chain from top to bottom, which can be put into another order, and beside
   it all settings of one of them. As the Effects view of the Chrome version, which has pictures where this has knobs. */
#include "Routing.h"
#include "Settings.h"

namespace ui {

class Effects : public juce::Component {
public:
  Effects (Host&, bool master);
  ~Effects() override;
  void sync();
  void follow(); // while automation moves something
  /* Which one of a strip is shown. */
  void choose (const std::string& strip, const std::string& effect) { if (! effect.empty()) chosen[strip] = effect; }
  bool drop(); // lets go of one that is dragged
  void resized() override;
  void paint (juce::Graphics&) override;
  void lookAndFeelChanged() override { sync(); }
  Settings settings;
private:
  struct Row; struct Chain;
  std::string strip() const { return main ? std::string() : host.desk().track(); }
  const daw::edit::Fx* now() const { return daw::edit::effectOf (host.desk().song(), strip(), shown); }
  std::vector<daw::edit::Field> fields() const;
  void presets();
  void arrange();
  Host& host;
  const bool main;
  std::unique_ptr<Chain> chain;
  juce::Viewport left, right;
  Opener add { "Add an effect" }, preset { "Preset" };
  Press remove { "Delete" };
  std::map<std::string, std::string> chosen;
  std::string shown, about; // the effect on show, and the strip that it is on
  juce::String title, none;
  Colour paper;
};

/* Where automation has a setting now, if it moves it at all. `lane` is as a project names it. */
std::optional<double> moving (const daw::edit::Desk&, const std::string& strip, const std::string& lane, const daw::edit::Dial&);

} // namespace ui
