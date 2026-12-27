#pragma once
/* The window that makes finished files of a song. It works in the background, but the app waits for it, since nothing should change meanwhile. */
#include "../edit/Export.h"
#include "../edit/Worker.h"
#include "Sheets.h"

#include <atomic>
#include <mutex>

namespace ui {

class ExportSheet : public Sheet, private juce::Timer {
public:
  /* `home` is where projects are; exports go to a folder beside them unless another one is chosen. */
  ExportSheet (daw::edit::Desk&, juce::PropertiesFile&, const juce::File& home);
  ~ExportSheet() override;
  void appeared() override { name.grabKeyboardFocus(); }
  bool keyPressed (const juce::KeyPress&) override;
  void go();
  void stop();
  bool working() const { return busy; }
  /* The last file or folder that was made, if any. */
  const juce::File& made() const { return result; }
  juce::String told() const { return words_; }
  daw::edit::ExportPlan plan;
  void draw(); // after a change of the plan

private:
  struct Bar : juce::Component { double now = 0; void paint (juce::Graphics&) override; };
  struct Text : juce::Component { juce::String text; void paint (juce::Graphics&) override; };
  struct Quality : juce::Component { void resized() override { for (auto* c : getChildren()) c->setBounds (getLocalBounds()); } };
  void timerCallback() override;
  void tell (const juce::String&);
  void remember();
  void set (std::function<void()> f) { f(); remember(); draw(); }

  daw::edit::Desk& desk;
  juce::PropertiesFile& settings;
  juce::TextEditor name;
  juce::Label place;
  Press other { "Change\u2026"_u };
  OneOf files, format, bits, kbps, rate, length, effects, level;
  Quality quality;
  Text about;
  Bar bar;
  Press *start = nullptr, *close = nullptr, *show = nullptr;
  std::unique_ptr<juce::FileChooser> chooser;
  juce::File folder, result;
  juce::String words_;
  bool busy = false, begun = false;

  /* What the work in the background says of itself. */
  std::atomic<bool> stopped { false };
  std::atomic<double> far { 0 };
  std::mutex lock;
  std::string doing;
  daw::edit::Worker worker { "DAW export" }; // the last one, so that it ends before the others go
};

} // namespace ui
