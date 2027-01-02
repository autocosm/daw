/* Automation: what can move and what comes of a recording, against the Chrome version (reference/edits.js), and recording knobs as they are turned. */
#include "DeskSet.h"
#include "../edit/Moving.h"
#include "../edit/Pen.h"
#include "../edit/Routes.h"
#include "../edit/Stretches.h"
#include "../edit/Touch.h"

#include <set>

namespace {

using namespace deskset;
using namespace daw::edit::moving;

struct MovingTests : juce::UnitTest {
  MovingTests() : juce::UnitTest ("Automation", "edit") {}

  static juce::String list (const Points& p, int places = 3) { juce::StringArray out; for (const auto& [t, v] : p) out.add (juce::String (t, places) + " " + (v.is_number() ? juce::String (v.get<double>(), places) : juce::String (v.dump()))); return out.joinIntoString (", "); }
  static bool same (const Json& a, const Json& b) { return a.is_number() && b.is_number() ? std::abs (a.get<double>() - b.get<double>()) <= 1e-6 * std::max (1., std::abs (b.get<double>())) : a == b; }
  static Points points (const Json& a) { Points out; for (const auto& p : a) out.emplace_back (p[0].get<double>(), p[1]); return out; }

  void against (const Json& m) {
    beginTest ("The same settings can move as in Chrome, and their knobs turn in the same way");
    const auto song = Song::from (m.at ("project"));
    int many = 0;
    for (const auto& x : m.at ("list")) {
      const auto owner = x.at ("id").get<std::string>();
      std::map<std::string, Spec> mine;
      for (auto& g : choices (song, owner)) for (auto& s : g.items) { expect (! mine.contains (s.id), "twice: " + s.id); mine.emplace (s.id, s); }
      std::set<std::string> theirs;
      for (const auto& g : x.at ("groups")) for (const auto& i : g.at ("items")) {
        const auto id = i.at ("id").get<std::string>();
        theirs.insert (id); many++;
        const auto it = mine.find (id);
        if (const auto now_ = specOf (song, owner, id); it == mine.end() && now_ && now_->group == "Noise Gate" && (id.ends_with (".ratio") || id.ends_with (".knee"))) continue; // which do nothing in this mode, and have no knob here
        expect (it != mine.end(), "Chrome can also move " + id + " of " + g.at ("name").get<std::string>());
        if (it == mine.end()) continue;
        expect (it->second.hold() == i.at ("hold").get<bool>(), id + " stays put, or does not");
        const double where[] { .1, .37, .8 };
        for (size_t k = 0; k < 3; k++) expect (same (it->second.value (where[k]), i.at ("at")[k]), id + ": " + it->second.value (where[k]).dump() + " and not " + i.at ("at")[k].dump());
        expect (! read (song, owner, id).is_null(), id + " cannot be read");
      }
      for (const auto& [id, s] : mine) expect (theirs.contains (id) || (id.starts_with ("fx.") && ! s.part.empty()), "Chrome does not move " + id + ", " + s.text()); // it only lists those of a picture that are in use, where here each has a knob
    }
    expect (many > 600);

    beginTest ("What is recorded goes into a lane as in Chrome");
    const auto first = m.at ("first").get<std::string>();
    for (const auto& t : m.at ("takes")) {
      const auto spec = specOf (song, first, t.at ("id").get<std::string>());
      if (! spec) { expect (false); continue; }
      const auto old = points (t.at ("old")), made = recorded (*spec, old, points (t.at ("points")), t.at ("end").get<double>(), t.at ("held").get<bool>()), want = points (t.at ("out"));
      bool ok = made.size() == want.size();
      for (size_t i = 0; ok && i < made.size(); i++) ok = std::abs (made[i].first - want[i].first) < 1e-9 && same (made[i].second, want[i].second);
      expect (ok, spec->text() + ": " + list (made).toStdString() + " and not " + list (want).toStdString());
      const double when[] { .3, 1.11, 2.5 };
      if (! old.empty()) for (size_t k = 0; k < 3; k++) expect (same (at (*spec, old, when[k]), t.at ("some")[k]));
    }
  }

  void drawing() {
    beginTest ("A lane is part of the song, and its setting is kept as its first value");
    Song s;
    const auto t = addTrack (s, "synth", "Lead"), bus = addBus (s, { t });
    const auto fx = addEffect (s, t, "compressor");
    const auto id = "fx." + fx + ".threshold";
    put (s, t, id, { { 1, -20 }, { 3, -40 } }); put (s, t, "volume", { { 0, -6 } }); put (s, {}, "volume", { { 2, -12 }, { 4, 0 } }); put (s, bus, "volume", { { 0, -3. } });
    expect (idsOf (s, t) == std::vector<std::string> { id, "volume" }); expect (same (read (s, t, id), -20)); expectEquals (s.track (t)->strip.volume, -6.);
    expectWithinAbsoluteError (s.volume, std::pow (10, -.6), 1e-9); expect (same (*now (s, {}, "volume", 9), 0)); expect (same (*now (s, t, id, 2), -30));
    const auto again = Song::from (s.json());
    expect (list (pointsOf (again, t, id)) == "1.000 -20.000, 3.000 -40.000" && idsOf (again, {}).size() == 1 && idsOf (again, bus).size() == 1);
    put (s, t, id, {}); expect (idsOf (s, t) == std::vector<std::string> { "volume" }); put (s, {}, "volume", {}); expect (s.lanes->is_null());
    expect (specOf (s, t, "send.nowhere") == std::nullopt && ! specOf (s, t, "fx.none.mix") && ! specOf (s, {}, "pan") && ! specOf (s, "gone", "volume") && ! specOf (s, t, "") && ! specOf (s, t, "snd.synth.nothing"));

    beginTest ("The pedal, the wheels and the gain have a stretch in each of their blocks");
    {
      Song x;
      const auto keys = addTrack (x, "synth", "Keys"), voice = addTrack (x, "audio", "Voice");
      Clip k; k.id = "k"; k.start = 4; k.offset = 1; k.length = 2;
      Steering was; was.lists[Steering::sustain] = { { .5, 1 }, { 2, 0 }, { 4, 1 } }; was.lists[Steering::bend] = { { 1.5, -5.5 } };
      was.put (k); x.edit (keys)->clips.push_back (k);
      expect (rowsOf (x, keys) == std::vector<std::string> { "ctl.sustain", "ctl.bend" } && rowsOf (x, voice).empty());
      auto all = stretchesOf (x, keys, "ctl.sustain");
      expect (all.size() == 1 && all[0].clip == "k" && all[0].first == 1 && all[0].from == 4 && all[0].to == 6);
      expectEquals (list (all[0].points, 2), juce::String ("5.00 0.00"));
      const auto pedal = *rowSpec (x, keys, "ctl.sustain"), wheel = *rowSpec (x, keys, "ctl.bend");
      expect (pedal.hold() && pedal.say (1) == "Down" && wheel.dial.max == 6 && wheel.dial.min == -6 && rowSpec (x, keys, "ctl.mod", 2)->text() == "Mod wheel", juce::String (wheel.dial.max));
      expect (same (*at (x, keys, "ctl.sustain", pedal, all[0], 4.5), 1) && same (*at (x, keys, "ctl.sustain", pedal, all[0], 5.5), 0));
      put (x, keys, "ctl.sustain", "k", { { 4, 0 }, { 5.5, 1 } }); // what lies outside of the block stays
      const auto now_ = Steering::of (x.track (keys)->clips[0]).lists[Steering::sustain];
      expect (now_ == Bend { { .5, 1 }, { 1, 0 }, { 2.5, 1 }, { 4, 1 } }, juce::String (now_.size()));
      clear (x, keys, "ctl.sustain"); clear (x, keys, "ctl.bend");
      expect (rowsOf (x, keys).empty() && (x.track (keys)->clips[0].more->is_null() || ! x.track (keys)->clips[0].more->contains ("ctl")));

      Clip v; v.id = "v"; v.sound = true; v.start = 10; v.offset = 2; v.length = 4; v.gain = -6;
      x.edit (voice)->clips.push_back (v);
      expect (rowsOf (x, voice) == std::vector<std::string> { "block.gain" });
      const auto gain = *rowSpec (x, voice, "block.gain");
      all = stretchesOf (x, voice, "block.gain");
      expectEquals (list (all[0].points, 1), juce::String ("10.0 -6.0, 14.0 -6.0"));
      for (const double dB : { -36., -12., 0., 3., 24. }) expectWithinAbsoluteError (gain.value (gain.position (dB)).get<double>(), dB, 1e-9);
      expectWithinAbsoluteError (gain.position (0.), daw::slopePlace (36) / (daw::slopePlace (36) + daw::slopePlace (24)), 1e-9);
      put (x, voice, "block.gain", "v", { { 10, -6. }, { 12, 0. }, { 12, -3. }, { 14, -6. } });
      all = stretchesOf (x, voice, "block.gain");
      expectEquals (list (all[0].points), juce::String ("10.000 -6.000, 12.000 0.000, 12.005 -3.000, 14.000 -6.000"));
      expect (same (*at (x, voice, "block.gain", gain, all[0], 12), 0));
      put (x, voice, "block.gain", "v", { { 10, 0. }, { 14, 0. } });
      expect (x.track (voice)->clips[0].curve.empty() && x.track (voice)->clips[0].gain == 0);
      put (x, voice, "volume", { { 1, -3. } }); put (x, keys, "snd.synth.attack", { { 0, .1 } }); put (x, keys, "volume", { { 0, .1 } });
      expect (rowsOf (x, voice) == std::vector<std::string> { "block.gain", "volume" } && rowsOf (x, keys).size() == 2);
      x.edit (keys)->type = "midi"; // a lane of an instrument that the track does not use is kept, but not shown
      expect (rowsOf (x, keys) == std::vector<std::string> { "volume" } && idsOf (x, keys).size() == 2);
    }

    beginTest ("Names say what they belong to");
    const auto called = [&] (const std::string& x) { const auto y = specOf (s, t, x); return y ? y->text() : std::string ("none"); };
    expectEquals (called ("volume"), std::string ("Volume")); expect (called (id) == "Compressor: Threshold", called (id));
    const auto second = addEffect (s, t, "compressor");
    expect (called (id) == "Compressor 1: Threshold" && called ("fx." + second + ".on") == "Compressor 2: On", called (id));
    const auto eq = s.track (t)->effects.front().id; const auto name_ = called ("fx." + eq + ".b2.freq");
    expect (s.track (t)->effects.front().type == "eq" && name_ == "EQ: Band 1 frequency", name_); expect (called ("fx." + eq + ".b0.slope") == "EQ: Low cut slope");
    expect (called ("snd.synth.attack") != "none", called ("snd.synth.attack"));

    beginTest ("Points move as far as their neighbors let them");
    const auto spec = *specOf (s, t, "pan");
    const Points p { { 1, 0. }, { 2, .5 }, { 3, -.5 }, { 5, 0. } };
    expectEquals (list (shifted (spec, p, { 1 }, 1, 4, .25, 0, 1e9), 2), juce::String ("1.00 0.00, 3.00 0.25, 3.00 -0.50, 5.00 0.00"));
    expectEquals (list (shifted (spec, p, { 1, 2 }, 1, -3, .25, 0, 1e9), 2), juce::String ("1.00 0.00, 1.00 0.25, 2.00 -0.75, 5.00 0.00"));
    expectEquals (list (shifted (spec, p, { 0 }, 0, -3, 0., .5, 1e9), 2), juce::String ("0.50 0.00, 2.00 0.50, 3.00 -0.50, 5.00 0.00"));
    expectEquals (list (shifted (spec, p, { 0, 1 }, 1, 1, .75, 0, 1e9, .005), 2), juce::String ("1.00 0.25, 2.00 0.75, 3.00 -0.50, 5.00 0.00"));
    const auto [more, at_] = with (p, 2.5, .1); expect (at_ == 2 && more.size() == 5); expect (with (p, 3, .1).first.size() == 4);

    beginTest ("Copied points keep their values, or their height in a lane of something else");
    const auto held = copy (spec, p, { 1, 2 });
    const auto back = paste (spec, p, held, 2.5, 1e9); expectEquals (list (back.points, 2), juce::String ("1.00 0.00, 2.00 0.50, 2.50 0.50, 3.50 -0.50, 5.00 0.00")); expect (back.first == 2 && back.many == 2);
    const auto other = paste (*specOf (s, t, "fx." + second + ".on"), {}, held, 1, 1.5); expect (other.many == 1 && other.points.front().second == true);
  }

  void writing() {
    Room room;
    Set x (room.at);
    Pen pen (x.desk);
    std::optional<double> song;
    juce::uint32 clock = 1000;
    pen.ticks = [] { return (int64_t) 0; }; pen.when = [&] (int64_t) { return song; }; pen.clock = [&] { return clock; };
    std::string t, comp;
    x.desk.change ([&] (Song& s) { t = addTrack (s, "synth"); comp = addEffect (s, t, "compressor"); Clip k; k.id = newId(); k.length = 60; daw::edit::Note n; n.d = 59; k.notes = Shared<Notes> (Notes { n }); s.edit (t)->clips.push_back (k); });
    x.settle();
    const auto lane = "fx." + comp + ".threshold";
    const auto volume = [&] (double v) { if (! pen.may (t, "volume")) return false; x.desk.turn ([&] (Song& s) { s.edit (t)->strip.volume = v; }); return true; };
    const auto threshold = [&] (double v) { if (! pen.may (t, lane)) return false; x.desk.adjust ("threshold", [&] (Song& s) { setField ("compressor", effectOf (s, t, comp)->data.edit(), "threshold", v); }); return true; };
    const auto of = [&] (const std::string& id) { return pointsOf (x.desk.song(), t, id); };
    const auto shape = [&] (const std::string& id) { return list (of (id), 2); };

    beginTest ("Nothing is recorded without the button, or while the song stands");
    expect (volume (-3)); pen.tick (false); expect (of ("volume").empty() && pen.holds().empty()); expect (pen.last() == std::pair { t, std::string ("volume") });
    pen.write (true); expect (volume (0)); pen.tick (false); expect (of ("volume").empty());

    beginTest ("A knob is recorded from when it is taken until it is let go of");
    x.desk.playPause(); song = 1; pen.tick (false); expect (volume (-10)); expect (pen.hold (t, "volume") != nullptr); song = 1.05; volume (-20); pen.tick (true); song = 2; volume (-5); pen.tick (true); expect (of ("volume").empty(), "it is not in the song before that");
    song = 2.5; pen.tick (false); expect (pen.holds().empty()); expectEquals (shape ("volume"), juce::String ("1.00 0.00, 1.00 -10.00, 1.05 -20.00, 1.98 -20.00, 2.00 -5.00, 2.50 -5.00"));

    beginTest ("All that is recorded until the song stops is one step");
    song = 3; expect (threshold (-30)); song = 3.5; threshold (-40); clock += 600; pen.tick (false); song = 3.7; clock += 5000; pen.tick (false); threshold (-10); clock += 600; song = 4; pen.tick (false);
    expect (of (lane).size() > 3); expect (same (of (lane).back().second, -10)); expect (same (read (x.desk.song(), t, lane), of (lane).front().second));
    x.desk.stop(); song.reset(); pen.tick (false);
    const auto made = shape (lane);
    x.desk.undo(); expect (of (lane).empty() && of ("volume").empty(), shape (lane) + " / " + shape ("volume")); x.desk.redo(); expectEquals (shape (lane), made); expect (! of ("volume").empty());

    beginTest ("What has automation is turned only while it is recorded, and then it goes back to what was there");
    x.desk.change ([&] (Song& s) { put (s, t, "volume", { { 0, 0. }, { 10, -20. } }); });
    expect (! pen.could (t, "volume") && ! volume (-1)); expectEquals ((int) of ("volume").size(), 2);
    x.desk.seek (2); x.desk.playPause(); song = 2; pen.tick (false); expect (pen.could (t, "volume") && volume (-40)); expect (of ("volume").empty(), "it is heard as it is turned");
    song = 3; pen.tick (true); pen.tick (false);
    const auto spec = *specOf (x.desk.song(), t, "volume");
    expect (same (at (spec, of ("volume"), 2.9), -40) && same (at (spec, of ("volume"), 1), at (spec, { { 0, 0. }, { 10, -20. } }, 1)) && same (at (spec, of ("volume"), 5), at (spec, { { 0, 0. }, { 10, -20. } }, 5)), shape ("volume"));
    x.desk.stop(); x.desk.undo(); expectEquals (shape ("volume"), juce::String ("0.00 0.00, 10.00 -20.00"));

    beginTest ("Each round of a loop is recorded for itself, and the newest counts");
    x.desk.change ([&] (Song& s) { put (s, t, "volume", {}); });
    x.desk.turn ([&] (Song& s) { s.edit (t)->strip.volume = 0; });
    x.desk.setLoop (2, 6); x.desk.playPause(); song = 2; pen.tick (true); song = 5; pen.tick (true); volume (-10); song = 5.9; pen.tick (true); song = 6.01; pen.tick (true); song = 2.1; pen.tick (true); song = 3; pen.tick (true); volume (-20); song = 4; pen.tick (true); pen.tick (false);
    { const auto p = of ("volume"); expect (! p.empty()); if (! p.empty()) expect (same (at (spec, p, 2.5), -10) && same (at (spec, p, 3.5), -20) && same (at (spec, p, 4.5), 0) && same (at (spec, p, 5.5), -10), shape ("volume")); }
    x.desk.stop(); x.desk.loopOn (false); x.desk.undo(); expect (of ("volume").empty(), shape ("volume"));

    beginTest ("A lane that is the same all the time goes along with the knob");
    pen.write (false);
    x.desk.change ([&] (Song& s) { put (s, t, "volume", { { 0, -6. }, { 4, -6. } }); });
    expect (volume (-9)); clock += 600; pen.tick (false); expectEquals (shape ("volume"), juce::String ("0.00 -9.00, 4.00 -9.00")); x.desk.undo(); expectEquals (shape ("volume"), juce::String ("0.00 -6.00, 4.00 -6.00"));
    x.desk.undo();

    beginTest ("A preset, and a knob that is only taken, leave no automation behind");
    pen.write (true); x.desk.playPause(); song = 1; pen.tick (true);
    x.desk.change ([&] (Song& s) { usePreset (*effectOf (s, t, comp), presetsOf ("compressor")[2], false); }); expect (pen.holds().empty());
    x.desk.change ([&] (Song& s) { put (s, t, "pan", { { 0, 0. }, { 8, 1. } }); });
    expect (pen.may (t, "pan")); pen.tick (true); pen.tick (false); expectEquals (shape ("pan"), juce::String ("0.00 0.00, 8.00 1.00"));
    x.desk.stop(); song.reset(); x.desk.undo(); expect (of ("pan").empty(), "and it is no step");

    beginTest ("A project that is saved while a knob is held has its recording");
    x.desk.playPause(); song = 1; pen.tick (true); volume (-30); song = 2; x.desk.save (room.at.getChildFile ("Song")); x.settle(); expect (pen.holds().empty() && ! of ("volume").empty());
    expect (! Song::from (x.desk.song().json()).track (t)->lanes->is_null()); x.desk.stop();

    beginTest ("The pedal and the wheels go into the blocks while the button is on");
    Take take (x.desk);
    Touch touch (x.desk, take);
    touch.writing = [&] { return pen.writing(); };
    take.when = [&] (int64_t) { return song; };
    x.desk.seek (0); x.desk.show (t); touch.sync(); x.desk.playPause(); song = 1; touch.turn (Steering::mod, .5); touch.tick(); expect (take.on() && ! take.recording()); song = 2; touch.turn (Steering::mod, 0); touch.tick(); song = 3; x.desk.stop();
    expect (! Steering::of (x.desk.song().track (t)->clips.front()).lists[Steering::mod].empty() && x.desk.song().track (t)->clips.size() == 1, x.last());
  }

  void runTest() override {
    drawing(); writing();
    try { against (Json::parse (juce::File (DAW_TESTS).getChildFile ("edits.json").loadFileAsString().toStdString()).at ("moves")); } catch (const std::exception& e) { expect (false, e.what()); }
  }
};
MovingTests tests;

} // namespace
