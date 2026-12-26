/* Renders the made-up projects of shared/test-projects.js and compares them with what Chrome made of them, sample by sample. The
   references come from `node desktop/reference/record.js engine`. */
#include "../engine/ProjectFile.h"
#include "../engine/Render.h"

namespace {
  using namespace daw;

  struct Clip { std::vector<float> sides[2]; double rate = 0; };
  Clip load (const juce::File& f) {
    juce::WavAudioFormat wav;
    const std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (f.createInputStream().release(), true));
    Clip c;
    if (! r) return c;
    c.rate = r->sampleRate;
    for (auto& s : c.sides) s.resize ((size_t) r->lengthInSamples);
    float* const to[2] { c.sides[0].data(), c.sides[1].data() };
    r->read (to, 2, 0, (int) r->lengthInSamples);
    return c;
  }
  juce::File folder() { return juce::File (juce::SystemStats::getEnvironmentVariable ("DAW_REFERENCE", DAW_REFERENCE)).getChildFile ("engine"); }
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
        try { for (const auto& r : t["renders"]) compare (place, from, r); }
        catch (const std::exception& e) { expect (false, e.what()); }
      }
    }

  private:
    int number = 0;
    void compare (const juce::File& place, const juce::File& from, const Json& r) {
      ProjectFile file (from);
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
}
