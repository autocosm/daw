#pragma once
/* Plain knobs and lists for all settings of an effect or an instrument, in their groups. Which there are may depend on how the others stand: whoever
   shows them says so again after every change, and those that stay are the same ones as before, so that one can be turned meanwhile. */
#include "../edit/Fields.h"
#include "Controls.h"

namespace ui {

class Settings : public juce::Component {
public:
  using Json = daw::Json;
  struct Source {
    std::function<Json (const std::string& id)> get;
    std::function<void (const std::string& id, const Json&)> set;
    /* Where automation has it now, if it moves it. */
    std::function<std::optional<Json> (const daw::edit::Field&)> moving;
    /* Called when somebody takes it, and with `now` just before it is turned. It gives back whether it can be, and says so if not. */
    std::function<bool (const daw::edit::Field&, bool now)> turn;
    std::function<bool (const daw::edit::Field&)> locked;
  };
  explicit Settings (Source s) : source (std::move (s)) {}
  void show (const std::vector<daw::edit::Field>&);
  /* Forgets the controls, when they are about something else from now on. */
  void clear() { groups.clear(); items.clear(); }
  void sync();
  /* Puts everything into its place, and gives back how high that is. */
  int arrange (int width);
  bool knobsFirst = false; // above the lists of a group, and as many beside each other as fit
  void paint (juce::Graphics&) override;
  juce::Component* find (const std::string& id) const { const auto it = items.find (id); return it == items.end() ? nullptr : it->second.what(); }
private:
  struct Item {
    daw::edit::Field field;
    std::unique_ptr<Knob> knob;
    std::unique_ptr<OneOf> choice;
    juce::Component* what() const { return knob ? static_cast<juce::Component*> (knob.get()) : choice.get(); }
  };
  struct Group { juce::String name; std::vector<Item*> knobs, choices; juce::Rectangle<int> at {}; };
  Json now (const daw::edit::Field&) const;
  Source source;
  std::map<std::string, Item> items;
  std::vector<Group> groups;
};

} // namespace ui
