/* Freezing tracks, going back to the notes, and accepting a freeze: nothing may sound different. */
#include "../edit/Freeze.h"
#include "../edit/Routes.h"
#include "../engine/Render.h"
#include "DeskSet.h"

namespace {
  using namespace deskset;
  using Sound2 = std::array<std::vector<float>, 2>;

  struct FreezeTests : juce::UnitTest {
    FreezeTests() : juce::UnitTest ("Freeze", "edit") {}

    static Clip notes (const std::string& name, double start, double length, std::vector<std::array<double, 3>> list) {
      Clip k; k.id = newId(); k.name = name; k.start = start; k.length = length;
      for (const auto& [t, d, key] : list) { edit::Note n; n.t = t; n.d = d; n.note = (int) key; k.notes.edit().push_back (n); }
      return k;
    }
    static Sound2 heard (Set& x) {
      Sound2 out;
      SoundMap sounds;
      for (const auto& id : soundsOf (x.desk.song())) if (const auto open = x.desk.pool.opener (id)) sounds[id] = std::make_shared<Sound> (atRate (open(), 44100));
      RenderOptions o; o.to = 9;
      render (Project::from (x.desk.song().json()), sounds, o, [&] (int, const float* l, const float* r, int n) { out[0].insert (out[0].end(), l, l + n); out[1].insert (out[1].end(), r, r + n); });
      return out;
    }
    /* How far apart two are at most, and how loud the first is. */
    static std::pair<double, double> apart (const Sound2& a, const Sound2& b) { double most = 0, loud = 0; for (size_t c = 0; c < 2; c++) for (size_t i = 0; i < std::min (a[c].size(), b[c].size()); i++) { most = std::max (most, (double) std::abs (a[c][i] - b[c][i])); loud = std::max (loud, (double) std::abs (a[c][i])); } return { most, loud }; }
    void same (const Sound2& a, const Sound2& b, const juce::String& what, double by = 2e-4) { const auto [most, loud] = apart (a, b); expect (loud > .01, what + ": there is no sound"); expect (most < loud * by, what + ": off by " + juce::String (most, 6) + " of " + juce::String (loud, 3)); }
    static void wait (Set& x, Freezer& f) { for (int i = 0; i < 12000 && f.busy(); i++) { x.desk.tick(); f.tick(); juce::Thread::sleep (5); } x.settle(); }

    void runTest() override { try { tracks(); drums(); trouble(); } catch (const std::exception& e) { expect (false, e.what()); } }

    void tracks() {
      beginTest ("A track sounds the same frozen, accepted and with its notes");
      const Room room;
      Set x (room.at.getChildFile ("data"));
      Freezer ice (x.desk);
      x.desk.create ({ "Cold", 120, 4, 4, { { "synth", "Lead" }, { "waveform", "Low" }, { "audio", "Voice" } } }); x.settle();
      const auto id = x.desk.song().tracks[0]->id, low = x.desk.song().tracks[1]->id;
      x.desk.change ([&] (Song& s) {
        auto& t = *s.edit (id);
        t.clips = { notes ("Verse", 0, 2, { { 0, .5, 60 }, { .5, 1, 64 } }), notes ("End", 6, 2, { { 0, .4, 67 } }) };
        t.strip.volume = -4; t.strip.left = -.5;
        effectOf (s, id, addEffect (s, id, "delay"));
        s.edit (low)->clips = { notes ("Bass", 2, 2, { { 0, 1, 40 } }) };
      });
      const auto live = heard (x);
      expect (canFreeze (*x.desk.song().track (id)) && ! canFreeze (*x.desk.song().tracks[2]));
      ice.press (id);
      expect (ice.busy() && ice.making (id).has_value() && ! ice.making (low).has_value());
      wait (x, ice);
      expect (x.desk.song().track (id)->isFrozen(), x.last());
      expect (x.last().starts_with ("Lead is frozen, using "), x.last());
      const auto& frozen = *x.desk.song().track (id)->frozen;
      expectEquals ((int) frozen.size(), 2, "The bars without sound are left out");
      expect (frozen[0]["name"] == "Verse" && frozen[1]["name"] == "End" && frozen[1]["start"] == 6.);
      same (live, heard (x), "Frozen");
      expect (x.desk.pool.sounds (x.desk.song()).size() == 2, "The player has its sounds");

      const auto folder = room.at.getChildFile ("Cold");
      x.desk.save (folder); x.settle();
      x.desk.open (folder); x.settle();
      expect (x.wrong.empty() && x.desk.song().track (id)->isFrozen());
      same (live, heard (x), "Saved and opened");

      ice.press (id);
      expect (! x.desk.song().track (id)->isFrozen() && x.last() == "Lead plays its notes again.", x.last());
      same (live, heard (x), "With its notes again");
      x.desk.undo();
      expect (x.desk.song().track (id)->isFrozen());
      const Track was = *x.desk.song().track (id);
      ice.accept (id);
      const auto& t = *x.desk.song().track (id);
      expect (t.type == "audio" && ! t.isFrozen() && t.clips.size() == 2 && t.clips[0].sound, x.last());
      same (live, heard (x), "Accepted");
      x.desk.undo();
      expect (x.desk.song().track (id)->type == "synth" && x.desk.song().track (id)->clips[0].notes->size() == 2, "Undo brings the notes back");
      expect (*x.desk.song().track (id) == was, "and leaves nothing behind");

      x.desk.undo(); // not frozen, as before
      x.desk.mark (id); x.desk.mark (low, true);
      if (x.desk.song().track (id)->isFrozen()) ice.press (id);
      ice.press (low); wait (x, ice);
      expect (x.desk.song().track (id)->isFrozen() && x.desk.song().track (low)->isFrozen(), "Both that are marked: " + x.last());
      expectEquals (x.desk.pool.opener ((*x.desk.song().track (low)->frozen)[0]["fileId"].get<std::string>())()->sides, 1, "It is the same on both sides");
    }

    void drums() {
      beginTest ("Drums that go a way of their own still go there");
      const Room room;
      Set x (room.at.getChildFile ("data"));
      Freezer ice (x.desk);
      x.desk.create ({ "Cold drums", 120, 4, 4, { { "drums", "Drums" } } }); x.settle();
      const auto id = x.desk.song().tracks[0]->id;
      std::string bus, room_;
      x.desk.change ([&] (Song& s) {
        bus = addBus (s, {}, "Snares"); room_ = addEffectsBus (s, "delay", { id });
        // the track is not panned: what a single drum sends does not follow that in the machine, but on its own track it does, as in Chrome
        s.edit (bus)->strip.volume = -3; s.edit (id)->strip.volume = -5;
        auto& t = *s.edit (id);
        t.clips = { notes ("Beat", 0, 4, { { .05, .1, 36 }, { .5, .1, 38 }, { 1, .1, 36 }, { 1, .1, 42 }, { 1.5, .1, 38 }, { 2, .1, 42 } }) };
        for (auto& [type, d] : t.sources) if (type == "drums") for (auto& p : d.edit()["pads"]) {
          if (p["note"] == 38) { p["out"] = bus; p["volume"] = -2; p["sends"] = Json::array ({ { { "to", room_ }, { "level", -9 }, { "pre", false } } }); }
          if (p["note"] == 42) p["sends"] = Json::array ({ { { "to", room_ }, { "level", -7 }, { "pre", true } } });
        }
      });
      const auto live = heard (x);
      ice.press (id); wait (x, ice);
      const auto* t = x.desk.song().track (id);
      expect (t->isFrozen(), x.last());
      if (! t->isFrozen()) return;
      std::set<std::string> pads;
      for (const auto& k : *t->frozen) pads.insert (k.value ("pad", std::string()));
      expectEquals ((int) pads.size(), 3, "The kit, and two drums by themselves");
      same (live, heard (x), "Frozen");
      ice.accept (id);
      expectEquals ((int) x.desk.song().tracks.size(), 3, x.last());
      for (const auto& a : x.desk.song().tracks) expect (a->type == "audio" && ! a->isFrozen() && ! a->clips.empty());
      expect (x.desk.song().tracks[1]->to == bus || x.desk.song().tracks[2]->to == bus);
      same (live, heard (x), "Accepted");

      // a hit at the very start of a recording keeps its attack
      for (int i = 0; i < 2; i++) x.desk.undo();
      x.desk.change ([&] (Song& s) { s.edit (id)->clips = { notes ("Beat", 0, 2, { { 0, .1, 36 } }) }; });
      const auto attack = [&] { const auto y = heard (x); double sum = 0; for (size_t i = 0; i < 132; i++) sum += y[0][i] * y[0][i]; return std::sqrt (sum); };
      const double was = attack();
      ice.press (id); wait (x, ice);
      expect (was > .01 && std::abs (attack() / was - 1) < .1, juce::String (was, 4) + " and " + juce::String (attack(), 4));
    }

    void trouble() {
      beginTest ("What gets in the way of freezing");
      const Room room;
      Set x (room.at.getChildFile ("data"));
      Freezer ice (x.desk);
      x.desk.create ({ "Cold", 120, 4, 4, { { "synth", "Lead" }, { "sampler", "Piano" }, { "drums", "Drums" } } }); x.settle();
      const auto id = x.desk.song().tracks[0]->id, piano = x.desk.song().tracks[1]->id, kit = x.desk.song().tracks[2]->id;
      const auto files = [&] { return x.desk.room().findChildFiles (juce::File::findFiles, false, "ice-*").size(); };
      ice.press (id);
      expect (! ice.busy() && x.last() == "Lead has no notes to record yet.", x.last());
      x.desk.change ([&] (Song& s) { for (const auto& i : { id, piano, kit }) s.edit (i)->clips = { notes ("Part", 0, 40, { { 0, 30, 60 }, { 0, 1, 36 } }) }; });
      ice.press (id);
      x.desk.change ([&] (Song& s) { s.edit (id)->clips[0].notes.edit()[0].note = 62; });
      wait (x, ice);
      expect (! x.desk.song().track (id)->isFrozen() && x.last().find ("changed while it was being recorded") != std::string::npos, x.last());
      ice.press (id); ice.press (id);
      expect (! ice.busy() && x.last() == "Stopped freezing.", x.last());
      const int had = files();
      ice.press (piano); wait (x, ice);
      expect (! x.desk.song().track (piano)->isFrozen() && x.last().find ("The recordings that Piano plays are not on this computer") == 0, x.last());
      expectEquals (files(), had, "What was stopped leaves no files");
      x.desk.change ([&] (Song& s) { const auto fx = addEffect (s, id, "compressor"); auto pads = (*s.track (kit)->source ("drums"))["pads"]; effectOf (s, id, fx)->data.edit()["key"] = kit + "/" + pads[0]["id"].get<std::string>(); });
      ice.press (kit); wait (x, ice);
      expect (! x.desk.song().track (kit)->isFrozen() && x.last().find ("An effect on Lead listens to ") == 0, x.last());
    }
  };
  const FreezeTests freezeTests;
}
