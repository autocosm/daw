/* Finished files: how loud a mix becomes, compared with the Chrome version (desktop/reference/edits.js), and what an export leaves behind. */
#include "../edit/Export.h"
#include "../edit/Routes.h"
#include "../engine/Loudness.h"
#include "../engine/Mp3Writer.h"
#include "../engine/Render.h"
#include "DeskSet.h"

#include <cmath>
#include <numbers>

namespace {
  using namespace deskset;

  struct ExportTests : juce::UnitTest {
    ExportTests() : juce::UnitTest ("Export", "edit") {}
    void near (double a, double b, double most, const juce::String& what = {}) { expectWithinAbsoluteError (a, b, most, what); }
    static bool go (double, const std::string&) { return true; }
    static juce::String str (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
    static Mix read (const juce::File& f) {
      const auto s = openFile (f, { false, f.getSiblingFile (".unpacked") });
      Mix m { std::vector<float> ((size_t) s->length), std::vector<float> ((size_t) s->length), s->rate };
      float* const into[2] { m.l.data(), m.r.data() };
      s->read (into, 0, (int) s->length);
      return m;
    }
    static double apart (const Mix& a, const Mix& b) { double most = a.l.size() == b.l.size() ? 0 : 1e9; for (size_t i = 0; i < std::min (a.l.size(), b.l.size()); i++) most = std::max ({ most, (double) std::abs (a.l[i] - b.l[i]), (double) std::abs (a.r[i] - b.r[i]) }); return most; }
    void refused (const std::function<void()>& f, const std::string& says) { try { f(); expect (false, "nothing was said"); } catch (const std::runtime_error& e) { expect (str (e.what()).contains (str (says)), str (e.what())); } }

    void loud() {
      const auto text = juce::File (DAW_TESTS).getChildFile ("edits.json").loadFileAsString();
      const auto all = Json::parse (text.toStdString());
      for (const auto& c : all["loud"]) {
        const double rate = c["rate"], tone = c["tone"], hits = c["hits"], goal = c["goal"];
        beginTest ("As loud as in Chrome: " + juce::String (c["lufs"].get<double>(), 1) + " to " + juce::String (goal) + " LUFS");
        const auto n = (size_t) (rate * c["seconds"].get<double>());
        Mix m { std::vector<float> (n), std::vector<float> (n), rate };
        for (size_t i = 0; i < n; i++) {
          const double t = (double) i / rate, hit = hits * std::exp (-40 * std::fmod (t, .5)) * std::sin (2 * std::numbers::pi * 1900 * t), quiet = std::fmod (t, 4) < 3 ? 1 : .05;
          m.l[i] = (float) (quiet * (tone * std::sin (2 * std::numbers::pi * 110 * t) + hit)); m.r[i] = (float) (quiet * (tone * std::sin (2 * std::numbers::pi * 165 * t) - .5 * hit));
        }
        near (loudness (m), c["lufs"], 1e-6, "loudness"); near (truePeak (m), c["peak"], 1e-6, "peak");
        const auto done = master (m, goal);
        const auto& want = c["master"];
        near (done.lufs, want["lufs"], 1e-5, "after"); near (done.peak, want["peak"], 1e-5, "peak after"); near (done.limited, want["limited"], 1e-4, "limited"); expect (done.isShort == want["short"].get<bool>());
        for (const auto& s : c["some"]) { const auto at = s[0].get<size_t>(); near (m.l[at], s[1], 1e-5, "left at " + juce::String (at)); near (m.r[at], s[2], 1e-5, "right at " + juce::String (at)); }
      }
    }

    void mp3 (const juce::File& at) {
      beginTest ("An MP3 begins and ends where it should, and sounds the same");
      for (const auto& [rate, kbps] : { std::pair { 44100., 320 }, { 48000., 320 }, { 44100., 128 } }) {
        const auto f = at.getChildFile ("x.mp3");
        Mix m { std::vector<float> (50000), std::vector<float> (50000), rate };
        for (size_t i = 0; i < m.l.size(); i++) { m.l[i] = (float) (.4 * std::sin (2 * std::numbers::pi * 440 * (double) i / rate)); m.r[i] = (float) (.2 * std::sin (2 * std::numbers::pi * 1000 * (double) i / rate)); }
        { Mp3Writer w (f, rate, kbps); for (int i = 0; i < 50000; i += 777) w.write (m.l.data() + i, m.r.data() + i, std::min (777, 50000 - i)); w.close(); }
        const auto back = read (f);
        expectEquals ((int) back.l.size(), 50000); expectEquals (back.rate, rate);
        near ((double) f.getSize(), 50000 / rate * kbps * 125, 3500, "size");
        double off = 0; for (size_t i = 3000; i < 47000 && i < back.l.size(); i++) off = std::max ({ off, (double) std::abs (back.l[i] - m.l[i]), (double) std::abs (back.r[i] - m.r[i]) });
        expect (off < (kbps == 320 ? .004 : .03), "off by " + juce::String (off));
      }
    }

    void files (const juce::File& at) {
      Set x (at.getChildFile ("data"));
      tone (at.getChildFile ("a.wav"), 2, 300, 2, 44100); tone (at.getChildFile ("b.wav"), 2, 500, 1);
      block (x.desk, at.getChildFile ("a.wav"), "A"); block (x.desk, at.getChildFile ("b.wav"), "B");
      x.settle();
      const auto to = at.getChildFile ("Exports");
      const auto make = [&] (ExportPlan p, const std::string& called = "Mix") { return Export (x.desk.song(), x.desk.pool, p, to, called).run (go); };
      const auto rendered = [&] (double rate = 44100) { RenderOptions o; o.rate = rate; Mix out; SoundMap sounds; for (const auto& id : soundsOf (x.desk.song())) sounds[id] = std::make_shared<Sound> (atRate (x.desk.pool.opener (id)(), rate)); render (Project::from (x.desk.song().json()), sounds, o, [&] (int, const float* l, const float* r, int n) { out.l.insert (out.l.end(), l, l + n); out.r.insert (out.r.end(), r, r + n); }); return out; };

      beginTest ("A WAV of the mix is what the engine makes");
      auto done = make ({ .bits = 32 });
      expectEquals (done.file.getFileName(), juce::String ("Mix.wav")); expect (str (done.saved) == "Saved Mix.wav." && str (done.note).startsWith ("Its peak is "), str (done.note));
      near (apart (read (done.file), rendered()), 0, 1e-9);
      done = make ({ .bits = 24 }); expectEquals (done.file.getFileName(), juce::String ("Mix 2.wav"), "nothing is written over"); near (apart (read (done.file), rendered()), 0, 2e-7);
      near (apart (read (make ({ .bits = 16, .rate = 48000 }).file), rendered (48000)), 0, 7e-5);

      beginTest ("Only the loop, and at a loudness");
      x.desk.change ([] (Song& s) { s.loop = { .25, .75, false }; });
      done = make ({ .loop = true, .level = "stream" }, "Loop");
      expectEquals ((int) read (done.file).l.size(), 22050); near (loudness (read (done.file)), -14, .05); expect (str (done.note).startsWith (str ("Its loudness is \u221214.0 LUFS and its peak ")), str (done.note));

      beginTest ("A file for each bus");
      refused ([&] { make ({ .each = true }); }, "no buses yet");
      std::string bus;
      x.desk.change ([&] (Song& s) { bus = addBus (s, { s.tracks[0]->id }); s.edit (bus)->name = "A / B"; });
      same (aboutParts (x.desk.song()), "2 files: A / B and Not on a bus. They keep the levels of the mix and start together. The master\u2019s effects are left out, so played together they add up to the mix.");
      done = make ({ .each = true, .bits = 32 }, "Song");
      expectEquals (done.file.getFileName(), juce::String ("Song buses")); same (done.saved, "Saved 2 files in Song buses."); same (done.note, "They are A / B and Not on a bus.");
      const auto one = done.file.getChildFile ("Song - A - B.wav"), rest = done.file.getChildFile ("Song - Not on a bus.wav");
      expect (one.existsAsFile() && rest.existsAsFile() && done.file.getNumberOfChildFiles (juce::File::findFiles) == 2);
      auto sum = read (one); const auto other = read (rest);
      expectEquals (sum.l.size(), other.l.size());
      for (size_t i = 0; i < sum.l.size(); i++) { sum.l[i] += other.l[i]; sum.r[i] += other.r[i]; }
      auto mix = rendered(); mix.l.resize (40000); mix.r.resize (40000); sum.l.resize (40000); sum.r.resize (40000);
      near (apart (sum, mix), 0, 1e-6);
      x.desk.change ([&] (Song& s) { s.edit (bus)->strip.mute = true; });
      done = make ({ .each = true, .mp3 = true, .kbps = 128 }, "Song");
      expectEquals (done.file.getFileName(), juce::String ("Song buses 2")); same (done.note, "It holds Not on a bus. A / B is silent and left out."); expect (done.file.getChildFile ("Song - Not on a bus.mp3").existsAsFile() && done.file.getNumberOfChildFiles (juce::File::findFiles) == 1);

      beginTest ("Nothing is left behind when nothing comes of it");
      const int before = to.getNumberOfChildFiles (juce::File::findFilesAndDirectories);
      for (const bool each : { false, true }) refused ([&] { Export (x.desk.song(), x.desk.pool, { .each = each }, to, "Stopped").run ([] (double p, const std::string&) { return p < .2; }); }, "Stopped");
      x.desk.change ([&] (Song& s) { for (const auto& t : s.tracks) s.edit (t->id)->strip.mute = true; });
      for (const bool each : { false, true }) refused ([&] { make ({ .each = each }); }, "silent, so there is nothing to export");
      expectEquals (to.getNumberOfChildFiles (juce::File::findFilesAndDirectories), before);

      beginTest ("Says which blocks it had to leave out");
      x.desk.change ([&] (Song& s) { for (const auto& t : s.tracks) s.edit (t->id)->strip.mute = false; s.edit (s.tracks[0]->id)->clips[0].fileId = "gone"; });
      expect (str (make ({}).note).endsWith (" 1 block was left out because the audio file is missing."));
    }
    void same (const std::string& a, const std::string& b) { expectEquals (str (a), str (b)); }

    void runTest() override { const Room room; loud(); mp3 (room.at); files (room.at); }
  };
  ExportTests exportTests;
}
