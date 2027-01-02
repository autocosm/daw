/* Homemade DAW. With `--check <folder>` it goes through a day's work by itself: it opens a project, plays it, changes it, saves it and opens it
   again, writes pictures of what the window showed and a report into the folder, and ends. The automatic builds do that on every system. */
#include "Example.h"
#include "Shell.h"
#include "Trial.h"
#include "../engine/instruments/Recordings.h"

using juce::String;

namespace {
  class Check : private juce::Timer {
  public:
    /* With `brief`, it stops after the pictures of effects. */
    Check (ui::Shell& s, const juce::File& f, bool brief, bool drums_, std::function<void (bool)> d) : shell (s), folder (f), done (std::move (d)), onlyEffects (brief), onlyDrums (drums_) {}
    void start() {
      auto& d = shell.desk();
      card = shell.audio.devices.getCurrentAudioDevice() != nullptr;
      told.add (String (JUCE_APPLICATION_NAME_STRING) + " " + JUCE_APPLICATION_VERSION_STRING + ", " + juce::SystemStats::getOperatingSystemName() + ", " + juce::SystemStats::getCpuModel().trim() + ", " + String (juce::SystemStats::getNumPhysicalCpus()) + " cores");
      told.add (shell.audio.describe());
      told.add ("The window is " + String (shell.getWidth()) + " by " + String (shell.getHeight()) + ".");
      picture ("1 Empty");
      samples = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("daw-check-" + juce::Uuid().toString());
      makeRecordings (samples);
      daw::inst::Recordings::use (std::make_shared<const daw::inst::Recordings> (samples));
      try { song = makeExample (folder); } catch (const std::exception& e) { finish (String::fromUTF8 (e.what())); return; }
      d.open (song);
      until ("The example was not opened.", 60, [&d] { return d.song().clips() > 0 && d.busy().empty() && ! d.loading(); }, [this] { opened(); });
    }
    ~Check() override { daw::inst::Recordings::use (nullptr); if (samples != juce::File()) samples.deleteRecursively(); }
  private:
    juce::File samples; // made up, for the Sampler
    void opened() {
      auto& d = shell.desk();
      if (! d.pool.lost (daw::edit::soundsOf (d.song())).empty()) { finish ("Sounds of the example are missing."); return; }
      if (d.changed()) { finish ("The project counts as changed as soon as it is open."); return; }
      shell.tracks()->fitAll();
      if (onlyDrums) { drums(); return; }
      if (! card) { told.add ("Nothing was played, since there is no sound card."); effects (0); return; }
      began = juce::Time::getMillisecondCounter();
      d.playPause();
      until ("Nothing was played.", 45, [this, &d] { loudest = std::max (loudest, d.player.position() > 0 ? shell.audio.outputPeak (0) : 0); return d.player.position() > 3 && loudest > .001f; }, [this] { played(); });
    }
    void played() {
      auto& d = shell.desk();
      picture ("2 Playing");
      told.add (progress());
      if (d.player.gaps()) { finish ("There were gaps."); return; }
      effects (0);
    }
    /* Opens every effect that has a picture on a track while the song plays. */
    void effects (size_t i) {
      static constexpr std::pair<const char*, int> ALL[] { { "eq", 3 }, { "graphic", 2 }, { "gain", 1 }, { "compressor", 1 }, { "multiband", 2 }, { "gate", 1 }, { "gate", 4 }, { "envelope", 1 }, { "envelope", 7 }, { "envelope", 12 }, { "envelope", 16 }, { "envelope", 22 }, { "debleed", 1 }, { "saturation", 2 }, { "reverb", 1 }, { "maximizer", 1 },
        { "phaser", 2 }, { "flanger", 1 }, { "chorus", 1 }, { "ring", 7 }, { "rotary", 2 }, { "delay", 5 }, { "delay", 13 }, { "space", 12 }, { "distortion", 2 }, { "phase", 11 }, { "width", 3 } }; // and a preset of each
      auto& d = shell.desk();
      const auto id = d.song().tracks[3]->id;
      if (i == std::size (ALL)) {
        told.add ("Every picture of an effect was shown. The slowest takes " + String (slowest.first, 1) + " ms to draw: " + slowest.second + ".");
        instruments (0);
        return;
      }
      const auto [type, preset] = ALL[i];
      d.change ([&, t = type, p = preset] (daw::edit::Song& s) { s.edit (id)->effects.clear(); auto* e = effectOf (s, id, daw::edit::addEffect (s, id, t)); usePreset (*e, daw::edit::presetsOf (t)[(size_t) p], false); if (e->type == "debleed") daw::edit::setField (e->type, e->data.edit(), "key", s.tracks[4]->id); });
      const bool learns = std::string_view (type) == "debleed";
      shell.routing().open (id); d.tick();
      if (learns) { shell.learner().press (id, d.song().track (id)->effects[0].id); shell.learner().tick(); picture ("De-Bleed learns"); }
      until (String ("The picture of this effect has no sound: ") + type, 20, [this, since = juce::Time::getMillisecondCounter(), learning = learns, id, part = -1.]() mutable {
          const auto* p = shell.effects()->picture(); auto& desk = shell.desk();
          if (learning) { // how long that takes is up to the computer, so the time begins anew as long as it gets on
            const auto& e = desk.song().track (id)->effects[0];
            if (const auto now = shell.learner().making (e.id); now && *now > part) { part = *now; waiting.end = juce::Time::getMillisecondCounter() + 20000; }
            if (! hasLearned (e)) { if (! shell.learner().busy()) problem = "De-Bleed has learned nothing: " + shell.said(); return false; }
            learning = false; since = juce::Time::getMillisecondCounter(); waiting.end = since + 20000;
            if (card) { if (! desk.player.playing()) desk.playPause(); desk.seek (4); } // the song may be nearly over by now
          }
          return p && (! card || (p->heard() && juce::Time::getMillisecondCounter() - since > (onlyEffects ? 1500u : 700u))); },
        [this, i, type] {
          auto* p = shell.effects()->picture();
          const double from = juce::Time::getMillisecondCounterHiRes();
          for (int k = 0; k < 10; k++) p->createComponentSnapshot (p->getLocalBounds());
          if (const double ms = (juce::Time::getMillisecondCounterHiRes() - from) / 10; ms > slowest.first) slowest = { ms, type };
          picture ("Effect " + String (i + 1) + ", " + type); if (std::string_view (type) == "debleed") shell.desk().undo(); shell.desk().undo(); shell.desk().tick(); effects (i + 1); });
    }
    /* The same with the panels of instruments. */
    void instruments (int i) {
      using Look = ui::SynthView::Look;
      auto& d = shell.desk();
      const auto track = [&] (const char* name) { for (const auto& t : d.song().tracks) if (t->name == name) return t->id; return std::string(); };
      if (i == 5) {
        shell.sound()->look (Look::graph);
        if (d.player.playing()) d.playPause();
        field (0);
        return;
      }
      if (d.player.playing()) d.seek (26);
      const auto id = track (i == 2 ? "Bells" : "Pluck");
      if (i == 1) d.turn ([&] (daw::edit::Song& s) { for (auto& [type, x] : s.edit (id)->sources) if (type == "synth") daw::edit::patch::add (x.edit()["params"], daw::edit::patch::Kind::steps); });
      if (i > 2) d.change ([&] (daw::edit::Step& s) { s.sounds.push_back (id); }, [&] (daw::edit::Song& s) { // the same notes on another instrument
        auto& t = *s.edit (id); setKind (t, i == 3 ? "strings" : "sampler");
        for (auto& [type, x] : t.sources) if (type == t.type) for (const auto& p : daw::edit::libraryOf (type, *x)) if (p.name == (i == 3 ? "Steel-string guitar" : "Concert grand")) { daw::edit::useInstrument (type, x.edit(), p); break; }
      });
      d.mark (id); shell.details()->show (ui::Panel::View::sound); shell.sound()->look (i == 1 ? Look::modules : Look::graph); d.tick();
      const auto since = juce::Time::getMillisecondCounter();
      until ("The panel of this instrument has no sound: " + String (i), 20, [this, since, i] {
        auto* view = shell.sound()->synth();
        const auto* p = view ? view->find (i == 1 ? "Steps 1" : i == 2 ? "Harmonics" : i == 3 ? "The string" : i == 4 ? "Keys and layers" : "Waves and filter") : nullptr;
        return p && (! card || ((i == 2 || p->heard()) && juce::Time::getMillisecondCounter() - since > 700)); },
        [this, i, id] {
          picture ("Instrument " + String (i + 1));
          if (i == 1) shell.desk().turn ([&] (daw::edit::Song& s) { for (auto& [type, x] : s.edit (id)->sources) if (type == "synth") daw::edit::patch::remove (x.edit()["params"], "m1"); });
          if (i > 2) shell.desk().undo();
          instruments (i + 1); });
    }
    /* The Mix view with everything in it, and then one track in the picture of its EQ. */
    void field (int i) {
      auto& d = shell.desk();
      std::string id; for (const auto& t : d.song().tracks) if (t->name == "Pluck") id = t->id;
      if (i == 2) {
        shell.settings().setValue ("eq field", false); shell.main (ui::Host::Main::arrange);
        if (d.player.playing()) d.playPause();
        shell.details()->showMixer (true); d.tick();
        if (onlyEffects) finish ({}); else edit();
        return;
      }
      if (card && ! d.player.playing()) { d.seek (26); d.playPause(); }
      if (i == 0) { shell.main (ui::Host::Main::mix); d.show (id); d.mark (id); }
      else { shell.settings().setValue ("eq field", true); std::string e; d.change ([&] (daw::edit::Song& s) { e = daw::edit::addEffect (s, id, "eq"); usePreset (*effectOf (s, id, e), daw::edit::presetsOf ("eq")[3], false); }); shell.routing().open (id, e); }
      d.tick();
      const auto since = juce::Time::getMillisecondCounter();
      until ("The Field hears nothing", 20, [this, since, i, id] { return ! card || ((i || shell.mix()->field.shown() > 4) && shell.hearing().place.heard (id) && juce::Time::getMillisecondCounter() - since > 1500); }, [this, i, id] {
        if (i == 0) {
          auto& f = shell.mix()->field;
          const double from = juce::Time::getMillisecondCounterHiRes(); for (int k = 0; k < 10; k++) f.follow();
          const double mid = juce::Time::getMillisecondCounterHiRes(); for (int k = 0; k < 10; k++) f.createComponentSnapshot (f.getLocalBounds());
          told.add ("The Field shows " + String (f.shown()) + " sounds. It takes " + String ((mid - from) / 10, 1) + " ms to work out and " + String ((juce::Time::getMillisecondCounterHiRes() - mid) / 10, 1) + " ms to draw.");
        }
        picture (i ? "Field of one track" : "Field");
        if (i) shell.desk().undo();
        else if (card) { if (const auto wrong = tryField (shell, id, [this] (const String& n) { picture (n); }); wrong.isNotEmpty()) { finish (wrong); return; } told.add ("Every handle of the Field was dragged, and undone."); }
        field (i + 1); });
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
      d.undo(); d.undo();
      if (const auto wrong = tryTools (shell, [this] (const String& n) { picture ("Tools, " + n.toLowerCase()); }); wrong.isNotEmpty()) { finish (wrong); return; }
      told.add ("Every tool for blocks was used, and undone.");
      auto& tools = shell.tracks()->tools;
      const auto id = d.song().tracks[3]->clips[0].id;
      tools.rename (id);
      picture ("Tools, renaming");
      auto* text = dynamic_cast<juce::TextEditor*> (tools.getChildComponent (0));
      if (! text) { finish ("A block cannot be renamed."); return; }
      text->setText ("Low end");
      text->onReturnKey();
      until ("A block was not renamed.", 10, [&d, id] { return d.song().find (id)->clip->name == "Low end"; }, [this, &d] { d.undo(); notes(); });
    }
    void notes() {
      if (const auto wrong = tryNotes (shell, [this] (const String& n) { picture ("Notes, " + n); }); wrong.isNotEmpty()) { finish (wrong); return; }
      told.add ("Notes were drawn, moved, copied and deleted, and all of it undone.");
      if (const auto wrong = tryMixer (shell, [this] (const String& n) { picture ("Mixer, " + n); }); wrong.isNotEmpty()) { finish (wrong); return; }
      told.add ("The Mixer, every effect and every kind of sound were tried, and all of it undone.");
      drums();
    }
    void drums() {
      if (const auto wrong = tryDrums (shell, [this] (const String& n) { picture ("Drums, " + n); }); wrong.isNotEmpty()) { finish (wrong); return; }
      told.add ("Steps were played with, and every drum by itself, and all of it undone.");
      if (onlyDrums) finish ({}); else if (card) record(); else bring();
    }
    /* Plays two notes on the piano while it records. */
    void record() {
      auto& d = shell.desk();
      const auto before = std::ranges::find_if (d.song().tracks, [] (const auto& t) { return t->name == "Piano"; })->get()->clips.size();
      d.seek (1);
      shell.record();
      if (! shell.take().on()) { finish ("It does not record."); return; }
      until ("It does not play while it records.", 20, [&d] { return d.player.position() > 1.5; }, [this, &d, before] {
        shell.touch().press ("check", 60, 100); shell.touch().press ("check too", 64, 80);
        until ("It stopped while it recorded.", 20, [&d] { return d.player.position() > 2; }, [this, &d, before] {
          shell.touch().release ("check");
          until ("It stopped while it recorded.", 20, [&d] { return d.player.position() > 2.4; }, [this, &d, before] {
            picture ("Notes, recording");
            shell.record();
            const auto* t = d.current();
            if (shell.take().on() || t->clips.size() != before + 1) { finish ("Nothing was recorded."); return; }
            const auto k = t->clips.back();
            if (k.notes->size() != 2 || (*k.notes)[0].d < .3 || (*k.notes)[0].d > .8 || (*k.notes)[1].d < (*k.notes)[0].d) { finish ("What was recorded is not what was played: " + shell.said()); return; }
            told.add ("Recorded two notes, " + String (k.start + (*k.notes)[0].t - 1.5, 3) + " seconds after they were due.");
            picture ("Notes, recorded");
            d.stop(); d.undo(); shell.keybed()->setTyping (false);
            write();
          });
        });
      });
    }
    /* Turns a knob that has no lane yet while automation is written. */
    void write() {
      auto& d = shell.desk();
      const auto id = d.song().tracks[3]->id;
      const auto before = d.song();
      shell.tracks()->showMoves (true);
      shell.pen().write (true);
      d.seek (1); d.playPause();
      auto knob = std::make_shared<ui::Handle> (ui::handleOf (shell, id, "volume"));
      until ("It does not play while it writes automation.", 20, [&d] { return d.player.position() > 1.5; }, [this, &d, id, before, knob] {
        knob->set (-10);
        until ("It stopped while it wrote automation.", 20, [&d, knob] { knob->set (-10 - 4 * d.player.position()); return d.player.position() > 2.5; }, [this, &d, id, before, knob] {
          shell.tracks()->reveal (id); picture ("Writing automation");
          d.stop(); shell.pen().write (false); d.tick();
          const auto points = daw::edit::moving::pointsOf (d.song(), id, "volume");
          if (points.size() < 3 || points.back().first < 2 || std::abs (points.back().second.get<double>() + 20) > 3 || ! knob->locked()) { finish ("What was turned did not become automation: " + String (points.size()) + " points."); return; }
          d.undo(); d.tick(); shell.tracks()->showMoves (false);
          if (! daw::edit::moving::pointsOf (d.song(), id, "volume").empty() || d.song().track (id)->strip.volume != before.track (id)->strip.volume) { finish ("Undo does not take written automation away."); return; }
          told.add ("A fader was turned while automation was written, and undone.");
          bring();
        });
      });
    }
    /* Brings files in, and answers what it asks. */
    void bring() {
      auto& d = shell.desk();
      const auto tracks = d.song().tracks.size();
      shell.importFiles (makeArrivals (folder.getChildFile ("Arrivals")), {}, 4);
      const auto yes = [this] { if (auto* s = shell.asked()) s->keyPressed (juce::KeyPress (juce::KeyPress::returnKey)); };
      until ("It did not ask where the parts should go.", 30, [this] { return shell.asking(); }, [this, yes, tracks, &d] {
        picture ("Import, parts"); earlier = shell.asked(); yes();
        until ("It did not ask about left and right.", 30, [this] { return shell.asking() && shell.asked() != earlier; }, [this, yes, tracks, &d] {
          picture ("Import, sides"); yes();
          until ("The files were not brought in.", 30, [this, tracks, &d] { return ! shell.asking() && d.song().tracks.size() == tracks + 2 && ! d.loading(); }, [this, tracks, &d] {
            const auto &room = *d.song().tracks[tracks], &notes = *d.song().tracks[tracks + 1];
            if (room.name != "Room" || room.clips.size() != 1 || room.clips[0].start != 4 || ! room.strip.stereo || notes.clips.size() != 1 || notes.clips[0].notes->size() != 24) { finish ("The files are not where they should be."); return; }
            told.add ("A pair of sounds and a MIDI file were brought in.");
            picture ("Import, done");
            exportIt();
          });
        });
      });
    }
    /* Makes an MP3 of a few bars at a loudness for streaming, and then a WAV for each bus. */
    void exportIt() {
      shell.desk().setLoop (2, 8);
      shell.exportMix();
      auto* s = dynamic_cast<ui::ExportSheet*> (shell.asked());
      if (! s) { finish ("There is no window for exporting."); return; }
      s->plan = { .each = false, .mp3 = true, .loop = true, .level = "stream" };
      s->draw(); s->go();
      until ("The mix was not exported.", 120, [s] { return ! s->working(); }, [this, s] {
        const auto file = s->made();
        const auto length = [] (const juce::File& f) { const auto x = daw::openFile (f, { false, f.getSiblingFile (".unpacked") }); return (double) x->length / x->rate; };
        try { if (! file.hasFileExtension ("mp3") || std::abs (length (file) - 6) > .001) { finish ("The MP3 is not right. " + s->told()); return; } } catch (const std::exception& e) { finish (String::fromUTF8 (e.what()) + " " + s->told()); return; }
        told.add (s->told());
        picture ("Export, a mix");
        s->plan = { .each = true, .loop = true };
        s->draw(); s->go();
        until ("The buses were not exported.", 120, [s] { return ! s->working(); }, [this, s, length] {
          const auto files = s->made().findChildFiles (juce::File::findFiles, false);
          if (files.isEmpty()) { finish ("No bus was exported. " + s->told()); return; }
          for (const auto& f : files) if (! f.hasFileExtension ("wav") || std::abs (length (f) - 6) > .001) { finish (f.getFileName() + " is not right."); return; }
          told.add (s->told());
          picture ("Export, buses");
          s->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
          if (shell.asking()) { finish ("The window for exporting stays open."); return; }
          freeze();
        });
      });
    }
    /* Freezes a track, looks at the load while it plays, accepts the freeze, and undoes all of it. */
    void freeze() {
      auto& d = shell.desk();
      const auto before = d.song();
      const auto id = std::ranges::find_if (before.tracks, [] (const auto& t) { return t->name == "Piano"; })->get()->id;
      const auto here = [&d, id] { return d.song().track (id); };
      d.show (id); d.mark (id); d.tick(); shell.tracks()->zoomRows (66, 0); shell.tracks()->reveal (id); shell.freeze (id); picture ("Freeze, going on");
      if (! shell.freezer().busy()) { finish ("It does not freeze: " + shell.said()); return; }
      until ("The track was not frozen.", 60, [this] { return ! shell.freezer().busy(); }, [this, &d, before, here, id] {
        if (! here()->isFrozen()) { finish ("The track is not frozen: " + shell.said()); return; }
        told.add (shell.said());
        shell.details()->show (ui::Panel::View::sound); picture ("Freeze, sound");
        shell.details()->show (ui::Panel::View::notes); picture ("Freeze, notes");
        shell.tracks()->zoomRows (30, 0); shell.tracks()->reveal (id); picture ("Freeze, low rows"); shell.tracks()->zoomRows (66, 0);
        const auto rest = [this, &d, before, here, id] {
          d.stop();
          shell.acceptFreeze (id); picture ("Freeze, accept");
          if (! shell.asking()) { finish ("It does not ask before it accepts a freeze."); return; }
          shell.asked()->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
          if (! here()->isFrozen()) { finish ("It accepted a freeze without a yes."); return; }
          shell.freezer().accept (id);
          if (here()->type != "audio" || here()->clips.empty() || ! here()->clips[0].sound) { finish ("The freeze was not accepted."); return; }
          picture ("Freeze, accepted");
          d.undo(); d.undo(); d.tick();
          if (! (d.song() == before)) { folder.getChildFile ("a.json").replaceWithText (before.json().dump (1)); folder.getChildFile ("b.json").replaceWithText (d.song().json().dump (1)); finish ("Undo did not bring the notes back."); return; }
          told.add ("A track was frozen, its freeze accepted, and both undone.");
          change();
        };
        if (! card) { rest(); return; }
        d.seek (0); d.playPause();
        until ("The load was not measured.", 45, [this, &d] { return d.player.position() > 2.5 && shell.workload().measured(); }, [this, rest] {
          shell.showLoad (shell.display()->loadButton());
          for (const auto& [strip, cost] : shell.workload().costs()) if (! (cost >= 0 && cost < 8)) { finish ("A strip cannot cost that much."); return; }
          picture ("Load");
          told.add ("Load " + String (juce::roundToInt (shell.workload().load() * 100)) + "%, at most " + String (juce::roundToInt (shell.workload().busiest() * 100)) + "%. " + String::fromUTF8 (shell.workload().reason().c_str()));
          shell.showLoad (shell.display()->loadButton());
          until ("", 5, [] { return true; }, rest); // once it is away
        });
      });
    }
    void change() {
      auto& d = shell.desk();
      const auto before = d.song();
      d.change ([&] (daw::edit::Song& s) { auto& t = *s.edit (before.tracks[0]->id); t.name = "Renamed"; t.clips[0].start += 1; });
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
      shell.asked()->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
      shell.openDemo ("snap");
      until ("The demo song was not opened.", 60, [this] { return dynamic_cast<ui::MissingSheet*> (shell.asked()) != nullptr; }, [this] { picture ("10 What is missing"); shell.asked()->dismiss(); demo(); });
    }
    void demo() {
      auto& d = shell.desk();
      shell.tracks()->fitAll(); shell.details()->showMixer (true); d.tick(); picture ("11 A demo song");
      if (d.changed() || d.folder() != juce::File() || d.song().name != "Snap Judgment") { finish ("The demo song is not as it should be."); return; }
      if (! card) { finish ({}); return; }
      loudest = 0; began = juce::Time::getMillisecondCounter();
      d.seek (8); d.playPause();
      until ("The demo song was not played.", 45, [this, &d] { loudest = std::max (loudest, shell.audio.outputPeak (0)); return d.player.position() > 11 && loudest > .01f; }, [this, &d] { told.add ("A demo song: " + progress()); d.stop(); others ({ "sodium", "lanterns", "tide" }); });
    }
    /* The other demo songs, each opened and played from its beginning as somebody would. */
    void others (std::vector<std::string> left) {
      if (left.empty()) { told.add ("The other demo songs play as well."); finish ({}); return; }
      const String id (left.front()); left.erase (left.begin());
      const auto before = shell.desk().song().name;
      shell.openDemo (id.toStdString());
      until ("The demo song " + id + " was not opened.", 60, [this, before] { const auto& d = shell.desk(); return d.song().name != before && d.busy().empty() && ! d.loading() && (shell.asked() || daw::Project::from (d.song().json()).missing().empty()); }, [this, id, left] {
        if (shell.asked()) shell.asked()->dismiss();
        auto& d = shell.desk();
        d.playPause();
        until ("The demo song " + id + " was not played.", 30, [&d] { return d.player.position() > 1.5; }, [this, &d, left] { d.stop(); d.stop(); others (left); });
      });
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
      const auto image = shell.createComponentSnapshot (shell.getLocalBounds(), true, 2 * shell.scale());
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
    const bool onlyEffects, onlyDrums;
    float loudest = 0;
    std::pair<double, String> slowest;
    juce::uint32 began = 0;
    const ui::Sheet* earlier = nullptr;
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
      if (at >= 0) { file.getParentDirectory().deleteRecursively(); for (const auto* made : { "Saved", "Exports" }) checking.getChildFile (made).deleteRecursively(); checking.getChildFile ("Example song").deleteRecursively(); }
      juce::LookAndFeel::setDefaultLookAndFeel (&look);
      settings = std::make_unique<juce::PropertiesFile> (file, o);
      if (at >= 0) { settings->setValue ("home", checking.getFullPathName()); settings->setValue ("dark", args.contains ("--dark")); }
      auto made = std::make_unique<ui::Shell> (look, *settings, file.getParentDirectory());
      shell = made.get();
      window = std::make_unique<Window> (std::move (made), *settings, at < 0);
      shell->begin();
      if (at < 0) return;
      if (const int size = args.indexOf ("--size"); size >= 0) window->setSize (args[size + 1].upToFirstOccurrenceOf ("x", false, false).getIntValue(), args[size + 1].fromFirstOccurrenceOf ("x", false, false).getIntValue()); // as on a small screen
      check = std::make_unique<Check> (*shell, checking, args.contains ("--effects"), args.contains ("--drums"), [this] (bool well) { setApplicationReturnValue (well ? 0 : 1); quit(); });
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
    /* Holds all of it at the size that somebody has chosen. */
    struct Frame : juce::Component {
      explicit Frame (std::unique_ptr<ui::Shell> s) : shell (std::move (s)) {
        addAndMakeVisible (*shell); shell->sized = [this] { resized(); if (auto* w = findParentComponentOfClass<Window>()) w->limit(); };
        setSize (juce::roundToInt ((float) shell->getWidth() * shell->scale()), juce::roundToInt ((float) shell->getHeight() * shell->scale()));
      }
      void resized() override { const auto z = shell->scale(); shell->setTransform (juce::AffineTransform::scale (z)); shell->setBounds (0, 0, (int) std::ceil ((float) getWidth() / z), (int) std::ceil ((float) getHeight() / z)); }
      std::unique_ptr<ui::Shell> shell;
    };
    struct Window : juce::DocumentWindow {
      Window (std::unique_ptr<ui::Shell> s, juce::PropertiesFile& p, bool remember) : juce::DocumentWindow (JUCE_APPLICATION_NAME_STRING, ui::theme().ground, allButtons) {
        setUsingNativeTitleBar (true); auto* all = s.get(); setContentOwned (new Frame (std::move (s)), true); setResizable (true, false); shell_ = all; limit();
        const auto place = p.getValue ("window");
        if (! remember) centreWithSize (getWidth(), getHeight());
        else if (place.isEmpty() || ! restoreWindowStateFromString (place)) {
          const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
          const auto r = d ? d->userBounds.toNearestInt().reduced (20) : juce::Rectangle<int> (1440, 860);
          centreWithSize (std::min (1440, r.getWidth()), std::min (900, r.getHeight()));
        }
        setVisible (true);
        shell_->grabKeyboardFocus();
      }
      /* Everything has to fit in, unless the screen is smaller than that. */
      void limit() {
        const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
        const auto room = d ? d->userBounds.toNearestInt() : juce::Rectangle<int> (1440, 860);
        const auto z = shell_->scale();
        setResizeLimits (std::min (juce::roundToInt (975 * z), room.getWidth()), std::min (juce::roundToInt (455 * z), room.getHeight()), 10000, 8000);
        if (getWidth() < juce::roundToInt (975 * z) && ! isFullScreen()) setSize (std::min (juce::roundToInt (975 * z), room.getWidth()), getHeight());
      }
      void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
      ui::Shell* shell_ = nullptr;
    };
    ui::Look look;
    std::unique_ptr<juce::PropertiesFile> settings;
    std::unique_ptr<Window> window;
    ui::Shell* shell = nullptr;
    std::unique_ptr<Check> check;
  };
}
START_JUCE_APPLICATION (App)
