#pragma once
/* The Field: each sound as a colored body, low notes at the bottom and high at the top, left to right as it is panned. As src/visualizer.js of the Chrome
   version. How far a body reaches to each side is how wide the sound is in stereo; a mono sound is a compact body. Wherever a sound is louder it is
   brighter, a little fuller and in front, row by row, so one can be in front in the bass and behind another in the treble. What other tracks take away is
   left as a faint trace, while the body draws in and drops behind. At the right end stands the selected sound's EQ, turned on its side: a node for each
   band, and louder to the right.

   It is used twice: for the whole mix, as the first tab of Mix, and for one strip in its EQ, in place of the curve. What is heard is measured in
   edit/Placement.h. */
#include "../edit/Placement.h"
#include "../edit/Routes.h"
#include "Host.h"

namespace ui {

/* Listens to all strips of the song, for whoever draws them. */
class Hearing {
public:
  explicit Hearing (Host&);
  /* The song is another one. */
  void sync() { stale = true; }
  void follow(); // for each picture of the screen
  /* Somebody draws it now. Call this for each picture. */
  void look() { wanted = true; }
  /* Takes in the song as it is now, which `follow` does by itself. */
  void refresh();
  double clock() const { return juce::Time::getMillisecondCounterHiRes() / 1000; }
  daw::edit::Placement place;
private:
  Host& host;
  bool stale = true, wanted = false, moves = false;
};

class SoundField : public juce::Component {
public:
  using Json = daw::Json;
  using Placement = daw::edit::Placement;
  /* With `single`, it shows the selected strip alone. */
  SoundField (Host&, bool single);
  ~SoundField() override;
  void follow(); // while it is in view, for each picture of the screen
  /* The strip whose handles are there, in the whole mix. */
  void setFocus (const std::string& id) { if (! single && focus != id) { focus = id; plan.reset(); band = -1; } }
  const std::string& focused() const { return single ? alone.strip : focus; }
  /* The EQ that it shows the strip of, and the band that is picked there, for one that is part of an EQ. */
  struct Alone { std::string strip, effect; std::function<int()> pick; std::function<void (int)> choose; } alone;
  /* Lets go of everything. */
  void drop();
  void paint (juce::Graphics&) override;
  void mouseDown (const juce::MouseEvent&) override;
  void mouseDrag (const juce::MouseEvent&) override;
  void mouseUp (const juce::MouseEvent&) override;
  void mouseMove (const juce::MouseEvent&) override;
  void mouseExit (const juce::MouseEvent&) override { over.reset(); }
  void mouseDoubleClick (const juce::MouseEvent&) override;
  void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
  bool keyPressed (const juce::KeyPress&) override;
  void focusGained (FocusChangeType how) override { ring = how == focusChangedByTabKey; repaint(); }
  void focusLost (FocusChangeType) override { repaint(); }

  /* Where something is, so that it can be tried without somebody at the mouse: "grip", "L", "R", or a band by its number. */
  std::optional<juce::Point<float>> find (const std::string& what) const;
  const juce::String& words() const { return said; } // what it says about itself
  int shown() const { return (int) bodies.size(); }

private:
  static constexpr int ROWS = Placement::ROWS;
  using Row = Placement::Row;
  struct Edges { Row lo {}, hi {}; };
  struct Body { const daw::edit::Track* track; std::string id; Placement::Shape s; Row half {}, was {}; float big = 0; Edges core {}, full {}, ghost {}; };
  struct Tilt;
  enum class Part { body, edge, spread, node };
  struct Hit { std::string id; Part part = Part::body; int band = -1, side = 1; bool region = false; juce::Point<float> at {}; };
  struct Label { const Body* of; float w, x, y, tall; bool fixed; juce::String name; };
  struct Drag : Hit {
    juce::Point<float> from, now;
    double pan = 0, row = 0, fineX = 0, fineY = 0;
    daw::Strip strip;
    std::string key;
    int click = -1;
    bool moved = false, wide = false, tall = false, center = false, lifted = false, told = false, sought = false;
    std::shared_ptr<Tilt> tilt;
    std::optional<std::pair<double, double>> start; // the band's row and gain
    juce::StringArray text;
    juce::String eqText;
  };

  // ----- the song
  const daw::edit::Song& song() const { return host.desk().song(); }
  const daw::edit::Track* focusedTrack() const { return song().strip (focused()); }
  std::vector<const daw::edit::Track*> strips() const;
  const daw::edit::Fx* eqOf (const std::string& strip) const;
  /* The bands of an EQ as they are now, with what automation does. */
  daw::fx::Bands bandsOf (const std::string& strip, const daw::edit::Fx&) const;
  using Changes = std::vector<std::pair<std::string, Json>>;
  void setBand (const std::string& strip, int band, const Changes&, const std::string& key);
  /* Its EQ, or a new one if it has none that is on. */
  void needEq (const std::string& strip, const std::string& key);
  void setPan (const std::string& strip, const std::function<void (daw::Strip&)>&, const std::string& key);
  void panTo (const std::string& strip, double to, const std::string& key);
  void put (const std::string& key, const std::function<void (daw::edit::Step&)>& about, const daw::edit::Desk::Edit& f) { host.desk().adjust (key, about, f, held.has_value()); }
  std::string once() { return "field" + std::to_string (++steps); }
  std::shared_ptr<Tilt> tilt (const std::string& strip) const;
  juce::String apply (const std::string& strip, const Tilt&, double by, const std::string& key);

  // ----- the picture
  void fit();
  float x (double p) const { return left + thick + (float) (p + 1) / 2 * across; }
  float y (double r) const { return up + (1 - (float) (r + .5) / ROWS) * high; }
  double row (float y_) const { return (1 - (y_ - up) / high) * ROWS - .5; }
  float half (double level) const { return (float) std::clamp ((level - floor) / Placement::RANGE, 0., 1.) * thick; }
  void look();
  Edges edges (const Placement::Shape&, const Row& half) const;
  juce::Path outline (const Edges&, int a, int b, float over = .5f) const;
  void sides (juce::Graphics&, const Edges&, int a, int b, Colour, float width) const;
  void grid (juce::Graphics&) const;
  void drawBodies (juce::Graphics&) const;
  void middles();
  void names();
  void drawNames (juce::Graphics&, bool mine) const;
  void handles (juce::Graphics&) const;
  void spreaders (juce::Graphics&, const daw::edit::Track&, float y) const;
  void rail (juce::Graphics&) const;
  void noRail (juce::Graphics&) const;
  void readout (juce::Graphics&) const;
  void spots();
  const Body* body (const std::string& id) const { for (const auto& b : bodies) if (b.id == id) return &b; return nullptr; }
  juce::String tell (const std::string& strip, int band) const;
  std::optional<Hit> hit (juce::Point<float>) const;
  int bandAt (const std::string& strip, double row) const;
  void pickBand (int);
  void carry(); void widen (bool one); void sculpt();
  void words (const std::vector<const daw::edit::Track*>&);
  int picked() const;

  Host& host;
  const bool single;
  std::string focus;
  std::vector<Body> bodies;
  std::optional<Body> still; // the average of the selected sound, which stays put under the live one
  std::vector<Label> labels;
  struct Node { int i; float x, y; }; std::vector<Node> nodes;
  struct End { const char* side; float x, y; }; std::vector<End> ends;
  std::optional<juce::Point<float>> grip;
  struct Spot { double at = 0, row = 0, lean = 0, pan = 0; int turns = -1; }; std::map<std::string, Spot> places;
  struct Plan { std::string id; int turns; double at; std::shared_ptr<Tilt> tilt; }; std::optional<Plan> plan;
  std::optional<Drag> held;
  std::optional<Hit> over;
  Placement::Scale own; // one sound on its own fills the picture
  std::string of;
  int band = -1, steps = 0, quiet = 0;
  std::map<std::string, std::pair<daw::Strip, double>> squeezed; // how wide a strip was before the edge of the picture squeezed it
  juce::String said; bool big = false, ring = false;
  float left = 46, up = 8, high = 1, thick = 1, across = 1, railX = 0, end = 0;
  double floor = -60;
};

/* Where automation has the bands of an EQ and its output now. */
void moveBands (const daw::edit::Desk&, const std::string& strip, const std::string& effect, daw::fx::Bands&, double& gain);

} // namespace ui
