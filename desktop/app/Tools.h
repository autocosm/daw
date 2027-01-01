#pragma once
/* The tools for the blocks in Tracks, as in src/tools.js and src/timeline.js of the Chrome version. One tool is in use, and a second one while Command,
   or Control where there is none, is held. It also draws what lies over the blocks: their handles, the marquee, the frame of the pointer and the line of
   the scissors. */
#include "../edit/Bench.h"
#include "Host.h"

namespace ui {

class Tracks;

/* Where a gain lies in a block that is `high` tall, from its top, and back: as loud as it gets at the top, and 0 dB a little above the middle. */
float gainY (double dB, float high);
double gainAt (float y, float high);
/* Whether a block this wide has a gain line, and where one of its corners is then, from its left edge. Those at the edges are drawn a little
   inside, beside the handles that trim. */
constexpr double LINED = 12, CORNERED = 48;
double cornerX (const daw::edit::Clip&, const daw::edit::blocks::Corner&, double pps);

enum class Tool { pointer, pencil, eraser, scissors, glue, mute, fade, slip, marquee };

class Tools : public juce::Component {
public:
  Tools (Tracks&, Host&);
  ~Tools() override;

  struct Kind { const char *id, *text; char key; Icon icon; int x, y; }; // the spot of its picture that points, where that is its cursor
  static constexpr int MANY = 9;
  static const Kind& kind (Tool);
  Tool tool() const { return tools[0]; }
  Tool second() const { return tools[1]; }
  Tool now() const { return tools[held]; }
  void pick (Tool, bool second = false);
  void menu (juce::Component& under, bool second = false);
  /* While its menu is open, a letter chooses a tool. */
  bool letter (int key);
  /* Escape puts the marquee and the tool away. False if there was neither. */
  bool escape();
  void hold (bool); // the key for the second tool
  std::function<void()> changed;

  daw::edit::Bench bench;
  void rename (const std::string& block);
  void settings (const std::string& block); // the box for gain and fades
  /* Moves the chosen blocks with the arrow keys. */
  void nudge (int by, bool fine);

  // ----- what happens to the rows
  void press (const juce::MouseEvent&);
  void drag (const juce::MouseEvent&);
  void release (const juce::MouseEvent&);
  void again (const juce::MouseEvent&); // a double-click
  void hover (const juce::MouseEvent&);
  void leave();
  void sync();
  bool busy() const { return act.has_value(); }
  void drop(); // lets go of what is being done, as if it had not begun

  void paint (juce::Graphics&) override;
  void lookAndFeelChanged() override { for (auto& c : cursors) c.reset(); }

private:
  using Clip = daw::edit::Clip;
  using Track = daw::edit::Track;
  using Ids = daw::edit::blocks::Ids;
  enum class Part { body, left, right, fadeIn, fadeOut, bowIn, bowOut, line, point, loud };
  /* What a press has begun. */
  struct Act { std::function<void (const juce::MouseEvent&, double t)> move; std::function<void (const juce::MouseEvent&, double t, bool moved)> up; bool sensitive = false; };
  struct Hit { const Track* track = nullptr; const Clip* clip = nullptr; explicit operator bool() const { return clip != nullptr; } };
  struct Item { std::string id, from; int at; Clip was; };
  struct Handle { Part part; juce::Rectangle<float> at; };

  std::optional<Act> begin (Tool, const juce::MouseEvent&, const Track&, Hit, double t);
  std::optional<Act> grab (const juce::MouseEvent&, const Track&, const Clip&, double t);
  std::optional<Act> gainAct (const juce::MouseEvent&, const Track&, const Clip&, Part, double t);
  std::optional<Act> frameAct (const juce::MouseEvent&, double t);
  std::optional<Act> marqueeAct (const juce::MouseEvent&, const Track&, double t);
  std::optional<Act> eraseAct (Hit);
  std::optional<Act> cutAct (const juce::MouseEvent&, Hit);
  std::optional<Act> glueAct (Hit);
  std::optional<Act> fadeAct (const Track&, double t);
  std::optional<Act> slipAct (Hit, double t);
  std::optional<Act> pencilAct (const Track&, Hit, double t);

  Hit under (juce::Point<int>) const;
  Hit find (const std::string& id) const;
  const Track* row (int y) const;
  juce::Rectangle<float> boxOf (const Track&, const Clip&) const;
  std::vector<Handle> handles (const Track&, const Clip&) const;
  Part partAt (const Track&, const Clip&, juce::Point<float>) const;
  /* A point of the gain line there, or the line itself. */
  std::optional<std::pair<Part, daw::edit::blocks::Corner>> lineAt (const Track&, const Clip&, juce::Point<float>) const;
  juce::Rectangle<float> amountOf (const Track&, const Clip&) const; // the number for its gain, where that is shown
  void paintGain (juce::Graphics&, const Track&, const Clip&) const;
  bool showsHandles (const Track&, const Clip&) const;
  double snap (double t, const juce::MouseEvent&) const;
  double seconds (const std::string& sound) const;
  Ids withIt (const Hit&) const; // all that are chosen, if this is one of them
  void point (const juce::MouseEvent&);
  void line (std::optional<double> t, const std::string& id = {});
  juce::MouseCursor cursor (Tool);

  Tracks& view;
  Host& host;
  Tool tools[2] { Tool::pointer, Tool::marquee };
  bool held = false, byKey = false, moved = false;
  int menuOf = 0; // 1 for the menu of the first tool, 2 for that of the second
  std::optional<Act> act;
  Part pressed = Part::body;
  daw::edit::blocks::Corner corner {};    // that was pressed
  struct { std::string id; double t = 0; } riding; // where the gain is being dragged, in the file
  std::string over;                       // the block under the mouse
  std::optional<juce::Rectangle<float>> frame;
  std::optional<double> cut; std::string cutIn;
  std::optional<daw::edit::Desk::Area> shown;
  std::vector<std::string> picks;
  std::optional<juce::MouseCursor> cursors[MANY];
  struct Typing;
  std::unique_ptr<Typing> typing;
  juce::Component::SafePointer<juce::CallOutBox> box;
};

/* The gain and the fades of the chosen blocks of sound, `id` being the one whose values are shown. */
class BlockBox : public juce::Component, private juce::Timer {
public:
  BlockBox (Host&, daw::edit::Bench&, const std::string& id);
  ~BlockBox() override;
  void paint (juce::Graphics&) override;
  void resized() override;
private:
  const daw::edit::Clip* first() const;
  void turn (const std::function<void (daw::edit::Song&, const std::vector<std::string>&)>&);
  void sync();
  void timerCallback() override;
  Host& host;
  daw::edit::Bench& bench;
  const std::string id;
  juce::String title;
  std::unique_ptr<Knob> gain, fades[2];
  std::unique_ptr<Press> shapes[2][3];
  Press normalize { "Normalize" }, plain { "Remove fades" };
};

} // namespace ui
