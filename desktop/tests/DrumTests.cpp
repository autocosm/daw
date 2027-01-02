/* Drums: single ones as strips with effects, sends and undo, their patterns and steps, kits, and a drum that gets a track of its own. */
#include "../edit/Drums.h"
#include "../edit/Fields.h"
#include "../edit/Freeze.h"
#include "../edit/Kits.h"
#include "../edit/Routes.h"
#include "../engine/Render.h"
#include "DeskSet.h"

namespace {
  using namespace deskset;
  using Sound2 = std::array<std::vector<float>, 2>;

  struct DrumTests : juce::UnitTest {
    DrumTests() : juce::UnitTest ("Drums", "edit") {}

    static Clip block (const std::string& name, double start, double length, std::vector<std::pair<double, int>> hits) {
      Clip k; k.id = newId(); k.name = name; k.start = start; k.length = length;
      for (const auto& [t, key] : hits) { edit::Note n; n.t = t; n.d = .1; n.note = key; k.notes.edit().push_back (n); }
      return k;
    }
    static Sound2 heard (Set& x) {
      Sound2 out;
      SoundMap sounds;
      for (const auto& id : soundsOf (x.desk.song())) if (const auto open = x.desk.pool.opener (id)) sounds[id] = std::make_shared<Sound> (atRate (open(), 44100));
      RenderOptions o; o.to = 5;
      render (Project::from (x.desk.song().json()), sounds, o, [&] (int, const float* l, const float* r, int n) { out[0].insert (out[0].end(), l, l + n); out[1].insert (out[1].end(), r, r + n); });
      return out;
    }
    void same (const Sound2& a, const Sound2& b, const juce::String& what, double by = 2e-4) {
      double most = 0, loud = 0, when = 0;
      for (size_t c = 0; c < 2; c++) for (size_t i = 0; i < std::min (a[c].size(), b[c].size()); i++) { if (const double d = std::abs (a[c][i] - b[c][i]); d > most) { most = d; when = (double) i / 44100; } loud = std::max (loud, (double) std::abs (a[c][i])); }
      expect (loud > .01, what + ": there is no sound"); expect (most < loud * by, what + ": off by " + juce::String (most, 6) + " of " + juce::String (loud, 3) + " at " + juce::String (when, 3));
    }
    static void wait (Set& x, Freezer& f) { for (int i = 0; i < 12000 && f.busy(); i++) { x.desk.tick(); f.tick(); juce::Thread::sleep (5); } x.settle(); }
    static std::string idOf (const Song& s, size_t i) { return s.tracks[0]->drums()[i]["id"].get<std::string>(); }
    static std::string drum (const Song& s, size_t i) { return s.tracks[0]->id + "/" + idOf (s, i); }
    static std::string letters (const Track& t) { std::string out; for (const auto& x : drums::patterns (t)) out += x.letter; return out; }

    void runTest() override { try { strips(); undo(); steps(); patterns(); machines(); turned(); saved(); split(); } catch (const std::exception& e) { expect (false, e.what()); } }

    void strips() {
      beginTest ("A single drum has effects and sends of its own, like any strip");
      Song s;
      const auto t = addTrack (s, "drums", "Drums"), lead = addTrack (s, "synth", "Lead");
      const auto kick = drum (s, 0), snare = drum (s, 1);
      expect (s.has (kick) && ! s.has (t + "/none") && s.stripName (kick) == "Kick" && outOf (s, kick).empty());
      const auto a = addEffect (s, kick, "compressor"), b = addEffect (s, kick, "delay");
      expect (chainOf (s, kick).size() == 2 && chainOf (s, t).size() == 1 && chainOf (s, snare).empty());
      const auto lanes = [&] (const std::string& fx) { return "snd.drums." + idOf (s, 0) + ".fx." + fx + ".mix"; };
      s.edit (t)->lanes = Json::array ({ { { "id", lanes (b) }, { "points", { { 0, .1 }, { 1, .9 } } } } });
      const Json saved = s.json()["channels"][0]["sources"]["drums"]["pads"][0]["effects"];
      expect (saved.size() == 2 && saved[1]["id"] == b, "They are saved with the drum");
      s.meter[0].id = "one";
      expect (Song::from (s.json()).json() == s.json(), "and come back");
      moveEffect (s, kick, b, lead, 0);
      expect (chainOf (s, kick).size() == 1 && effectOf (std::as_const (s), lead, b) && (*s.track (lead)->lanes)[0]["id"] == "fx." + b + ".mix" && s.track (t)->lanes->is_null(), "An effect goes to another track with its automation");
      moveEffect (s, lead, b, snare, 0);
      expect ((*s.track (t)->lanes)[0]["id"] == "snd.drums." + idOf (s, 1) + ".fx." + b + ".mix", "and back to a drum");
      removeEffect (s, snare, b); removeEffect (s, kick, a);
      expect (s.track (t)->kit.empty() && s.track (t)->lanes->is_null());

      const auto room = addEffectsBus (s, "reverb", { kick, lead }), bus = addBus (s, { kick });
      expect (sendsOf (s, kick).size() == 1 && s.track (lead)->sends.size() == 1 && outOf (s, kick) == bus && s.strip (bus)->to.empty());
      setSend (s, kick, room, -20); setSendPre (s, kick, room, true);
      expect (sendsOf (s, kick)[0].level == -20 && sendsOf (s, kick)[0].pre);
      removeSend (s, kick, room); playInto (s, { kick }, "");
      expect (sendsOf (s, kick).empty() && outOf (s, kick).empty());

      const int was = drums::colorOf (*s.track (t), idOf (s, 2));
      const auto third = drum (s, 2);
      placeStrip (s, third, 0);
      expect (drum (s, 0) == third && drums::colorOf (*s.track (t), idOf (s, 0)) == was, "A drum that is moved keeps its color");
      const auto comp = addEffect (s, drum (s, 1), "compressor");
      effectOf (s, drum (s, 1), comp)->data.edit()["key"] = drum (s, 2);
      const auto two = addCopy (s, *s.track (t));
      const auto& copy = s.track (two)->kit.begin()->second[0];
      expect (copy.id != comp && (*copy.data)["key"] == two + "/" + idOf (s, 2), "In a copy, a drum listens to the copy of the other");
    }

    void undo() {
      beginTest ("Undo brings drums back and leaves how they are set, and what is turned is heard at once");
      const Room room;
      Set x (room.at.getChildFile ("data"));
      auto& d = x.desk;
      d.create ({ "Kit", 120, 4, 4, { { "drums", "Drums" } } }); x.settle();
      const auto& s = d.song();
      const auto t = s.tracks[0]->id, kick = drum (s, 0), snare = drum (s, 1);
      const auto volume = [&] (const std::string& id) { return s.track (t)->drum (Place (id).drum)->value ("volume", 0.); };
      d.change ([&] (Song& y) { addEffect (y, kick, "compressor"); });
      const auto many = s.tracks[0]->drums().size();
      d.change ([&] (Step& y) { y.sounds.push_back (t); }, [&] (Song& y) { drums::remove (y, snare); });
      d.show (kick);
      expect (d.track() == t && d.strip() == kick);
      d.turn ([&] (Song& y) { (*y.editDrum (kick))["volume"] = -9; });
      d.undo();
      expect (s.tracks[0]->drums().size() == many && s.has (snare) && volume (kick) == -9., "The drum is back, and the volume stays");
      expect (d.strip() == kick && chainOf (s, kick).size() == 1);
      d.show (snare); d.redo();
      expect (d.strip() == t, "A drum that is gone is not chosen any more");
      d.undo(); d.undo();
      expect (chainOf (s, kick).empty());
      d.change ([&] (Step& y) { y.levels.push_back (kick); }, [&] (Song& y) { (*y.editDrum (kick))["volume"] = 0; });
      d.undo();
      expect (volume (kick) == -9., "Where a step is about the volume, that goes back");
      d.turn ([&] (Song& y) { drums::solo (y, kick, true); });
      expect (s.tracks[0]->strip.solo && d.audible (kick) && ! d.audible (snare) && d.audible (t));
      d.change ([] (Step& y) { y.flag = Step::Flag::solo; }, [&] (Song& y) { drums::solo (y, kick, false); });
      expect (d.audible (snare) && ! s.tracks[0]->strip.solo);
      d.undo();
      expect (! d.audible (snare));
    }

    void steps() {
      beginTest ("Steps, rolls and swing");
      drums::Steps x (block ("A", 0, 2, {}), .5, 4, 0);
      expectEquals (x.count(), 16);
      x.put (36, 0, true); x.put (36, 4, true, 80); x.roll (38, 2, 3, 3, drums::Shape::up, 120);
      expect (x.clip.notes->size() == 8 && x.strikes (38).size() == 2 && x.strikes (38)[0].size() == 3 && x.stepOf ((*x.clip.notes)[x.strikes (38)[1][0]]) == 3, "Two rolls of three");
      const auto loud = x.at (38, 2);
      expect (loud.size() == 3 && loud[0] < loud[1] && loud[1] < loud[2] && x.at (38, 3).back() == 120.);
      const auto before = x.clip.notes;
      x.swing (1);
      expectWithinAbsoluteError (x.timeOf (3), 3 * .125 + .5 / 12, 1e-9);
      expect (x.stepOf ((*x.clip.notes)[x.strikes (38)[1][0]]) == 3);
      x.swing (0);
      for (size_t i = 0; i < before->size(); i++) expectWithinAbsoluteError ((*x.clip.notes)[i].t, (*before)[i].t, 1e-9);
      x.level (38, 2, 60); expect (x.at (38, 2).back() == 60.);
      x.shift (36, -1);
      expect (! x.at (36, 15).empty() && ! x.at (36, 3).empty() && x.at (36, 0).empty(), "What goes out at one end comes in at the other");
      x.put (38, 2, false); expect (x.at (38, 2).empty() && x.at (38, 3).size() == 3);
      const auto kick = x.lift (36);
      x.lay (42, kick); expect (x.at (42, 15).size() == 1);
      x.fill (42, 2); expect (x.strikes (42).size() == 8);
      x.clear(); expect (x.clip.notes->empty());
    }

    void patterns() {
      beginTest ("Blocks that play the same share a letter and are changed together");
      Song s;
      const auto t = addTrack (s, "drums", "Drums");
      auto& list = s.edit (t)->clips;
      list = { block ("Drums", 0, 2, { { 0, 36 }, { 1, 38 } }), block ("Drums", 2, 2, { { 0, 36 }, { 1, 38 } }), block ("Drums", 4, 2, { { 0, 36 } }), block ("Drums C", 6, 2, { { 0, 42 } }), block ("Drums", 8, 2, { { 0, 36 }, { 1, 38 } }) };
      expectEquals (letters (*s.track (t)), std::string ("AABCA"));
      const auto one = s.track (t)->clips[1];
      drums::change (s, t, one, 4, false, [] (drums::Steps& x) { x.put (42, 2, true); });
      expectEquals (letters (*s.track (t)), std::string ("AABCA"));
      expect (s.track (t)->clips[0].notes->size() == 3 && s.track (t)->clips[4].notes->size() == 3 && s.track (t)->clips[2].notes->size() == 1, "A change goes to all blocks of the pattern");
      drums::change (s, t, s.track (t)->clips[1], 4, true, [] (drums::Steps& x) { x.put (42, 3, true); });
      expectEquals (letters (*s.track (t)), std::string ("ABDCA"), "Only this block");
      expect (! drums::twice (s, t, s.track (t)->clips[0].id) && drums::twice (s, t, s.track (t)->clips[4].id) && s.track (t)->clips[4].length == 4 && s.track (t)->clips[4].notes->size() == 6);
      expectEquals (drums::roomFor (s, *s.track (t), 1), 12.);
      const auto draft = drums::fresh (s, *s.track (t), 12);
      expectEquals (draft.length, 4.);
      drums::change (s, t, draft, 4, false, [] (drums::Steps& x) { x.put (36, 0, true); });
      expect (s.track (t)->clips.size() == 6, "A new block comes in with its first hit");
      drums::setSwing (s, t, .5);
      expect (drums::swingOf (*s.track (t)) == .5);

      const auto& all = *s.track (t);
      auto w = drums::windowOf (s, all, all.clips[0], 4, 0, -1, 0, 1200);
      expect (w.many == 2 && w.first == 0 && w.columns.size() == 32 && w.columns[16].clip == &all.clips[1] && ! w.paged, "As many bars as fit: " + juce::String (w.many));
      w = drums::windowOf (s, all, all.clips[4], 4, 10.5, -1, 0, 540);
      expect (w.many == 1 && w.paged && w.pages == 2 && w.first == 5 && w.sees (10.5), "A part of a longer block");
      const auto free = drums::between (s, all, 17, 4);
      expect (free.start == 16. && free.length == 4.);
    }

    void machines() {
      beginTest ("Kits, and drums that come and go");
      Song s;
      const auto t = addTrack (s, "drums", "Drums");
      s.edit (t)->clips = { block ("Drums", 0, 2, { { 0, 36 }, { .5, 38 }, { 1, 51 } }) };
      addEffect (s, drum (s, 1), "reverb");
      expectEquals (drums::loadKit (s, t, "Trap kit"), 1, "No drum for the ride");
      expect (s.track (t)->kit.size() == 1 && s.track (t)->kit.contains (idOf (s, 1)) && (*s.track (t)->source ("drums"))["preset"] == "Trap kit", "The effects go on to the drum on the same note");
      const auto id = drums::add (s, t);
      expect (! id.empty() && s.track (t)->drum (id)->value ("note", 0) == 51 && s.track (t)->drums().back()["id"] == id);
      const auto more = drums::twin (s, drum (s, 1));
      expect (idOf (s, 2) == more && s.track (t)->kit.size() == 2 && drums::hitsOf (*s.track (t), more) == 1);
      drums::setNote (s, drum (s, 0), 20); expect (drums::hitsOf (*s.track (t), idOf (s, 0)) == 1 && (*s.track (t)->clips[0].notes)[0].note == 20);
      drums::remove (s, drum (s, 2)); expect (s.track (t)->kit.size() == 1 && s.track (t)->clips[0].notes->size() == 3);
      while (! drums::add (s, t).empty()) {}
      expectEquals ((int) s.track (t)->drums().size(), drums::MOST);
    }

    void turned() {
      beginTest ("A drum is renamed, colored and turned like a track, and undo knows it");
      const Room room;
      Set x (room.at.getChildFile ("data"));
      auto& d = x.desk;
      d.create ({ "Strips", 120, 4, 4, { { "drums", "Drums" } } }); x.settle();
      const auto& s = d.song();
      const auto t = s.tracks[0]->id, kick = drum (s, 0), snare = drum (s, 1);
      const auto* one = d.at (kick);
      expect (one && one->id == kick && one->type == "drum" && one->name == "Kick" && one->to.empty() && one->effects.empty());
      expect (d.at (t + "/nobody") == nullptr && d.at (t) == s.tracks[0].get());
      d.change ([&] (Song& y) { nameStrip (y, kick, "Boom"); }); expectEquals (d.at (kick)->name, std::string ("Boom"));
      d.change ([&] (Song& y) { dyeStrip (y, kick, 30); }); expectEquals (d.at (kick)->color, 30);
      d.undo(); expect (d.at (kick)->color != 30 && d.at (kick)->name == "Boom");
      d.undo(); expectEquals (d.at (kick)->name, std::string ("Kick"));
      d.turn ([&] (Song& y) { turnStrip (y, snare, [] (Strip& z) { z.volume = -7; z.pan = .25; z.mute = true; }); });
      expect (d.at (snare)->strip.volume == -7 && d.at (snare)->strip.pan == .25 && d.at (snare)->strip.mute && ! d.audible (snare) && d.audible (kick));
      d.turn ([&] (Song& y) { turnStrip (y, t, [] (Strip& z) { z.volume = -2; }); }); expect (s.tracks[0]->strip.volume == -2);
      std::string bus;
      d.change ([&] (Song& y) { bus = addBus (y, { kick }); });
      expect (s.strip (bus)->name == "Kick" && d.at (kick)->to == bus && d.at (snare)->to.empty());
      const auto second = [&] { std::string id; d.change ([&] (Song& y) { id = addBus (y, { kick }); }); return id; }();
      expectEquals (s.strip (second)->name, std::string ("Kick 2"));
      d.undo(); d.undo(); expect (d.at (kick)->to.empty() && s.buses.empty());
      expect (d.at (snare)->strip.volume == -7, "Undo turns back what was turned since.");

      // the settings of one that the synth plays
      d.change ([&] (Song& y) { drums::loadKit (y, t, "Analog kit"); });
      auto pad = s.tracks[0]->drums()[0];
      const auto fields = drumFields (pad);
      expect (std::ranges::any_of (fields, [] (const auto& f) { return f.id.starts_with ("synth."); }), "The synth of a drum has no settings.");
      for (const auto& f : fields) if (f.options.empty() && f.id.starts_with ("synth.")) { const auto had = drumValue (pad, f.id); setDrum (pad, f.id, f.dial.max); expect (drumValue (pad, f.id) != had || had == Json (f.dial.max), f.id); }
    }

    void saved() {
      beginTest ("Kits that somebody saves go along with their sounds");
      const Room room;
      Set x (room.at.getChildFile ("data"));
      auto& d = x.desk;
      d.create ({ "Kits", 120, 4, 4, { { "drums", "Drums" } } }); x.settle();
      const auto t = d.song().tracks[0]->id;
      const auto file = room.at.getChildFile ("hit.wav");
      tone (file, .3, 200);
      d.pool.put ({ "hit", "Hit", file, {}, {} });
      d.change ([&] (Song& y) { setSample (*y.edit (t), Place (drum (y, 0)).drum, "hit", "Hit"); addSend (y, drum (y, 1), addEffectsBus (y, "reverb", {})); });
      const auto folder = room.at.getChildFile ("kits");
      Kits kits (folder);
      expect (kits.names().empty() && ! kits.find ("Mine") && kits.save ("Mine", d.song().tracks[0]->drums(), d.pool) && kits.save ("Another", d.song().tracks[0]->drums(), d.pool));
      expect (kits.names() == std::vector<std::string> { "Another", "Mine" } && kits.find ("mINE") == "Mine");
      file.deleteFile();
      const Kits again (folder); // as when the app starts another day, with another song
      expect (again.names().size() == 2);
      Set late (room.at.getChildFile ("late"));
      auto& other = late.desk.pool;
      const auto pads = again.open ("Mine", other, room.at.getChildFile ("other"));
      expect (pads.is_array() && pads.size() == d.song().tracks[0]->drums().size());
      expect (! pads[1].contains ("sends") || pads[1]["sends"].empty(), "A kit has nothing of the project.");
      const auto id = pads[0]["file"]["fileId"].get<std::string>();
      expect (other.opener (id) && other.opener (id)(), "The sound of a kit did not come with it.");
      d.change ([&] (Song& y) { drums::loadKit (y, t, "Mine", &pads); });
      expect (d.song().tracks[0]->source ("drums")->value ("preset", std::string()) == "Mine" && d.song().tracks[0]->drums()[0]["kind"] == "file");
      expect (kits.remove ("Mine") && ! kits.find ("Mine") && Kits (folder).names().size() == 1);
    }

    void split() {
      beginTest ("A drum on a track of its own sounds the same, as notes and as sound");
      const Room room;
      Set x (room.at.getChildFile ("data"));
      auto& d = x.desk;
      Freezer ice (d);
      d.create ({ "Apart", 120, 4, 4, { { "drums", "Drums" } } }); x.settle();
      const auto& s = d.song();
      const auto t = s.tracks[0]->id, kick = drum (s, 0), snare = drum (s, 1), hat = drum (s, 3);
      std::string fx, late;
      d.change ([&] (Song& y) {
        auto& c = *y.edit (t);
        c.clips = { block ("Beat", 0, 2, { { .05, 36 }, { .5, 38 }, { 1, 36 }, { 1.5, 38 }, { .25, 42 }, { .75, 42 } }) };
        c.effects.clear(); c.strip.volume = -5; c.strip.left = -.6;
        late = addEffect (y, snare, "delay"); fx = addEffect (y, hat, "distortion");
        (*y.editDrum (hat))["volume"] = -3; (*y.editDrum (snare))["pan"] = .4;
      });
      const auto before = heard (x);
      expect (canFreeze (*s.track (t)));
      ice.press (t); wait (x, ice);
      expect (s.track (t)->isFrozen(), x.last()); same (before, heard (x), "Frozen, with effects on single drums", 5e-4);
      ice.press (t);
      ice.split (hat, false);
      expect (s.tracks.size() == 2 && s.tracks[1]->name == "Closed hat" && x.last() == "Closed hat is now a MIDI track of its own. It and Open hat no longer cut each other off. Undo puts it back into Drums.", x.last());
      expect (d.track() == s.tracks[1]->id && s.tracks[1]->kit.size() == 1 && ! s.has (hat));
      same (before, heard (x), "As notes");
      ice.split (snare, true); wait (x, ice);
      expect (s.tracks.size() == 3 && s.tracks[1]->type == "audio" && s.tracks[1]->name == "Snare" && ! s.has (snare), x.last());
      same (before, heard (x), "As sound");
      d.undo(); d.undo();
      expect (s.tracks.size() == 1 && s.has (hat) && s.has (snare));
      same (before, heard (x), "Undone");
      ice.split (drum (s, 7), true); expect (x.last().ends_with (" has no hits yet, so there is nothing to record."), x.last());
    }
  };
  DrumTests drumTests;
}
