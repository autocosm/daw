#pragma once
/* All that is in the window: the ribbons, the Tracks view, the panel below it and the keyboard at the foot, and what the commands do. */
#include "Audio.h"
#include "Beat.h"
#include "Effects.h"
#include "Exporting.h"
#include "Keybed.h"
#include "Load.h"
#include "MixView.h"
#include "Mixer.h"
#include "Panel.h"
#include "PianoRoll.h"
#include "PlayView.h"
#include "Ribbons.h"
#include "Sheets.h"
#include "Sound.h"
#include "Tracks.h"

#include <variant>

namespace ui {

/* "This, that, and the other" */
juce::String listed (const juce::StringArray&);
/* What stands beside a command in a menu, as this computer writes it. */
juce::String keysOf (int key, bool shift = false);
void item (juce::PopupMenu&, const juce::String& text, const juce::String& shortcut, bool active, std::function<void()>, bool on = false);

class Shell : public juce::Component, public Host, private juce::Timer {
public:
  /* `data` is the app's own folder. */
  Shell (Look&, juce::PropertiesFile&, const juce::File& data);
  ~Shell() override;

  /* Opens the sound card, and the project that was open last. */
  void begin();
  /* Settles what becomes of changes that are not saved, and calls `then` unless somebody would rather stay. */
  void leave (std::function<void()> then);

  // ---------- Host
  daw::edit::Desk& desk() override { return desk_; }
  juce::PropertiesFile& settings() override { return settings_; }
  daw::edit::Touch& touch() override { return touch_; }
  daw::edit::Take& take() override { return take_; }
  daw::edit::Pen& pen() override { return pen_; }
  void record() override;
  Hearing& hearing() override { return ears; }
  Main main() const override { return above; }
  void main (Main) override;
  daw::edit::Freezer& freezer() override { return ice; }
  daw::edit::Learner& learner() override { return learner_; }
  daw::edit::Fetch& fetch() override { return fetch_; }
  void freeze (const std::string& track) override;
  void acceptFreeze (const std::string& track) override;
  void say (const juce::String&) override;
  void projectMenu (juce::Component& under) override;
  void soundCard() override;
  const daw::edit::Workload& workload() const override { return work; }
  void showLoad (juce::Component& under) override;
  void exportMix() override;
  void addTrack() override;
  void removeTracks (const std::vector<std::string>& ids) override;
  void consolidate() override;
  void joinSides() override;
  void trackMenu (const std::string& id) override;
  void colors (const std::string& id, juce::Component& under) override;
  void signature (const std::string& id, int bar, juce::Rectangle<int> under) override;
  void blockMenu (const std::string& id) override;
  void areaMenu() override;
  void laneMenu (const std::string& track, double time) override;
  void openBlock (const std::string& id) override;
  void openPattern (const std::string& id) override;
  void newBlock() override;
  void notesMenu (double time) override;
  void chooseFiles (const std::string& track = {}) override;
  void openProject() override;
  void sizes (juce::Component& under) override;
  void switchMode() override;
  Routing& routing() override { return routes; }
  Beat& beat() override { return rhythm; }
  void sure (const juce::String& title, const juce::String& lost, const juce::String& yes, std::function<void()>) override;
  void open (juce::PopupMenu&, int width, juce::Component* under = nullptr) override;
  std::pair<float, float> peak (const std::string& strip) const override { const auto it = peaks.find (strip); return it == peaks.end() ? std::pair (0.f, 0.f) : it->second; }

  // ---------- commands
  void newProject();
  void openDemo (const juce::String& id);
  void missing(); // says what this version cannot play of the song
  void save (std::function<void()> then = {});
  void saveAs (std::function<void()> then = {});
  void options();
  void undo (bool redo);
  bool copy();
  bool copyTracks();
  void duplicateTracks();
  void cut();
  void paste (std::optional<double> time = {});
  void duplicate();
  void remove (bool close = false); // `close` has what comes after deleted blocks move up
  /* Brings files in, on a track if one is given. */
  void importFiles (const std::vector<juce::File>&, const std::string& row, double time);

  void ask (std::unique_ptr<Sheet>);
  Sheet* asked() const { return sheet.get(); }
  const juce::String& said() const { return line; }
  bool asking() const { return sheet != nullptr; }
  void mode (bool dark);
  /* The size of everything, in percent. 100 is a notch below the size that all of it is drawn in, as in the Chrome version. */
  int size() const { return std::clamp (settings_.getIntValue ("size", 100), 75, 150); }
  float scale() const { return (float) size() / 100 * 12 / 13; }
  void zoom (int percent);
  std::function<void()> sized;
  void follow();

  void resized() override;
  void paint (juce::Graphics&) override;
  bool keyPressed (const juce::KeyPress&) override;
  void modifierKeysChanged (const juce::ModifierKeys&) override;
  void mouseDown (const juce::MouseEvent&) override;
  bool keyStateChanged (bool down) override { if (! down) bed->lift(); return false; }

  Audio audio;
  Display* display() { return top.get(); }
  Controls* controls() { return ribbon.get(); }
  Tracks* tracks() { return rows.get(); }
  PianoRoll* notes() { return roll.get(); }
  Sound* sound() { return voice.get(); }
  Effects* effects() { return effects_.get(); }
  Mixer* mixer() { return console.get(); }
  PlayView* stage() { return play.get(); }
  MixView* mix() { return mixing.get(); }
  Panel* details() { return panel.get(); }
  Keybed* keybed() { return bed.get(); }

private:
  using Desk = daw::edit::Desk;
  void timerCallback() override;
  void heard();
  void trouble (const std::string&);
  void open (const juce::File&);
  juce::File home() const;
  std::vector<std::string> chosenTracks() const;
  void addCopies (const std::vector<daw::edit::Track>&, const juce::String& did);
  juce::String boardText() const;
  juce::String names (const std::vector<std::string>& ids) const;
  struct Incoming;
  void partsOf (std::shared_ptr<Incoming>);
  void sidesOf (std::shared_ptr<Incoming>);
  void arrive (std::shared_ptr<Incoming>);
  void chooseSample (const std::string& track, const std::string& pad); // for the keys, or for a drum
  void loadSample (const juce::File&, const std::string& track, const std::string& pad);
  void words(); // the line at the foot
  void joinThese (const std::string& left, const std::string& right);
  void strip (bool pan, double value); // from the faders of a MIDI keyboard
  bool inNotes() const { return roll->working(); }

  Look& look;
  juce::PropertiesFile& settings_;
  const juce::File data;
  Desk desk_;
  daw::edit::Take take_ { desk_ };
  daw::edit::Touch touch_ { desk_, take_ };
  daw::edit::Pen pen_ { desk_ };
  daw::edit::Freezer ice { desk_ };
  daw::edit::Learner learner_ { desk_ };
  daw::edit::Fetch fetch_;
  daw::edit::Workload work;
  Hearing ears { *this };
  Main above = Main::arrange;
  std::unique_ptr<MixView> mixing;
  std::unique_ptr<PlayView> play;
  void measure();
  double measuredAt = 0; // when the work of the strips was asked for last, or 0 while nothing plays
  std::string measured;  // the song that it was
  std::unique_ptr<Display> top;
  std::unique_ptr<Controls> ribbon;
  std::unique_ptr<Tracks> rows;
  std::unique_ptr<Sound> voice;
  std::unique_ptr<PianoRoll> roll;
  std::unique_ptr<Effects> effects_;
  std::unique_ptr<Mixer> console;
  std::unique_ptr<Panel> panel;
  Routing routes { *this };
  Beat rhythm;
  std::map<std::string, std::pair<float, float>, std::less<>> peaks; // of every strip, since the last picture
  std::unique_ptr<Keybed> bed;
  std::unique_ptr<Sheet> sheet;
  juce::Component::SafePointer<juce::CallOutBox> callout;
  std::variant<std::monostate, std::vector<daw::edit::Track>, daw::edit::Copied, daw::edit::CopiedNotes> board; // the tracks, blocks or notes that were copied last
  std::unique_ptr<juce::FileChooser> chooser;
  juce::String line, card;
  juce::uint32 saidAt = 0;
  bool played = false, focused = true;
  std::unique_ptr<juce::VBlankAttachment> frames;
  juce::uint32 drawnAt = 0;
};

} // namespace ui
