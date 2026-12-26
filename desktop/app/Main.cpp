/* Homemade DAW. With `--check <folder>` it goes through a day's work by itself: it opens a project, plays it, changes it, saves it and opens it
   again, writes pictures of what the window showed and a report into the folder, and ends. The automatic builds do that on every system. */
#include "Example.h"
#include "Shell.h"

using juce::String;

namespace {
  class Check : private juce::Timer {
  public:
    Check (ui::Shell& s, const juce::File& f, std::function<void (bool)> d) : shell (s), folder (f), done (std::move (d)) {}
    void start() {
      auto& d = shell.desk();
      card = shell.audio.devices.getCurrentAudioDevice() != nullptr;
      told.add (String (JUCE_APPLICATION_NAME_STRING) + " " + JUCE_APPLICATION_VERSION_STRING + ", " + juce::SystemStats::getOperatingSystemName() + ", " + juce::SystemStats::getCpuModel().trim() + ", " + String (juce::SystemStats::getNumPhysicalCpus()) + " cores");
      told.add (shell.audio.describe());
      picture ("1 Empty");
      try { song = makeExample (folder); } catch (const std::exception& e) { finish (String::fromUTF8 (e.what())); return; }
      d.open (song);
      until ("The example was not opened.", 60, [&d] { return d.song().clips() > 0 && d.busy().empty() && ! d.loading(); }, [this] { opened(); });
    }
  private:
    void opened() {
      auto& d = shell.desk();
      if (! d.pool.lost (daw::edit::soundsOf (d.song())).empty()) { finish ("Sounds of the example are missing."); return; }
      if (d.changed()) { finish ("The project counts as changed as soon as it is open."); return; }
      shell.tracks()->fitAll();
      if (! card) { told.add ("Nothing was played, since there is no sound card."); edit(); return; }
      began = juce::Time::getMillisecondCounter();
      d.playPause();
      until ("Nothing was played.", 45, [this, &d] { loudest = std::max (loudest, d.player.position() > 0 ? shell.audio.outputPeak (0) : 0); return d.player.position() > 3 && loudest > .001f; }, [this] { played(); });
    }
    void played() {
      auto& d = shell.desk();
      picture ("2 Playing");
      told.add (progress());
      d.playPause();
      if (d.player.gaps()) { finish ("There were gaps."); return; }
      edit();
    }
    String progress() const {
      const auto& p = shell.desk().player;
      return "Played " + String (p.position(), 1) + " seconds in " + String ((juce::Time::getMillisecondCounter() - began) / 1000., 1) + ", " + String (p.gaps()) + " gaps, load " + String (juce::roundToInt (p.load() * 100)) + "%, loudest " + String (loudest, 3);
    }
    void edit() {
      auto& d = shell.desk();
      const auto before = d.song();
      const auto first = before.tracks[0]->id;
      d.change ([&] (daw::edit::Song& s) { s.edit (first)->name = "Renamed"; s.edit (first)->clips[0].start += 1; });
      d.setBpm (before.bpm + 10);
      d.undo(); d.undo();
      if (! (d.song() == before)) { finish ("Undo did not bring everything back."); return; }
      d.redo(); d.redo();
      d.mark (d.song().tracks[1]->id);
      shell.duplicate();
      d.setLoop (2, 8);
      const auto to = folder.getChildFile ("Saved").getChildFile ("Example, changed");
      d.rename ("Example, changed");
      wanted = d.song();
      shell.mode (! ui::theme().dark); shell.tracks()->zoomRows (66, 0); picture ("3 Changed");
      d.save (to, [this, to] (bool well) {
        if (! well) { finish ("It could not be saved."); return; }
        auto& x = shell.desk();
        if (x.changed()) { finish ("It counts as changed after it was saved."); return; }
        x.create ({});
        x.open (to);
        until ("What was saved was not opened again.", 60, [&x] { return x.song().clips() > 0 && x.busy().empty() && ! x.loading(); }, [this] { again(); });
      });
    }
    void again() {
      const auto now = shell.desk().song();
      auto a = wanted.json(), b = now.json();
      a.erase ("id"); b.erase ("id");
      if (a != b) { finish ("What was opened is not what was saved."); return; }
      told.add ("Changed, undone, saved and opened again: " + String (now.clips()) + " blocks on " + String ((int) now.tracks.size()) + " tracks.");
      shell.mode (! ui::theme().dark);
      sheets();
    }
    void sheets() {
      shell.newProject(); picture ("4 New project");
      shell.openProject(); picture ("5 Open");
      shell.saveAs(); picture ("6 Save as");
      shell.options(); picture ("7 Options");
      shell.soundCard(); picture ("8 Sound card");
      shell.removeTracks ({ shell.desk().song().tracks[0]->id }); picture ("9 Delete");
      finish ({});
    }

    /* Waits for something, and gives up after a while. */
    void until (const String& otherwise, double seconds, std::function<bool()> is, std::function<void()> next) {
      waiting = { otherwise, juce::Time::getMillisecondCounter() + (juce::uint32) (seconds * 1000), std::move (is), std::move (next) };
      startTimer (30);
    }
    void timerCallback() override {
      if (problem.isNotEmpty()) { finish (problem); return; }
      if (waiting.is()) { stopTimer(); auto next = std::move (waiting.next); next(); }
      else if (juce::Time::getMillisecondCounter() > waiting.end) { stopTimer(); if (began) told.add (progress()); finish (waiting.otherwise); }
    }
    void picture (const String& name) {
      shell.desk().tick(); shell.follow();
      const auto image = shell.createComponentSnapshot (shell.getLocalBounds(), true, 2);
      const auto f = folder.getChildFile (name + ".png");
      f.deleteFile();
      if (auto out = f.createOutputStream()) juce::PNGImageFormat().writeImageToStream (image, *out);
    }
    void finish (const String& wrong) {
      stopTimer();
      told.add (wrong.isEmpty() ? String ("The check went well.") : "The check failed: " + wrong);
      const auto text = told.joinIntoString ("\n") + "\n";
      folder.getChildFile ("report.txt").replaceWithText (text);
      std::fputs (text.toRawUTF8(), stdout); std::fflush (stdout);
      done (wrong.isEmpty());
    }

    ui::Shell& shell;
    const juce::File folder;
    std::function<void (bool)> done;
    juce::StringArray told;
    juce::File song;
    daw::edit::Song wanted;
    bool card = false;
    float loudest = 0;
    juce::uint32 began = 0;
    String problem;
    struct { String otherwise; juce::uint32 end = 0; std::function<bool()> is; std::function<void()> next; } waiting;
  };

  class App : public juce::JUCEApplication {
  public:
    const String getApplicationName() override { return JUCE_APPLICATION_NAME_STRING; }
    const String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return false; }
    void anotherInstanceStarted (const String&) override { if (window) window->toFront (true); }

    void initialise (const String&) override {
      const auto args = getCommandLineParameterArray();
      const int at = args.indexOf ("--check");
      const auto checking = at < 0 ? juce::File() : juce::File::getCurrentWorkingDirectory().getChildFile (args[at + 1]);
      juce::PropertiesFile::Options o;
      o.applicationName = getApplicationName(); o.filenameSuffix = ".settings"; o.osxLibrarySubFolder = "Application Support"; o.folderName = getApplicationName(); o.millisecondsBeforeSaving = 1000;
      const auto file = at < 0 ? o.getDefaultFile() : checking.getChildFile ("App/check.settings"); // a check leaves what is there alone, and finds nothing
      if (at >= 0) { file.getParentDirectory().deleteRecursively(); checking.getChildFile ("Saved").deleteRecursively(); checking.getChildFile ("Example song").deleteRecursively(); }
      juce::LookAndFeel::setDefaultLookAndFeel (&look);
      settings = std::make_unique<juce::PropertiesFile> (file, o);
      if (at >= 0) { settings->setValue ("home", checking.getFullPathName()); settings->setValue ("dark", args.contains ("--dark")); }
      auto made = std::make_unique<ui::Shell> (look, *settings, file.getParentDirectory());
      shell = made.get();
      window = std::make_unique<Window> (std::move (made), *settings, at < 0);
      shell->begin();
      if (at < 0) return;
      check = std::make_unique<Check> (*shell, checking, [this] (bool well) { setApplicationReturnValue (well ? 0 : 1); quit(); });
      check->start();
    }
    void shutdown() override {
      check.reset();
      if (shell) shell->desk().close();
      if (window && settings) settings->setValue ("window", window->getWindowStateAsString());
      shell = nullptr; window.reset(); settings.reset();
      juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }
    void systemRequestedQuit() override { if (shell && ! check) shell->leave ([] { quit(); }); else quit(); }

  private:
    struct Window : juce::DocumentWindow {
      Window (std::unique_ptr<ui::Shell> s, juce::PropertiesFile& p, bool remember) : juce::DocumentWindow (JUCE_APPLICATION_NAME_STRING, ui::theme().ground, allButtons) {
        setUsingNativeTitleBar (true); setContentOwned (s.release(), true); setResizable (true, false); setResizeLimits (900, 420, 10000, 8000);
        const auto place = p.getValue ("window");
        if (! remember) centreWithSize (getWidth(), getHeight());
        else if (place.isEmpty() || ! restoreWindowStateFromString (place)) {
          const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
          const auto r = d ? d->userBounds.toNearestInt().reduced (20) : juce::Rectangle<int> (1440, 860);
          centreWithSize (std::min (1440, r.getWidth()), std::min (900, r.getHeight()));
        }
        setVisible (true);
        getContentComponent()->grabKeyboardFocus();
      }
      void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };
    ui::Look look;
    std::unique_ptr<juce::PropertiesFile> settings;
    std::unique_ptr<Window> window;
    ui::Shell* shell = nullptr;
    std::unique_ptr<Check> check;
  };
}
START_JUCE_APPLICATION (App)
