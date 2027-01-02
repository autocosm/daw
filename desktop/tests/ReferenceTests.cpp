/* Renders the made-up projects of shared/test-projects.js and compares them with what Chrome made of them, sample by sample. The
   references come from `node desktop/reference/record.js engine`. */
#include "../engine/Catalog.h"
#include "../edit/Song.h"
#include "../engine/ProjectFile.h"
#include "../engine/Render.h"
#include "../engine/instruments/Dls.h"
#include "../engine/instruments/Recordings.h"

#include <thread>

namespace {
  using namespace daw;

  struct Clip { std::vector<float> sides[2]; double rate = 0; };
  Clip load (const juce::File& f) {
    juce::WavAudioFormat wav;
    Clip c;
    if (! f.existsAsFile()) return c;
    const std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (f.createInputStream().release(), true));
    if (! r) return c;
    c.rate = r->sampleRate;
    for (auto& s : c.sides) s.resize ((size_t) r->lengthInSamples);
    float* const to[2] { c.sides[0].data(), c.sides[1].data() };
    r->read (to, 2, 0, (int) r->lengthInSamples);
    return c;
  }
  juce::File made() { return juce::File (juce::SystemStats::getEnvironmentVariable ("DAW_REFERENCE", DAW_REFERENCE)); }
  juce::File folder() { return made().getChildFile ("engine"); }
  juce::String dB (double x) { return x > 0 ? juce::String (20 * std::log10 (x), 1) + " dB" : juce::String ("nothing"); }

  class ReferenceTests : public juce::UnitTest {
  public:
    ReferenceTests() : juce::UnitTest ("Same as Chrome", "reference") {}
    void runTest() override {
      const auto list = folder().getChildFile ("tests.json");
      if (! list.existsAsFile()) { beginTest ("References"); expect (false, "There are no references. Make them with: node desktop/reference/record.js engine"); return; }
      const auto tests = Json::parse (list.loadFileAsString().toStdString());
      const auto only = juce::SystemStats::getEnvironmentVariable ("DAW_ONLY", {}).toStdString();
      for (const auto& t : tests) {
        const auto title = t["name"].get<std::string>();
        if (title.find (only) == std::string::npos) continue;
        const auto place = folder().getChildFile (juce::String (title));
        beginTest (title);
        // every other one from its zip, the rest from their folder
        const auto from = place.getChildFile (++number % 2 ? "project" : "project.zip");
        try {
          if (const auto bank = place.getChildFile ("bank.dls"); bank.existsAsFile()) inst::DlsBank::use (inst::DlsBank::open (bank));
          for (const auto& r : t["renders"]) compare (place, from, r);
        } catch (const std::exception& e) { expect (false, e.what()); }
        inst::DlsBank::use (nullptr);
      }
    }

  private:
    int number = 0;
    void compare (const juce::File& place, const juce::File& from, const Json& r) {
      ProjectFile file (from);
      file.project = Project::from (edit::Song::from (file.index["project"]).json()); // by way of what is edited, which must not change a thing
      RenderOptions o;
      o.likeChrome = true; o.rate = r["rate"]; o.from = r["from"]; o.effects = r.value ("effects", false);
      if (r["to"].is_number()) o.to = r["to"].get<double>();
      if (r.contains ("buses")) o.parts = r["buses"].get<std::vector<std::string>>();
      const auto sounds = file.sounds (o.rate, true);
      std::vector<Clip> ours (std::max<size_t> (1, o.parts.size()));
      const auto done = render (file.project, sounds, o, [&] (int part, const float* a, const float* b, int n) {
        ours[(size_t) part].sides[0].insert (ours[(size_t) part].sides[0].end(), a, a + n);
        ours[(size_t) part].sides[1].insert (ours[(size_t) part].sides[1].end(), b, b + n);
      });
      const double most = r["most"];
      for (size_t i = 0; i < ours.size(); i++) {
        const auto as = juce::String (r["as"].get<std::string>()) + (o.parts.empty() ? juce::String() : "-" + juce::String (o.parts[i]));
        const auto theirs = load (place.getChildFile (as + ".wav"));
        const auto n = theirs.sides[0].size();
        expect (n > 0, as + " has no reference");
        expectEquals ((int) ours[i].sides[0].size(), (int) n, as + " is not as long");
        const auto upto = std::min ({ n, ours[i].sides[0].size(), (size_t) std::max (0., (r.value ("upto", 1e6) - o.from) * o.rate) });
        double off = 0, sum = 0, loud = 0;
        size_t where = 0;
        for (int c = 0; c < 2; c++) for (size_t k = 0; k < upto; k++) {
          const double d = std::abs ((double) ours[i].sides[c][k] - theirs.sides[c][k]);
          sum += d * d; loud += (double) theirs.sides[c][k] * theirs.sides[c][k];
          if (d > off) { off = d; where = k; }
        }
        logMessage ("  " + as + ": off by at most " + dB (off) + (off > 0 ? " at " + juce::String ((double) where / o.rate, 4) + " s" : juce::String()) + ", on average " + dB (std::sqrt (sum / 2 / (double) std::max<size_t> (1, upto))) + ", of a sound of " + dB (std::sqrt (loud / 2 / (double) std::max<size_t> (1, upto))));
        expect (off <= most, as + " is off by " + juce::String (off, 9) + ", and " + juce::String (most, 9) + " is allowed");
        expect (std::abs (done[i].peak) < 100, "The peak is not a number");
      }
    }
  };
  ReferenceTests referenceTests;

  /* Every preset of every effect and instrument, as record.js plays them. These references are large and take minutes to make, so they are not
     part of every run: node desktop/reference/record.js effects instruments */
  class PresetTests : public juce::UnitTest {
  public:
    PresetTests() : juce::UnitTest ("Presets as in Chrome", "presets") {}

    struct Case { std::string type, name; juce::File file; Json channel; std::string line; double off = 0; bool found = true; };

    void runTest() override {
      const auto& all = Schema::catalog();
      const auto only = juce::SystemStats::getEnvironmentVariable ("DAW_ONLY", {}).toStdString();
      const auto signal = made().getChildFile ("signal.wav");
      std::vector<Case> cases;
      const auto add = [&] (const std::string& part, const std::string& type, int i, const std::string& title, Json channel) {
        juce::String clean = juce::String::fromUTF8 (title.c_str());
        for (const auto c : { '/', '\\', ':', '*', '?', '"', '<', '>', '|' }) clean = clean.replaceCharacter ((juce::juce_wchar) c, '-');
        const auto file = made().getChildFile (juce::String (part)).getChildFile (juce::String (type)).getChildFile (juce::String (i).paddedLeft ('0', 3) + " " + clean + ".wav");
        channel["id"] = "a"; channel["strip"] = all.at ("strip").at ("defaults");
        if ((part + "/" + type + "/" + title).find (only) != std::string::npos) cases.push_back ({ part + "/" + type, title, file, std::move (channel), {} });
      };
      const auto note = [] (double t, double d, int key, double vel) { return Json { { "t", t }, { "d", d }, { "note", key }, { "vel", vel } }; };
      const auto phrase = [] (Json notes) { std::stable_sort (notes.begin(), notes.end(), [] (const Json& a, const Json& b) { return a["t"].get<double>() < b["t"].get<double>(); }); return Json::array ({ { { "kind", "notes" }, { "start", 0 }, { "offset", 0 }, { "length", 4 }, { "notes", std::move (notes) } } }); };
      const auto tune = phrase ({ note (0, .9, 48, 100), note (0, .9, 55, 80), note (0, .9, 64, 90), note (1, .2, 72, 96), note (1.25, .2, 76, 60), note (1.5, .2, 79, 120), note (1.75, .2, 84, 40), note (2, 1.5, 36, 110), note (2.5, .9, 67, 70) });
      Json hits = Json::array();
      for (int i = 0; i < 32; i++) {
        if (i % 4 == 0) hits.push_back (note (i * .125, .1, i % 8 ? 38 : 36, 110));
        hits.push_back (note (i * .125, .05, i % 7 == 6 ? 46 : 42, i % 2 ? 60 : 90));
        if (i > 27) hits.push_back (note (i * .125, .1, 45 + i % 3 * 2, 100));
        if (i == 0) hits.push_back (note (0, 1, 49, 90));
      }
      const auto drums = phrase (hits);

      for (const auto& [type, d] : all.at ("effects").items()) if (knowsEffect (type)) {
        int i = 0;
        for (const auto& preset : d.at ("presets")) {
          Json e { { "id", "e" }, { "type", type }, { "on", true }, { "params", preset.at ("params") } };
          if (type == "eq") { e["bands"] = d.at ("bands").at ("flat"); for (const auto& [k, band] : preset.at ("params").items()) for (const auto& [id, v] : band.items()) e["bands"][(size_t) std::atoi (k.c_str())][id] = v; }
          const Json block { { "id", "k" }, { "kind", "audio" }, { "fileId", "signal" }, { "start", 0 }, { "offset", 0 }, { "length", 3 } };
          add ("effects", type, i++, preset.at ("name"), { { "type", "audio" }, { "clips", Json::array ({ block }) }, { "effects", Json::array ({ e }) }, { "sources", { { "audio", { { "params", { { "level", 1 } } } } } } } });
        }
      }
      for (const auto& [type, d] : all.at ("sources").items()) if (type != "drums" && knowsSource (type)) {
        int i = 0;
        for (const auto& preset : d.at ("presets")) {
          Json p = Json::object(); // a saved sound has all settings: what is missing keeps the value of the first preset
          for (const auto& x : d.at ("settings")) p[x.at ("id").get<std::string>()] = x.at ("def");
          p.update (preset.at ("params"));
          Json source { { "params", p } };
          if (type == "midi") source = { { "parts", Json::array ({ { { "id", "p" }, { "params", p } } }) } };
          if (type == "audio") source["fileId"] = "signal";
          add ("instruments", type, i++, preset.at ("name"), { { "type", type }, { "clips", p.contains ("program") && p["program"] == 128 ? drums : tune }, { "effects", Json::array() }, { "sources", { { type, source } } } });
        }
      }
      int kit = 0;
      for (const auto& [title, pads] : all.at ("sources").at ("drums").at ("kits").items()) {
        Json list = pads;
        int n = 0;
        for (auto& x : list) x["id"] = "d" + std::to_string (n++);
        add ("instruments", "drums", kit++, title, { { "type", "drums" }, { "clips", drums }, { "effects", Json::array() }, { "sources", { { "drums", { { "pads", list } } } } } });
      }

      const SoundMap sounds { { "signal", std::make_shared<Sound> (atRate (openFile (signal, { true, {} }), 44100)) } };
      inst::Recordings::use (std::make_shared<const inst::Recordings> (made().getChildFile ("samples"))); // made up by record.js
      std::atomic<size_t> next { 0 };
      const auto work = [&] {
        for (size_t i; (i = next++) < cases.size(); ) {
          auto& x = cases[i];
          const auto theirs = load (x.file);
          if (theirs.sides[0].empty()) { x.found = false; continue; }
          const auto project = Project::from ({ { "version", Project::VERSION }, { "volume", 1 }, { "bpm", 120 }, { "channels", Json::array ({ x.channel }) } });
          RenderOptions o;
          o.likeChrome = true; o.to = 5; o.threads = 1;
          /* When a sound ends, Chrome cuts off what a bend still holds. Ours lets it ring out, so Saturation is compared up to shortly before that. */
          const size_t until = x.type == "effects/saturation" ? (size_t) (2.98 * 44100) : SIZE_MAX;
          double most = 0, sum = 0, loud = 0;
          size_t at = 0, where = 0;
          const auto began = juce::Time::getMillisecondCounterHiRes();
          render (project, sounds, o, [&] (int, const float* l, const float* r, int n) {
            for (int c = 0; c < 2; c++) for (int k = 0; k < n && at + (size_t) k < std::min (until, theirs.sides[c].size()); k++) {
              const double y = theirs.sides[c][at + (size_t) k], d = std::abs ((double) (c ? r : l)[k] - y);
              sum += d * d; loud += y * y;
              if (d > most) { most = d; where = at + (size_t) k; }
            }
            at += (size_t) n;
          });
          x.off = std::sqrt (sum / std::max (loud, 1e-12));
          x.line = ("  " + juce::String (x.type + " ").paddedRight (' ', 24) + juce::String::fromUTF8 (x.name.c_str()).paddedRight (' ', 28) + "off by " + dB (x.off) + " of its own, at most " + dB (most) + " at " + juce::String ((double) where / 44100, 3) + " s, in " + juce::String (juce::Time::getMillisecondCounterHiRes() - began, 0) + " ms").toStdString();
        }
      };
      std::vector<std::thread> threads;
      for (int i = 0; i < std::max (1, juce::SystemStats::getNumCpus()); i++) threads.emplace_back (work);
      for (auto& t : threads) t.join();
      std::string type;
      for (const auto& x : cases) {
        if (x.type != type) beginTest (type = x.type);
        if (! x.found) { expect (false, x.name + " has no reference"); continue; }
        logMessage (juce::String::fromUTF8 (x.line.c_str()));
        expect (x.off < 1e-3, juce::String (x.type + ", " + x.name + " is off by ") + dB (x.off));
      }
    }
  };
  PresetTests presetTests;
}
