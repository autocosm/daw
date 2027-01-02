/* How De-Bleed learns from two tracks: what it finds, what it says, and when it lets go. */
#include "../edit/Fields.h"
#include "../edit/Learn.h"
#include "../edit/Routes.h"
#include "../engine/Render.h"
#include "../engine/effects/Bleed.h"
#include "DeskSet.h"

namespace {
  using namespace deskset;

  struct LearnTests : juce::UnitTest {
    LearnTests() : juce::UnitTest ("Learning", "edit") {}

    static void file (const juce::File& f, const std::vector<float>& x, double rate) {
      f.getParentDirectory().createDirectory();
      std::unique_ptr<juce::OutputStream> out = f.createOutputStream();
      const auto w = juce::WavAudioFormat().createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (1).withBitsPerSample (24));
      const float* p[] { x.data() };
      w->writeFromFloatArrays (p, 1, (int) x.size());
    }
    static void wait (Set& x, Learner& l) { for (int i = 0; i < 12000 && l.busy(); i++) { x.desk.tick(); l.tick(); juce::Thread::sleep (5); } x.settle(); }
    static double loud (Set& x, double from, double to) {
      SoundMap sounds;
      for (const auto& id : soundsOf (x.desk.song())) if (const auto open = x.desk.pool.opener (id)) sounds[id] = std::make_shared<Sound> (atRate (open(), 44100));
      RenderOptions o; o.from = from; o.to = to; double sum = 0;
      render (Project::from (x.desk.song().json()), sounds, o, [&] (int, const float* l, const float*, int n) { for (int i = 0; i < n; i++) sum += (double) l[i] * l[i]; });
      return 10 * std::log10 (sum + 1e-20);
    }

    void runTest() override { try { lessons(); } catch (const std::exception& e) { expect (false, e.what()); } }

    void lessons() {
      beginTest ("De-Bleed learns how another track arrives");
      const Room room;
      Set x (room.at.getChildFile ("data"));
      Learner l (x.desk);
      constexpr double rate = 44100; constexpr size_t n = (size_t) (rate * 8), LATE = 300;
      // hits, and a voice that picks them up with a pause of its own
      juce::Random dice (5);
      std::vector<float> hits (n), voice (n);
      for (size_t i = 0; i < n; i++) { const double t = (double) i / rate; hits[i] = (float) ((dice.nextDouble() - .5) * std::exp (-std::fmod (t, .25) * 14)); }
      for (size_t i = 0; i < n; i++) { const double t = (double) i / rate; const bool sings = std::fmod (t, 2) > 1; voice[i] = (sings ? .2f * (float) std::sin (t * 2 * juce::MathConstants<double>::pi * 220) : 0) + (i >= LATE ? .4f * hits[i - LATE] : 0); }
      file (room.at.getChildFile ("voice.wav"), voice, rate); file (room.at.getChildFile ("hits.wav"), hits, rate);
      x.desk.create ({ "Two mics", 120, 4, 4, {} }); x.settle();
      block (x.desk, room.at.getChildFile ("voice.wav"), "voice"); block (x.desk, room.at.getChildFile ("hits.wav"), "hits"); x.settle();
      const auto& song = x.desk.song();
      const auto mic = song.tracks[song.tracks.size() - 2]->id, other = song.tracks.back()->id;
      std::string id;
      x.desk.change ([&] (Song& s) { for (const auto& t : { mic, other }) s.edit (t)->clips[0].length = 8; s.edit (other)->strip.volume = -60; s.edit (mic)->strip.solo = true; id = addEffect (s, mic, "debleed"); });
      const auto now = [&] { return effectOf (x.desk.song(), mic, id); };
      const auto set = [&] (const std::string& f, const Json& v) { x.desk.change ([&] (Song& s) { setField ("debleed", effectOf (s, mic, id)->data.edit(), f, v); }); };

      l.press (mic, id);
      expect (! l.busy() && x.last().starts_with ("Choose the other"), "It learns without another track");
      set ("key", other);
      const double before = loud (x, .5, .9);
      l.press (mic, id);
      expect (l.busy() && l.making (id).has_value() && ! l.making ("x"));
      wait (x, l);
      expect (hasLearned (*now()), "It has learned nothing: " + juce::String (x.last()));
      if (! hasLearned (*now())) return;
      const auto b = *fx::Bleed::of (*now()->data);
      expect (x.last().starts_with ("Learned from"), x.last());
      expect (b.high > 0 && b.fall > 15, "It finds no way to cancel it: " + juce::String (b.fall));
      const auto f = fx::bleedFilter (b, rate);
      size_t top = 0; const auto& way = f.sides[0][0];
      for (size_t i = 0; i < way.size(); i++) if (std::abs (way[i]) > std::abs (way[top])) top = i;
      expectWithinAbsoluteError (b.arrive * rate, (double) LATE, 1.5, "It arrives at another time");
      expectWithinAbsoluteError ((double) top - f.pre, (double) LATE, 1.5, "The filter is late");
      expectWithinAbsoluteError ((double) way[top], .4, .03, "It is as loud as something else");
      expect (loud (x, .5, .9) < before - 15, "It does not go away: " + juce::String (before) + " before, " + juce::String (loud (x, .5, .9)) + " now");

      x.desk.undo(); expect (! hasLearned (*now()), "Undo does not take it back"); x.desk.redo(); expect (hasLearned (*now()));
      set ("duck", 3); expect (hasLearned (*now()), "A setting makes it forget");
      set ("key", other); expect (hasLearned (*now()), "The same track makes it forget");

      beginTest ("It forgets and stops when another track is chosen");
      l.press (mic, id); l.press (mic, id);
      expect (! l.busy(), "It can't be stopped"); wait (x, l); expect (hasLearned (*now()));
      l.press (mic, id); set ("key", ""); l.tick();
      expect (! l.busy(), "It goes on without its track"); expect (! now()->data->contains ("learned"), "It remembers the wrong track");
      set ("key", other); l.press (mic, id); x.desk.change ([&] (Song& s) { removeEffect (s, mic, id); }); l.tick();
      expect (! l.busy(), "It goes on without the effect"); x.desk.undo();

      beginTest ("It learns from the loop, and says when there is nothing to hear");
      x.desk.change ([&] (Song& s) { s.loop = { 20, 24, true }; });
      l.press (mic, id); wait (x, l); expect (! hasLearned (*now()) && x.last().find ("in the loop") != std::string::npos, x.last());
      x.desk.change ([&] (Song& s) { s.loop.on = false; s.edit (other)->clips[0].start = 30; });
      l.press (mic, id); wait (x, l); expect (! hasLearned (*now()) && x.last().find ("too little sound") != std::string::npos, x.last());

      beginTest ("On a bus it learns from the whole song");
      x.desk.change ([&] (Song& s) { s.edit (other)->clips[0].start = 0; const auto bus = addBus (s, { mic }); moveEffect (s, mic, id, bus, 0); });
      const auto bus = x.desk.song().track (mic)->to;
      l.press (bus, id); wait (x, l);
      const auto* e = effectOf (x.desk.song(), bus, id);
      expect (e && hasLearned (*e), "It learns nothing there: " + juce::String (x.last()));
    }
  };
  LearnTests learnTests;
}
