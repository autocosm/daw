/* The patch bay of the synths: cables, modules and harmonics as a project keeps them, and what the window gets to see of an instrument. */
#include "../edit/Edits.h"
#include "../edit/Patching.h"
#include "../engine/instruments/Harmonics.h"

#include <juce_core/juce_core.h>

namespace {
  using namespace daw;
  using namespace daw::edit;

  struct PatchTests : juce::UnitTest {
    PatchTests() : juce::UnitTest ("Patch bay", "edit") {}

    void runTest() override {
      beginTest ("Cables are plugged in and out");
      {
        Json p = Json::object();
        expect (patch::has ("synth") && patch::has ("additive") && ! patch::has ("waveform") && ! patch::has ("drums"));
        const auto a = patch::plug (p, "lfo2", "cutoff");
        expect (a == "c1" && p["c1From"] == "lfo2" && p["c1To"] == "cutoff" && p["c1Amt"] == .4);
        expect (patch::plug (p, "lfo2", "cutoff") == a && patch::cables (p).size() == 1, "The same cable twice");
        expect (patch::reading ("synth", { "c1", "lfo2", "cutoff", -.5 }) == "-1.5 oct" || patch::reading ("synth", { "c1", "lfo2", "cutoff", -.5 }) == "\xe2\x88\x92" "1.5 oct", patch::reading ("synth", { "c1", "lfo2", "cutoff", -.5 }));
        const std::string one = "synth", two = "additive";
        for (const auto& t : patch::targets (one)) patch::plug (p, "key", t.id);
        expect (patch::cables (p).size() == patch::MOST && patch::plug (p, "random", "pan").empty(), "There is room for eight");
        patch::unplug (p, "c3");
        expect (patch::plug (p, "random", "pan") == "c3");
        const Schema *all = &Schema::source ("synth"), *other = &Schema::source ("additive");
        for (const auto& l : patch::links (one)) expect (all->find (l.knob) >= 0, l.knob);
        for (const auto& l : patch::links (two)) expect (other->find (l.knob) >= 0, l.knob);
        for (const std::string type : { "strings", "sampler" }) {
          expect (patch::has (type) && ! patch::links (type).empty() && ! patch::targets (type).empty(), type);
          for (const auto& l : patch::links (type)) expect (Schema::source (type).find (l.knob) >= 0, type + ", " + l.knob);
        }
      }
      beginTest ("Modules come and go with their cables");
      {
        Json p = Json::object();
        expect (patch::add (p, patch::Kind::steps) == "m1" && patch::add (p, patch::Kind::knob) == "m2" && patch::add (p, patch::Kind::melody) == "m3");
        const auto all = patch::modules (p);
        expect (all.size() == 3 && all[0].name == "Steps 1" && all[1].name == "Knob 1" && all[2].name == "Steps 2");
        expect (patch::cables (p).size() == 1 && patch::cables (p)[0].from == "m3" && patch::cables (p)[0].to == "pitch" && p["m3Snap"] == "notes");
        expect (patch::sources ("synth", p).size() == 12);
        patch::remove (p, "m3");
        expect (patch::cables (p).empty() && ! p.contains ("m3Steps") && patch::modules (p).size() == 2);
        // the engine reads all of it as it is meant
        Settings s (Schema::source ("synth")); s.read (p);
        expect (s.is ("m1Kind", "steps") && s.text ("m1Steps") == p["m1Steps"].get<std::string>());
        setSetting ("synth", p, "m1Steps", "0.5 -1"); setSetting ("synth", p, "m1Note", 5); setSetting ("synth", p, "m1Shape", "fall");
        expect (p["m1Steps"] == "0.5 -1" && settingOf ("synth", p, "m1Note") == 5 && settingOf ("synth", p, "m1Shape") == "fall", "Words are kept as they are");
      }
      beginTest ("Other recordings bring their sound along, unless somebody has turned a knob");
      {
        const std::string type = "sampler";
        const auto played = [&] (const Json& s) { const auto v = settingOf (type, s["params"], "instrument"); return v.is_string() ? v.get<std::string>() : std::string(); };
        Json s = freshSource (type); useInstrument (type, s, libraryOf (type, s).front());
        expect (played (s) == "grand"); chooseRecordings (s, "wurlitzer");
        expect (played (s) == "wurlitzer" && ! presetName (type, s).empty(), "The first of its presets is used");
        const auto first = presetName (type, s);
        setSetting (type, s["params"], "attack", .5);
        chooseRecordings (s, "grand");
        expect (played (s) == "grand" && settingOf (type, s["params"], "attack") == .5, "What was set by hand is gone");
        expect (presetName (type, s).empty(), "It still goes by the name of " + first);
      }
      beginTest ("Steps and harmonics are written as the Chrome version does");
      {
        expect (patch::text ({ .9, -.4, 0, 1. / 3, -1 }) == "0.9 -0.4 0 0.3333 -1", patch::text ({ .9, -.4, 0, 1. / 3, -1 }));
        expect (patch::levels ("0.5 x 7 -0.25") == std::vector<double> { .5, 0, 1, -.25 });
        expect (patch::tone ({ 1, .5, 0, .33333, 0, 0 }) == "1 0.5 0 0.333");
        const auto* const from = &Schema::source ("additive"); const auto& library = *from;
        expect (patch::tone (patch::tones()[1].second) == library.all[(size_t) library.find ("toneA")].standard.text, "Saw is where a new sound begins");
        expect (patch::tone (patch::tones()[2].second) == library.all[(size_t) library.find ("toneB")].standard.text, "and Square is the other tone");
        juce::Random luck (7);
        for (const auto& f : patch::fills()) { const auto v = patch::fill (f, 16, luck); expect (v.size() == 16 && std::ranges::all_of (v, [] (double x) { return x >= -1 && x <= 1; }), f); }
        Settings s (library); s.set ("partials", 4.); s.set ("morph", 0.);
        const auto now = inst::harmonics (s);
        expect (now[0] > now[1] && now[3] > 0 && now[4] == 0, "What is above the count is silent");
      }
    }
  } patchTests;
}
