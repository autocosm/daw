/* Notes: what can be done to them in the piano roll, playing by hand, and recording. */
#include "../edit/Touch.h"
#include "DeskSet.h"

namespace {
  using namespace deskset;

  struct NoteTests : juce::UnitTest {
    NoteTests() : juce::UnitTest ("Notes", "edit") {}

    static std::string clipOn (Desk& d, const std::string& track, double start, double length, Notes notes, double offset = 0) {
      Clip k; k.id = newId(); k.name = "Block"; k.start = start; k.length = length; k.offset = offset; k.notes = Shared<Notes> (std::move (notes));
      d.change ([&] (Song& s) { s.edit (track)->clips.push_back (k); });
      return k.id;
    }
    static edit::Note n (double t, double d, int note, double vel = 100) { edit::Note x; x.t = t; x.d = d; x.note = note; x.vel = vel; return x; }
    /* "0.5 60 1" for each note: when, which and how long. */
    static juce::String list (const Notes& all) { juce::StringArray a; for (const auto& x : all) a.add (juce::String (x.t, 2) + " " + juce::String (x.note) + " " + juce::String (x.d, 2)); return a.joinIntoString (", "); }

    void runTest() override { roll(); byHand(); recording(); }

    void roll() {
      beginTest ("Notes are moved, made longer, copied and deleted, and undo brings them back as they were");
      Room room;
      Set x (room.at);
      std::string t;
      x.desk.change ([&] (Song& s) { t = addTrack (s, "synth"); });
      const auto id = clipOn (x.desk, t, 2, 4, { n (0, .5, 60), n (.5, .5, 64, 60), n (1, .5, 67), n (6, 1, 70) }); // the last one is past the end
      Roll r (x.desk);
      r.show (id);
      const auto now = [&] { return list (*r.clip()->notes); };
      const auto first = now();
      r.selectAll(); expectEquals ((int) r.picked().size(), 3);
      expectEquals (r.velocityShown(), 87.);
      r.begin(); r.move (.25, 2); r.move (10, 100); expectEquals (now(), juce::String ("2.98 120 0.50, 3.48 124 0.50, 3.98 127 0.50, 6.00 70 1.00"), "it stops at the edges, and keeps its shape");
      r.move (-1, -61); expectEquals (now(), juce::String ("0.00 0 0.50, 0.50 4 0.50, 1.00 7 0.50, 6.00 70 1.00")); r.move (.5, 1); x.desk.end();
      expectEquals (now(), juce::String ("0.50 61 0.50, 1.00 65 0.50, 1.50 68 0.50, 6.00 70 1.00")); expectEquals ((int) r.picked().size(), 3);
      x.desk.undo(); r.sync(); expectEquals (now(), first); expectEquals ((int) r.picked().size(), 0);
      r.pick ({ 1, 2 }); r.begin(); r.size (.3); r.size (9); expectEquals (now(), juce::String ("0.00 60 0.50, 0.50 64 3.50, 1.00 67 3.00, 6.00 70 1.00")); r.size (-9); x.desk.giveUp(); expectEquals (now(), first);
      r.setVelocity (90); r.setVelocity (110); x.desk.end(); expectEquals (r.note (1).vel, 90.); expectEquals (r.note (2).vel, 127.); x.desk.undo(); r.sync(); expectEquals (r.note (1).vel, 60.);

      r.pick ({ 0, 1 }); r.duplicate (.1); expectEquals (now(), first + ", 1.00 60 0.50, 1.50 64 0.50"); expect (r.picked() == Roll::Places { 4, 5 });
      const auto copy = r.copied(); expect (copy && copy->at == 1 && list (copy->notes) == "0.00 60 0.50, 0.50 64 0.50");
      r.remove(); expectEquals (now(), first);
      x.desk.seek (5); r.paste (*copy); expectEquals (now(), first + ", 3.00 60 0.50, 3.50 64 0.50"); x.desk.undo(); r.sync();
      r.paste (*copy, 5.6); expectEquals (now(), first + ", 3.60 60 0.50"); expect (x.last() == "1 of the notes did not fit in this block.", x.last()); x.desk.undo(); r.sync();
      r.paste (*copy, 20.); expectEquals (now(), first + ", 1.00 60 0.50, 1.50 64 0.50", "where they were in their block"); x.desk.undo(); r.sync();
      r.add (r.snap (2.1, .1, true), 72); expectEquals (now(), first + ", 2.00 72 0.50"); expect (r.picked() == Roll::Places { 4 });

      expect (r.arrow (1, 0, false, .1)); expectEquals (r.note (4).t, 2.125); expect (r.arrow (0, 1, true, .1)); expectEquals (r.note (4).note, 84); expect (r.arrow (-1, 0, true, .1)); expectEquals (r.note (4).d, .375);
      r.pick ({ 0 }); expect (! r.arrow (-1, 0, false, .1)); r.pick ({}); expect (r.arrow (1, 0, false, .1)); expect (r.picked() == Roll::Places { 0 }, "the first note is chosen when there was none");

      beginTest ("Notes play the instrument that is chosen for them");
      std::string m;
      x.desk.change ([&] (Song& s) {
        m = addTrack (s, "midi");
        for (auto& [type, d] : s.edit (m)->sources) if (type == "midi") { auto& j = d.edit(); auto one = j["parts"][0], two = one; one["id"] = "p1"; two["id"] = "p2"; two["name"] = "Second"; j["parts"] = Json::array ({ one, two }); }
      });
      const auto k = clipOn (x.desk, m, 0, 4, { n (0, 1, 60), n (1, 1, 62) });
      r.show (k); expect (partNow (*r.track()) == "p1" && partsOf (*r.track())[1].name == "Second");
      r.pick ({ 1 }); r.setPart ("p2"); expect (r.note (1).part == "p2" && r.note (0).part.empty());
      r.pick ({}); r.setPart ("p2"); expect (partNow (*r.track()) == "p2"); r.add (2, 65); expect (r.note (2).part == "p2");
    }

    void byHand() {
      beginTest ("What is pressed is let go of once, whoever presses it");
      Room room;
      Set x (room.at);
      Take take (x.desk);
      Touch touch (x.desk, take);
      touch.sync(); touch.press ("a", 60, 100); touch.tick(); expect (x.last() == "Add a track first.", x.last());
      std::string t, u;
      x.desk.change ([&] (Song& s) { t = addTrack (s, "synth"); u = addTrack (s, "synth"); });
      x.desk.show (t); touch.sync();
      touch.press ("a", 60, 100); touch.midi ("Keys", 0x90, 60, 80, juce::Time::getHighResolutionTicks()); touch.press ("b", 64, 100);
      expect (touch.down() == std::set { 60, 64 }); touch.release ("a"); expect (touch.down() == std::set { 60, 64 }); touch.midi ("Keys", 0x80, 60, 0, juce::Time::getHighResolutionTicks()); expect (touch.down() == std::set { 64 });
      touch.midi ("Keys", 0xe0, 0, 0, 0); expectEquals (touch.value (Steering::bend), -2.); touch.midi ("Keys", 0xe0, 127, 127, 0); expectEquals (touch.value (Steering::bend), 2.);
      touch.midi ("Keys", 0xb0, 64, 127, 0); expectEquals (touch.value (Steering::sustain), 1.); touch.midi ("Keys", 0xb0, 1, 127, 0); expectEquals (touch.value (Steering::mod), 1.);
      x.desk.show (u); touch.sync(); expectEquals (touch.value (Steering::sustain), 0., "the pedal comes up when another track is played");
      juce::uint32 clock = 1000; touch.clock = [&] { return clock; }; // the computer may be busy, and a short sleep a long one
      touch.bendTo (2); expectEquals (touch.value (Steering::bend), 0.); clock += 45; expect (touch.glide()); expectWithinAbsoluteError (touch.value (Steering::bend), 1., 1e-9); clock += 45; expect (! touch.glide()); expectEquals (touch.value (Steering::bend), 2.);
      std::pair<bool, double> strip; touch.strip = [&] (bool pan, double v) { strip = { pan, v }; }; touch.midi ("Keys", 0xb0, 10, 0, 0); touch.tick(); expect (strip == std::pair { true, -1. });
      touch.silence(); expect (touch.down().empty()); expectEquals (touch.value (Steering::bend), 0.);
    }

    void recording() {
      Room room;
      Set x (room.at);
      Take take (x.desk);
      double clock = 0;
      std::optional<double> song;
      take.ticks = [&] { return (int64_t) (clock * 1e6); };
      take.when = [&] (int64_t at) -> std::optional<double> { if (! song) return {}; return *song + (double) at / 1e6 - clock; };
      const auto to = [&] (double t) { clock += t - *song; song = t; take.tick(); };
      const auto ticks = [&] { return (int64_t) (clock * 1e6); };
      std::string t;
      x.desk.change ([&] (Song& s) { t = addTrack (s, "synth"); }); // 120 beats a minute, so a bar takes 2 seconds
      const auto clips = [&] { return x.desk.song().track (t)->clips; };

      beginTest ("What is played becomes a block from bar line to bar line");
      x.desk.seek (3); x.settle(); song = 3; take.start (t); expect (take.on() && x.desk.player.playing());
      to (3.5); take.note (true, 60, 90, ticks()); to (4.25); take.note (false, 60, 0, ticks()); take.note (true, 62, 80, ticks()); to (4.5); take.note (true, 62, 70, ticks());
      to (4.75); take.turn (Steering::sustain, 1, ticks()); to (5); take.note (false, 62, 0, ticks()); to (6.5); take.turn (Steering::sustain, 0, ticks()); to (7);
      if (const auto s = take.shown()) expect (s->notes.size() == 3 && s->far == 7); else expect (false);
      x.desk.stop(); song.reset();
      expect (! take.on() && ! x.desk.player.playing()); expectEquals ((int) clips().size(), 1); expect (x.last() == "Recorded 3 notes with sustain pedal.", x.last());
      const auto k = clips().back();
      expectEquals (k.start, 2.); expectEquals (k.length, 6., "as long as the pedal holds the last note"); expectEquals (list (*k.notes), juce::String ("1.50 60 0.75, 2.25 62 0.25, 2.50 62 0.50"));
      expect (Steering::of (k).lists[0] == Bend { { 2.75, 1 }, { 4.5, 0 } }); expect (x.desk.isPicked (k.id));
      x.desk.undo(); expect (clips().empty());

      beginTest ("Notes during the count-in do not count, except just before it ends");
      x.desk.seek (2); song = .5; take.start (t);
      to (1); take.note (true, 50, 90, ticks()); to (1.2); take.note (false, 50, 0, ticks()); to (1.95); take.note (true, 52, 90, ticks()); to (2.4); take.note (false, 52, 0, ticks()); x.desk.stop(); song.reset();
      expectEquals (list (*clips().back().notes), juce::String ("0.00 52 0.40")); expectEquals (clips().back().start, 2.); x.desk.undo();

      beginTest ("Every round of a loop adds to the block, and is heard in the next");
      x.desk.setLoop (2, 6); x.desk.seek (2); x.settle(); song = 2; take.start (t);
      to (3); take.note (true, 60, 90, ticks()); to (3.5); take.note (false, 60, 0, ticks()); to (5.5); expect (x.desk.also != nullptr, "the player has it before the loop begins again");
      take.note (true, 64, 90, ticks()); to (5.99); song = 1.99; clock += .001; take.tick(); song = 2.02; clock += .03; take.tick(); // the last of the first round is heard a little late
      to (2.2); take.note (false, 64, 0, ticks()); to (4); take.note (true, 67, 90, ticks()); to (4.5);
      x.desk.stop(); song.reset();
      expectEquals ((int) clips().size(), 1); expectEquals (list (*clips().back().notes), juce::String ("1.00 60 0.50, 2.00 67 0.50, 3.50 64 0.50")); expect (x.desk.also == nullptr);
      x.desk.undo(); x.desk.loopOn (false);

      beginTest ("The pedal and the wheels alone go into the blocks that are there");
      const auto id = clipOn (x.desk, t, 2, 4, { n (0, 1, 60) });
      x.desk.seek (0); song = 0; take.start (t); to (3); take.turn (Steering::mod, .5, ticks()); to (3.5); take.turn (Steering::mod, 0, ticks()); to (4); x.desk.stop(); song.reset();
      expectEquals ((int) clips().size(), 1); const auto mod = Steering::of (*x.desk.song().find (id)->clip).lists[Steering::mod];
      expectWithinAbsoluteError (Steering::value (Steering::mod, mod, 1.2), .5, 1e-9); expectWithinAbsoluteError (Steering::value (Steering::mod, mod, 1.8), 0., 1e-9); expect (x.last().starts_with ("Recorded the pedal and wheels"), x.last());
      x.desk.undo(); expect (Steering::of (*x.desk.song().find (id)->clip).none());
      x.desk.seek (0); song = 0; take.start (t); to (1); x.desk.stop(); song.reset(); expect (x.last() == "Nothing was played, so nothing was recorded.", x.last());

      beginTest ("With the player's own clock, a note is where it was heard");
      Take real (x.desk);
      Touch touch (x.desk, real);
      real.late = .02;
      x.desk.show (t); touch.sync();
      std::vector<float> l (512), r (512);
      x.desk.seek (8); x.settle();
      real.start (t);
      /* A busy computer may hold the test up at any moment, so it looks at the clock around everything that counts: a key is heard as long after the
         beginning of the block as it was pressed after the player began to make it. `tick` takes the
         key before the next block, whose beginning may be late. */
      struct Span { double least = 0, most = 0; } down, up;
      const auto now = [] { return juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks()); };
      const auto begun = now();
      for (int i = 0; i < 90; i++) {
        while (now() < begun + i * 512 / 44100.) juce::Thread::sleep (1);
        const double at = x.player.position(), before = now();
        x.player.process (l.data(), r.data(), 512);
        const double after = now();
        x.desk.tick(); touch.tick();
        const auto key = [&] (const std::function<void()>& f) { const double pressed = now(); f(); const double done = now(); touch.tick(); return Span { at + pressed - after - .02, at + done - before - .02 }; };
        if (i == 50) down = key ([&] { touch.press ("a", 60, 100); });
        if (i == 70) up = key ([&] { touch.release ("a"); });
      }
      x.desk.stop();
      const auto k2 = clips().back();
      const double first = k2.start + (*k2.notes)[0].t, last = first + (*k2.notes)[0].d;
      expect (first > down.least - .001 && first < down.most + .001, juce::String (first, 4) + " is not from " + juce::String (down.least, 4) + " to " + juce::String (down.most, 4));
      expect (last > up.least - .001 && last < up.most + .001, juce::String (last, 4) + " is not from " + juce::String (up.least, 4) + " to " + juce::String (up.most, 4));
      expect (first > 8.3 && last > first);

      beginTest ("Dragging the playhead holds the song, and it goes on from there");
      const auto pass = [&] (int n) { for (int i = 0; i < n; i++) { x.player.process (l.data(), r.data(), 512); x.desk.tick(); juce::Thread::sleep (2); } };
      x.desk.seek (1); x.settle();
      x.desk.scrub (2); pass (3);
      expect (! x.player.playing()); expectEquals (x.player.position(), 2.);
      x.desk.endScrub(); expect (! x.player.playing(), "it was not playing before");
      x.desk.playPause(); pass (20); expect (x.player.playing());
      x.desk.scrub (4); x.desk.scrub (5); pass (5);
      expect (! x.player.playing()); expectEquals (x.player.position(), 5.);
      x.desk.endScrub(); expect (x.player.playing());
      pass (60); expectGreaterThan (x.player.position(), 5.);
      x.desk.scrub (-3); expectEquals (x.player.position(), 0.); x.desk.stop(); x.desk.endScrub(); x.desk.stop();
    }
  };
  NoteTests noteTests;
}
