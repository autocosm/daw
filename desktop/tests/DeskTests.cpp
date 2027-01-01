/* What the app has in hand, without its window: files, undo between projects, and what is left after a crash. */
#include "DeskSet.h"
#include "../engine/ProjectFile.h"

#include <atomic>
#include <thread>

namespace {
  using namespace deskset;

  struct DeskTests : juce::UnitTest {
    DeskTests() : juce::UnitTest ("The app without its window", "edit") {}

    /* What is in `a` but not in `b`, except for noughts, which `b` may leave out. */
    static std::string lost (const Json& a, const Json& b, const std::string& at = {}) {
      if (a.is_number() && b.is_number()) return std::abs (a.get<double>() - b.get<double>()) < 1e-9 ? "" : at;
      if (a.type() != b.type()) return a.is_null() ? "" : at;
      if (a.is_object()) { for (const auto& [k, v] : a.items()) { if (! b.contains (k)) { if (v == 0) continue; return at + "/" + k; } if (const auto x = lost (v, b[k], at + "/" + k); ! x.empty()) return x; } return {}; }
      if (a.is_array()) { if (a.size() != b.size()) return at; for (size_t i = 0; i < a.size(); i++) if (const auto x = lost (a[i], b[i], at + "/" + std::to_string (i)); ! x.empty()) return x; return {}; }
      return a == b ? "" : at;
    }

    void runTest() override {
      beginTest ("The demo songs of the Chrome version open, and lose nothing");
      {
        const juce::File home (DAW_DEMOS);
        const auto list = Json::parse (home.getChildFile ("demos.json").loadFileAsString().toStdString());
        expectEquals ((int) list.size(), 4);
        for (const auto& x : list) {
          Room room;
          Set s (room.at.getChildFile ("data"));
          const auto file = home.getChildFile (juce::String (x["id"].get<std::string>()) + ".zip");
          s.desk.openCopy ([file] { return file; }); s.settle();
          const auto& song = s.desk.song();
          expect (s.wrong.empty() && song.name == x["name"].get<std::string>() && song.bpm == x["bpm"].get<double>() && std::abs (song.end() - x["seconds"].get<double>()) < 1, file.getFileName());
          expect (! s.desk.changed() && s.desk.folder() == juce::File() && s.last() == "Opened " + song.name + ".", s.last());
          const ProjectFile was (file);
          expectEquals (juce::String (lost (was.project.json, song.json())), juce::String());
          expect (! was.project.missing().empty() && Project::from (song.json()).missing() == was.project.missing(), "it says what this version cannot play");
          for (const auto& m : was.project.missing()) logMessage ("  " + juce::String::fromUTF8 (m.c_str()));
        }
      }

      beginTest ("Several threads may make the same folder at the same moment");
      {
        const auto base = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("daw-folders-" + juce::String (newId()));
        std::atomic<int> failed { 0 }, ready { 0 };
        std::vector<std::thread> all;
        for (int k = 0; k < 4; k++) all.emplace_back ([&] { for (int i = 0; i < 300; i++) { ++ready; while (ready < (i + 1) * 4) std::this_thread::yield(); if (! daw::haveFolder (base.getChildFile (juce::String (i) + "/data/Autosave/song"))) ++failed; } });
        for (auto& t : all) t.join();
        expectEquals (failed.load(), 0);
        base.deleteRecursively();
      }
      beginTest ("A new project, saved, opened again and renamed");
      {
        Room room;
        const auto homes = room.at.getChildFile ("Projects");
        tone (room.at.getChildFile ("in/one.wav"), 1.5, 220, 2); tone (room.at.getChildFile ("in/two.wav"), 1, 330);
        std::string first, second;
        {
          Set x (room.at.getChildFile ("data"));
          expect (! x.desk.changed(), "nothing has been done yet");
          x.desk.create ({ "Kite: one", 100, 3, 4, { { "synth", "Lead" }, { "drums", "" } } });
          x.settle();
          expect (! x.desk.changed()); expectEquals ((int) x.desk.song().tracks.size(), 2); expect (x.desk.song().tracks[1]->name == "Channel 2"); expect (x.desk.song().meter[0].beats == 3);
          first = block (x.desk, room.at.getChildFile ("in/one.wav"), "A/B.wav"); second = block (x.desk, room.at.getChildFile ("in/two.wav"), "A/B.wav");
          x.settle();
          expect (x.desk.changed()); expect (x.desk.pool.get (first)->sound != nullptr); expect (x.desk.pool.get (first)->peaks->sides == 2);
          const auto& p = *x.desk.pool.get (first)->peaks;
          expectWithinAbsoluteError ((double) p.side[0].size(), std::ceil (72000 / 256.), 1.); expectWithinAbsoluteError (p.side[1][40].hi, .5f, .01f); expectWithinAbsoluteError (p.side[1][40].lo, -.5f, .01f);

          bool good = false;
          x.desk.save (homes.getChildFile (fileNameOf (x.desk)), [&] (bool b) { good = b; });
          x.settle();
          expect (good && ! x.desk.changed(), x.wrong.empty() ? "" : x.wrong[0]);
          const auto folder = homes.getChildFile ("Kite- one");
          expect (folder.getChildFile ("project.json").existsAsFile() && folder.getChildFile ("Audio/A-B.wav").existsAsFile() && folder.getChildFile ("Audio/A-B 2.wav").existsAsFile());
          expect (x.desk.pool.get (second)->file.isAChildOf (folder)); expect (x.desk.folder() == folder);

          // a sound that is there is left alone
          const auto when = folder.getChildFile ("Audio/A-B.wav").getLastModificationTime();
          x.desk.change ([] (Song& s) { s.edit (s.tracks[0]->id)->name = "Voice"; });
          expect (x.desk.changed()); x.desk.undo(); expect (! x.desk.changed(), "undo leads back to what is saved"); x.desk.redo();
          x.desk.save(); x.settle();
          expect (! x.desk.changed()); expect (folder.getChildFile ("Audio/A-B.wav").getLastModificationTime() == when); expectEquals (folder.getChildFile ("Audio").getNumberOfChildFiles (juce::File::findFiles), 2);

          // the folder takes a new name when it is saved, and the sounds go on
          x.desk.rename ("Heron"); expect (x.desk.changed());
          x.desk.save(); x.settle();
          expect (! folder.exists() && homes.getChildFile ("Heron/project.json").existsAsFile()); expect (x.desk.folder() == homes.getChildFile ("Heron"));
          expect (x.desk.pool.get (first)->file.existsAsFile() && x.desk.pool.get (second)->file.existsAsFile());
          expect (x.desk.recent.size() == 1 && x.desk.recent[0] == homes.getChildFile ("Heron"));
          expect (x.wrong.empty());
          x.desk.close();
        }
        {
          Set x (room.at.getChildFile ("data"));
          x.desk.resume(); x.settle();
          expect (x.desk.song().name == "Heron" && x.desk.song().tracks[0]->name == "Voice" && x.desk.song().bpm == 100 && ! x.desk.changed(), "the last project opens again"); expect (x.last() == "Opened Heron.", x.last());
          expect (x.desk.pool.get (first)->sound != nullptr);

          // undo goes back to the project before, and to its file
          const auto before = x.desk.song().id;
          x.desk.create ({ "Other" }); x.settle();
          expect (x.desk.folder() == juce::File()); expect (x.desk.song().tracks.empty());
          x.desk.undo(); x.settle();
          expect (x.desk.song().id == before && x.desk.folder() == homes.getChildFile ("Heron") && ! x.desk.changed());
          x.desk.redo(); expect (x.desk.song().name == "Other");

          // what somebody has renamed or lost outside of the app
          homes.getChildFile ("Heron").moveFileTo (homes.getChildFile ("Crane")); homes.getChildFile ("Crane/Audio/A-B 2.wav").deleteFile();
          x.desk.open (homes.getChildFile ("Crane")); x.settle();
          expect (x.desk.song().name == "Crane"); expect (x.last() == "Opened Crane. A/B.wav is missing.", x.last()); expect (x.desk.pool.get (second)->missing && ! x.desk.pool.get (first)->missing);
          x.desk.open (homes); x.settle();
          expect (x.wrong.size() == 1 && x.wrong[0] == "There is no project in this folder." && x.desk.song().name == "Crane" && x.desk.busy().empty());
        }
      }

      beginTest ("After a crash");
      {
        Room room;
        const auto data = room.at.getChildFile ("data"), saved = room.at.getChildFile ("Projects/Lake");
        tone (room.at.getChildFile ("one.wav"), 1, 220);
        std::string id;
        {
          Set x (data);
          x.desk.create ({ "Lake" });
          id = block (x.desk, room.at.getChildFile ("one.wav"), "one.wav");
          x.settle (1300);
        } // stopped without a word
        {
          Set x (data);
          x.desk.resume(); x.settle();
          expect (x.desk.song().name == "Lake" && x.desk.song().clips() == 1 && x.desk.changed() && x.desk.pool.get (id)->sound, "a project that was never saved"); expect (x.last() == "Lake is back as you left it, with changes that are not saved yet.", x.last());
          x.desk.save (saved); x.settle (3400);
          x.desk.change ([] (Song& s) { s.edit (s.tracks[0]->id)->clips[0].start = 5; });
          x.settle (1300);
        }
        {
          Set x (data);
          x.desk.resume(); x.settle();
          expect (x.desk.song().tracks[0]->clips[0].start == 5 && x.desk.changed() && x.desk.folder() == saved, "changes to one that was");
          x.desk.change ([] (Song& s) { s.edit (s.tracks[0]->id)->clips[0].start = 0; });
          expect (! x.desk.changed(), "it knows what is in the file");
        }
        {
          Set x (data);
          const auto s = x.desk.rescue.state();
          x.desk.rescue.note ({ s.id, s.folder, true, true });
          x.desk.resume(); x.settle();
          expect (x.desk.song().tracks.empty(), "it stopped the app while it was opened, so it is not opened again"); expect (x.desk.stuck() == "Lake", x.desk.stuck());
          x.desk.resume (true); x.settle();
          expect (x.desk.song().tracks[0]->clips[0].start == 5 && x.desk.changed(), "unless somebody says so");
        }
        {
          Set x (data);
          x.desk.open (saved); x.settle (3400);
          x.desk.change ([] (Song& s) { s.edit (s.tracks[0]->id)->clips[0].start = 7; }); x.settle (1300);
          x.desk.close(); // and nobody wanted to save
        }
        {
          Set x (data);
          x.desk.resume(); x.settle();
          expect (x.desk.song().tracks[0]->clips[0].start == 0 && ! x.desk.changed());
        }
      }

      beginTest ("Without a sound card, blocks still have their waves and lengths");
      {
        Room room;
        tone (room.at.getChildFile ("one.wav"), 1.5, 220, 2);
        Player player;
        Desk desk (player, room.at.getChildFile ("data"));
        const auto id = block (desk, room.at.getChildFile ("one.wav"), "One.wav");
        for (int i = 0; i < 2000 && desk.loading(); i++) { desk.tick(); juce::Thread::sleep (5); }
        expect (desk.pool.get (id)->peaks != nullptr); expectWithinAbsoluteError (desk.pool.length (id), 1.5, 1e-3);
        player.prepare (44100, 512); desk.card (44100);
        for (int i = 0; i < 2000 && desk.loading(); i++) { desk.tick(); juce::Thread::sleep (5); }
        expect (desk.pool.get (id)->sound && desk.pool.get (id)->sound->rate == 44100);
      }

      beginTest ("Edits reach the player, and a knob is no step for undo");
      {
        Room room;
        Set x (room.at.getChildFile ("data"));
        x.desk.create ({ "Play", 120, 4, 4, { { "synth", "A" }, { "synth", "B" } } });
        const auto a = x.desk.song().tracks[0]->id, b = x.desk.song().tracks[1]->id;
        x.settle();
        const bool could = x.desk.canUndo();
        x.desk.turn ([&] (Song& s) { s.edit (a)->strip.volume = -9; });
        expect (x.desk.canUndo() == could); expect (x.desk.changed());
        expect (! x.desk.change ([] (Song&) {}), "nothing came of it");

        const auto turn = [&] (const char* key, const std::string& id, const std::string& v) { x.desk.adjust (key, [&] (Song& s) { s.edit (id)->name = v; }); };
        const auto called = [&] (const std::string& id) { return x.desk.song().track (id)->name; };
        for (const char* v : { "1", "2", "3" }) turn ("a", a, v); // one step for undo, as long as it is the same knob
        turn ("b", b, "4"); turn ("a", a, "5"); expect (called (a) == "5");
        x.desk.undo(); expect (called (a) == "3" && called (b) == "4"); x.desk.undo(); x.desk.undo(); expect (called (a) == "A" && called (b) == "B" && x.desk.canUndo() == could);

        x.desk.begin();
        for (int i = 1; i < 20; i++) x.desk.keep ([&] (Song& s) { moveTracks (s, { a }, i % 2 ? 2 : 0); });
        x.desk.end();
        expect (x.desk.song().tracks[0]->id == b); x.desk.undo(); expect (x.desk.song().tracks[0]->id == a, "a drag is one step"); expectEquals (x.desk.song().track (a)->strip.volume, -9.);
        x.desk.begin(); x.desk.keep ([&] (Song& s) { removeTracks (s, { a }); }); expectEquals ((int) x.desk.song().tracks.size(), 1); x.desk.giveUp(); expectEquals ((int) x.desk.song().tracks.size(), 2);

        x.desk.mark (a); x.desk.mark (b, false, true); expectEquals ((int) x.desk.marked().size(), 2); expect (x.desk.track() == b); x.desk.mark (b, true); expect (x.desk.marked() == std::vector { a }); x.desk.change ([&] (Song& s) { removeTracks (s, { a }); }); expect (x.desk.marked().empty()); x.desk.undo();

        x.desk.seek (4); x.desk.setBpm (60); expectWithinAbsoluteError (x.player.position(), 8., .001, "the bar stays"); x.desk.undo(); expectWithinAbsoluteError (x.player.position(), 4., .001);
        x.desk.setLoop (6, 2); expect (x.desk.song().loop.on && x.desk.song().loop.start == 2); x.desk.stop(); expectWithinAbsoluteError (x.player.position(), 2., .001); x.desk.stop(); expectWithinAbsoluteError (x.player.position(), 0., .001);
        x.settle(); expect (x.wrong.empty());
      }
    }
    static juce::String fileNameOf (const Desk& d) { return juce::String (d.song().name).replaceCharacters ("/:", "--"); }
  };
  DeskTests deskTests;
}
