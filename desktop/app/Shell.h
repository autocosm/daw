#pragma once
/* All that is in the window: the ribbons, the Tracks view and the line at the foot, and what the commands do. */
#include "Audio.h"
#include "Ribbons.h"
#include "Sheets.h"
#include "Tracks.h"

namespace ui {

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
  void say (const juce::String&) override;
  void projectMenu (juce::Component& under) override;
  void soundCard() override;
  void addTrack() override;
  void removeTracks (const std::vector<std::string>& ids) override;
  void trackMenu (const std::string& id) override;
  void colors (const std::string& id, juce::Component& under) override;
  void signature (const std::string& id, int bar, juce::Rectangle<int> under) override;
  void loadExample() override;
  void switchMode() override;

  // ---------- commands
  void newProject();
  void openProject();
  void save (std::function<void()> then = {});
  void saveAs (std::function<void()> then = {});
  void options();
  void undo (bool redo);
  void copy();
  void paste();
  void duplicate();
  void remove();

  void ask (std::unique_ptr<Sheet>);
  bool asking() const { return sheet != nullptr; }
  void mode (bool dark);
  void follow() { top->follow(); ribbon->follow(); rows->follow(); }

  void resized() override;
  void paint (juce::Graphics&) override;
  bool keyPressed (const juce::KeyPress&) override;
  void mouseDown (const juce::MouseEvent&) override;
  bool keyStateChanged (bool) override { return false; }

  Audio audio;
  Display* display() { return top.get(); }
  Controls* controls() { return ribbon.get(); }
  Tracks* tracks() { return rows.get(); }

private:
  using Desk = daw::edit::Desk;
  void timerCallback() override;
  void heard();
  void trouble (const std::string&);
  void open (const juce::File&);
  juce::File home() const;
  std::vector<std::string> chosenTracks() const;
  void addCopies (const std::vector<daw::edit::Track>&, const juce::String& did);
  juce::Rectangle<int> foot() const { return getLocalBounds().removeFromBottom (26); }

  Look& look;
  juce::PropertiesFile& settings_;
  const juce::File data;
  Desk desk_;
  std::unique_ptr<Display> top;
  std::unique_ptr<Controls> ribbon;
  std::unique_ptr<Tracks> rows;
  std::unique_ptr<Sheet> sheet;
  juce::Component::SafePointer<juce::CallOutBox> callout;
  std::vector<daw::edit::Track> board; // the tracks that were copied last
  juce::String line, card;
  juce::uint32 saidAt = 0;
  std::unique_ptr<juce::VBlankAttachment> frames;
  juce::uint32 drawnAt = 0;
};

} // namespace ui
