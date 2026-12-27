#include "Exporting.h"
#include "../engine/Names.h"

#include <algorithm>

namespace ui {

using namespace daw::edit;

namespace {
  constexpr int KBPS[] { 128, 192, 256, 320 }, BITS[] { 16, 24, 32 };
  template <size_t N> int placeOf (const int (&all)[N], int v) { return (int) (std::ranges::find (all, v) - std::begin (all)) % (int) N; }
  juce::StringArray levelNames() { juce::StringArray a; for (const auto& l : levels()) a.add (str (l.name)); return a; }
  int levelOf (const std::string& id) { const auto& a = levels(); const auto it = std::ranges::find_if (a, [&] (const Level& l) { return l.id == id; }); return (int) (it == a.end() ? a.size() - 1 : (size_t) (it - a.begin())); }
}

void ExportSheet::Bar::paint (juce::Graphics& g) {
  const auto r = getLocalBounds().toFloat().withSizeKeepingCentre ((float) getWidth(), 8);
  g.setColour (theme().ink); g.drawRoundedRectangle (r.reduced (.6f), 4, 1.2f);
  if (now > 0) g.fillRoundedRectangle (r.withWidth (std::max (8.f, r.getWidth() * (float) now)), 4);
}
void ExportSheet::Text::paint (juce::Graphics& g) { g.setColour (theme().soft); g.setFont (font (12.5f)); g.drawFittedText (text, getLocalBounds(), juce::Justification::topLeft, 4, 1); }

ExportSheet::ExportSheet (Desk& d, juce::PropertiesFile& p, const juce::File& home)
  : Sheet ("Export the mix", 600), desk (d), settings (p),
    files ({}, { "One mix", "One for each bus" }, [this] { return plan.each ? 1 : 0; }, [this] (int i) { set ([&] { plan.each = i == 1; }); }, 500),
    format ({}, { "WAV", "MP3" }, [this] { return plan.mp3 ? 1 : 0; }, [this] (int i) { set ([&] { plan.mp3 = i == 1; }); }, 500),
    bits ("Quality", { "16-bit", "24-bit", "32-bit float" }, [this] { return placeOf (BITS, plan.bits); }, [this] (int i) { set ([&] { plan.bits = BITS[i]; }); }, 500),
    kbps ("Quality", { "128 kbps", "192", "256", "320" }, [this] { return placeOf (KBPS, plan.kbps); }, [this] (int i) { set ([&] { plan.kbps = KBPS[i]; }); }, 500),
    rate ({}, { "44.1 kHz", "48 kHz" }, [this] { return plan.rate > 46000 ? 1 : 0; }, [this] (int i) { set ([&] { plan.rate = i == 1 ? 48000 : 44100; }); }, 500),
    length ("Length", { "Whole song", "Loop range" }, [this] { return plan.loop ? 1 : 0; }, [this] (int i) { set ([&] { plan.loop = i == 1; }); }, 500),
    effects ("Effects", { "Apply all", "Bypass all" }, [this] { return plan.effects ? 0 : 1; }, [this] (int i) { set ([&] { plan.effects = i == 0; }); }, 500),
    level ({}, levelNames(), [this] { return levelOf (plan.level); }, [this] (int i) { set ([&] { plan.level = levels()[(size_t) i].id; }); }, 500),
    folder (p.getValue ("exports", home.getChildFile ("Exports").getFullPathName())) {
  // what was chosen last
  const auto was = juce::StringArray::fromTokens (p.getValue ("export"), " ", {});
  if (was.size() == 8) {
    plan.each = was[0] == "buses"; plan.mp3 = was[1] == "mp3"; plan.bits = BITS[placeOf (BITS, was[2].getIntValue())]; plan.kbps = KBPS[placeOf (KBPS, was[3].getIntValue())];
    plan.rate = was[4] == "48000" ? 48000 : 44100; plan.loop = was[5] == "loop" && looped (d.song()); plan.effects = was[6] != "off"; plan.level = levels()[(size_t) levelOf (was[7].toStdString())].id;
  }
  field (name, "Name", str (d.song().name)); name.setInputRestrictions (80);
  place.setFont (font()); place.setBorderSize ({ 0, 0, 0, 0 }); place.setInterceptsMouseClicks (false, false); place.setText (nice (folder), juce::dontSendNotification);
  quality.addAndMakeVisible (bits); quality.addAndMakeVisible (kbps);
  const int left = 200;
  row ("Name", { { &name, 0 } });
  row ("In", { { &place, 0 }, { &other, 82 } });
  if (looped (d.song())) row ("Files", { { &files, left }, { &length, 0 } }); else row ("Files", { { &files, 0 } });
  row ("Format", { { &format, left }, { &quality, 0 } });
  row ("Sample rate", { { &rate, left }, { &effects, 0 } });
  row ("Loudness", { { &level, 0 } });
  row (" ", { { &about, 0 } }, 50, true);
  row ({}, { { &bar, 0 } }, 14);
  bar.setTitle ("Export progress"); level.setTitle ("Mastering level");
  other.onClick = [this] {
    auto at = folder; while (! at.isDirectory() && at.getParentDirectory() != at) at = at.getParentDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Choose a folder for your exports", at);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [safe = SafePointer (this)] (const juce::FileChooser& c) {
      if (! safe || c.getResult() == juce::File()) return;
      safe->folder = c.getResult(); safe->place.setText (nice (safe->folder), juce::dontSendNotification); safe->settings.setValue ("exports", safe->folder.getFullPathName());
    });
  };
  show = &button ("Show in folder", [this] { result.revealToUser(); }, false, true);
  close = &button ("Close", [this] { if (busy) stop(); else cancel(); });
  start = &button ("Export", [this] { go(); }, true);
  show->setVisible (false);
  onCancel = [this] { stopped = true; };
  if (d.song().end() <= 0) tell ("There is nothing on the timeline yet.");
  else for (const auto& e : d.song().effects) if (e.on && e.type == "gain" && e.data->value ("/params/sound"_json_pointer, "") == "mono") tell ("The master is in mono: Mono is on in its Gain Stage."); // left on after a check, perhaps
  draw();
}
ExportSheet::~ExportSheet() { stopped = true; worker.finish(); }

void ExportSheet::tell (const juce::String& t) { words_ = t; note (t); }
void ExportSheet::remember() {
  settings.setValue ("export", juce::StringArray { plan.each ? "buses" : "mix", plan.mp3 ? "mp3" : "wav", juce::String (plan.bits), juce::String (plan.kbps), plan.rate > 46000 ? "48000" : "44100", plan.loop ? "loop" : "song", plan.effects ? "on" : "off", juce::String (plan.level) }.joinIntoString (" "));
}
void ExportSheet::draw() {
  bits.setVisible (! plan.mp3); kbps.setVisible (plan.mp3);
  for (auto* x : { &files, &format, &bits, &kbps, &rate, &length, &effects, &level }) { x->sync(); x->setEnabled (! busy); }
  name.setEnabled (! busy); other.setEnabled (! busy);
  const auto& l = levels()[(size_t) levelOf (plan.level)];
  about.text = plan.each ? str (aboutParts (desk.song())) : (l.lufs ? juce::String (l.lufs.value() < 0 ? "\u2212"_u : juce::String()) + juce::String (std::abs (juce::roundToInt (*l.lufs))) + " LUFS. " : juce::String()) + str (l.use);
  about.repaint();
  hide (level, plan.each); hide (bar, ! busy);
  start->setEnabled (! busy && desk.song().end() > 0 && ! (plan.each && desk.song().buses.empty()));
  close->setButtonText (busy ? "Stop" : "Close");
  show->setVisible (! busy && result != juce::File());
  resized();
}
bool ExportSheet::keyPressed (const juce::KeyPress& k) {
  if (busy && k == juce::KeyPress::escapeKey) { stop(); return true; }
  return Sheet::keyPressed (k);
}
void ExportSheet::go() {
  if (busy) return;
  desk.pause();
  busy = true; begun = false; stopped = false; far = 0; bar.now = 0; result = juce::File();
  { const std::lock_guard l (lock); doing = "Preparing\u2026"; }
  tell ("Preparing\u2026"_u); draw();
  startTimerHz (20);
}
void ExportSheet::stop() {
  if (! busy) return;
  stopped = true;
  if (! begun) { busy = false; stopTimer(); tell ("Stopped. No file was made."); draw(); }
}
void ExportSheet::timerCallback() {
  if (! begun) {
    if (desk.loading()) return; // they are being unpacked, and are better not unpacked twice
    begun = true;
    auto work = std::make_shared<Export> (desk.song(), desk.pool, plan, folder, daw::fileName (name.getText(), "Mix").toStdString());
    worker.add ([this, work]() -> Worker::After {
      Export::Done done; std::string wrong;
      try { done = work->run ([this] (double x, const std::string& what) { far = x; { const std::lock_guard l (lock); doing = what; } return ! stopped.load(); }); }
      catch (const std::exception& e) { wrong = e.what(); if (wrong.empty()) wrong = "Something went wrong while saving."; }
      return [this, done, wrong] {
        busy = false; stopTimer();
        if (wrong.empty()) { result = done.file; tell (str (done.saved + " " + done.note)); }
        else if (stopped) tell ("Stopped. No file was made.");
        else tell (str ((plan.each ? "The buses were not exported. " : "The mix was not exported. ") + wrong));
        draw();
      };
    });
  }
  if (worker.tick()) return;
  bar.now = std::clamp (far.load(), 0., 1.); bar.repaint();
  std::string now;
  { const std::lock_guard l (lock); now = doing; }
  tell (stopped ? "Stopping\u2026"_u : str (now));
}

} // namespace ui
