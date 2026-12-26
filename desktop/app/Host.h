#pragma once
/* What the parts of the window ask of the whole. */
#include "../edit/Desk.h"
#include "Controls.h"

namespace ui {

class Host {
public:
  virtual ~Host() = default;
  virtual daw::edit::Desk& desk() = 0;
  virtual juce::PropertiesFile& settings() = 0;
  /* A line at the foot of the window. */
  virtual void say (const juce::String&) = 0;
  virtual void projectMenu (juce::Component& under) = 0;
  virtual void soundCard() = 0;
  virtual void addTrack() = 0;
  /* Asks first. */
  virtual void removeTracks (const std::vector<std::string>& ids) = 0;
  virtual void trackMenu (const std::string& id) = 0;
  virtual void colors (const std::string& id, juce::Component& under) = 0;
  /* The editor of a time signature: of one that is there, or a new one at a bar. It opens under `under`, on the screen. */
  virtual void signature (const std::string& id, int bar, juce::Rectangle<int> under) = 0;
  /* What can be done to the chosen blocks, `id` being the one that was clicked, to the part inside of the marquee, and to an empty place. */
  virtual void blockMenu (const std::string& id) = 0;
  virtual void areaMenu() = 0;
  virtual void laneMenu (const std::string& track, double time) = 0;
  virtual void openBlock (const std::string& id) = 0;
  virtual void chooseFiles() = 0;
  virtual void loadExample() = 0;
  virtual void switchMode() = 0;
};

/* The settings of a strip that automation moves are shown as they are now, and cannot be turned. */
double heard (const daw::edit::Desk&, const daw::edit::Track&, const char* lane, double set);
bool follows (const daw::edit::Track&, const char* lane);

} // namespace ui
