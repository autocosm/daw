/* The commands on blocks, and bringing files in, with the sounds that they are about. */
#include "../edit/Bench.h"
#include "../edit/Import.h"
#include "../engine/Render.h"
#include "DeskSet.h"

namespace {
  using namespace deskset;

  struct BenchTests : juce::UnitTest {
    BenchTests() : juce::UnitTest ("Commands on blocks", "edit") {}

    /* The song as it sounds. */
    static std::vector<float> heard (const Set& x) {
      std::vector<float> out;
      RenderOptions o; o.to = 8;
      render (Project::from (x.desk.song().json()), x.desk.pool.sounds (x.desk.song()), o, [&] (int, const float* l, const float* r, int n) { for (int i = 0; i < n; i++) { out.push_back (l[i]); out.push_back (r[i]); } });
      return out;
    }
    void same (const std::vector<float>& a, const std::vector<float>& b, float most, const juce::String& what) {
      expectEquals ((int) a.size(), (int) b.size(), what);
      float far = 0, top = 0; size_t place = 0;
      for (size_t i = 0; i < std::min (a.size(), b.size()); i++) { if (std::abs (a[i] - b[i]) > far) { far = std::abs (a[i] - b[i]); place = i; } top = std::max (top, std::abs (a[i])); }
      expect (far <= most, what + ": " + juce::String (far, 7) + " at " + juce::String ((double) (place / 2) / 44100, 4)); expect (top > .05f, what + ", which has to be heard");
    }
    static const Clip& at (const Set& x, size_t track, size_t i) { return x.desk.song().tracks[track]->clips.at (i); }
    static std::vector<double> starts (const Set& x, size_t track) { std::vector<double> out; for (const auto& k : x.desk.song().tracks[track]->clips) out.push_back (whole (k.start * 1000) / 1000); std::ranges::sort (out); return out; }

    void runTest() override {
      beginTest ("Cutting, copying and joining");
      {
        Room room;
        Set x (room.at.getChildFile ("data"));
        Bench bench (x.desk);
        tone (room.at.getChildFile ("in/one.wav"), 3, 220, 2, 44100); tone (room.at.getChildFile ("in/two.wav"), 2, 330, 1, 44100);
        const auto one = block (x.desk, room.at.getChildFile ("in/one.wav"), "One.wav"), two = block (x.desk, room.at.getChildFile ("in/two.wav"), "Two.wav");
        x.settle();
        const auto a = x.desk.song().tracks[0]->id, b = x.desk.song().tracks[1]->id;
        x.desk.change ([&] (Song& s) {
          auto& k = s.edit (a)->clips[0]; k.length = 2.5; k.offset = .25; blocks::setGain (k, -3); blocks::setFade (k, true, .5); blocks::setBend (k, true, .5);
          Clip m = s.track (b)->clips[0]; m.id = newId(); m.start = 2.2; m.length = 1.5; m.fadeOut = 1; s.edit (a)->clips.push_back (m);
        });
        x.settle();

        // a block that is cut and joined again is what it was, without a new sound
        const auto whole_ = at (x, 0, 0);
        x.desk.pick ({ whole_.id }); x.desk.seek (1); bench.split();
        expectEquals ((int) x.desk.song().tracks[0]->clips.size(), 3); expect (x.desk.isPicked (at (x, 0, 2).id)); expectWithinAbsoluteError (at (x, 0, 2).offset, 1.25, 1e-9);
        x.desk.pick ({ at (x, 0, 0).id, at (x, 0, 2).id }); bench.join();
        expect (at (x, 0, 1).fileId == one && at (x, 0, 1).length == 2.5 && at (x, 0, 1).fadeIn == .5, x.last()); expect (x.last() == "Joined 2 blocks into one. Undo takes it apart again.", x.last());

        // two sounds become a new one that sounds the same
        const auto before = heard (x);
        x.desk.pick ({ at (x, 0, 0).id, at (x, 0, 1).id }); bench.join(); x.settle();
        expectEquals ((int) x.desk.song().tracks[0]->clips.size(), 1, x.last());
        const auto joined = at (x, 0, 0);
        expect (joined.fileId != one && joined.fileId != two && x.desk.pool.get (joined.fileId)->file.existsAsFile()); expectWithinAbsoluteError (joined.length, 3.7, 1e-9);
        same (before, heard (x), 2e-3f, "joined"); // a bent fade is played in 256 straight lines, and written smoothly expectEquals (x.desk.pool.get (joined.fileId)->sound->sides, 2);
        x.desk.undo(); expectEquals ((int) x.desk.song().tracks[0]->clips.size(), 2); x.desk.redo(); x.settle();

        // backward, and back
        x.desk.pick ({ joined.id }); bench.reverse(); x.settle();
        const auto turned = heard (x);
        expect (at (x, 0, 0).fileId != joined.fileId && x.desk.pool.get (at (x, 0, 0).fileId)->sound, x.last());
        expect (std::abs (turned[2 * 10] - before[2 * 10]) < 1); bench.reverse(); x.settle();
        expect (at (x, 0, 0).fileId == joined.fileId); expectWithinAbsoluteError (at (x, 0, 0).offset, joined.offset, 1e-4);
        bench.normalize(); expectWithinAbsoluteError (at (x, 0, 0).gain, -20 * std::log10 ((double) blocks::peak (at (x, 0, 0), x.desk.pool.get (joined.fileId)->peaks.get())), .01); expect (x.last().find ("is at 0 dB now, with a gain of ") != std::string::npos, x.last());

        // what was made is saved with the project
        x.desk.save (room.at.getChildFile ("Projects/Reed")); x.settle();
        expect (x.wrong.empty() && ! x.desk.changed() && x.desk.pool.get (joined.fileId)->file.isAChildOf (room.at.getChildFile ("Projects/Reed")));

        // the marquee
        x.desk.setArea (Desk::Area { .5, 1, { a, b } }); expect (x.desk.blocks().empty()); bench.split();
        expect (starts (x, 0) == std::vector { 0., .5, 1. } && starts (x, 1) == std::vector { 0., .5 }); expect (! x.desk.area() && x.desk.blocks().size() == 2);
        x.desk.undo();
        x.desk.setArea (Desk::Area { .5, .75, { a, b } }); bench.remove (true);
        expect (starts (x, 0) == std::vector { 0., .5 } && starts (x, 1) == std::vector { 0., .5 }); expectWithinAbsoluteError (at (x, 1, 1).offset, .75, 1e-9); expect (x.last() == "Deleted 2 blocks. Undo brings them back.", x.last());
        x.desk.undo();
        x.desk.setArea (Desk::Area { .5, .75, { b } }); bench.crop(); expect (starts (x, 1) == std::vector { .5 }); expectWithinAbsoluteError (at (x, 1, 0).length, .25, 1e-9); x.desk.undo();
        x.desk.setArea (Desk::Area { .5, .75, { b } });
        const auto part = bench.copied(); expect (part && part->items.size() == 1 && part->length == .25);
        bench.duplicate(); expect (starts (x, 1) == std::vector { 0., .75 }); expect (x.desk.area() && x.desk.area()->from == .75); x.desk.undo();
        const auto after = bench.paste (*part, a, 6); expect (after && *after == 6.25); expect (at (x, 0, 1).fileId == two && at (x, 0, 1).start == 6.); x.desk.undo();
        x.desk.change ([&] (Song& s) { addTrack (s, "synth", "Lead"); });
        expect (! bench.paste (*part, x.desk.song().tracks[2]->id, 0)); expect (x.last() == "Lead can\u2019t play audio blocks. Select an Audio track first.", x.last());

        // blocks that only touch reach for more of their sounds
        x.desk.change ([&] (Song& s) { auto& t = *s.edit (b); t.clips[0].start = 1; t.clips[0].length = 1; t.clips[0].offset = .5; Clip k = t.clips[0]; k.id = newId(); k.start = 2; k.fileId = one; t.clips.push_back (k); });
        bench.selectAll(); expectEquals ((int) bench.pairs().size(), 1); bench.cross();
        expect (x.last() == "Crossfaded over 100 ms. Drag its handles to make it longer or shorter.", x.last()); expectWithinAbsoluteError (at (x, 1, 1).start, 1.95, 1e-9); expect (at (x, 1, 1).bendIn == .5);
        bench.hush(); expect (at (x, 0, 0).mute && at (x, 1, 1).mute); expect (x.last() == "3 blocks are muted.", x.last()); bench.hush(); expect (! at (x, 1, 1).mute);
        bench.loop(); expect (x.desk.song().loop.on && x.desk.song().loop.start == 0);
      }

      beginTest ("A block that is dragged is one step, and what it is cut from is cut once");
      {
        Room room;
        Set x (room.at.getChildFile ("data"));
        tone (room.at.getChildFile ("in/one.wav"), 1, 220);
        block (x.desk, room.at.getChildFile ("in/one.wav"), "One.wav"); x.settle();
        const auto t = x.desk.song().tracks[0]->id;
        blocks::Ids inside;
        x.desk.begin();
        x.desk.settle ([&] (Song& s) { inside = blocks::isolate (s, { t }, .25, .5, 48000); });
        for (int i = 0; i < 30; i++) x.desk.keep ([&] (Song& s) { s.edit (t)->clip (inside[0])->start += i * .1; });
        x.desk.end();
        expectEquals ((int) x.desk.song().tracks[0]->clips.size(), 3); expectWithinAbsoluteError (x.desk.song().find (inside[0])->clip->start, 3.15, 1e-9);
        x.desk.undo(); expectEquals ((int) x.desk.song().tracks[0]->clips.size(), 1);
        x.desk.redo(); expectEquals ((int) x.desk.song().tracks[0]->clips.size(), 3);
        x.desk.begin(); x.desk.settle ([&] (Song& s) { blocks::remove (s, inside); }); x.desk.keep ([] (Song& s) { s.name = "Not"; }); x.desk.giveUp();
        expectEquals ((int) x.desk.song().tracks[0]->clips.size(), 3); x.desk.undo(); expectEquals ((int) x.desk.song().tracks[0]->clips.size(), 1, "and nothing of it is left to undo");
      }

      beginTest ("Sound files that are brought in");
      {
        Room room;
        Set x (room.at.getChildFile ("data"));
        const auto in = room.at.getChildFile ("in");
        tone (in.getChildFile ("Piano L.wav"), 2, 220); tone (in.getChildFile ("Piano R.wav"), 1.5, 330); tone (in.getChildFile ("Voice.wav"), 1, 440); in.getChildFile ("Notes.txt").replaceWithText ("no sound");
        auto got = readFiles ({ in.getChildFile ("Piano L.wav"), in.getChildFile ("Voice.wav"), in.getChildFile ("Piano R.wav"), in.getChildFile ("Notes.txt") }, x.desk.pool.unpacked());
        expectEquals ((int) got.list.size(), 3); expect (got.problems == std::vector<std::string> { "Notes.txt could not be read as audio." });
        std::vector<std::string> names; for (const auto& i : got.list) names.push_back (i.name);
        for (const auto& e : got.sounds) x.desk.pool.put (e);
        const auto sides = findSides (names); expect (sides.size() == 1 && sides[0].name == "Piano.wav");
        const auto both = x.desk.pool.pair (got.list[0].sound, got.list[2].sound, "Piano.wav");
        got.list[0] = { "Piano.wav", both, 2, {} }; got.list.pop_back();
        x.desk.create ({ "In", 120, 4, 4, { { "synth", "" } } });
        x.desk.change ([&] (Song& s) { land (s, got.list, { 1, {}, x.desk.track(), true, false }); }); x.settle();
        const auto& s = x.desk.song();
        expectEquals ((int) s.tracks.size(), 3); expect (s.tracks[1]->name == "Piano" && s.tracks[1]->strip.stereo && s.tracks[1]->clips[0].start == 1 && s.tracks[1]->clips[0].length == 2 && s.tracks[2]->name == "Voice");
        expect (x.desk.pool.get (both)->sound && x.desk.pool.get (both)->sound->sides == 2); expect (s.tracks[2]->source ("audio")->value ("fileId", "") == got.list[1].sound);
        x.desk.save (room.at.getChildFile ("Projects/In")); x.settle(); expect (x.wrong.empty());
        in.deleteRecursively();
        x.desk.open (room.at.getChildFile ("Projects/In")); x.settle();
        expect (x.last() == "Opened In.", x.last());
      }
    }
  };
  BenchTests benchTests;
}
