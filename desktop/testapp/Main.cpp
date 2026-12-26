/* Homemade DAW Test: the app of phase 1. With `--check <folder>` it tries by itself what it can without a person, writes pictures of its
   panels and a report into the folder, and ends. The automatic builds do that on every system. */
#include "../app/Example.h"
#include "Panels.h"

using juce::String;

namespace {
  constexpr const char* NAMES[STEPS] { "Sound card", "Recording", "Delay", "MIDI keyboard", "Project", "Timeline" };
  constexpr int COLORS[STEPS] { 0, 2, 5, 9, 16, 13 };

  String report (Shared& all) {
    juce::StringArray t { String (JUCE_APPLICATION_NAME_STRING) + " " + JUCE_APPLICATION_VERSION_STRING + ", " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M"),
      juce::SystemStats::getOperatingSystemName() + ", " + juce::SystemStats::getCpuModel().trim() + ", " + String (juce::SystemStats::getNumPhysicalCpus()) + " cores, " + String (juce::SystemStats::getMemorySizeInMegabytes() / 1024) + " GB",
      all.audio.describe() + (all.audio.devices.getCurrentAudioDevice() ? " (" + all.audio.devices.getCurrentAudioDeviceType() + ")" : String()), "" };
    for (int i = 0; i < STEPS; i++) {
      const auto& c = all.checks.all[i];
      t.add (String (NAMES[i]) + ": " + (c.state == Checks::good ? "works" : c.state == Checks::bad ? "has a problem" : c.lines.isEmpty() ? "not tried" : "tried in part"));
      for (const auto& l : c.lines) t.add ("  " + l);
    }
    return t.joinIntoString ("\n") + "\n";
  }

  /* The steps on the left, each in its color. */
  class StepButton : public juce::Button {
  public:
    StepButton (Shared& s, int n) : juce::Button (n < STEPS ? NAMES[n] : "Results"), all (s), number (n) { setRadioGroupId (1); setClickingTogglesState (true); }
    void paintButton (juce::Graphics& g, bool over, bool) override {
      const auto r = getLocalBounds().toFloat();
      const bool last = number == STEPS, lit = getToggleState();
      const auto color = last ? juce::Colour (0xffc3c6d1) : look::paint (COLORS[number]);
      g.fillAll (lit ? color : over ? look::key : look::ground);
      g.setColour (color); g.fillRect (r.withWidth (8));
      g.setColour (lit ? look::black : look::ink); g.setFont (look::font (14, true));
      g.drawText (getName(), r.withTrimmedLeft (20).withTrimmedTop (9).withHeight (20), juce::Justification::centredLeft, true);
      const auto state = last ? Checks::open : all.checks.all[number].state;
      const bool some = ! last && ! all.checks.all[number].lines.isEmpty();
      g.setColour (lit ? look::black : state == Checks::bad ? look::lamp : look::soft); g.setFont (look::font (12));
      g.drawText (last ? "To copy and send" : state == Checks::good ? "Works" : state == Checks::bad ? "Has a problem" : some ? "Tried in part" : "Not tried yet", r.withTrimmedLeft (20).withTrimmedTop (28).withHeight (18), juce::Justification::centredLeft, true);
      if (state == Checks::good) { juce::Path p; const float x = r.getRight() - 28, y = r.getCentreY(); p.startNewSubPath (x, y); p.lineTo (x + 5, y + 5); p.lineTo (x + 14, y - 6); g.setColour (lit ? look::black : look::ink); g.strokePath (p, juce::PathStrokeType (2.2f)); }
      g.setColour (look::line); g.fillRect (r.withTop (r.getBottom() - 1));
    }
  private:
    Shared& all;
    const int number;
  };

  class ResultsPanel : public Panel {
  public:
    explicit ResultsPanel (Shared& s) : Panel (s, 0) {
      setColour (look::on, look::black); setColour (juce::ResizableWindow::backgroundColourId, juce::Colour (0xffc3c6d1));
      title.set ("Results"); about.set ("Everything that was found out. Copy it and paste it into the project's chat. Of your files, it only names those that you used here, and their folders.");
      add ({ &copy, &text });
      text.setMultiLine (true); text.setReadOnly (true); text.setFont (look::font (12.5f)); text.setCaretVisible (false);
      copy.onClick = [this] { juce::SystemClipboard::copyTextToClipboard (text.getText()); status.set ("Copied."); };
    }
    void shown() override { text.setText (report (all)); status.set ({}); }
    void lay (juce::Rectangle<int> a) override { a = row (a, 30, { { &copy, 100 }, { &status, 200 } }); status.setBounds (status.getBounds().translated (0, 6)); text.setBounds (a); }
  private:
    juce::TextButton copy { "Copy" };
    juce::TextEditor text;
  };

  class Main : public juce::Component, private juce::ChangeListener, private juce::Timer {
  public:
    explicit Main (juce::PropertiesFile* settings) : all (settings) {
      all.audio.cardChanged = [this] { if (all.cardChanged) all.cardChanged(); repaint (top()); };
      all.checks.addChangeListener (this);
      problem = all.audio.open();
      panels.push_back (soundPanel (all)); panels.push_back (recordingPanel (all)); panels.push_back (delayPanel (all)); panels.push_back (midiPanel (all));
      auto p = std::make_unique<ProjectPanel> (all); project = p.get();
      panels.push_back (std::move (p)); panels.push_back (timelinePanel (all)); panels.push_back (std::make_unique<ResultsPanel> (all));
      for (int i = 0; i <= STEPS; i++) {
        addChildComponent (*panels[(size_t) i]);
        steps.push_back (std::make_unique<StepButton> (all, i));
        addAndMakeVisible (*steps.back());
        steps.back()->onClick = [this, i] { show (i); };
      }
      setSize (1100, 700);
      steps[0]->setToggleState (true, juce::sendNotificationSync);
      startTimerHz (30);
    }
    ~Main() override { stopTimer(); all.checks.removeChangeListener (this); all.audio.cardChanged = nullptr; all.audio.midiChanged = nullptr; }

    void show (int n) {
      if (n == now) return;
      if (now >= 0) { panels[(size_t) now]->hidden(); panels[(size_t) now]->setVisible (false); }
      now = n;
      steps[(size_t) n]->setToggleState (true, juce::dontSendNotification);
      panels[(size_t) n]->setVisible (true); panels[(size_t) n]->shown(); panels[(size_t) n]->resized();
    }
    void paint (juce::Graphics& g) override {
      g.fillAll (look::ground);
      const auto r = top();
      g.setColour (look::dark); g.fillRoundedRectangle (r.toFloat(), 8);
      auto t = r.reduced (14, 0);
      g.setColour (juce::Colours::white); g.setFont (look::font (19, true)); g.drawText ("Homemade DAW Test", t.removeFromLeft (230), juce::Justification::centredLeft, true);
      g.setFont (look::font (12)); g.setColour (look::soft); g.drawText ("Load " + String (juce::roundToInt (all.audio.devices.getCpuUsage() * 100)) + "%", t.removeFromRight (70), juce::Justification::centredRight, true);
      g.drawText (problem.isNotEmpty() && ! all.audio.devices.getCurrentAudioDevice() ? problem : all.audio.describe(), t, juce::Justification::centredRight, true);
    }
    void resized() override {
      auto r = getLocalBounds().withTrimmedTop (62);
      auto left = r.removeFromLeft (200);
      for (auto& s : steps) s->setBounds (left.removeFromTop (54));
      for (auto& p : panels) p->setBounds (r);
    }

    /* What a computer can find out alone. Calls `done` with whether all went well. */
    void check (const juce::File& folder, std::function<void (bool)> done) {
      folder.createDirectory();
      if (juce::File song; true) {
        try { song = makeExample (folder); } catch (const std::exception& e) { finish (folder, String::fromUTF8 (e.what()), done); return; }
        show (4);
        project->open (song, [this, folder, done] {
          if (! project->project()) { finish (folder, "The example could not be opened.", done); return; }
          const bool card = all.audio.devices.getCurrentAudioDevice() != nullptr;
          if (card) project->play();
          after (card ? 4000 : 100, [this, folder, done, card] {
            const double at = all.audio.player.position();
            project->saveInto (folder);
            picture (folder, 4);
            String wrong;
            if (card && at < 1) wrong = "Nothing was played.";
            if (all.audio.player.gaps()) wrong = "There were gaps.";
            if (! folder.getChildFile ("Example song copy").getChildFile ("project.json").existsAsFile()) wrong = "Nothing was saved.";
            if (card) project->play();
            for (int i : { 0, 1, 2, 3 }) { show (i); picture (folder, i); }
            show (5);
            after (300, [this, folder, done, wrong] {
              auto* time = dynamic_cast<Timeline*> (find<Timeline> (*panels[5]));
              if (time == nullptr) { finish (folder, "There is no timeline.", done); return; }
              time->run (4, [this, folder, done, wrong] (Timeline::Speed s) {
                picture (folder, 5);
                all.checks.set (Step::timeline, s.frames > 0 ? Checks::good : Checks::bad, { String (juce::roundToInt (s.frames)) + " pictures a second, " + String (s.drawing, 1) + " ms to draw one, " + String (s.slowest, 1) + " ms for the slowest" });
                finish (folder, s.frames > 0 ? wrong : String ("Nothing was drawn."), done);
              });
            });
          });
        });
      }
    }

    /* The same for a computer whose output is wired to its input: plays the tone, records it, and measures the delay. */
    void checkWired (const juce::File& folder, std::function<void (String wrong)> done) {
      folder.createDirectory();
      all.audio.openInput ([this, folder, done] (String no) {
        if (no.isNotEmpty()) { done (no); return; }
        all.audio.tone = true;
        after (1500, [this, folder, done] {
          if (const auto bad = all.audio.record (folder); bad.isNotEmpty()) { done (bad); return; }
          after (2000, [this, done] {
            const auto take = all.audio.stopRecording();
            all.audio.tone = false;
            const std::unique_ptr<juce::AudioFormatReader> file (juce::WavAudioFormat().createReaderFor (take.file.createInputStream().release(), true));
            const float level = all.audio.toneLevel;
            String wrong = take.problem;
            if (! file || std::abs ((double) file->lengthInSamples / file->sampleRate - take.seconds) > .001 || take.seconds < 1.5 || take.lost > 0) wrong = "The recording has not come out whole.";
            else {
              juce::Range<float> range[2];
              file->readMaxLevels (0, file->lengthInSamples, range, (int) file->numChannels);
              if (std::abs (range[0].getEnd() - level) > .01f || std::abs (take.peak - level) > .01f) wrong = "The tone was recorded with a peak of " + String (range[0].getEnd(), 3) + " and not " + String (level, 3) + ".";
            }
            all.checks.set (Step::recording, wrong.isEmpty() ? Checks::good : Checks::bad, { String (take.seconds, 1) + " seconds, peak " + String (take.peak, 3) });
            if (wrong.isNotEmpty()) { done (wrong); return; }
            after (500, [this, done] {
              all.audio.measure ([this, done] (Audio::Delay d) {
                const bool good = d.found == d.bursts && d.spread <= 1 && d.samples > 0;
                all.checks.set (Step::delay, good ? Checks::good : Checks::bad, { String (d.samples) + " samples at " + String (juce::roundToInt (d.rate)) + " Hz, " + String (d.reported) + " expected" });
                done (good ? String() : "The delay came out as " + String (d.samples) + " samples, with " + String (d.found) + " of " + String (d.bursts) + " bursts heard.");
              });
            });
          });
        });
      });
    }

  private:
    juce::Rectangle<int> top() const { return getLocalBounds().removeFromTop (54).reduced (12, 0).withTrimmedTop (8); }
    void changeListenerCallback (juce::ChangeBroadcaster*) override { for (auto& s : steps) s->repaint(); }
    void timerCallback() override {
      if (now >= 0) panels[(size_t) now]->tick();
      if (++ticks % 15 == 0) repaint (top());
    }
    template <typename T> static juce::Component* find (juce::Component& in) { for (auto* c : in.getChildren()) { if (dynamic_cast<T*> (c)) return c; if (auto* x = find<T> (*c)) return x; } return nullptr; }
    void after (int ms, std::function<void()> fn) { juce::Timer::callAfterDelay (ms, [safe = SafePointer (this), fn] { if (safe) fn(); }); }
    void picture (const juce::File& folder, int n) {
      const auto image = createComponentSnapshot (getLocalBounds(), true, 1.5f);
      const auto f = folder.getChildFile (String (n + 1) + " " + (n < STEPS ? NAMES[n] : "Results") + ".png");
      f.deleteFile();
      if (auto out = f.createOutputStream()) juce::PNGImageFormat().writeImageToStream (image, *out);
    }
    void finish (const juce::File& folder, const String& wrong, const std::function<void (bool)>& done) {
      show (STEPS); picture (folder, STEPS);
      const auto text = report (all) + "\n" + (wrong.isEmpty() ? String ("The check went well.") : "The check failed: " + wrong) + "\n";
      folder.getChildFile ("report.txt").replaceWithText (text);
      std::fputs (text.toRawUTF8(), stdout); std::fflush (stdout);
      done (wrong.isEmpty());
    }

    Shared all;
    String problem;
    std::vector<std::unique_ptr<Panel>> panels;
    std::vector<std::unique_ptr<StepButton>> steps;
    ProjectPanel* project = nullptr;
    int now = -1, ticks = 0;
  };

  class App : public juce::JUCEApplication {
  public:
    const String getApplicationName() override { return JUCE_APPLICATION_NAME_STRING; }
    const String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return false; }
    void initialise (const String&) override {
      juce::LookAndFeel::setDefaultLookAndFeel (&style);
      const auto args = getCommandLineParameterArray();
      const int at = args.indexOf ("--check");
      if (at < 0) {
        juce::PropertiesFile::Options o;
        o.applicationName = getApplicationName(); o.filenameSuffix = ".settings"; o.osxLibrarySubFolder = "Application Support"; o.folderName = getApplicationName();
        settings = std::make_unique<juce::PropertiesFile> (o);
      }
      window = std::make_unique<Window> (std::make_unique<Main> (settings.get()));
      if (at < 0) return;
      const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile (args[at + 1]);
      const auto rest = [this, folder] (const String& before) {
        window->main().check (folder, [this, before] (bool well) {
          if (before.isNotEmpty()) std::fputs (("Before that: " + before + "\n").toRawUTF8(), stdout);
          setApplicationReturnValue (well && before.isEmpty() ? 0 : 1); quit();
        });
      };
      if (args.contains ("--wired")) window->main().checkWired (folder, rest); else rest ({});
    }
    void shutdown() override { window.reset(); settings.reset(); juce::LookAndFeel::setDefaultLookAndFeel (nullptr); }
    void systemRequestedQuit() override { quit(); }

  private:
    struct Window : juce::DocumentWindow {
      explicit Window (std::unique_ptr<Main> m) : juce::DocumentWindow (JUCE_APPLICATION_NAME_STRING, look::ground, allButtons) {
        setUsingNativeTitleBar (true); setContentOwned (m.release(), true); setResizable (true, false); setResizeLimits (860, 560, 6000, 4000);
        centreWithSize (getWidth(), getHeight()); setVisible (true);
      }
      void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
      Main& main() { return *static_cast<Main*> (getContentComponent()); }
    };
    look::Look style;
    std::unique_ptr<juce::PropertiesFile> settings;
    std::unique_ptr<Window> window;
  };
}
START_JUCE_APPLICATION (App)
