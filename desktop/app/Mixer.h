#pragma once
/* The Mixer: a console with a strip for every track, and at the right end the buses beside the master, as in src/mixer.js of the Chrome version.
   From the top, a strip has its effects, its sends, where it plays, pan, a fader beside its meter, mute and solo, and its name. */
#include "Carry.h"
#include "Routing.h"

namespace ui {

class Mixer : public juce::Component {
public:
  explicit Mixer (Host&);
  ~Mixer() override;
  void sync();   // the song, or what is chosen, is another
  void follow(); // many times a second
  /* Brings a strip into view. */
  void reveal (const std::string& id) { shows = id; }
  void rename (const std::string& id);
  /* Lets go of an effect or a strip that is dragged. False if there is none. */
  bool drop();
  void resized() override;
  void paint (juce::Graphics&) override;
  void paintOverChildren (juce::Graphics&) override;
  void lookAndFeelChanged() override { first = true; sync(); repaint(); }
  /* Where it is, so that it can be tried without somebody at the mouse. */
  juce::Component* find (const std::string& strip, const juce::String& title) const;

private:
  struct Slot; struct Tap; struct Lamps; struct Highest; struct Channel; struct Ghost; struct Frame;
  /* What all strips have in common, so that their faders line up. */
  struct Plan { int slots = 2, sends = 1; bool low = false; bool operator== (const Plan&) const = default; };
  struct Shelf : juce::Viewport { Shelf() { setScrollBarsShown (false, true); setViewedComponent (&inside, false); } juce::Component inside; };
  /* An effect on its way to another place. `at` counts the ones that are there, with it. */
  struct Drag { std::string strip, effect, to; juce::String name; juce::Point<int> mouse; int at = -1; bool on = false; };
  void dragged (const Slot&, juce::Point<int> mouse);
  void dropped (const Slot&);
  void carried (Channel&, const juce::MouseEvent&); // a strip, among its own kind
  void put (Channel&);
  void place();
  std::vector<Channel*> all() const;
  static Frame* frameOf (const std::vector<std::unique_ptr<Frame>>&, const Channel&); // the open group that it is in, if any

  Host& host;
  Shelf row, sums;
  std::vector<std::unique_ptr<Frame>> frames; // around the drums of a track, and that track
  std::vector<std::unique_ptr<Channel>> tracks, buses; // the drums of an open group come before it
  std::unique_ptr<Channel> master;
  std::unique_ptr<Ghost> bus, fx;
  Plan plan;
  Drag drag;
  Carry carry;
  std::vector<std::pair<std::string, std::string>> named; // the buses, by id
  std::string chosen, shows, focus; // the selected strip, what to bring into view, and the effect that the keyboard goes on with
  juce::uint32 last = 0;
  bool first = true, given = false; // `given`: the drag was given up
};

} // namespace ui
