#include "Panels.h"
#include "../app/Example.h"
#include "../engine/instruments/Dls.h"

using juce::String;

void Shared::play (std::shared_ptr<const daw::Project> p, const daw::SoundMap& sounds) { audio.player.stop(); audio.player.open (std::move (p), sounds); audio.player.seek (0); audio.player.play(); }

namespace {
  String ms (double seconds) { return String (seconds * 1000, 1) + " ms"; }
  String clock (double s) { return String ((int) s / 60) + ":" + String (std::fmod (s, 60), 1).paddedLeft ('0', 4); }
  String count (int n, const char* one, const char* many) { return String (n) + " " + (n == 1 ? one : many); }
  String level (float peak) { return peak > 0 ? String (20 * std::log10 (peak), 1) + " dB" : String ("silent"); }
}

// ---------- what panels have in common
Panel::Panel (Shared& s, int color) : all (s) {
  look::tint (*this, color); setColour (juce::ResizableWindow::backgroundColourId, look::paint (color));
  add ({ &title, &about, &status });
}
void Panel::add (std::initializer_list<juce::Component*> list) { for (auto* c : list) addAndMakeVisible (c); }
void Panel::paint (juce::Graphics& g) { g.fillAll (findColour (juce::ResizableWindow::backgroundColourId)); }
void Panel::resized() {
  auto area = getLocalBounds().reduced (20, 16);
  title.setBounds (area.removeFromTop (28));
  below (area, about, 14);
  lay (area);
}
void Panel::below (juce::Rectangle<int>& area, look::Text& t, int gap) {
  const int wide = std::min (area.getWidth(), 720), h = t.heightFor (wide);
  t.setBounds (area.removeFromTop (h).withWidth (wide));
  if (h) area.removeFromTop (gap);
}
juce::Rectangle<int> Panel::row (juce::Rectangle<int> area, int height, std::initializer_list<std::pair<juce::Component*, int>> list, int gap) {
  auto line = area.removeFromTop (height);
  for (const auto& [c, w] : list) { if (c) c->setBounds (line.removeFromLeft (w)); else line.removeFromLeft (w); line.removeFromLeft (gap); }
  area.removeFromTop (10);
  return area;
}

// ---------- 1: the sound card, and a tone
namespace {
  struct SoundPanel : Panel {
    look::Text systemName, outputName, rateName, sizeName, loudName;
    juce::ComboBox system, output, rate, size;
    juce::TextButton tone { "Play a tone" }, yes { "I hear it clearly" }, no { "Something is wrong" };
    juce::Slider loud { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    bool filling = false;

    explicit SoundPanel (Shared& s) : Panel (s, 0) {
      title.set ("Sound card"); about.set ("Choose where the sound goes, then play the tone. It should be steady, without clicks or gaps.");
      systemName.set ("System"); outputName.set ("Output"); rateName.set ("Sample rate"); sizeName.set ("Samples at a time"); loudName.set ("Level");
      add ({ &systemName, &system, &outputName, &output, &rateName, &rate, &sizeName, &size, &tone, &loudName, &loud, &yes, &no });
      for (auto* c : { &system, &output, &rate, &size }) c->onChange = [this, c] { if (! filling) change (c); };
      loud.setRange (.01, .5); loud.setValue (.1, juce::dontSendNotification); loud.setTitle ("Level of the tone");
      loud.onValueChange = [this] { all.audio.toneLevel = (float) loud.getValue(); };
      tone.onClick = [this] { all.audio.player.stop(); all.audio.tone = ! all.audio.tone; tone.setToggleState (all.audio.tone, juce::dontSendNotification); resized(); };
      yes.onClick = [this] { answer (Checks::good, "Heard clearly"); };
      no.onClick = [this] { answer (Checks::bad, "Not heard, or not clearly"); };
    }
    void answer (Checks::State s, const String& said) { all.checks.set (Step::sound, s, { said, all.audio.describe() + " (" + all.audio.devices.getCurrentAudioDeviceType() + ")", late(), count (all.audio.dropouts(), "dropout", "dropouts") }); }
    String late() const { auto* d = all.audio.devices.getCurrentAudioDevice(); return d ? "The system says that sound comes out " + ms (d->getOutputLatencyInSamples() / d->getCurrentSampleRate()) + " late" : String(); }
    void shown() override { fill(); }
    void hidden() override { all.audio.tone = false; tone.setToggleState (false, juce::dontSendNotification); }
    void fill() {
      const juce::ScopedValueSetter<bool> quiet (filling, true);
      auto& dm = all.audio.devices;
      const auto put = [] (juce::ComboBox& c, const juce::StringArray& list, const String& now) { c.clear (juce::dontSendNotification); c.addItemList (list, 1); c.setSelectedItemIndex (list.indexOf (now), juce::dontSendNotification); };
      juce::StringArray types;
      for (auto* t : dm.getAvailableDeviceTypes()) types.add (t->getTypeName());
      put (system, types, dm.getCurrentAudioDeviceType());
      if (auto* t = dm.getCurrentDeviceTypeObject()) put (output, t->getDeviceNames (false), dm.getAudioDeviceSetup().outputDeviceName);
      juce::StringArray rates, sizes;
      if (auto* d = dm.getCurrentAudioDevice()) {
        for (double r : d->getAvailableSampleRates()) rates.add (String (r / 1000) + " kHz");
        for (int n : d->getAvailableBufferSizes()) sizes.add (String (n));
        put (rate, rates, String (d->getCurrentSampleRate() / 1000) + " kHz"); put (size, sizes, String (d->getCurrentBufferSizeSamples()));
      } else { put (rate, rates, {}); put (size, sizes, {}); }
      status.set (dm.getCurrentAudioDevice() ? late() + "." : String ("No sound card is open. Is one connected?"));
    }
    void change (juce::ComboBox* c) {
      auto& dm = all.audio.devices;
      auto s = dm.getAudioDeviceSetup();
      auto* d = dm.getCurrentAudioDevice();
      const int i = c->getSelectedItemIndex();
      String wrong;
      if (c == &system) { dm.setCurrentAudioDeviceType (system.getText(), true); if (! dm.getCurrentAudioDevice()) wrong = dm.initialiseWithDefaultDevices (0, 2); }
      else {
        if (c == &output) { s.outputDeviceName = output.getText(); s.sampleRate = 0; s.bufferSize = 0; s.useDefaultOutputChannels = true; }
        else if (c == &rate && d) s.sampleRate = d->getAvailableSampleRates()[i];
        else if (c == &size && d) s.bufferSize = d->getAvailableBufferSizes()[i];
        wrong = all.audio.use (s);
      }
      fill();
      if (wrong.isNotEmpty()) status.set (wrong);
    }
    void lay (juce::Rectangle<int> a) override {
      const auto pair = [&] (look::Text& t, juce::ComboBox& c, int w) { auto line = a.removeFromTop (28); t.setBounds (line.removeFromLeft (130).withTrimmedTop (6)); c.setBounds (line.removeFromLeft (w)); a.removeFromTop (8); };
      systemName.setVisible (system.getNumItems() > 1); system.setVisible (system.getNumItems() > 1);
      if (system.isVisible()) pair (systemName, system, 260);
      pair (outputName, output, 380); pair (rateName, rate, 130); pair (sizeName, size, 130);
      below (a, status);
      a.removeFromTop (6);
      a = row (a, 30, { { &tone, 130 }, { nullptr, 8 }, { &loudName, 40 }, { &loud, 180 } });
      loudName.setBounds (loudName.getBounds().translated (0, 6));
      yes.setVisible (all.audio.tone); no.setVisible (all.audio.tone);
      row (a, 30, { { &yes, 150 }, { &no, 170 } });
    }
  };

  // ---------- 2: recording
  struct RecordingPanel : Panel {
    struct Picture : juce::Component {
      Audio& audio; explicit Picture (Audio& a) : audio (a) {}
      void paint (juce::Graphics& g) override {
        g.setColour (look::dark); g.fillRoundedRectangle (getLocalBounds().toFloat(), 6);
        g.setColour (juce::Colour (0xffb9f0c4));
        auto& p = audio.picture;
        if (p.getTotalLength() > 0) p.drawChannels (g, getLocalBounds().reduced (6), std::max (0.0, p.getTotalLength() - 30), std::max (3.0, p.getTotalLength()), 1);
      }
    } picture;
    juce::TextButton openInput { "Use a microphone or line input" }, choose { "Another folder" }, show { "Show in folder" };
    look::Text inputName, sideName, folderName;
    juce::ComboBox input, side;
    look::Meter meter;
    look::IconButton rec { look::IconButton::record, "Record" }, play { look::IconButton::play, "Play the recording" };
    look::Text time { 19, true };
    juce::File folder;
    Audio::Take take;
    bool filling = false;

    explicit RecordingPanel (Shared& s) : Panel (s, 2), picture (s.audio) {
      title.set ("Recording"); about.set ("Record something, look at it, and play it back. It is saved as a 24-bit WAV file.");
      inputName.set ("Input"); sideName.set ("Channel");
      folder = s.folder ("recordings", juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Homemade DAW test"));
      add ({ &openInput, &inputName, &input, &sideName, &side, &meter, &rec, &play, &time, &picture, &folderName, &choose, &show });
      openInput.onClick = [this] { status.set ("The system may ask first."); all.audio.openInput ([safe = SafePointer (this)] (String wrong) { if (safe) { safe->fill(); safe->status.set (wrong); safe->resized(); } }); };
      input.onChange = [this] { if (filling) return; auto d = all.audio.devices.getAudioDeviceSetup(); d.inputDeviceName = input.getText(); d.useDefaultInputChannels = false; d.inputChannels.setRange (0, 64, true); const auto wrong = all.audio.use (d); fill(); status.set (wrong); };
      side.onChange = [this] { if (filling) return; const int id = side.getSelectedId(); if (id >= 1000) all.audio.listen (id - 1000, id - 999); else all.audio.listen (id - 1, -1); };
      rec.onClick = [this] { if (all.audio.recording()) finish(); else begin(); };
      play.onClick = [this] { if (all.audio.player.playing()) { all.audio.player.stop(); return; } listen(); };
      choose.onClick = [this] {
        all.chooser = std::make_unique<juce::FileChooser> ("Where should recordings go?", folder.exists() ? folder : juce::File::getSpecialLocation (juce::File::userHomeDirectory));
        all.chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [safe = SafePointer (this)] (const juce::FileChooser& c) { if (safe && c.getResult() != juce::File()) { safe->folder = c.getResult(); safe->all.remember ("recordings", safe->folder); safe->tellFolder(); } });
      };
      show.onClick = [this] { (take.file.existsAsFile() ? take.file : folder).revealToUser(); };
      tellFolder();
    }
    void tellFolder() { folderName.set ("Recordings go to " + folder.getFullPathName() + "."); }
    bool hasInput() const { auto* d = all.audio.devices.getCurrentAudioDevice(); return d && ! d->getActiveInputChannels().isZero(); }
    void shown() override { fill(); }
    void hidden() override { if (all.audio.recording()) finish(); all.audio.player.stop(); }
    void fill() {
      const juce::ScopedValueSetter<bool> quiet (filling, true);
      auto& dm = all.audio.devices;
      input.clear (juce::dontSendNotification); side.clear (juce::dontSendNotification);
      if (auto* t = dm.getCurrentDeviceTypeObject()) { const auto names = t->getDeviceNames (true); input.addItemList (names, 1); input.setSelectedItemIndex (names.indexOf (dm.getAudioDeviceSetup().inputDeviceName), juce::dontSendNotification); }
      if (auto* d = dm.getCurrentAudioDevice()) {
        const int n = d->getActiveInputChannels().countNumberOfSetBits();
        for (int i = 0; i < n; i++) side.addItem (String (i + 1) + ", mono", i + 1);
        for (int i = 0; i + 1 < n; i += 2) side.addItem (String (i + 1) + " and " + String (i + 2) + ", stereo", 1000 + i);
        side.setSelectedId (n > 1 ? 1000 : 1, juce::dontSendNotification);
        all.audio.listen (0, n > 1 ? 1 : -1);
      }
      resized();
    }
    void begin() {
      all.audio.player.stop(); all.audio.tone = false;
      const auto wrong = all.audio.record (folder);
      status.set (wrong); take = {};
      rec.setToggleState (wrong.isEmpty(), juce::dontSendNotification); resized();
    }
    void finish() {
      take = all.audio.stopRecording();
      rec.setToggleState (false, juce::dontSendNotification);
      const bool quiet = take.peak < .001f, fine = take.problem.isEmpty() && ! take.lost && ! quiet;
      juce::StringArray lines { clock (take.seconds) + " recorded, peak " + level (take.peak), "Input: " + all.audio.devices.getAudioDeviceSetup().inputDeviceName + ", " + (all.audio.sides() == 2 ? "stereo" : "mono"), all.audio.describe() };
      if (take.problem.isNotEmpty()) lines.add (take.problem);
      if (take.lost) lines.add (count (take.lost, "block was", "blocks were") + " lost, since the disk was too slow");
      if (quiet) lines.add ("It is almost silent. Is the right input chosen, and its level turned up?");
      all.checks.set (Step::recording, fine ? Checks::good : Checks::bad, lines);
      status.set ("Saved " + take.file.getFileName() + ", " + clock (take.seconds) + ", peak " + level (take.peak) + "." + (quiet ? " " + lines[lines.size() - 1] : String()) + (take.problem.isNotEmpty() ? " " + take.problem : String()));
      resized(); picture.repaint();
    }
    void listen() {
      try {
        auto s = std::make_shared<daw::Sound> (daw::atRate (daw::openFile (take.file, {}), all.audio.sampleRate()));
        const daw::Json p { { "version", daw::Project::VERSION }, { "volume", 1 }, { "channels", daw::Json::array ({ { { "id", "a" }, { "type", "audio" }, { "strip", { { "volume", 0 } } }, { "clips", daw::Json::array ({ { { "id", "k" }, { "kind", "audio" }, { "fileId", "x" }, { "start", 0 }, { "length", s->duration() } } }) } } }) } };
        all.play (std::make_shared<daw::Project> (daw::Project::from (p)), { { "x", s } });
      } catch (const std::exception& e) { status.set (String::fromUTF8 (e.what())); }
    }
    void tick() override {
      const float l = all.audio.inputPeak (0), r = all.audio.inputPeak (1);
      meter.set (l, all.audio.sides() == 2 ? r : l);
      if (all.audio.recording()) { time.set (clock (all.audio.recorded())); picture.repaint(); }
      else time.set (all.audio.player.playing() ? clock (std::min (take.seconds, all.audio.player.position())) : take.seconds > 0 ? clock (take.seconds) : String ("0:00.0"));
      play.setToggleState (all.audio.player.playing(), juce::dontSendNotification);
    }
    void lay (juce::Rectangle<int> a) override {
      const bool on = hasInput();
      openInput.setVisible (! on);
      for (auto* c : std::initializer_list<Component*> { &inputName, &input, &sideName, &side, &meter, &rec, &play, &time, &picture }) c->setVisible (on);
      if (! on) a = row (a, 30, { { &openInput, 250 } });
      else {
        a = row (a, 28, { { &inputName, 60 }, { &input, 320 }, { nullptr, 6 }, { &sideName, 62 }, { &side, 150 } });
        inputName.setBounds (inputName.getBounds().translated (0, 6)); sideName.setBounds (sideName.getBounds().translated (0, 6));
        meter.setBounds (a.removeFromTop (14).withWidth (std::min (a.getWidth(), 640))); a.removeFromTop (14);
        a = row (a, 34, { { &rec, 40 }, { &play, 40 }, { nullptr, 4 }, { &time, 120 } });
        time.setBounds (time.getBounds().translated (0, 4)); play.setEnabled (take.file.existsAsFile() && ! all.audio.recording());
        picture.setBounds (a.removeFromTop (std::clamp (a.getHeight() - 110, 60, 150)).withWidth (std::min (a.getWidth(), 640))); a.removeFromTop (12);
      }
      below (a, status);
      below (a, folderName);
      show.setVisible (take.file.existsAsFile());
      row (a, 30, { { &choose, 130 }, { &show, 130 } });
    }
  };

  // ---------- 3: how late sound comes back
  struct DelayPanel : Panel {
    juce::TextButton openInput { "Use a microphone or line input" }, go { "Measure" };
    explicit DelayPanel (Shared& s) : Panel (s, 5) {
      title.set ("Delay");
      about.set ("How long sound takes from the app through the speakers and back in through the input. Recordings will be moved by that much, so that they line up with the song.\n\nBest is a cable from an output of the sound card to an input. Without one, turn the speakers up a little and hold the microphone close to one of them. You will hear five short bursts of noise.");
      add ({ &openInput, &go });
      openInput.onClick = [this] { all.audio.openInput ([safe = SafePointer (this)] (String wrong) { if (safe) { safe->status.set (wrong); safe->resized(); } }); };
      go.onClick = [this] {
        all.audio.tone = false; all.audio.player.stop(); go.setEnabled (false); status.set ("Listening...");
        all.audio.measure ([safe = SafePointer (this)] (Audio::Delay d) { if (safe) safe->tell (d); });
      };
    }
    bool hasInput() const { auto* d = all.audio.devices.getCurrentAudioDevice(); return d && ! d->getActiveInputChannels().isZero(); }
    void shown() override { resized(); }
    void tell (Audio::Delay d) {
      go.setEnabled (true);
      const auto s = [&] (int n) { return ms (n / d.rate) + " (" + String (n) + " samples)"; };
      if (d.found < 3) {
        status.set (d.found ? "The bursts came back at different times. Try it again with less noise around, or closer to the speaker." : "The bursts were not heard. Turn the speakers or the input up, or hold the microphone closer.");
        all.checks.set (Step::delay, Checks::bad, { "Bursts found in the same place: " + String (d.found) + " of " + String (d.bursts), all.audio.describe() });
        return;
      }
      juce::StringArray lines { "From output to input: " + s (d.samples), "The system says " + s (d.reported) + ", which is " + ms (std::abs (d.samples - d.reported) / d.rate) + (d.samples >= d.reported ? " less" : " more"), "Found " + String (d.found) + " of " + String (d.bursts) + " bursts within " + count (d.spread, "sample", "samples"), all.audio.describe() };
      status.set (lines[0] + ".\n" + lines[1] + ".\n" + lines[2] + ".");
      all.checks.set (Step::delay, Checks::good, lines);
    }
    void lay (juce::Rectangle<int> a) override {
      openInput.setVisible (! hasInput()); go.setVisible (hasInput());
      a = row (a, 30, { { hasInput() ? &go : &openInput, hasInput() ? 110 : 250 } });
      below (a, status);
    }
  };

  // ---------- 4: a MIDI keyboard
  struct MidiPanel : Panel {
    juce::MidiKeyboardComponent keyboard;
    juce::TextButton hear { "Hear the notes" };
    look::Text list;
    juce::StringArray last;
    int came = 0;
    explicit MidiPanel (Shared& s) : Panel (s, 9), keyboard (s.audio.keys, juce::MidiKeyboardComponent::horizontalKeyboard) {
      title.set ("MIDI keyboard"); about.set ("Connect a keyboard or another controller, now or later, and play. Its notes, wheels and pedals show up below. The keys on the screen work with the mouse.");
      add ({ &keyboard, &hear, &list });
      keyboard.setAvailableRange (24, 96); keyboard.setOctaveForMiddleC (4); keyboard.setScrollButtonsVisible (false); keyboard.setWantsKeyboardFocus (false);
      keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, look::lamp); keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, look::lamp.withAlpha (.3f));
      keyboard.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);
      hear.setToggleState (true, juce::dontSendNotification);
      hear.onClick = [this] { all.audio.hearKeys = ! all.audio.hearKeys; hear.setToggleState (all.audio.hearKeys, juce::dontSendNotification); };
      all.audio.midiChanged = [safe = SafePointer (this)] { if (safe) safe->tell(); };
      tell();
    }
    void tell() { status.set (all.audio.midiDevices.isEmpty() ? String ("No MIDI device is connected.") : "Connected: " + all.audio.midiDevices.joinIntoString (", ") + "."); }
    void tick() override {
      const auto fresh = all.audio.takeNotes();
      if (fresh.empty()) return;
      const bool first = came == 0;
      for (const auto& n : fresh) { came++; last.insert (0, n.device + ": " + n.text); }
      last.removeRange (12, last.size());
      list.set (last.joinIntoString ("\n"));
      if (first) all.checks.set (Step::midi, Checks::good, { "Devices: " + all.audio.midiDevices.joinIntoString (", "), "First message: " + last[last.size() - 1] });
    }
    void lay (juce::Rectangle<int> a) override {
      below (a, status);
      a = row (a, 30, { { &hear, 130 } });
      keyboard.setBounds (a.removeFromTop (90)); keyboard.setKeyWidth ((float) std::max (8, a.getWidth()) / 43);
      a.removeFromTop (12); list.setBounds (a);
    }
  };

  // ---------- 6: how fast things are drawn
  struct TimelinePanel : Panel {
    Timeline view;
    juce::ComboBox tracks;
    juce::TextButton test { "Run the test" }, card { "Draw with the graphics card" };
    juce::StringArray lines;
    explicit TimelinePanel (Shared& s) : Panel (s, 13) {
      title.set ("Timeline"); about.set ("A timeline with made-up tracks, to see how fast this computer draws. Scroll in it with the wheel or trackpad, and hold Alt or Command to zoom. The test takes 16 seconds.");
      add ({ &tracks, &test, &card, &view });
      for (int n : { 32, 100, 300 }) tracks.addItem (String (n) + " tracks", n);
      tracks.setSelectedId (100, juce::dontSendNotification);
      tracks.onChange = [this] { view.setTracks (tracks.getSelectedId()); };
      card.onClick = [this] { card.setToggleState (! card.getToggleState(), juce::dontSendNotification); view.useCard (card.getToggleState()); };
      test.onClick = [this] { run (8); };
    }
    void run (double seconds) {
      all.audio.player.stop();
      for (auto* c : std::initializer_list<Component*> { &tracks, &test, &card }) c->setEnabled (false);
      status.set ("Drawing with the processor...");
      const bool before = card.getToggleState();
      view.useCard (false);
      view.run (seconds, [safe = SafePointer (this), seconds, before] (Timeline::Speed a) {
        if (! safe) return;
        safe->status.set ("Drawing with the graphics card...");
        safe->view.useCard (true);
        safe->view.run (seconds, [safe, a, before] (Timeline::Speed b) { if (safe) safe->finish (a, b, before); });
      });
    }
    void finish (Timeline::Speed a, Timeline::Speed b, bool before) {
      view.useCard (before);
      for (auto* c : std::initializer_list<Component*> { &tracks, &test, &card }) c->setEnabled (true);
      const auto line = [] (const char* with, const Timeline::Speed& s) { return String (with) + String (juce::roundToInt (s.frames)) + " pictures a second, " + String (s.drawing, 1) + " ms to draw one, " + String (s.slowest, 1) + " ms for the slowest, longest wait " + String (juce::roundToInt (s.wait)) + " ms"; };
      const auto box = view.getScreenBounds();
      const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (box);
      lines = { line ("Processor: ", a), line ("Graphics card: ", b), String (view.tracks()) + " tracks in " + String (box.getWidth()) + " x " + String (box.getHeight()) + " points, " + (d ? String (d->scale, 1) + " pixels to a point" : String()) + (a.screen > 0 ? ", screen at " + String (juce::roundToInt (a.screen)) + " Hz" : String()) };
      status.set (lines[0] + ".\n" + lines[1] + ".");
      all.checks.set (Step::timeline, std::max (a.frames, b.frames) >= 40 ? Checks::good : Checks::bad, lines);
    }
    void lay (juce::Rectangle<int> a) override {
      a = row (a, 30, { { &tracks, 120 }, { &test, 120 }, { &card, 210 } });
      below (a, status);
      view.setBounds (a);
    }
  };
}
std::unique_ptr<Panel> soundPanel (Shared& s) { return std::make_unique<SoundPanel> (s); }
std::unique_ptr<Panel> recordingPanel (Shared& s) { return std::make_unique<RecordingPanel> (s); }
std::unique_ptr<Panel> delayPanel (Shared& s) { return std::make_unique<DelayPanel> (s); }
std::unique_ptr<Panel> midiPanel (Shared& s) { return std::make_unique<MidiPanel> (s); }
std::unique_ptr<Panel> timelinePanel (Shared& s) { return std::make_unique<TimelinePanel> (s); }

// ---------- 5: a project
/* The whole song from left to right, with a row for each track, and where it is playing. A click plays from there. */
class ProjectPanel::Overview : public juce::Component {
public:
  explicit Overview (ProjectPanel& p) : panel (p) {}
  void paint (juce::Graphics& g) override {
    g.setColour (look::dark); g.fillRoundedRectangle (getLocalBounds().toFloat(), 6);
    if (! panel.current) return;
    const auto& p = *panel.current;
    const double end = std::max (1.0, p.end());
    const float h = juce::jlimit (3.f, 24.f, ((float) getHeight() - 8) / (float) std::max<size_t> (1, p.channels.size())), wide = (float) getWidth() - NAMES - 6;
    g.setFont (look::font (11));
    int n = 0;
    for (const auto& c : p.channels) {
      const float y = 4 + h * (float) n++;
      if (y + h > (float) getHeight()) break;
      const bool bus = c.kind == daw::Channel::Kind::bus;
      const auto color = bus ? juce::Colour (0xffa3a6b3) : c.color.empty() ? look::paint (n - 1) : look::palette (String (c.color).getIntValue());
      g.setColour (color);
      if (bus) g.fillRect ((float) NAMES, y + h / 2, wide, 1.f);
      for (const auto& b : c.blocks) { g.setColour (color.withMultipliedAlpha (b.mute ? .35f : 1)); g.fillRect (NAMES + (float) (b.start / end) * wide, y, std::max (1.f, (float) (b.length / end) * wide - 1), h - 1); }
      if (! c.frozen) for (const auto& b : c.notes) drawNotes (g, b, color.withMultipliedAlpha (b.mute ? .35f : 1), { NAMES + (float) (b.start / end) * wide, y, std::max (1.f, (float) (b.length / end) * wide - 1), h - 1 });
      if (h >= 12) {
        g.setColour (color); g.drawText (String::fromUTF8 (c.name.c_str()), juce::Rectangle<float> (10, y, NAMES - 18, h - 1), juce::Justification::centredLeft, true);
      }
    }
    g.setColour (look::lamp); g.fillRect (NAMES + (float) std::clamp (panel.all.audio.player.position() / end, 0.0, 1.0) * wide, 0.f, 2.f, (float) getHeight());
  }
  void mouseDown (const juce::MouseEvent& e) override { if (panel.current) panel.all.audio.player.seek (panel.current->end() * juce::jlimit (0.0, 1.0, (e.x - NAMES) / (double) (getWidth() - NAMES - 6))); }
private:
  /* A block of notes: a pale one, with a line for each note, the lowest at the bottom. */
  static void drawNotes (juce::Graphics& g, const daw::NoteBlock& b, juce::Colour color, juce::Rectangle<float> a) {
    g.setColour (color.withMultipliedAlpha (.3f)); g.fillRect (a);
    if (b.notes.empty() || b.length <= 0) return;
    const auto [low, high] = std::minmax_element (b.notes.begin(), b.notes.end(), [] (const auto& x, const auto& y) { return x.note < y.note; });
    const float each = a.getHeight() / (float) (high->note - low->note + 1), thick = std::max (1.f, each);
    g.setColour (color);
    for (const auto& n : b.notes) {
      const double from = std::max (0.0, n.t - b.offset), to = std::min (b.length, n.t + n.d - b.offset);
      if (to > from) g.fillRect (a.getX() + (float) (from / b.length) * a.getWidth(), std::min (a.getBottom() - thick, a.getY() + each * (float) (high->note - n.note)), std::max (1.f, (float) ((to - from) / b.length) * a.getWidth()), thick);
    }
  }
  static constexpr int NAMES = 120;
  ProjectPanel& panel;
};

ProjectPanel::ProjectPanel (Shared& s) : Panel (s, 16), overview (std::make_unique<Overview> (*this)) {
  title.set ("Project"); about.set ("Open a project that was saved by the DAW, as a folder or as a zip, play it, and save it into another folder. It sounds as it does in Chrome, with all its instruments and effects.");
  add ({ &openFolder, &openZip, &example, &save, &loop, &start, &playStop, &stop, &time, &meter, overview.get() });
  const auto choose = [this] (const String& ask, const char* key, int what, const String& kinds, std::function<void (juce::File)> then) {
    all.chooser = std::make_unique<juce::FileChooser> (ask, all.folder (key, juce::File::getSpecialLocation (juce::File::userMusicDirectory)), kinds);
    all.chooser->launchAsync (what, [safe = SafePointer (this), key = String (key), then] (const juce::FileChooser& c) { if (const auto f = c.getResult(); safe && f != juce::File()) { safe->all.remember (key, f.isDirectory() ? f : f.getParentDirectory()); then (f); } });
  };
  constexpr int folders = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, files = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
  openFolder.onClick = [this, choose] { choose ("Which project folder?", "projects", folders, {}, [this] (const juce::File& f) { open (f); }); };
  openZip.onClick = [this, choose] { choose ("Which zip?", "projects", files, "*.zip", [this] (const juce::File& f) { open (f); }); };
  example.onClick = [this, choose] { choose ("Where should the example go?", "saved", folders, {}, [this] (const juce::File& f) { try { open (makeExample (f)); } catch (const std::exception& e) { problem = String::fromUTF8 (e.what()); tell(); } }); };
  save.onClick = [this, choose] { choose ("In which folder?", "saved", folders, {}, [this] (const juce::File& f) { saveInto (f); }); };
  start.onClick = [this] { all.audio.player.seek (0); };
  playStop.onClick = [this] { play(); };
  stop.onClick = [this] { all.audio.player.stop(); };
  loop.onClick = [this] { loop.setToggleState (! loop.getToggleState(), juce::dontSendNotification); all.audio.player.setLoop (loop.getToggleState()); };
  all.cardChanged = [safe = SafePointer (this)] { if (safe) safe->again(); };
  tell();
}
ProjectPanel::~ProjectPanel() { worker.removeAllJobs (true, 20000); }

void ProjectPanel::open (const juce::File& f, std::function<void()> then) {
  all.audio.player.stop(); all.audio.tone = false;
  problem.clear(); saved.clear(); opened = "Opening " + f.getFileName() + "..."; current = nullptr; sounds.clear();
  played = loudest = mostLoad = 0; gaps = 0;
  tell();
  const double rate = all.audio.sampleRate();
  worker.addJob ([this, f, rate, then] {
    const auto begun = juce::Time::getMillisecondCounterHiRes();
    auto got = std::make_shared<std::pair<std::shared_ptr<daw::ProjectFile>, daw::SoundMap>>();
    String wrong;
    const SafePointer safe (this);
    static const bool bank = [] { daw::inst::DlsBank::use (daw::inst::DlsBank::own()); return true; }(); // the computer's own instruments, once
    juce::ignoreUnused (bank);
    try {
      got->first = std::make_shared<daw::ProjectFile> (f);
      got->second = got->first->sounds (rate, false, [safe] (const std::string& s) { juce::MessageManager::callAsync ([safe, s] { if (safe) { safe->status.set (String::fromUTF8 (s.c_str()) + "..."); } }); });
    } catch (const std::exception& e) { wrong = String::fromUTF8 (e.what()); }
    const double took = juce::Time::getMillisecondCounterHiRes() - begun;
    juce::MessageManager::callAsync ([safe, got, wrong, took, rate, then] {
      if (! safe) return;
      auto& me = *safe;
      if (wrong.isNotEmpty()) { me.problem = wrong; me.opened.clear(); me.all.checks.set (Step::project, Checks::bad, { "Opening failed: " + wrong }); }
      else {
        me.file = got->first; me.sounds = got->second; me.soundRate = rate;
        me.current = std::make_shared<daw::Project> (me.file->project);
        const auto& p = *me.current;
        int tracks = 0, blocks = 0;
        for (const auto& c : p.channels) { tracks += c.kind == daw::Channel::Kind::track; blocks += (int) c.blocks.size(); }
        me.opened = String::fromUTF8 (p.name.c_str()) + ": " + count (tracks, "track", "tracks") + ", " + count ((int) p.channels.size() - tracks, "bus", "buses") + ", " + count (blocks, "block of sound", "blocks of sound") + ", " + clock (p.end()) + ". Opened in " + String (took / 1000, 1) + " seconds.";
        me.gapsBefore = me.all.audio.player.gaps();
        me.all.audio.player.open (me.current, me.sounds);
        me.all.audio.player.setLoop (me.loop.getToggleState()); me.all.audio.player.seek (0);
      }
      me.tell(); me.resized();
      if (then) then();
    });
  });
}
/* A sound card with another sample rate needs all sounds anew, and any other one the project. */
void ProjectPanel::again() {
  if (! file) return;
  if (soundRate == all.audio.sampleRate()) all.audio.player.open (current, sounds);
  else if (current) open (file->place);
}
void ProjectPanel::play() {
  if (! current) return;
  all.audio.tone = false;
  if (all.audio.player.playing()) { all.audio.player.stop(); return; }
  all.audio.player.open (current, sounds); // a recording may have been played in between
  all.audio.player.play();
}
void ProjectPanel::hidden() { all.audio.player.stop(); }

void ProjectPanel::saveInto (const juce::File& folder) {
  if (! file) return;
  problem.clear();
  try {
    const auto name = folder == file->place.getParentDirectory() || folder.getChildFile (file->place.getFileNameWithoutExtension()).exists() ? file->place.getFileNameWithoutExtension() + " copy" : file->place.getFileNameWithoutExtension();
    const auto to = folder.getNonexistentChildFile (name, {}, true);
    file->saveTo (to);
    // read it again, to be sure
    const daw::ProjectFile check (to);
    auto a = file->index, b = check.index;
    for (auto* j : { &a, &b }) { j->erase ("saved"); j->erase ("name"); (*j)["project"].erase ("name"); }
    if (a != b) throw std::runtime_error ("What was saved is not the same as what was opened.");
    saved = "Saved to " + to.getFullPathName() + ", and read again to make sure.";
  } catch (const std::exception& e) { problem = String::fromUTF8 (e.what()); saved.clear(); }
  tell();
}

void ProjectPanel::tell() {
  juce::StringArray lines;
  if (problem.isNotEmpty()) lines.add (problem);
  if (opened.isNotEmpty()) lines.add (opened);
  if (current) {
    for (const auto& s : current->missing()) lines.add (String::fromUTF8 (s.c_str()));
    if (file && ! file->lost.empty()) { juce::StringArray x; for (const auto& s : file->lost) x.add (String::fromUTF8 (s.c_str())); lines.add ("These sounds could not be read: " + x.joinIntoString (", ") + "."); }
    if (played > 1) lines.add ("Played " + clock (played) + ", " + (gaps ? count (gaps, "gap", "gaps") + " since the disk was too slow" : String ("without gaps")) + ". Making the sound takes up to " + String (juce::roundToInt (mostLoad * 100)) + "% of the time there is, on " + count (all.audio.player.helpers() + 1, "core", "cores") + ".");
  }
  if (saved.isNotEmpty()) lines.add (saved);
  status.set (lines.joinIntoString ("\n"));
  if (current) all.checks.set (Step::project, problem.isEmpty() && gaps == 0 && saved.isNotEmpty() && played > 1 ? Checks::good : problem.isNotEmpty() || gaps ? Checks::bad : Checks::open, lines);
  for (auto* c : std::initializer_list<juce::Component*> { &save, &loop, &start, &playStop, &stop }) c->setEnabled (current != nullptr);
}
void ProjectPanel::tick() {
  auto& p = all.audio.player;
  meter.set (all.audio.outputPeak (0), all.audio.outputPeak (1));
  playStop.setToggleState (p.playing(), juce::dontSendNotification);
  time.set (current ? clock (p.position()) : String());
  if (current && p.playing()) {
    const double before = played;
    if (const double x = p.position() - lastPlace; x > 0 && x < 1) played += x;
    if (played > .5) mostLoad = std::max (mostLoad, p.load());
    gaps = p.gaps() - gapsBefore;
    if ((int) (before * 2) != (int) (played * 2)) tell();
    overview->repaint();
  }
  lastPlace = p.position();
}
void ProjectPanel::lay (juce::Rectangle<int> a) {
  a = row (a, 30, { { &openFolder, 120 }, { &openZip, 100 }, { &example, 140 }, { &save, 150 } });
  const bool on = current != nullptr;
  for (auto* c : std::initializer_list<juce::Component*> { &loop, &start, &playStop, &stop, &time, &meter, overview.get() }) c->setVisible (on);
  if (on) {
    a = row (a, 34, { { &start, 40 }, { &playStop, 40 }, { &stop, 40 }, { &loop, 70 }, { nullptr, 4 }, { &time, 100 }, { &meter, 200 } });
    time.setBounds (time.getBounds().translated (0, 4)); meter.setBounds (meter.getBounds().withSizeKeepingCentre (meter.getWidth(), 14));
  }
  auto text = a; below (text, status);
  a.removeFromTop (std::max (64, text.getY() - a.getY())); // room for three lines, so that nothing moves away from the mouse when one is added
  overview->setBounds (a);
}
