#pragma once
/* One effect of a strip or of the master: its name and its presets on the left, and beside them everything that can be set. Or, for "+", all kinds of
   effects to choose from. The tabs that lead here are in Panel.h. In the middle is the picture of the effect, where there is one: see Picture.h. */
#include "Picture.h"
#include "Settings.h"
#include "Sound.h"

namespace ui {

class Effects : public juce::Component {
public:
  explicit Effects (Host&);
  ~Effects() override;
  /* Which strip, or the master for an empty id, and whether it offers new effects instead of the one that is open. */
  void show (const std::string& strip, bool adding);
  void sync();
  void follow(); // while automation moves something
  /* Which effect of a strip is open from now on. */
  void choose (const std::string& of, const std::string& effect) { if (! effect.empty()) chosen[of].id = effect; }
  const std::string& shown() const { return open; } // empty while it offers new ones
  void resized() override;
  void visibilityChanged() override;
  void paint (juce::Graphics&) override;
  void lookAndFeelChanged() override { sync(); }
  Picture* picture() const { return view.get(); }
  Settings settings;
  Library presets;
private:
  struct Kinds; struct Power;
  const daw::edit::Fx* now() const { return daw::edit::effectOf (host.desk().song(), strip, open); }
  std::vector<daw::edit::Field> fields() const;
  void advise (const daw::edit::Preset&);
  void arrange();
  void look();
  Host& host;
  std::unique_ptr<Kinds> kinds;
  std::unique_ptr<Power> power;
  juce::Viewport left, right, all;
  std::unique_ptr<Subject> subject;
  std::unique_ptr<Picture> view; // of `subject`
  Press remove { "Delete" };
  struct Last { std::string id; size_t place = 0; }; // the one after it opens when it is deleted
  std::map<std::string, Last> chosen;
  std::string strip, open, about;
  bool adding = false;
  juce::String name, note;
  Colour paper;
};

/* Where automation has a setting now, if it moves it at all. `lane` is as a project names it. */
std::optional<double> moving (const daw::edit::Desk&, const std::string& strip, const std::string& lane, const daw::edit::Dial&);
/* The same for any setting, such as a list. */
std::optional<daw::Json> led (Host&, const std::string& strip, const std::string& lane);

} // namespace ui
