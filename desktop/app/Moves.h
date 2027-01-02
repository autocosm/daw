#pragma once
/* The automation lanes in Tracks, as src/automation-view.js of the Chrome version: a row for every setting that moves, below its track, and at the end
   those of the buses and the master. The pedal and the wheels have lanes too, which are drawn inside the blocks of notes that they belong to, and the
   gain of blocks of sound has one in place of the lines on the blocks. A press puts a point where the mouse is and drags it, a double-click takes one
   away, and Shift draws a frame around several. */
#include "../edit/Stretches.h"
#include "Host.h"

namespace ui {

class Tracks;
class Curve;

class Moves : public juce::Component {
public:
  /* The rows lie in this, over the blocks, and their heads in `left`. */
  Moves (Tracks&, Host&, juce::Component& left);
  ~Moves() override;

  static constexpr int HIGH = 40, MORE = 25, BREAK = 14; // of a lane, of the row below to add one, and the room before the buses
  bool open() const { return on; }
  void show (bool);
  /* The ids of the rows of a track, a bus or the master, which has an empty id. */
  const std::vector<std::string>& rowsOf (const std::string& owner) const;

  void sync();   // the song is another. Call it before the rows are laid out,
  void place();  // and this after they have moved
  void follow();
  void redraw(); // the part of the song on show is another

  void add (const std::string& owner, const std::string& id);
  void drop (const std::string& owner, const std::string& id);
  /* What could still move, in menus of their own for each effect and instrument. */
  juce::PopupMenu offer (const std::string& owner);
  Curve* find (const std::string& owner, const std::string& id) const;

  // ----- for the curves
  void alone (const Curve*); // points are picked in one lane at a time
  std::optional<daw::edit::moving::Copied> held;
  Tracks& view;
  Host& host;
private:
  struct Head;
  struct Foot;
  struct Row { std::string owner, id; std::unique_ptr<Head> head; std::unique_ptr<Curve> curve; };
  std::vector<std::string> wanted (const std::string& owner) const;
  juce::Component& left;
  bool on = false;
  std::map<std::string, std::vector<std::string>> slots;
  std::map<std::string, std::set<std::string>> hands; // of the pedal and the wheels, what was asked for on a track, used or not
  std::vector<Row> rows;
  std::map<std::string, std::unique_ptr<Foot>> feet;
  juce::uint32 told = 0;
};

/* One lane. */
class Curve : public juce::Component {
public:
  using Json = daw::Json;
  using Stretch = daw::edit::moving::Stretch;
  Curve (Moves&, std::string owner, std::string id);
  void sync();
  bool live() const; // it is being recorded
  juce::String text() const;     // its name
  juce::String standing() const; // its value where the playhead is, or that of the picked point
  void clear() { if (! picked.empty()) { picked.clear(); repaint(); } }
  juce::Point<float> spot (size_t stretch, size_t point) const; // where a point is drawn

  void paint (juce::Graphics&) override;
  void mouseDown (const juce::MouseEvent&) override;
  void mouseDrag (const juce::MouseEvent&) override;
  void mouseUp (const juce::MouseEvent&) override;
  void mouseMove (const juce::MouseEvent&) override;
  void mouseDoubleClick (const juce::MouseEvent&) override;
  bool keyPressed (const juce::KeyPress&) override;
  void focusGained (FocusChangeType) override { repaint(); }
  void focusLost (FocusChangeType) override { repaint(); }

  const std::string owner, id;
  const std::vector<Stretch>& parts() const { return all; }
  const std::set<size_t>& chosen() const { return picked; }
private:
  using Points = daw::edit::moving::Points;
  using Copied = daw::edit::moving::Copied;
  struct Hit { int part = -1; size_t point = 0; explicit operator bool() const { return part >= 0; } };
  /* What is in hand: points, the frame, or the whole of a gain line. */
  struct Drag {
    std::string clip;
    double from = 0, to = 0;
    size_t lead = 0;
    Points points;
    juce::Point<float> at;
    bool begun = false, moved = false, sideways = false, shown = false;
    std::optional<juce::Rectangle<float>> frame;
    struct Whole { double t = 0, v = 0, by = 0; float last = 0; std::vector<std::pair<std::string, daw::edit::Clip>> items; };
    std::optional<Whole> whole;
  };
  bool free() const; // whether it may be changed. What belongs to the notes of a frozen track may not
  double x (double t) const;
  float y (const Json&) const;
  Json value (float y) const;
  Hit hit (juce::Point<float>) const;
  const Stretch* partAt (double t) const;
  const Stretch* part() const;     // the one that is worked on
  const Stretch* over (juce::Point<float>) const; // the block whose gain line lies there
  double playhead() const;
  double snap (double t, const juce::ModifierKeys&) const;
  void pick (const std::string& clip, std::set<size_t>);
  bool give (const std::string& clip, const Points&);
  void pull (const juce::MouseEvent&);
  void shift (const Drag&, double by, const Json& value);
  void selectAll (double t);
  void remove();
  void add();
  void step (int by);
  bool copy();
  void paste (double t);
  void menu (const juce::MouseEvent&);
  void paintPart (juce::Graphics&, const Stretch&, Colour paint);
  void paintLive (juce::Graphics&);
  void bubble (juce::Graphics&);
  Moves& moves;
  Host& host;
  const std::optional<daw::edit::Steering::Kind> hand;
  const bool gain;
  std::optional<daw::edit::moving::Spec> spec;
  std::vector<Stretch> all;
  std::string working;      // the block that the picked points are in
  std::set<size_t> picked;
  std::optional<Drag> drag;
  juce::uint32 made = 0;    // when a press made a point
};

} // namespace ui
