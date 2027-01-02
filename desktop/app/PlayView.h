#pragma once
/* Play: the view for making parts of a song by playing with them. It fills the top of the window, with a tab for each of its modules. The first is Drums: the
   steps of a drum machine, a row for each drum, and above them where its patterns play in the song. As src/play-view.js, src/play-drums.js and the grid of
   src/drum-view.js of the Chrome version. */
#include "Beat.h"
#include "MixView.h"

namespace ui {

/* The steps, in rows of one drum each, with the controls of the drums at the left. */
class DrumStage : public juce::Component, public juce::FileDragAndDropTarget {
public:
  explicit DrumStage (Host&);
  ~DrumStage() override;
  void sync();
  void follow(); // while it is in view
  void reveal(); // the block that is edited, in the strip of the song
  /* A key that nothing in it took: up and down choose a drum, and a number puts so many hits into the step under the mouse. */
  bool key (const juce::KeyPress&);
  void resized() override;
  void paint (juce::Graphics&) override;
  void mouseDown (const juce::MouseEvent&) override;
  static constexpr int SIDE = 186, ROW = 28, STEPS = 194, RIGHT = 20;
  /* Somebody dropped a sound file on a drum. */
  std::function<void (const juce::File&, const std::string& track, const std::string& drum)> load;
  std::function<void (const std::string& track)> arranged; // Arrange opened for a block of it
  bool isInterestedInFileDrag (const juce::StringArray&) override { return load != nullptr; }
  void filesDropped (const juce::StringArray&, int x, int y) override;
  bool chase() const;    // whether the steps go along with the song
  void chase (bool);

  // ---------- what is on show
  struct Part { std::string id; juce::String letter; int from = 0, to = 0, step = 0; bool now = false; }; // a block, in which columns, and which of its steps comes first
  struct Show {
    int first = -1, many = 0, pages = 1, from = 0;
    bool paged = false;
    double start = 0, end = 0;
    int columns = 0;
    std::vector<int> bars;                       // where they begin
    std::vector<int> part;                       // of every column, or -1 between blocks
    std::vector<Part> parts;
    std::map<std::pair<int, int>, std::vector<float>> hits; // how hard, by note and column
    int barOf (int column) const;
    bool sees (double t) const { return t >= start - 1e-6 && t < end - 1e-6; }
  };
  const Show& shown() const { return now; }
  /* Where a step is, in this component. */
  juce::Rectangle<int> spotOf (int row, int column) const;
  juce::Component& grid();
  juce::Component* head (int row); // what stands before the steps of a drum

private:
  class Slim; class Song_; class Bars; class Grid; class Rows;
  void look();
  void arrange();
  void song (const std::string& track);
  void page (int first);
  void letters();
  Host& host;
  Beat& beat;
  Show now;
  std::string of;    // the track on show
  std::string heads; // its drums
  bool ran = false;

  NameField name;
  Opener groups { "Group of drums" };
  Press mute { "M" }, solo { "S" }, ice { Icon::ice, "Freeze" };
  Fall fall;
  Opener kit { "Kit" };
  Press save { "Save\u2026"_u }, forget { Icon::close, "Delete this kit" }, add { "Add a drum" };
  std::unique_ptr<Song_> strip;
  juce::Component bar;
  juce::OwnedArray<Press> patterns, pages;
  Press fresh { "+" };
  Choice whom, steps, brush, swell;
  Opener list { "Pattern" };
  Slide swing;
  Press along { "Follow" }, twice { "Double" }, wipe { "Clear" };
  std::vector<std::pair<juce::String, juce::Rectangle<int>>> words; // in the bar
  juce::String said;                                                // what the letters and the pages were made for
  std::unique_ptr<Bars> line;
  juce::Viewport field;
  std::unique_ptr<Rows> rows;
  Press first { "Add drums" }; // to a song without
  bool swinging = false;
};

class PlayView : public juce::Component {
public:
  explicit PlayView (Host&);
  void sync() { if (isVisible()) drums.sync(); }
  void follow() { if (isVisible()) drums.follow(); }
  void visibilityChanged() override { sync(); }
  void resized() override;
  DrumStage drums;
private:
  DarkTabs tabs;
};

} // namespace ui
