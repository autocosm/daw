#pragma once
/* What the parts of the window ask of the whole. */
#include "../edit/Freeze.h"
#include "../edit/Fetch.h"
#include "../edit/Learn.h"
#include "../edit/Pen.h"
#include "../edit/Touch.h"
#include "Controls.h"

namespace daw::edit { class Workload; }

namespace ui {

class Host {
public:
  virtual ~Host() = default;
  virtual daw::edit::Desk& desk() = 0;
  virtual juce::PropertiesFile& settings() = 0;
  /* What is played by hand, and what is made of it while it is recorded. */
  virtual daw::edit::Touch& touch() = 0;
  virtual daw::edit::Take& take() = 0;
  /* What writes automation. */
  virtual daw::edit::Pen& pen() = 0;
  virtual void record() = 0; // or stops it
  /* Where the sound of every strip is, for whoever draws it. */
  virtual class Hearing& hearing() = 0;
  /* What stands above the panel. */
  enum class Main { play, arrange, mix };
  virtual Main main() const = 0;
  virtual void main (Main) = 0;
  /* What records the notes of tracks so that their instruments can rest. `freeze` also goes back to the notes, or stops what it does, and `acceptFreeze` asks first. */
  virtual daw::edit::Freezer& freezer() = 0;
  virtual void freeze (const std::string& track) = 0;
  virtual void acceptFreeze (const std::string& track) = 0;
  /* What De-Bleed learns with. */
  virtual daw::edit::Learner& learner() = 0;
  /* What gets the recordings of the Sampler. */
  virtual daw::edit::Fetch& fetch() = 0;
  /* A line at the foot of the window. */
  virtual void say (const juce::String&) = 0;
  virtual void projectMenu (juce::Component& under) = 0;
  virtual void soundCard() = 0;
  /* What the song asks of this computer, and the small window about it. */
  virtual const daw::edit::Workload& workload() const = 0;
  virtual void showLoad (juce::Component& under) = 0;
  /* Makes finished files of the song. */
  virtual void exportMix() = 0;
  virtual void addTrack() = 0;
  /* Asks first. */
  virtual void removeTracks (const std::vector<std::string>& ids) = 0;
  /* Of the marked tracks: turns MIDI tracks into one, or two audio tracks into the sides of one. They say so if it cannot be done, and ask about what would be lost. */
  virtual void consolidate() = 0;
  virtual void joinSides() = 0;
  virtual void trackMenu (const std::string& id) = 0;
  virtual void colors (const std::string& id, juce::Component& under) = 0;
  /* The editor of a time signature: of one that is there, or a new one at a bar. It opens under `under`, on the screen. */
  virtual void signature (const std::string& id, int bar, juce::Rectangle<int> under) = 0;
  /* What can be done to the chosen blocks, `id` being the one that was clicked, to the part inside of the marquee, and to an empty place. */
  virtual void blockMenu (const std::string& id) = 0;
  virtual void areaMenu() = 0;
  virtual void laneMenu (const std::string& track, double time) = 0;
  virtual void openBlock (const std::string& id) = 0;
  virtual void openPattern (const std::string& id) = 0; // a block of a drum machine, in Play
  /* An empty block for notes at the playhead, on the selected track. */
  virtual void newBlock() = 0;
  /* What can be done to the chosen notes, `time` being the place in the block that was clicked. */
  virtual void notesMenu (double time) = 0;
  virtual void chooseFiles (const std::string& track = {}) = 0;
  virtual void openProject() = 0;
  virtual void switchMode() = 0;
  /* The size of everything, in percent. It opens a small box under what was pressed. */
  virtual void sizes (juce::Component& under) = 0;
  /* The drums that somebody works on. */
  virtual class Beat& beat() = 0;
  /* What can be done to buses, sends and effects. */
  virtual class Routing& routing() = 0;
  /* Asks before something is lost. `yes` is what the button for it says. */
  virtual void sure (const juce::String& title, const juce::String& lost, const juce::String& yes, std::function<void()>) = 0;
  /* Opens a menu at the mouse, or under what was pressed. */
  virtual void open (juce::PopupMenu&, int width, juce::Component* under = nullptr) = 0;
  /* How loud a strip has been since the last picture, on both sides. An empty id is the master. */
  virtual std::pair<float, float> peak (const std::string& strip) const = 0;
};

/* The settings of a strip that automation moves are shown as they are now, and cannot be turned unless that is recorded. `lane` is "volume", "pan", "left" or "right". */
double heard (const daw::edit::Desk&, const daw::edit::Track&, const char* lane, double set);
bool follows (const daw::edit::Track&, const char* lane);
/* Says that a setting follows its automation, if it does and somebody cannot turn it now. `may` is for the moment before it is turned, and gives back whether it can be. */
bool stuck (Host&, const std::string& strip, const std::string& lane, const juce::String& what);
bool may (Host&, const std::string& strip, const std::string& lane, const juce::String& what);
Handle handleOf (Host&, const std::string& strip, const char* lane);
/* The level of one side of a split strip. */
Handle sideOf (Host&, const std::string& strip, bool right);
/* The snowflake of a track, which freezes it. Plain while the track plays its notes, frosted while it is frozen, and a turning circle while it is recorded, which
   `turnFreeze` turns many times a second. */
void showFreeze (Press&, Host&, const daw::edit::Track&);
void turnFreeze (Press&);
/* What a strip is painted in, and the ink for what stands on it. */
Colour paperOf (const daw::edit::Track&);
void tint (juce::Component&, const daw::edit::Track&);
/* The master fader, in decibels. */
Handle masterOf (Host&);

} // namespace ui
