#pragma once
/* The piano roll: the notes of one block, on the color of its track, as in src/piano-roll.js of the Chrome version. Times on screen are those of
   the project. What can be done to notes is in edit/Roll.h. */
#include "../edit/Roll.h"
#include "Frozen.h"

namespace ui {

class PianoRoll : public juce::Component, private juce::ScrollBar::Listener {
public:
  explicit PianoRoll (Host&);
  ~PianoRoll() override;

  void sync();   // the song, or what is chosen, is another
  void follow(); // many times a second
  void resized() override;
  void paint (juce::Graphics&) override;
  void lookAndFeelChanged() override { first = true; sync(); }
  void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
  void mouseMagnify (const juce::MouseEvent&, float) override;

  daw::edit::Roll roll;
  bool active = false; // the last click was in here, so that commands are about notes
  bool working() const { return active && isVisible() && roll.clip(); }

  static constexpr int KEYS = 46, TOP = 19, BAR = 38;
  double pps = 60, key = 12; // pixels in a second, and the height of a key
  void zoom (double, std::optional<double> x = {});
  void setKey (double, std::optional<double> y = {});
  void fit();
  /* The least seconds between two lines of the grid. */
  double least() const { return 10 / pps; }
  /* Lets go of what is being dragged, as if it had not begun. False if there is nothing. */
  bool drop();
  bool arrow (int side, int up, bool far);
  /* Sounds a note until the next one, or `hush`. */
  void sound (int note, double velocity, const std::string& part);
  void hush();
  /* Where a time in the block and a note are, in `grid`. */
  juce::Rectangle<float> box (const daw::edit::Note&) const;
  struct Grid;
  juce::Component& sheet();

private:
  struct Line : juce::Component { Line() { setInterceptsMouseClicks (false, false); } void paint (juce::Graphics& g) override { g.fillAll (theme().playhead); } };
  std::string wanted() const; // the block to show
  int own() const;            // the note of the drum that is chosen, or -1. The others are pale then
  double x (double t) const;  // of a time inside the block
  double y (double note) const { return TOP + (127 - note) * key - top; }
  double wide() const { return std::max (40, getWidth() - KEYS - 12); }
  void limits();
  void scrollTo (double left, double top);
  void scrollBarMoved (juce::ScrollBar*, double) override;
  void placeLine();
  juce::Rectangle<int> area() const { return getLocalBounds().withTrimmedTop (BAR); }

  Host& host;
  std::unique_ptr<Grid> grid;
  Line line;
  Choice part;
  Slide loud;
  ZoomSlider across, tall;
  Press create { "Add one at the playhead" };
  FrozenCard cold { host };
  juce::ScrollBar down { true }, along { false };
  double left = 0, top = 0;
  bool wasIn = true, moving = false, first = true;
  juce::String title, owner, none, velocity;
  std::vector<daw::edit::Part> parts;
  daw::edit::Clip seen;
  int color = -1;
  struct { std::string track, part; int note = -1; } sounding;
};

} // namespace ui
