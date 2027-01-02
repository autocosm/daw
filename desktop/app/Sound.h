#pragma once
/* What the selected track sounds like: its instruments on the left, to choose from, and beside them everything that can be set. Of a bus it shows what plays
   into it. The Chrome version has pictures here as well. */
#include "Frozen.h"
#include "Routing.h"
#include "Settings.h"
#include "Synths.h"

namespace ui {

/* A long list in groups, to choose one of. */
class Library : public juce::Component {
public:
  std::function<void (const daw::edit::Preset&)> pick, drop;
  void show (std::vector<daw::edit::Preset>, const juce::String& filter, const std::string& now);
  juce::String none; // what it says when nothing matches
  void paint (juce::Graphics&) override;
  void mouseMove (const juce::MouseEvent&) override;
  void mouseExit (const juce::MouseEvent&) override { over = -1; repaint(); }
  void mouseUp (const juce::MouseEvent&) override;
  bool keyPressed (const juce::KeyPress&) override;
  void focusGained (FocusChangeType) override { repaint(); }
  void focusLost (FocusChangeType) override { repaint(); }
  Library() { setTitle ("Instruments"); setWantsKeyboardFocus (true); setMouseClickGrabsKeyboardFocus (false); }
private:
  static constexpr int LINE = 25, HEAD = 26;
  struct Line { int y, high, item; juce::String text; }; // `item` is -1 for the name of a group
  int at (int y) const;
  void reveal();
  std::vector<daw::edit::Preset> all;
  std::vector<Line> lines;
  juce::String filter;
  std::string now;
  int over = -1;
};

class Sound : public juce::Component {
public:
  /* `presets` is the file with somebody's own. */
  Sound (Host&, const juce::File& presets);
  ~Sound() override;
  void sync();
  void follow();
  void resized() override;
  void paint (juce::Graphics&) override;
  void lookAndFeelChanged() override { said.clear(); sync(); }
  std::function<void()> addMidi;                                    // files, on the selected track
  std::function<void (const std::string& track, const std::string& pad)> addSample; // chooses a file for the keys, or for a drum
  void pick (const daw::edit::Preset& p) { use (p); }
  void save();                                                      // the sound under the name that is typed
  Settings settings;
  juce::TextEditor name;
  /* What of a synth is shown: its pictures, its knobs, its patch bay or its modules. */
  void look (SynthView::Look);
  SynthView* synth() const { return view.get(); }
  void visibilityChanged() override;

private:
  using Json = daw::Json;
  /* Something above or below the knobs: a title, a text, and whatever stands in a line. */
  struct Section { juce::String title, text; std::vector<std::pair<std::unique_ptr<juce::Component>, int>> parts; std::vector<std::unique_ptr<Knob>> knobs; juce::Rectangle<int> at {}; };
  struct Page : juce::Component { explicit Page (Sound& s) : view (s) {} void paint (juce::Graphics&) override; Sound& view; };
  const daw::edit::Track* track() const { return host.desk().current(); }
  const Json* source() const { const auto* t = track(); return t && ! t->bus ? t->source (t->type) : nullptr; }
  /* The settings that the knobs are about, in the source of the track: those of an instrument, or a drum. */
  Json* paramsIn (const std::string& type, Json& source) const;
  bool single() const { return ! host.desk().drum().empty(); } // one drum of the track, and not all of them
  int part (const daw::edit::Track&, const Json& source) const; // the instrument or the drum that is chosen, or -1
  std::string lane (const std::string& field) const;
  void edit (const std::function<void (const std::string& type, Json&)>&);   // a knob
  void change (const std::function<void (daw::edit::Track&, Json&)>&);       // and what undo brings back
  void build();
  void instruments();
  void drums();
  void drum();
  void bus();
  void sample();
  void bank();
  Section& section (const juce::String& title = {}, const juce::String& text = {});
  void press (Section&, const juce::String&, std::function<void()>, bool can = true);
  void arrange();
  SynthView::Look looks() const;
  void use (const daw::edit::Preset&);
  Host& host;
  daw::edit::Shelf shelf;
  Library library;
  juce::TextEditor search;
  juce::Viewport left, right;
  Page page { *this };
  Press keep { "Save" };
  std::vector<std::unique_ptr<Section>> sections;
  std::string said, shown; // what the sections were made of, and which track and instrument the knobs are about
  juce::String title, about;
  FrozenCard cold { host };
  OneOf views;
  Oscilloscope wave;
  SamplePicture sampled;
  std::unique_ptr<SynthView> view;
  Colour paper;
  std::unique_ptr<juce::FileChooser> chooser;
};

/* The instruments that MIDI tracks play: those of the app, those that come with the computer, or a file. */
void openBank (juce::PropertiesFile&);

} // namespace ui
