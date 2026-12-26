#pragma once
/* The steps of the test, one panel each. Every panel tells `Checks` what came of it. */
#include "../engine/ProjectFile.h"
#include "../app/Audio.h"
#include "Look.h"
#include "Timeline.h"

enum class Step { sound, recording, delay, midi, project, timeline };
inline constexpr int STEPS = 6;

/* What is known of each step. The report is made from it. */
struct Checks : juce::ChangeBroadcaster {
  enum State { open, good, bad };
  struct Check { State state = open; juce::StringArray lines; };
  Check all[STEPS];
  void set (Step s, State state, const juce::StringArray& lines) { all[(int) s] = { state, lines }; sendChangeMessage(); }
  const Check& operator[] (Step s) const { return all[(int) s]; }
};

/* What the panels share. */
struct Shared {
  Audio audio;
  Checks checks;
  juce::PropertiesFile* settings;
  std::unique_ptr<juce::FileChooser> chooser; // one window at a time
  std::function<void()> cardChanged;
  /* Plays a project, or what is open in the project panel again with nothing. */
  void play (std::shared_ptr<const daw::Project>, const daw::SoundMap&);
  explicit Shared (juce::PropertiesFile* p) : audio (p), settings (p) {}
  juce::File folder (const juce::String& key, const juce::File& otherwise) const { const auto s = settings ? settings->getValue (key) : juce::String(); return s.isNotEmpty() && juce::File (s).isDirectory() ? juce::File (s) : otherwise; }
  void remember (const juce::String& key, const juce::File& f) { if (settings) settings->setValue (key, f.getFullPathName()); }
};

class Panel : public juce::Component {
public:
  Panel (Shared&, int color);
  void paint (juce::Graphics&) override;
  void resized() final;
  virtual void tick() {}  // about 30 times a second while it is seen
  virtual void shown() {}
  virtual void hidden() {}
protected:
  virtual void lay (juce::Rectangle<int> area) = 0; // below the title
  void add (std::initializer_list<juce::Component*>);
  /* Puts things side by side, each as wide as its number says, and gives back what is left below. */
  static juce::Rectangle<int> row (juce::Rectangle<int> area, int height, std::initializer_list<std::pair<juce::Component*, int>>, int gap = 8);
  static void below (juce::Rectangle<int>& area, look::Text&, int gap = 10);
  Shared& all;
  look::Text title { 19, true }, about, status;
};

std::unique_ptr<Panel> soundPanel (Shared&), recordingPanel (Shared&), delayPanel (Shared&), midiPanel (Shared&), timelinePanel (Shared&);

/* Kept apart, since the check that runs by itself uses it too. */
class ProjectPanel : public Panel {
public:
  explicit ProjectPanel (Shared&);
  ~ProjectPanel() override;
  void tick() override;
  void hidden() override;
  void open (const juce::File&, std::function<void()> then = {});
  void saveInto (const juce::File& folder);
  void play();
  const std::shared_ptr<const daw::Project>& project() const { return current; }
private:
  class Overview;
  void lay (juce::Rectangle<int>) override;
  void tell();
  void again(); // after the sound card has changed
  juce::TextButton openFolder { "Open a folder" }, openZip { "Open a zip" }, example { "Make an example" }, save { "Save into a folder" }, loop { "Loop" };
  look::IconButton start { look::IconButton::start, "Back to the start" }, playStop { look::IconButton::play, "Play" }, stop { look::IconButton::stop, "Stop" };
  look::Text time { 19, true };
  look::Meter meter;
  std::unique_ptr<Overview> overview;
  std::shared_ptr<daw::ProjectFile> file;
  std::shared_ptr<const daw::Project> current;
  daw::SoundMap sounds;
  double soundRate = 0;
  juce::ThreadPool worker { juce::ThreadPoolOptions().withNumberOfThreads (1).withThreadName ("DAW open") };
  juce::String opened, saved, problem;
  double played = 0, lastPlace = 0, loudest = 0; int gapsBefore = 0, gaps = 0; double mostLoad = 0;
};
