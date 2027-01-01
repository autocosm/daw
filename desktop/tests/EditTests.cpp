/* The song as it is edited: that nothing is lost when it is read and saved, and that every edit and undo leaves what it should. */
#include "../edit/Blocks.h"
#include "../edit/Edits.h"
#include "../edit/History.h"

#include <juce_core/juce_core.h>

namespace {
  using namespace daw;
  using namespace daw::edit;

  /* Something of everything that a file can hold, and things that only a newer version would know. */
  Json made() {
    return Json::parse (R"({
      "version": 24, "id": "song0001", "name": "Made up", "volume": 0.7, "bpm": 120, "meter": [{"id": "m1", "bar": 0, "beats": 4, "unit": 4}, {"id": "m2", "bar": 4, "beats": 6, "unit": 8}],
      "loop": {"start": 2, "end": 6, "on": true}, "dyed": 2,
      "channels": [
        {"id": "aaa", "name": "Voice", "color": 18, "to": "bus1", "type": "audio", "strip": {"volume": -3, "pan": 0, "left": -1, "right": 1, "stereo": true, "split": false, "trimL": 0, "trimR": 0, "base": 1, "mute": false, "solo": false},
         "clips": [{"id": "k1", "kind": "audio", "name": "One", "fileId": "f1", "start": 0, "offset": 0.5, "length": 4, "fadeOut": 1, "bendOut": 0.5, "later": {"a": [1, 2]}}, {"id": "k2", "kind": "audio", "name": "Two", "fileId": "f2", "start": 3, "offset": 0, "length": 5, "gain": -2.5, "mute": true, "fadeIn": 1, "bendIn": 0.5}],
         "frozen": null, "effects": [{"id": "e1", "type": "eq", "on": true, "key": "bbb", "gain": 1, "bands": []}, {"id": "e2", "type": "delay", "on": false, "params": {"time": 0.3}}], "sends": [{"to": "bus2", "level": -9, "pre": true}],
         "sources": {"audio": {"params": {"level": 1}, "preset": "", "fileId": ""}}, "lanes": [{"id": "volume", "points": [[0, -3], [4, -9.5]]}, {"id": "fx.e2.time", "points": [[1, 0.3], [2, 0.4]]}], "newer": true},
        {"id": "bbb", "name": "Keys 2", "color": 19, "to": "", "type": "midi", "strip": {"volume": 0, "pan": 0.35, "left": -1, "right": 1, "stereo": false, "split": false, "trimL": 0, "trimR": 0, "base": 1, "mute": false, "solo": false},
         "clips": [{"id": "k3", "kind": "notes", "name": "Notes", "start": 2, "offset": 0.25, "length": 2, "notes": [{"t": 0.5, "d": 0.25, "note": 60, "vel": 90, "v": "p1", "bend": [[0, 0], [0.1, 1.5]]}, {"t": 1, "d": 0.5, "note": 64, "vel": 70}], "ctl": {"sustain": [[0.5, 1], [1.5, 0]]}}],
         "frozen": [{"id": "z1", "kind": "audio", "name": "Frozen", "fileId": "f3", "start": 2, "offset": 0, "length": 3}], "effects": [], "sources": {"midi": {"parts": [{"id": "p1", "name": "", "preset": "", "params": {"program": 4}}]}, "synth": {"params": {"cutoff": 900}, "preset": "Mine"}}}],
      "buses": [{"id": "bus1", "name": "Bus 1", "color": 54, "to": "", "strip": {"volume": -1, "pan": 0, "left": -1, "right": 1, "stereo": true, "split": false, "trimL": 0, "trimR": 0, "base": 1, "mute": false, "solo": false}, "effects": []},
                {"id": "bus2", "name": "Reverb", "to": "", "strip": {"volume": 0, "pan": 0, "left": -1, "right": 1, "stereo": true, "split": false, "trimL": 0, "trimR": 0, "base": 1, "mute": false, "solo": false}, "effects": [{"id": "e3", "type": "reverb", "on": true, "params": {"decay": 2}}], "fx": true}],
      "cues": {"list": [{"id": "q", "t": 3, "kind": "light"}], "rig": [], "pages": []}, "master": {"effects": [], "lanes": [{"id": "volume", "points": [[0, 0], [8, -6]]}]}, "mastering": {"chain": [1]}, "dyedBuses": 1, "fromTheFuture": {"x": 1}})");
  }
  /* The same whatever the order of the keys. */
  nlohmann::json plain (const Json& j) { return nlohmann::json::parse (j.dump()); }

  struct EditTests : juce::UnitTest {
    EditTests() : juce::UnitTest ("Editing", "edit") {}
    void near (double a, double b, const juce::String& what = {}) { expectWithinAbsoluteError (a, b, 1e-9, what); }

    void runTest() override {
      beginTest ("A file comes out as it went in");
      {
        const auto j = made();
        const auto s = Song::from (j);
        const auto d = nlohmann::json::diff (plain (j), plain (s.json()));
        expect (d.empty(), d.dump());
        expect (Song::from (s.json()) == s);
        expectEquals ((int) s.tracks.size(), 2); expectEquals (s.clips(), 3); near (s.end(), 8);
        expect (s.track ("bbb")->isFrozen() && ! s.track ("aaa")->isFrozen()); expect (s.track ("aaa")->lane ("volume")); expect (s.strip ("bus2")->fx);
        expectThrows (Song::from (Json::object())); expectThrows (Song::from (Json { { "version", 99 }, { "channels", Json::array() } }));
      }

      beginTest ("Copies share what they have in common");
      {
        auto a = Song::from (made());
        const auto b = a;
        a.edit ("bbb")->strip.volume = -5;
        expect (a.tracks[0].same (b.tracks[0])); expect (! a.tracks[1].same (b.tracks[1])); expect (a.track ("bbb")->clips[0].notes.same (b.track ("bbb")->clips[0].notes));
        near (b.track ("bbb")->strip.volume, 0);
      }

      beginTest ("Bars and beats");
      {
        const Meter m ({ { "a", 0, 4, 4 }, { "b", 4, 6, 8 } }, 120);
        near (m.timeOf (4), 8); near (m.timeOf (5), 9.5); expectEquals (m.where (8.8).bar, 4); expectEquals (m.where (8.8).beat, 3);
        expectEquals (juce::String (m.say (2.625)), juce::String ("Bar 2, beat 2.25"));
        near (m.snap (2.3, .2), 2.25); near (m.snap (7.9, .4), 8); near (m.snap (2.3, .4, true), 2); near (m.snap (9.4, 1.4), 9.5); near (m.barAfter (8.01), 9.5);
        const auto lines = m.lines (7, 10, .4);
        expectEquals ((int) lines.size(), 5); near (lines[2].t, 8); expectEquals (lines[2].level, 2); near (lines[3].t, 8.75); near (lines[4].t, 9.5);
        expectEquals ((int) Meter::clean ({ { "x", 3, 5, 3 }, { "y", 2, 40, 4 } }).size(), 2); expectEquals (Meter::clean ({ { "y", 2, 40, 4 } })[1].beats, 32);
      }

      beginTest ("Tracks are added, copied, moved and removed");
      {
        auto s = Song::from (made());
        const auto id = addTrack (s, "synth", {}, 1);
        expectEquals (s.place (id), 1); expectEquals (juce::String (s.track (id)->name), juce::String ("Channel 3")); expectEquals (s.track (id)->color, nthColor (2)); expectEquals (s.dyed, 3);
        expectEquals (juce::String (s.track (id)->effects[0].type), juce::String ("eq"));
        for (const auto* kind : KINDS) { const auto t = addTrack (s, kind); expect (s.track (t)->source (kind) != nullptr, kind); }
        expect (Project::from (s.json()).channels.size() == s.tracks.size() + s.buses.size());

        const auto copy = addCopy (s, *s.track ("aaa"), 1);
        const auto& c = *s.track (copy);
        expectEquals (juce::String (c.name), juce::String ("Voice 2")); expect (c.id != "aaa" && c.clips[0].id != "k1" && c.effects[1].id != "e2"); expect (c.lane ("fx." + c.effects[1].id + ".time")); expect (c.lane ("volume"));
        expectEquals (juce::String (addCopy (s, *s.track ("bbb")).empty() ? "" : s.tracks.back()->name), juce::String ("Keys 3"));
        Song other;
        const auto there = addCopy (other, *s.track ("aaa"));
        expect (other.track (there)->to.empty() && other.track (there)->sends.empty());

        moveTracks (s, { "bbb" }, 0); expectEquals (s.place ("bbb"), 0); expectEquals (s.place ("aaa"), 1);
        moveTracks (s, { "bbb" }, 2); expectEquals (s.place ("bbb"), 1); expectEquals (s.place ("aaa"), 0);
        removeTracks (s, { "aaa", copy }); expect (! s.track ("aaa") && s.track ("bbb"));
      }

      beginTest ("Buses have colors, and projects from before that get them");
      {
        auto d = made();
        d.erase ("dyedBuses"); d["buses"][0].erase ("color");
        auto one = d["buses"][0]; one["id"] = "older"; one["name"] = "Older";
        auto room = d["buses"][0]; room["id"] = "room"; room["fx"] = true; room["color"] = 3;
        d["buses"] = Json::array ({ room, d["buses"][0], one });
        const auto s = Song::from (d);
        expect (s.buses[0]->id == "bus1" && s.buses[1]->id == "older" && s.buses[2]->id == "room", "effects buses come last");
        expectEquals (s.buses[1]->color, busColor (0), "the oldest is the last"); expectEquals (s.buses[0]->color, busColor (1)); expectEquals (s.buses[2]->color, -1); expectEquals (s.dyedBuses, 2);
        const auto out = s.json(); expect (out["buses"][0]["color"] == busColor (1) && ! out["buses"][2].contains ("color") && out["dyedBuses"] == 2); expect (Song::from (out) == s);
      }

      beginTest ("Mono, stereo and split keep the sound where it is");
      {
        auto s = Song::from (made());
        auto& t = *s.edit ("bbb");
        setMode (t, Mode::stereo); near (t.strip.left, -.3); near (t.strip.right, 1); expect (modeOf (t.strip) == Mode::stereo);
        setMode (t, Mode::split); expect (t.strip.split);
        const auto a = t.strip.matrix(); auto even = t.strip; even.split = false; near (a.ll, even.matrix().ll); near (a.rr, even.matrix().rr);
        setSideLevel (t.strip, true, -10); near (t.strip.volume, 0); near (t.strip.trimR, -10); near (sideLevel (t.strip, true), -10);
        setSideLevel (t.strip, false, -20); near (t.strip.volume, -10); near (sideLevel (t.strip, false), -20); near (sideLevel (t.strip, true), -10);
        setMode (t, Mode::mono); near (t.strip.pan, .35);
        t.lanes = Json::parse (R"([{"id": "pan", "points": [[0, -0.5], [2, 0.5]]}, {"id": "volume", "points": [[0, 0]]}])");
        setMode (t, Mode::stereo);
        expect (t.lane ("left") && t.lane ("right") && t.lane ("volume") && ! t.lane ("pan"));
        for (const auto& l : *t.lanes) if (l["id"] == "left") expect (l["points"] == Json::parse ("[[0.0,-1.0],[1.0,-1.0],[2.0,0.0]]"), l.dump());
        setMode (t, Mode::mono);
        for (const auto& l : *t.lanes) if (l["id"] == "pan") expect (l["points"] == Json::parse ("[[0.0,-0.5],[1.0,0.0],[2.0,0.5]]"), l.dump());
      }

      beginTest ("A new tempo moves everything but the sound");
      {
        auto s = Song::from (made());
        setBpm (s, 60);
        const auto &a = *s.track ("aaa"), &b = *s.track ("bbb");
        near (a.clips[0].length, 4); near (a.clips[1].start, 6); near (a.clips[0].fadeOut, 0, "apart now"); near (a.clips[1].fadeIn, 0);
        near (b.clips[0].start, 4); near (b.clips[0].offset, .5); near ((*b.clips[0].notes)[0].t, 1); near ((*(*b.clips[0].notes)[0].more)["bend"][1][0].get<double>(), .2);
        near ((*b.clips[0].more)["ctl"]["sustain"][1][0].get<double>(), 3); expect (! b.isFrozen()); near (s.loop.end, 12);
        near ((*s.more)["cues"]["list"][0]["t"].get<double>(), 6); near ((*a.lanes)[0]["points"][1][0].get<double>(), 8); near ((*s.lanes)[0]["points"][1][0].get<double>(), 16);
        auto fast = Song::from (made());
        setBpm (fast, 125); // closer together, so they overlap for longer
        const auto& f = *fast.track ("aaa");
        near (f.clips[0].fadeOut, 4 - 3 * 120 / 125.); near (f.clips[1].fadeIn, f.clips[0].fadeOut); near (f.clips[0].bendOut, .5);
      }

      beginTest ("Time signatures");
      {
        auto s = Song::from (made());
        const auto id = setSign (s, 8, 3, 4);
        expectEquals ((int) s.meter.size(), 3);
        moveSign (s, id, 4, -1); expectEquals (s.meter[1].bar, 3); expectEquals (juce::String (s.meter[1].text()), juce::String ("3/4"));
        moveSign (s, "m1", 5); expectEquals (s.meter[0].bar, 0); removeSign (s, "m1"); expectEquals ((int) s.meter.size(), 3); removeSign (s, id); expectEquals ((int) s.meter.size(), 2);
        expect (setSign (s, 4, 5, 4) == "m2");
      }

      beginTest ("Undo and redo");
      {
        auto s = Song::from (made());
        History h;
        expect (! h.undo (s));
        const auto first = s;
        h.mark (s); removeTracks (s, { "aaa" });
        s.volume = .3; s.edit ("bbb")->strip.volume = -12; s.edit ("bbb")->strip.mute = true; s.edit ("bbb")->sources[0].second.edit()["preset"] = "Turned"; // none of it is a step
        s.loop.start = 1; s.name = "Renamed"; s.more.edit()["mastering"] = 5;
        expect (h.undo (s) && ! h.canUndo());
        expect (s.track ("aaa") && *s.track ("aaa") == *first.track ("aaa"));
        near (s.track ("bbb")->strip.volume, -12); expect (s.track ("bbb")->strip.mute); near (s.volume, .3); near (s.loop.start, 1); expect (s.name == "Renamed" && (*s.more)["mastering"] == 5 && (*s.track ("bbb")->source ("midi"))["preset"] == "Turned");
        expect (h.redo (s) && ! s.track ("aaa") && ! h.canRedo());
        h.undo (s);

        h.mark (s).levels = { "bbb" }; s.edit ("bbb")->strip.volume = 3;
        h.mark (s).flag = Step::Flag::mute; for (auto& t : s.tracks) t.edit().strip.mute = false;
        h.undo (s); expect (s.track ("bbb")->strip.mute); h.undo (s); near (s.track ("bbb")->strip.volume, -12);

        h.mark (s); setMode (*s.edit ("bbb"), Mode::stereo); s.edit ("bbb")->strip.volume = -1;
        h.undo (s); expect (! s.track ("bbb")->strip.stereo); near (s.track ("bbb")->strip.volume, -1);
        h.mark (s); setBpm (s, 60); near (s.loop.start, 2); h.undo (s); near (s.loop.start, 1); near (s.bpm, 120);

        const auto was = s;
        h.mark (s); s = Song(); addTrack (s, "synth");
        h.undo (s); expect (s == was && s.id == was.id); h.redo (s); expect (s.id != was.id && s.tracks.size() == 1);
        for (int i = 0; i < 150; i++) h.mark (s);
        int n = 0; while (h.undo (s)) n++; expectEquals (n, 100);
      }
    }
  } editTests;
}
