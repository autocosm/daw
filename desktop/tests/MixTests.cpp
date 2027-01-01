/* Buses, sends, effect chains, and the settings of everything as knobs. */
#include "../edit/Fields.h"
#include "../edit/Routes.h"
#include "../engine/Catalog.h"

#include <juce_core/juce_core.h>

namespace {
  using namespace daw;
  using namespace daw::edit;

  struct MixTests : juce::UnitTest {
    MixTests() : juce::UnitTest ("Mixing", "edit") {}
    void near (double a, double b, const juce::String& what = {}, double most = 1e-9) { expectWithinAbsoluteError (a, b, most, what); }
    void same (const std::string& a, const std::string& b, const juce::String& what = {}) { expectEquals (juce::String::fromUTF8 (a.c_str()), juce::String::fromUTF8 (b.c_str()), what); }

    static Clip notes (double start, double length, std::vector<edit::Note> list) { Clip k; k.id = newId(); k.name = "Notes"; k.start = start; k.length = length; k.notes = std::move (list); return k; }
    static edit::Note note (double t, double d, int pitch) { edit::Note n; n.t = t; n.d = d; n.note = pitch; return n; }
    static Clip sound (const std::string& file, double start, double length) { Clip k; k.id = newId(); k.name = file; k.fileId = file; k.sound = true; k.start = start; k.length = length; return k; }

    void routes() {
      beginTest ("Buses and what plays into them");
      Song s;
      const auto a = addTrack (s, "synth", "A"), b = addTrack (s, "synth", "B"), c = addTrack (s, "drums", "C");
      const auto one = addBus (s, { a, b }), two = addBus (s, { a, b });
      same (s.strip (one)->name, "Bus 1"); same (s.strip (two)->name, "Bus 2"); same (s.buses[0]->id, two, "the newest is the leftmost");
      same (s.track (a)->to, two); same (s.strip (two)->to, one, "it goes between them and where they played"); expect (s.strip (one)->effects.size() == 1 && s.strip (one)->effects[0].type == "eq");
      expect (! canSend (s, one, two) && ! canSend (s, one, one) && canSend (s, two, one) && canSend (s, a, one) && canSend (s, one, "") && ! canSend (s, a, "nothing"));
      playInto (s, { one, c }, two); same (s.strip (one)->to, ""); same (s.track (c)->to, two);

      beginTest ("Effects buses and sends");
      const auto fx = addEffectsBus (s, "reverb", { a, one }), other = addEffectsBus (s, "reverb");
      same (s.strip (other)->name, "Reverb 2"); expect (s.strip (fx)->fx && s.strip (fx)->to.empty()); near (s.strip (fx)->effects[0].data->at ("params").at ("mix"), 1);
      near (sendOf (*s.track (a), fx)->level, -12); expect (! sendOf (*s.track (a), fx)->pre && ! sendOf (*s.track (b), fx));
      addSend (s, a, fx); expectEquals ((int) s.track (a)->sends.size(), 1);
      expect (! canSend (s, fx, one) && ! canSend (s, fx, two), "a send counts as a way too");
      setSend (s, a, fx, 40); near (sendOf (*s.track (a), fx)->level, 6); setSendPre (s, a, fx, true); expect (sendOf (*s.track (a), fx)->pre);
      s.edit (a)->lanes = Json::array ({ { { "id", "send." + fx } }, { { "id", "volume" } } });
      removeSend (s, a, fx); expect (s.track (a)->sends.empty() && s.track (a)->lanes->size() == 1);
      addSend (s, a, fx); s.edit (a)->to = fx;
      auto& pads = [&]() -> Json& { for (auto& [t, x] : s.edit (c)->sources) if (t == "drums") return x.edit()["pads"]; throw 0; }();
      pads[0]["out"] = fx; pads[1]["sends"] = Json::array ({ { { "to", fx }, { "level", -6 } }, { { "to", other }, { "level", -6 } } });
      expect (! canSend (s, fx, "nothing"));
      s.edit (fx)->to = one;
      expect (sendOf (*s.strip (one), fx) != nullptr); removeSend (s, one, fx);
      removeBus (s, fx);
      expect (! s.strip (fx)); same (s.track (a)->to, one); expect (s.track (a)->sends.empty());
      const auto& after = (*s.track (c)->source ("drums"))["pads"]; same (after[0]["out"], one); expect (after[1]["sends"].size() == 1 && after[1]["sends"][0]["to"] == other);

      beginTest ("Strips change places among their own kind");
      const auto three = addBus (s), deep = addEffectsBus (s, "delay");
      const auto row = [&] (const auto& list) { std::string out; for (const auto& t : list) out += (out.empty() ? "" : ", ") + t->name; return out; };
      same (row (s.buses), "Bus 3, Bus 2, Bus 1, Delay, Reverb 2", "effects buses are beside the master"); expectEquals (s.strip (three)->color, busColor (2)); expectEquals (s.strip (deep)->color, -1);
      placeStrip (s, one, 0); same (row (s.buses), "Bus 1, Bus 3, Bus 2, Delay, Reverb 2"); placeStrip (s, one, 99); same (row (s.buses), "Bus 3, Bus 2, Bus 1, Delay, Reverb 2");
      placeStrip (s, deep, 1); placeStrip (s, a, 1); same (row (s.buses), "Bus 3, Bus 2, Bus 1, Reverb 2, Delay"); same (row (s.tracks), "B, A, C"); placeStrip (s, a, 0); same (row (s.tracks), "A, B, C");
      expect (peersOf (s, deep) == std::vector { other, deep } && peersOf (s, a) == std::vector { a, b, c } && peersOf (s, "").empty());
      removeBus (s, three); removeBus (s, deep);

      beginTest ("Effects in a chain, and from one to another");
      const auto comp = addEffect (s, a, "compressor"), gain = addEffect (s, a, "gain"), max = addEffect (s, a, "maximizer"), delay = addEffect (s, a, "delay");
      const auto order = [&] (const std::string& strip) { std::string out; for (const auto& e : chainOf (s, strip)) out += e.type + " "; return out; };
      same (order (a), "gain eq compressor delay maximizer ");
      s.edit (a)->lanes = Json::array ({ { { "id", "fx." + comp + ".ratio" } }, { { "id", "volume" } } });
      effectOf (s, a, comp)->data.edit()["key"] = b;
      moveEffect (s, a, comp, a, 0); same (order (a), "compressor gain eq delay maximizer "); expectEquals ((int) s.track (a)->lanes->size(), 2);
      moveEffect (s, a, comp, b, 1); same (order (b), "eq compressor "); same (s.track (b)->lanes->at (0).at ("id"), "fx." + comp + ".ratio"); same (effectOf (std::as_const (s), b, comp)->data->at ("key"), "", "not the track that it is on"); expectEquals ((int) s.track (a)->lanes->size(), 1);
      moveEffect (s, a, delay, "", 9); same (order (""), "delay ");
      removeEffect (s, b, comp); expect (s.track (b)->lanes->is_null() && s.track (b)->effects.size() == 1);
      removeEffect (s, a, gain); removeEffect (s, a, max); addEffect (s, a, "eq"); same (effectNames (chainOf (s, a))[1], "EQ 2");
      same (busKinds()[0].first, "reverb"); expect (std::ranges::none_of (busKinds(), [] (auto& x) { return x.first == "eq"; }));
    }

    void several() {
      beginTest ("MIDI tracks become one");
      Song s;
      const auto a = addTrack (s, "midi", "Piano"), b = addTrack (s, "midi", "Strings"), c = addTrack (s, "synth", "Lead");
      s.edit (a)->strip.volume = -6; s.edit (b)->strip.volume = 0;
      s.edit (a)->clips.push_back (notes (2, 4, { note (0, 1, 60), note (5, 1, 61) }));
      auto k = notes (0, 4, { note (1, 1, 64) }); k.more = Json { { "ctl", { { "sustain", Json::array ({ Json::array ({ .5, 1 }), Json::array ({ 3, 0 }) }) }, { "bend", Json::array ({ Json::array ({ 1.5, 2 }), Json::array ({ 1.6, 0 }) }) } } } };
      s.edit (b)->clips.push_back (k);
      auto hushed = notes (8, 4, { note (0, 1, 70) }); hushed.mute = true; s.edit (b)->clips.push_back (hushed);
      const auto comp = addEffect (s, c, "compressor"); effectOf (s, c, comp)->data.edit()["key"] = b;
      expect (! canConsolidate (s, { a }).refusal.empty() && ! canConsolidate (s, { a, c }).refusal.empty() && canConsolidate (s, { a, b }).refusal.empty() && canConsolidate (s, { a, b }).lost.empty());
      s.edit (a)->strip.pan = .5; s.edit (a)->strip.stereo = false; addEffect (s, a, "reverb"); expectEquals ((int) canConsolidate (s, { a, b }).lost.size(), 2); s.edit (a)->strip = s.track (b)->strip; s.edit (a)->strip.volume = -6;
      const auto made = consolidate (s, { b, a });
      expect (made.size() == 1 && s.tracks.size() == 2 && s.place (made[0]) == 0); const auto& t = *s.track (made[0]);
      same (t.name, "Consolidated MIDI"); near (t.strip.volume, 0); expectEquals ((int) t.clips.size(), 1); near (t.clips[0].start, 0); near (t.clips[0].length, 6);
      const auto& parts = (*t.source ("midi"))["parts"]; same (parts[0]["name"], "Piano"); near (parts[0]["params"]["level"], .8 * std::pow (10., -.3)); near (parts[1]["params"]["level"], .8);
      expectEquals ((int) t.clips[0].notes->size(), 2, "the one that was trimmed away and the muted one stay out");
      const auto& held = (*t.clips[0].notes)[0]; expectEquals (held.note, 64); near (held.d, 2, "held by the pedal"); same (held.part, parts[1]["id"]); expect (held.more && (*held.more)["bend"].size() > 3);
      same (effectOf (std::as_const (s), c, comp)->data->at ("key"), made[0]);
      for (int i = 0; i < 17; i++) { const auto x = addTrack (s, "midi"); for (auto& [type, settings] : s.edit (x)->sources) settings.edit()["parts"][0]["params"]["program"] = i; s.edit (x)->clips.push_back (notes (0, 1, { note (0, 1, 60) })); }
      std::vector<std::string> all; for (const auto& x : s.tracks) if (x->type == "midi" && x->id != made[0]) all.push_back (x->id);
      const auto many = consolidate (s, all); expectEquals ((int) many.size(), 2, "more than 16 instruments"); same (s.track (many[0])->name, "Consolidated MIDI 2"); expectEquals ((int) s.tracks.size(), 4);

      beginTest ("Two audio tracks become left and right");
      Song q;
      const auto l = addTrack (q, "audio", "Piano L"), r = addTrack (q, "audio", "Piano R");
      expect (! cannotJoin (q, l, r).empty());
      q.edit (l)->clips.push_back (sound ("p L.wav", 1, 4)); q.edit (r)->clips.push_back (sound ("p R.wav", 1.2, 4)); expect (! cannotJoin (q, l, r).empty());
      q.edit (r)->clips[0].start = 1; q.edit (r)->clips[0].length = 5; q.edit (r)->strip.volume = -3; addEffect (q, l, "compressor"); expect (cannotJoin (q, l, r).empty());
      const auto both = joinSides (q, l, r, [&] (const std::string& x, const std::string& y, const std::string& n) { same (n, "p.wav"); return std::pair (x + "+" + y, 4.5); });
      const auto& w = *q.track (both); expectEquals ((int) q.tracks.size(), 1); same (w.name, "Piano"); same (w.clips[0].fileId, "p L.wav+p R.wav"); near (w.clips[0].length, 4.5);
      expect (w.strip.split && w.strip.stereo); near (w.strip.volume, 0); near (w.strip.trimR, -3); near (w.strip.trimL, 0); expectEquals ((int) w.effects.size(), 2);
    }

    void fields() {
      beginTest ("Every setting has a knob or a list, and keeps what it is set to");
      for (const auto& [type, called] : effectKinds()) {
        auto data = *freshEffect (type).data;
        for (const auto& f : fieldsOf (type, data)) {
          expect (! f.label.empty(), type + " " + f.id);
          const auto v = valueOf (type, data, f.id);
          if (f.heeds) { expect (v == ""); continue; }
          if (f.options.empty()) expect (v.is_number() && v >= f.dial.min && v <= f.dial.max, type + " " + f.id + " " + v.dump());
          else expect (std::ranges::any_of (f.options, [&] (const auto& o) { return o.value == v; }), type + " " + f.id + " " + v.dump());
          auto turned = data;
          const Json to = f.options.empty() ? Json (f.dial.value (.7)) : f.options.back().value;
          setField (type, turned, f.id, to);
          const auto now = valueOf (type, turned, f.id);
          if (f.options.empty()) near (now.get<double>(), to.get<double>(), type + " " + f.id, f.dial.names.empty() ? 1e-9 : .5); else expect (now == to, type + " " + f.id + " " + now.dump());
        }
        for (const auto& p : presetsOf (type)) { auto e = freshEffect (type); usePreset (e, p, false); for (const auto& f : fieldsOf (type, *e.data)) if (const auto v = valueOf (type, *e.data, f.id); f.options.empty()) expect (v.is_number(), type + " " + p.name + " " + f.id); }
      }
      const auto has = [&] (const std::string& type, const Json& d, const std::string& id) { return std::ranges::any_of (fieldsOf (type, d), [&] (const auto& f) { return f.id == id; }); };
      auto d = *freshEffect ("delay").data;
      expect (has ("delay", d, "note") && ! has ("delay", d, "time") && ! has ("delay", d, "level1")); setField ("delay", d, "sync", "free"); expect (has ("delay", d, "time") && ! has ("delay", d, "note")); setField ("delay", d, "mode", "steps"); setField ("delay", d, "steps", 5); expect (has ("delay", d, "level5") && ! has ("delay", d, "level6") && d["preset"] == "");
      auto m = *freshEffect ("multiband").data; const bool there = has ("multiband", m, "threshold1"); setField ("multiband", m, "on1", there ? "none" : "on"); expect (has ("multiband", m, "threshold1") != there);
      auto r = freshEffect ("reverb"); setField ("reverb", r.data.edit(), "mix", 1); usePreset (r, presetsOf ("reverb")[1], true); near (valueOf ("reverb", *r.data, "mix"), 1); usePreset (r, presetsOf ("reverb")[1], false); expect (valueOf ("reverb", *r.data, "mix") < 1);

      beginTest ("The bands of an EQ, whole and split");
      auto eq = freshEffect ("eq");
      auto& e = eq.data.edit();
      expect (has ("eq", e, "b2.freq") && ! has ("eq", e, "b0.freq") && has ("eq", e, "b0.on") && ! has ("eq", e, "b8.on"));
      setField ("eq", e, "b2.gain", 5); setField ("eq", e, "b2.split", "mid"); expect (has ("eq", e, "b8.gain")); near (valueOf ("eq", e, "b8.gain"), 5); same (valueOf ("eq", e, "b8.place"), "side");
      setField ("eq", e, "b8.gain", -3); near (valueOf ("eq", e, "b2.gain"), 5); setField ("eq", e, "b8.key", "x"); same (valueOf ("eq", e, "b2.key"), "x"); near (valueOf ("eq", e, "b2.duck"), 6);
      setField ("eq", e, "b8.split", "both"); near (valueOf ("eq", e, "b2.gain"), -3); expect (! has ("eq", e, "b8.on")); setField ("eq", e, "b2.type", "notch"); expect (! has ("eq", e, "b2.gain"));
      usePreset (eq, presetsOf ("eq")[1], false); expect (valueOf ("eq", *eq.data, "b0.on") == true); near (valueOf ("eq", *eq.data, "b2.gain"), -2.5);

      beginTest ("Instruments, their parts, and presets of one's own");
      for (const auto* kind : KINDS) {
        auto s = freshSource (kind);
        const auto all = libraryOf (kind, s); expect (! all.empty(), kind);
        const auto level = [&]() -> Json& { return std::string (kind) == "midi" ? s["parts"][0]["params"] : s["params"]; };
        setSetting (kind, level(), "level", .5); useInstrument (kind, s, all.back()); same (presetName (kind, s), all.back().name);
        near (settingOf (kind, level(), "level"), std::string (kind) == "midi" || std::string (kind) == "drums" ? .5 : settingOf (kind, level(), "level").get<double>());
        for (const auto& f : settingsOf (kind, level())) { const auto v = settingOf (kind, level(), f.id); expect (f.options.empty() ? v.is_number() : std::ranges::any_of (f.options, [&] (const auto& o) { return o.value == v; }), std::string (kind) + " " + f.id + " " + v.dump()); }
      }
      const auto kit = freshSource ("drums"); expectEquals ((int) drumFields (kit["pads"][0]).size(), 4); auto pad = kit["pads"][0]; setDrum (pad, "tune", 3.4); near (drumValue (pad, "tune"), 3); near (drumValue (pad, "decay"), 4);
      Song s; const auto id = addTrack (s, "midi"); auto& t = *s.edit (id); auto& midi = t.sources[0].second.edit();
      const auto first = midi["parts"][0]["id"].get<std::string>(), second = addPart (midi, "Honky-tonk piano"); same (midi["now"], second); same (presetName ("midi", midi), "Honky-tonk piano");
      auto x = note (0, 1, 60), y = note (1, 1, 62); x.part = first; y.part = second; t.clips.push_back (notes (0, 4, { x, y }));
      removePart (t, first); expectEquals ((int) t.clips[0].notes->size(), 1); same ((*t.clips[0].notes)[0].part, second); expectEquals ((int) (*t.source ("midi"))["parts"].size(), 1); removePart (t, second); expectEquals ((int) (*t.source ("midi"))["parts"].size(), 1);
      const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("daw-shelf-" + juce::String (newId())).getChildFile ("presets.json");
      { Shelf shelf (file); expect (shelf.of ("synth").empty() && shelf.save ("synth", "Mine", { { "cutoff", 700 } }) && shelf.save ("synth", "Mine", { { "cutoff", 800 } }) && shelf.save ("synth", "Too", {})); }
      { Shelf shelf (file); expectEquals ((int) shelf.of ("synth").size(), 2); expect (shelf.of ("synth")[0].params["cutoff"] == 800); shelf.remove ("synth", "Mine"); expectEquals ((int) shelf.of ("synth").size(), 1); }
      file.getParentDirectory().deleteRecursively();
    }

    void runTest() override { routes(); several(); fields(); }
  } mixTests;
}
