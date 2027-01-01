#pragma once
/* What is below the Tracks view: a line to drag it higher or lower by, a switch between the rack of the selected strip and the Mixer, and a button that
   puts all of it away. The rack has a tab for the sound, one for the piano roll, and one for every effect in the order that the sound goes through them.
   What they show stands on the color of the strip. */
#include "Carry.h"
#include "Effects.h"

namespace ui {

class Mixer;

class Panel : public juce::Component {
public:
  enum class View { sound, notes, effects };
  Panel (Host&, juce::Component& sound, juce::Component& notes, Effects&, Mixer&);
  ~Panel() override;
  void sync();
  /* Opens something, and brings the panel back if it was put away. */
  void show (View);                                                        // of the selected strip
  void showEffect (const std::string& strip, const std::string& effect);   // of the master, if the strip is empty. Without an effect, the one that was open last
  void showMixer (bool);
  void hide (bool);
  bool hidden() const { return away; }
  bool mixing() const { return console && ! away; }
  View shown() const { return view; }
  bool ofMaster() const { return main; }
  void leaveMaster() { if (main) { main = adding = false; turned(); } }
  std::string strip() const { return main ? std::string() : track; }
  void say (const juce::String&);  // a line that stands in the row while there is nothing else
  bool drop();                     // lets go of a tab that is dragged
  int tall (int window) const;     // how high it would like to be
  int least() const { return away ? GRIP + TABS : 90 + GRIP + TABS; }
  std::function<void()> moved;     // it is higher or lower now, or shows something else
  int most = 2000;                 // and no higher than this
  /* Where the tab of an effect is, or of "+" for no id, so that it can be tried without somebody at the mouse. */
  juce::Component* find (const std::string& effect) const;
  void resized() override;
  void paint (juce::Graphics&) override;
  void paintOverChildren (juce::Graphics&) override;
  void lookAndFeelChanged() override { sync(); }
  void mouseMove (const juce::MouseEvent&) override;
  void mouseDown (const juce::MouseEvent& e) override { was = e.y < GRIP && ! away ? getHeight() : 0; from = e.getEventRelativeTo (getParentComponent()).y; }
  void mouseDrag (const juce::MouseEvent&) override;
  void mouseDoubleClick (const juce::MouseEvent& e) override;
private:
  static constexpr int GRIP = 8, TABS = 27, USUAL = 300, WIDE = 144, GAP = 4;
  struct Tab; struct Chain;
  const std::vector<daw::edit::Fx>& effects() const;
  bool plus() const { return view == View::effects && (adding || effects().empty()); } // the page with all kinds of effects is open
  void size (int);
  void turned();
  void list();
  void place (Tab&, size_t to);
  Host& host;
  juce::Component &sound_, &notes_;
  Effects& effects_;
  Mixer& desk;
  Press rack { "Rack" }, mixer { "Mixer" }, fold { Icon::fold, "Hide the lower panel" };
  std::unique_ptr<Tab> sound, notes, add;
  std::unique_ptr<Chain> chain;
  std::vector<std::unique_ptr<Tab>> tabs; // of the effects
  Opener many { "All effects" };
  Carry carry;
  View view = View::sound;
  bool console = false, away = false, main = false, adding = false, tight = false, given = false;
  std::string track, seen, focus; // the selected strip, the effect that was brought into view, and the one that the keyboard goes on with
  juce::String line;
  int high = 0, tallMixer = 0, was = 0, from = 0; // 0 as long as nobody has dragged it
  Colour paper, ink;
};

} // namespace ui
