/* A whole day's work on the made-up songs of reference/record.js: opened, exported and compared with Chrome's export; then edited, saved and exported,
   for reference/back.js, which has Chrome open what was saved here and compares again. Only run by hand: `daw-tests songs`. */
#include "../edit/Blocks.h"
#include "../edit/Export.h"
#include "../edit/Fields.h"
#include "../edit/Learn.h"
#include "../edit/Routes.h"
#include "../engine/instruments/Recordings.h"
#include "DeskSet.h"

namespace {
  using namespace deskset;

  struct SongTests : juce::UnitTest {
    SongTests() : juce::UnitTest ("Songs", "songs") {}
    static juce::String dB (double x) { return x > 0 ? juce::String (20 * std::log10 (x), 1) + " dB" : juce::String ("nothing"); }
    void compare (const juce::File& a, const juce::File& b) {
      const auto x = openFile (a, {}), y = openFile (b, {});
      expectWithinAbsoluteError ((double) x->length, (double) y->length, .01 * x->rate, "the length"); // it ends where the echoes fall under a level, which a hair decides
      const auto n = (size_t) std::min (x->length, y->length);
      double most = 0, sum = 0, all = 0;
      std::vector<float> d[4];
      for (auto& s : d) s.resize (n);
      float *const p[2] { d[0].data(), d[1].data() }, *const q[2] { d[2].data(), d[3].data() };
      x->read (p, 0, (int) n); y->read (q, 0, (int) n);
      for (size_t c = 0; c < 2; c++) for (size_t i = 0; i < n; i++) { const double off = std::abs (d[c][i] - d[c + 2][i]); most = std::max (most, off); sum += off * off; all += d[c + 2][i] * d[c + 2][i]; }
      logMessage ("  off by at most " + dB (most) + ", on average " + dB (std::sqrt (sum / all)) + " of the song's own loudness");
      expect (sum < all * 1e-6, "They do not sound the same");
    }
    /* Some of everything that somebody does in a day. */
    void edit (Desk& d) {
      const auto after = [] (const std::string& id, const char* type, const char* field, Json v) { return [=] (Song& s) { const auto fx = addEffect (s, id, type); auto* e = effectOf (s, id, fx); setField (type, e->data.edit(), field, v); }; };
      std::string first, second;
      for (const auto& t : d.song().tracks) if (! t->clips.empty() && ! t->isFrozen()) { if (first.empty()) first = t->id; else if (second.empty()) second = t->id; }
      const double beat = d.song().beat();
      d.change ([&] (Song& s) { s.edit (first)->clips[0].start += beat; });
      d.change ([&] (Song& s) { auto& k = s.edit (second)->clips[0]; blocks::split (s, k.id, k.start + k.length / 2, 44100); });
      d.change ([&] (Song& s) { auto& k = s.edit (second)->clips.back(); blocks::setGain (k, 4); blocks::setFade (k, true, .2); blocks::setFade (k, false, .3); blocks::setBend (k, false, .5); });
      d.change ([&] (Song& s) { for (const auto& t : s.tracks) for (size_t i = 0; i < t->clips.size(); i++) if (const auto& k = t->clips[i]; ! k.sound && k.notes->size() > 1) { auto& n = s.edit (t->id)->clips[i].notes.edit(); n[0].note += 3; n[1].vel = 120; n.erase (n.begin() + 1); return; } });
      d.change (after (first, "eq", "gain", 2)); d.change (after (second, "gain", "gain", -3)); d.change (after (first, "phaser", "mix", .3)); d.change (after ({}, "compressor", "ratio", 3));
      std::string bus;
      d.change ([&] (Song& s) { bus = addBus (s, { first, second }); s.edit (bus)->strip.volume = -2; });
      d.change ([&] (Song& s) { const auto room = addEffectsBus (s, "delay", { second }); setSend (s, second, room, -6); });
      d.change ([&] (Song& s) { s.edit (second)->strip.pan = -.4; s.volume = .7; });
    }
    void runTest() override {
      const juce::File made (juce::SystemStats::getEnvironmentVariable ("DAW_REFERENCE", juce::File (DAW_TESTS).getSiblingFile ("reference/out").getFullPathName()));
      const auto home = made.getChildFile ("songs");
      inst::Recordings::use (std::make_shared<const inst::Recordings> (juce::File (juce::SystemStats::getEnvironmentVariable ("DAW_SAMPLES", made.getChildFile ("samples").getFullPathName()))));
      for (const auto* song : { "example", "band", "machine", "sloped", "drums", "spill", "plucked", "sodium", "lanterns", "tide", "snap" }) try {
        if (! juce::String (song).contains (juce::SystemStats::getEnvironmentVariable ("DAW_ONLY", {}))) continue;
        beginTest (juce::String ("The song \"") + song + "\"");
        const auto from = home.getChildFile (song);
        const Room room;
        Set x (room.at.getChildFile ("data"));
        x.desk.open (from.getChildFile ("project.zip")); x.settle();
        expect (x.wrong.empty() && x.desk.song().clips() > 0, "It is not there. Make it with: node desktop/reference/record.js songs");
        if (x.desk.song().clips() == 0) continue;
        const auto make = [&] (const juce::String& called) { const auto done = Export (x.desk.song(), x.desk.pool, { .bits = 32 }, room.at, called.toStdString()).run ([] (double, const std::string&) { return true; }); logMessage ("  " + juce::String::fromUTF8 (done.note.c_str())); return done.file; };
        compare (make ("Mix"), from.getChildFile ("mix.wav"));
        for (const auto& t : x.desk.song().tracks) for (const auto& e : t->effects) if (hasLearned (e)) { // learns the same from the same two tracks
          auto then = x.desk.song(); // Chrome learned before the song had any other effects
          for (auto& s : then.tracks) std::erase_if (s.edit().effects, [] (const auto& f) { return f.type != "debleed"; });
          const auto got = Lesson (then, t->id, e.id, x.desk.pool, 44100).run ([] (double) { return true; });
          expect (got.has_value(), "It learns nothing");
          if (! got) continue;
          const auto& was = e.data->at ("learned");
          const auto n = [&] (const char* k, double by) { const double a = was.at (k).get<double>(), b = got->at (k).get<double>(); logMessage ("  " + juce::String (k) + ": " + juce::String (b, 6) + " here, " + juce::String (a, 6) + " in Chrome"); expectWithinAbsoluteError (b, a, by); };
          n ("arrive", 1e-5); n ("fall", .2); n ("clean", .3); n ("level", .2); n ("high", .02 * was.at ("high").get<double>());
          for (const char* k : { "first", "left" }) for (size_t i = 0; i < was.at (k).size(); i++) expectWithinAbsoluteError (got->at (k)[i].get<double>(), was.at (k)[i].get<double>(), .5, juce::String (k) + " " + juce::String (i));
        }
        edit (x.desk); x.settle();
        const auto to = from.getChildFile ("edited");
        to.deleteRecursively();
        x.desk.save (to); x.settle();
        expect (x.wrong.empty() && ! x.desk.changed(), "It was not saved");
        make ("Edited").moveFileTo (from.getChildFile ("edited.wav"));
      } catch (const std::exception& e) { expect (false, e.what()); }
    }
  };
  SongTests songTests;
}
