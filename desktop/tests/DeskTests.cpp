/* What the app has in hand, without its window: files, undo between projects, and what is left after a crash. */
#include "../edit/Desk.h"

namespace {
  using namespace daw;
  using namespace daw::edit;

  struct DeskTests : juce::UnitTest {
    DeskTests() : juce::UnitTest ("The app without its window", "edit") {}

    /* A folder that goes when this does. */
    struct Room {
      juce::File at = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("daw-desk-" + juce::String (newId()));
      Room() { at.createDirectory(); }
      ~Room() { at.deleteRecursively(); }
    };
    static void tone (const juce::File& f, double seconds, double hz, int sides = 1, double rate = 48000) {
      f.getParentDirectory().createDirectory();
      std::unique_ptr<juce::OutputStream> out = f.createOutputStream();
      const auto w = juce::WavAudioFormat().createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (sides).withBitsPerSample (24));
      juce::AudioBuffer<float> b (sides, (int) (seconds * rate));
      for (int c = 0; c < sides; c++) for (int i = 0; i < b.getNumSamples(); i++) b.setSample (c, i, (float) (.5 * std::sin (2 * juce::MathConstants<double>::pi * hz * i / rate)));
      w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }
    /* The desk with a player, and what it has said. */
    struct Set {
      explicit Set (const juce::File& data) : desk (player, data) {
        desk.say = [this] (auto& s) { said.push_back (s); }; desk.trouble = [this] (auto& s) { wrong.push_back (s); };
        player.prepare (44100, 512); desk.card (44100);
      }
      Player player;
      Desk desk;
      std::vector<std::string> said, wrong;
      /* Lets time pass until nothing is going on, or `more` milliseconds after that. */
      void settle (int more = 0) {
        for (int quiet = 0, i = 0; i < 4000 && quiet <= more / 5 + 2; i++) { desk.tick(); quiet = desk.busy().empty() && ! desk.loading() ? quiet + 1 : 0; juce::Thread::sleep (5); }
      }
      std::string last() const { return said.empty() ? std::string() : said.back(); }
    };
    /* A block of sound on a new track. */
    static std::string block (Desk& d, const juce::File& file, const std::string& name) {
      const auto id = newId();
      d.pool.put ({ id, name, file, {}, {} });
      d.change ([&] (Song& s) {
        const auto t = addTrack (s, "audio", "Track of " + name);
        Clip k; k.id = newId(); k.name = name; k.fileId = id; k.sound = true; k.length = 1;
        s.edit (t)->clips.push_back (k);
      });
      d.pool.want ({ id });
      return id;
    }

    void runTest() override {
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
