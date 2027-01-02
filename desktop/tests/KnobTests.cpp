/* Settings of effects that somebody turns while the song plays: that each is heard at once, although the plan is far ahead, and ends up sounding as
   if it had been so from the beginning. */
#include "../edit/Edits.h"
#include "../edit/Fields.h"
#include "../edit/Routes.h"
#include "../engine/Player.h"
#include "../engine/effects/Bleed.h"

#include <juce_core/juce_core.h>

namespace {
  using namespace daw;
  constexpr double RATE = 44100;
  constexpr int BLOCK = 512;

  /* Beats of noise and a chord, not the same on both sides, so that everything has something to do. */
  struct Made : Source {
    explicit Made (double seconds) { sides = 2; rate = RATE; length = (int64_t) (seconds * RATE); }
    void fill (float* const* to, int64_t from, int n) override {
      for (int i = 0; i < n; i++) {
        const double t = (double) (from + i) / RATE, beat = std::fmod (t, .25), low = std::sin (6.283185307 * 110 * t), high = std::sin (6.283185307 * 1760 * t), mid = std::sin (6.283185307 * 523 * t);
        const auto x = (uint32_t) ((from + i) * 2654435761u); const double noise = ((x ^ (x >> 15)) % 20000) / 10000. - 1;
        to[0][i] = (float) (.25 * low + .15 * mid + .05 * high + .3 * noise * std::exp (-beat * 30));
        if (to[1]) to[1][i] = (float) (.25 * low - .1 * mid + .08 * high + .2 * noise * std::exp (-beat * 20));
      }
    }
  };

  struct KnobTests : juce::UnitTest {
    KnobTests() : juce::UnitTest ("Knobs", "engine") {}

    static std::shared_ptr<Project> song (const edit::Fx& fx) {
      edit::Song s;
      for (const char* name : { "One", "Two" }) { const auto id = addTrack (s, "audio", name); auto& t = *s.edit (id); edit::Clip k; k.id = edit::newId(); k.fileId = "x"; k.sound = true; k.length = 8; t.clips.push_back (k); t.effects.clear(); if (s.tracks.size() == 1) t.effects.push_back (fx); }
      s.edit (s.tracks[1]->id)->strip.volume = -40;
      if (fx.type == "debleed") s.edit (s.tracks[0]->id)->effects[0].data.edit()["key"] = s.tracks[1]->id;
      return std::make_shared<Project> (Project::from (s.json()));
    }
    /* A De-Bleed does nothing before it has learned: here that the other track comes half as loud, and two milliseconds later. */
    static void teach (edit::Fx& fx) {
      std::vector<uint8_t> bytes (8192 * 2); bytes[(882 + 88) * 2] = 0xff; bytes[(882 + 88) * 2 + 1] = 0x7f;
      const auto flat = [] (double v) { auto a = Json::array(); for (int i = 0; i < daw::fx::BLEED_BANDS; i++) a.push_back (v); return a; };
      fx.data.edit()["learned"] = Json { { "rate", RATE }, { "refs", 1 }, { "sides", 1 }, { "first", flat (-6) }, { "left", flat (-16) }, { "fall", 10 }, { "clean", 5 }, { "level", -6 }, { "arrive", 88 / RATE }, { "high", .5 }, { "data", juce::Base64::toBase64 (bytes.data(), bytes.size()).toStdString() } };
    }
    static Effect turned (const edit::Fx& fx, const std::string& key = {}) { Json d = *fx.data; if (! key.empty()) d["key"] = key; d["id"] = fx.id; d["type"] = fx.type; d["on"] = fx.on; return Effect::from (d); }

    struct Take { std::vector<float> l, r; };
    /* Plays on for some blocks, with the plan a second ahead as in the player. */
    static void play (Show& s, int blocks, Take& to) {
      const auto quanta = (BLOCK + audio::QUANTUM - 1) / audio::QUANTUM * audio::QUANTUM;
      for (int i = 0; i < blocks; i++) {
        s.hurry (0);
        while (s.ready() - s.made() < (int64_t) RATE) { s.hurry (0); s.plan(); }
        s.process (quanta);
        const auto& m = s.graph.mix();
        for (int k = 0; k < quanta; k++) { to.l.push_back (m.silent ? 0 : m.l[(size_t) k]); to.r.push_back (m.silent ? 0 : m.r[(size_t) k]); }
      }
    }
    /* How loud a stretch is, and how loud the difference of two is, in decibels. */
    static double loud (const Take& a, const Take* b, size_t from, size_t to) {
      double sum = 1e-20;
      for (size_t i = from; i < std::min (to, a.l.size()); i++) { const double x = a.l[i] - (b ? b->l[i] : 0), y = a.r[i] - (b ? b->r[i] : 0); sum += x * x + y * y; }
      return 10 * std::log10 (sum / 2 / (double) (to - from));
    }

    /* The same through the player, which goes on playing. */
    void live (const SoundMap& sounds) {
      beginTest ("The player takes a knob while it plays, and while it does not");
      Player player; player.prepare (RATE, BLOCK);
      std::vector<float> l (BLOCK), r (BLOCK);
      const auto run = [&] (double seconds) { // how loud the end of it is
        double sum = 0; int n = 0;
        const int blocks = (int) (seconds * RATE / BLOCK), last = std::max (0, blocks - (int) (.1 * RATE / BLOCK) - 1);
        for (int i = 0; i < blocks; i++) {
          for (int k = 0; k < 5000 && player.planned() < .1; k++) juce::Thread::sleep (1);
          player.process (l.data(), r.data(), BLOCK);
          juce::Thread::sleep (3);
          if (i >= last) { for (float v : l) sum += v * v; n += BLOCK; }
        }
        return 10 * std::log10 (sum / std::max (1, n) + 1e-12);
      };
      /* Plays until it is as loud as that. How soon depends on the computer, which may have other things to do. */
      const auto becomes = [&] (double level, double most, const char* what) { double now = 0; for (int i = 0; i < 40; i++) if (now = run (.15); std::abs (now - level) < most) return; expectWithinAbsoluteError (now, level, most, what); };
      const auto ready = [&] { for (int i = 0; i < 2000 && ! player.ready(); i++) juce::Thread::sleep (1); };
      auto fx = edit::freshEffect ("gain");
      auto now = std::make_shared<edit::Song>();
      { const auto t = addTrack (*now, "audio", "One"); auto& x = *now->edit (t); edit::Clip k; k.id = "k"; k.fileId = "x"; k.sound = true; k.length = 8; x.clips.push_back (k); x.effects = { fx, edit::freshEffect ("phase") }; }
      const auto strip = now->tracks[0]->id;
      const auto maker = [&] { return [json = now->json()] { return std::make_shared<const Project> (Project::from (json)); }; };
      const auto set = [&] (size_t which, const char* field, Json v) { auto& e = now->edit (strip)->effects[which]; edit::setField (e.type, e.data.edit(), field, v); player.tweak ({ { strip, turned (e) } }, maker()); };
      player.open (std::make_shared<Project> (Project::from (now->json())), sounds);
      ready(); player.play();
      const double usual = run (.6);
      set (0, "gain", -24); becomes (usual - 24, 3, "the gain");
      set (0, "gain", 0); set (1, "mono", 300); // the second takes another show, since it makes the sound late
      becomes (usual, 3, "as before");
      set (0, "gain", -12); for (int i = 0; i < 12; i++) { set (1, "rotate", 10 + i); run (.05); }
      ready(); becomes (usual - 12, 3, "one knob after the other"); expect (player.playing());
      player.stop(); run (.1); set (0, "gain", -30); juce::Thread::sleep (40); player.seek (.5); ready(); player.play();
      becomes (usual - 30, 3.5, "after a stop");
      expectEquals (player.gaps(), 0);
    }

    void runTest() override {
      const auto one = juce::SystemStats::getEnvironmentVariable ("DAW_ONLY", {});
      const SoundMap sounds { { "x", std::make_shared<Sound> (std::make_unique<Made> (8)) } };
      if (one.isEmpty() || one == "knobs" || one == "live") live (sounds);
      const juce::StringArray waves { "phaser", "flanger", "chorus", "ring", "rotary" }; // where their waves are depends on all that came before
      for (const auto& [type, called] : edit::effectKinds()) {
        if (one.isNotEmpty() && one != "knobs" && one != juce::String (type)) continue;
        beginTest (juce::String (called) + ": every knob is heard at once");
        const bool echoes = type == "delay" || type == "reverb" || type == "space"; // what came before is heard for long
        auto base = edit::freshEffect (type);
        if (const auto& all = edit::presetsOf (type); all.size() > 1) edit::usePreset (base, all[1], false);
        if (type == "debleed") teach (base);
        for (const auto& f : edit::fieldsOf (type, *base.data)) {
          if (f.heeds) continue;
          std::vector<Json> goals;
          const auto had = edit::valueOf (type, *base.data, f.id);
          if (f.options.empty()) goals.push_back (f.dial.value (f.dial.position (had.get<double>()) > .5 ? .2 : .8)); else for (const auto& o : f.options) if (o.value != had) goals.push_back (o.value);
          for (const auto& goal : goals) {
            const auto what = juce::String (type + " " + f.id + " " + goal.dump());
            auto next = base;
            edit::setField (type, next.data.edit(), f.id, goal);
            const auto before = song (base), after = song (next);
            Show a (*before, sounds, RATE, BLOCK), b (*after, sounds, RATE, BLOCK), old (*before, sounds, RATE, BLOCK);
            Take x, y, z;
            play (a, 60, x); play (b, 60, y); play (old, 60, z);
            const bool live = a.turn ({ before->channels[0].id, turned (next, before->channels[0].effects[0].key) });
            const bool another = after->channels[0].effects[0].latency (RATE) != before->channels[0].effects[0].latency (RATE);
            expect (live != another, what + (live ? " should take another show" : " should not take another show"));
            if (! live) continue;
            const int more = echoes ? 560 : 260;
            play (a, more, x); play (b, more, y); play (old, more, z);
            const size_t at = 60 * BLOCK, end = x.l.size(), late = end - 60 * BLOCK;
            const double level = loud (y, nullptr, late, end), off = loud (x, &y, late, end), change = loud (z, &y, late, end), soon = loud (x, &z, at, at + (size_t) ((echoes ? .8 : .3) * RATE));
            if (waves.contains (juce::String (type)) || f.id == "freeze") expect (std::abs (loud (x, nullptr, late, end) - level) < 4, what + ": " + juce::String (loud (x, nullptr, late, end)) + " and not " + juce::String (level));
            else expect (off < level - 40 || off < -90, what + ": off by " + juce::String (off, 1) + " at " + juce::String (level, 1));
            if (change > level - 30) expect (soon > level - 60, what + " is not heard soon: " + juce::String (soon, 1));
          }
        }
      }
    }
  } knobTests;
}
