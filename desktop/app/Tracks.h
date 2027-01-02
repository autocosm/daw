#pragma once
/* The Tracks view: a ruler, the time signatures, a row for each track with its controls on the left and its blocks on the right, and the
   playhead over all of it. As src/timeline.js and src/project-track.js of the Chrome version. */
#include "Moves.h"
#include "Tools.h"

namespace ui {

/* What part of the song is in view, and how large. */
struct View {
  static constexpr int GUTTER = 356, STRIP = 15, RULER = 51;
  static constexpr double WIDEST = 3000;
  double pps = 40, left = 0; // pixels in a second, and to the left of the view
  int row = 66, top = 0;     // the height of a track, and pixels above the view
  static constexpr int SLIM = 28; // the row of a single drum
  double x (double t) const { return t * pps - left; }
  double time (double x_) const { return std::max (0., (x_ + left) / pps); }
};

class Tracks;

/* The controls of a track, at the left of its row. */
class Head : public juce::Component {
public:
  Head (Tracks&, Host&, std::string id);
  void sync();
  void follow(); // what moves by itself while it plays
  void resized() override;
  void paint (juce::Graphics&) override;
  void paintOverChildren (juce::Graphics&) override;
  void mouseDown (const juce::MouseEvent&) override;
  void mouseDrag (const juce::MouseEvent&) override;
  void mouseUp (const juce::MouseEvent&) override;
  const std::string id;
  void rename() { name.rename(); }
private:
  const daw::edit::Track* track() const { return host.desk().song().track (id); }
  bool slim() const { return getHeight() < 54; }
  juce::Rectangle<int> meterArea() const;
  Tracks& view;
  Host& host;
  Press close { Icon::close, "Delete" };
  NameField name;
  Choice kind;
  Press mute { "M" }, solo { "S" }, mode { Icon::mono, "Mono" }, ice { Icon::ice, "Freeze" }, fold { Icon::closed, "Show the drums" };
  Knob pan, volume;
  SidesKnob sides;
  Fall fall;
  daw::edit::Shared<daw::edit::Track> seen; // as it was at the last `sync`
  bool shown = false, marked = false, dragging = false, first = true, icing = false;
};

/* The controls of a single drum, all in one line. */
class DrumHead : public juce::Component {
public:
  DrumHead (Tracks&, Host&, std::string strip);
  void sync();
  void follow();
  void resized() override;
  void paint (juce::Graphics&) override;
  void paintOverChildren (juce::Graphics&) override;
  void mouseDown (const juce::MouseEvent&) override;
  void mouseDrag (const juce::MouseEvent&) override;
  void mouseUp (const juce::MouseEvent&) override;
  bool keyPressed (const juce::KeyPress&) override;
  const std::string id;
  void rename() { name.rename(); }
private:
  const daw::edit::Track* drum() const { return host.desk().at (id); }
  juce::Rectangle<int> meterArea() const { return { getWidth() - 15, 3, 7, getHeight() - 7 }; }
  Tracks& view;
  Host& host;
  NameField name;
  Press mute { "M" }, solo { "S" };
  Knob pan, volume;
  Fall fall;
  Colour group; // of its track
  bool shown = false, marked = false, silent = false, dragging = false;
};

/* The strip for the loop, minutes and seconds, and bars. */
class Ruler : public juce::Component {
public:
  Ruler (Tracks& t, Host& h) : view (t), host (h) { setTitle ("Ruler"); setOpaque (true); }
  void paint (juce::Graphics&) override;
  void mouseDown (const juce::MouseEvent&) override;
  void mouseDrag (const juce::MouseEvent&) override;
  void mouseUp (const juce::MouseEvent&) override;
  void mouseMove (const juce::MouseEvent&) override;
  enum class Part { none, fresh, body, start, end };
  Part held() const { return moved ? part : Part::none; }
private:
  Part at (juce::Point<int>) const;
  Tracks& view;
  Host& host;
  Part part = Part::none;
  bool moved = false, scrubbing = false;
  double from = 0, grab = 0;
  daw::edit::Loop before;
};

/* The time signatures: a block for each stretch. It folds away to one line. */
class Signs : public juce::Component {
public:
  Signs (Tracks& t, Host& h) : view (t), host (h) { setTitle ("Time signatures"); setOpaque (true); }
  void paint (juce::Graphics&) override;
  void mouseDown (const juce::MouseEvent&) override;
  void mouseDrag (const juce::MouseEvent&) override;
  void mouseUp (const juce::MouseEvent&) override;
  void mouseDoubleClick (const juce::MouseEvent&) override;
  bool keyPressed (const juce::KeyPress&) override;
  void focusLost (FocusChangeType) override { repaint(); }
  void remove (const std::string& id);
  std::string picked;
private:
  const daw::edit::Meter::Span* spanAt (const daw::edit::Meter&, double x) const;
  Tracks& view;
  Host& host;
  bool moved = false;
};

/* The rows with the blocks. */
class Lanes : public juce::Component {
public:
  Lanes (Tracks& t, Host& h) : view (t), host (h) { setTitle ("Blocks"); setOpaque (true); setBufferedToImage (true); }
  void paint (juce::Graphics&) override;
  void mouseDown (const juce::MouseEvent&) override;
  void mouseDrag (const juce::MouseEvent&) override;
  void mouseUp (const juce::MouseEvent&) override;
  void mouseMove (const juce::MouseEvent&) override;
  void mouseExit (const juce::MouseEvent&) override;
  void mouseDoubleClick (const juce::MouseEvent&) override;
  /* The row and the block that lie at a place. Nothing where a single drum has its row, which `drumAt` gives as a strip. */
  const daw::edit::Track* trackAt (int y) const;
  std::string drumAt (int y) const;
  const daw::edit::Clip* clipAt (juce::Point<int>) const;
private:
  void drawRow (juce::Graphics&, const daw::edit::Track&, juce::Rectangle<int>);
  void drawDrum (juce::Graphics&, const daw::edit::Track& host, const std::string& strip, juce::Rectangle<int>);
  void drawClip (juce::Graphics&, const daw::edit::Track&, const daw::edit::Clip&, juce::Rectangle<int> row, Colour paint, bool picked);
  void drawWave (juce::Graphics&, const daw::edit::Clip&, float x0, float a, float b, float top, float high, bool stereo);
  void drawNotes (juce::Graphics&, const daw::edit::Track&, const daw::edit::Clip&, float x0, float a, float b, float top, float high);
  void drawTake (juce::Graphics&, const daw::edit::Track&, juce::Rectangle<int> row); // what is being recorded
  void drawName (juce::Graphics&, const daw::edit::Clip&, float a, float b, float top);
  void drawGain (juce::Graphics&, const daw::edit::Clip&, float x0, float a, float b, float top, float high);
  void drawFades (juce::Graphics&, const daw::edit::Clip&, float x0, float top, float high, bool shade);
  Tracks& view;
  Host& host;
  bool onDrum = false; // the mouse went down on the row of a single drum
};

class Tracks : public juce::Component, public juce::FileDragAndDropTarget, private juce::ScrollBar::Listener {
public:
  explicit Tracks (Host&);
  ~Tracks() override;

  void sync();   // the song, or what is chosen, is another
  void follow(); // many times a second
  void resized() override;
  void paint (juce::Graphics&) override;
  void paintOverChildren (juce::Graphics&) override;
  void lookAndFeelChanged() override;
  void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
  void mouseMagnify (const juce::MouseEvent&, float) override;

  View at;
  /* Sizes. `x` and `y` are what stays where it is, in the rows; by default that is the playhead, and the middle. */
  void zoom (double pps, std::optional<double> x = {});
  void zoomRows (double row, std::optional<int> y = {});
  void fitAll();
  void scrollTo (double left, int top);
  void nudge (int x); // while something is dragged past an edge
  void reveal (const std::string& id);
  void bring (int y, int tall); // what lies there in the rows into view
  void rename (const std::string& id);
  /* The lanes of automation, or not. */
  void showMoves (bool);
  double snap (double t, const juce::ModifierKeys&) const;
  double position() const;
  int rowsTall() const;
  /* One after the other from the top down: each track, and below it its drums if they are shown, and its automation. Then come the lanes of the buses and the
     master, which have no track, -1. `y` is from the top of the song, and `strip` a drum, or whose automation it is. */
  struct Row { int track; std::string strip; int y, high; enum class Kind { track, drum, lane, more } kind = Kind::track; };
  std::vector<Row> plan() const;
  int yOf (int track) const;      // where its row begins, or the end of the last one
  std::optional<Row> rowAt (int y) const;
  /* A drum is dragged by its head, among its own. */
  void dragDrum (const std::string& strip, int y, bool done);
  /* A track is dragged by its head: where it would go, or -1. */
  void dragTracks (int y, bool done);
  void redraw() { lanes.repaint(); tools.repaint(); moves.redraw(); ruler.repaint(); signs.repaint(); repaint(); }
  /* Something that can lie over the blocks, and whether it does. The heads stay beside it. */
  void cover (juce::Component*);
  void covered (bool);
  std::function<void (const std::string& track)> pressed; // by its head
  void showSigns (bool);
  bool signsOpen() const { return open; }

  bool isInterestedInFileDrag (const juce::StringArray&) override { return dropped != nullptr; }
  void fileDragEnter (const juce::StringArray&, int, int) override { over = true; repaint(); }
  void fileDragExit (const juce::StringArray&) override { over = false; repaint(); }
  void filesDropped (const juce::StringArray& f, int x, int y) override;
  std::function<void (const juce::StringArray&, const std::string& track, double time)> dropped;

  Ruler ruler;
  Signs signs;
  Lanes lanes;
  Tools tools;
private:
  juce::Component left; // clips the heads
public:
  Moves moves;
private:
  struct Line : juce::Component { // the playhead
    explicit Line (Tracks& t) : view (t) { setTitle ("Playhead"); }
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseDown (const juce::MouseEvent&) override {}
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    Tracks& view;
  };
  void scrollBarMoved (juce::ScrollBar*, double) override;
  void placeLine();
  void corner();
  void limits();
  int above() const { return View::RULER + 31; }
  juce::Rectangle<int> rows() const;
  double span() const;
  Host& host;
  juce::Component* over_ = nullptr;
  std::string taking; // the track that is recorded on
  bool open = true, over = false, wasIn = true, moving = false, reading = false;
  int dropAt = -1; // pixels from the top of the song
  bool sides = false;          // the two that are marked could be left and right
  juce::Rectangle<int> marks;
  Press add { Icon::add, "Add track" }, noMute { "M" }, noSolo { "S" }, auto_ { Icon::lanes, "Show automation" }, fit { Icon::fit, "Fit the whole song" }, merge { "Consolidate" }, gather { "Bus" }; // the last two while several tracks are marked
  ZoomSlider wide, high;
  Press fold { Icon::fold, "Project" }, more { Icon::add, "Change the time signature at the playhead" };
  std::vector<std::unique_ptr<Head>> heads;
  std::vector<std::unique_ptr<DrumHead>> drums;
  void placeHeads();
  juce::ScrollBar down { true }, along { false };
  Line line { *this };
  Press example { "Open a demo song\u2026"_u };
  daw::edit::Song seen;
  bool first = true;
  std::vector<std::string> picks;
};

} // namespace ui
