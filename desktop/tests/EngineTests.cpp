/* What the comparison with Chrome cannot tell: several cores, live playback, long files from the disk, and files that are read and written. */
#include "../engine/effects/Ducker.h"
#include "../engine/effects/Compare.h"
#include "../engine/Catalog.h"
#include "../engine/Names.h"
#include "../engine/Player.h"
#include "../engine/ProjectFile.h"
#include "../engine/Render.h"
#include "../engine/instruments/Instrument.h"
#include "../engine/instruments/Recordings.h"

namespace {
  using namespace daw;
  constexpr double RATE = 44100;

  /* A made-up sound: a function of the side and the sample. */
  class Made : public Source {
  public:
    Made (double seconds, int howManySides, std::function<float (int, int64_t)> f, double r = RATE) : fn (std::move (f)) { sides = howManySides; rate = r; length = (int64_t) (seconds * r); }
    void fill (float* const* out, int64_t start, int n) override { reads++; for (int c = 0; c < sides; c++) for (int i = 0; i < n; i++) out[c][i] = fn (c, start + i); }
    std::function<float (int, int64_t)> fn;
    int reads = 0;
  };
  /* The same noise for the same sample, whoever asks. */
  std::function<float (int, int64_t)> noise (uint32_t seed) {
    return [seed] (int side, int64_t i) { auto x = (uint64_t) i * 2 + (uint64_t) side + ((uint64_t) seed << 40); x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9u; x = (x ^ (x >> 27)) * 0x94d049bb133111ebu; return (float) ((double) ((x ^ (x >> 31)) >> 40) / 16777216 - .5) * .2f; };
  }
  std::function<float (int, int64_t)> sine (double hz, float level = .5f, double r = RATE) { return [=] (int, int64_t i) { return level * (float) std::sin (2 * std::numbers::pi * hz * (double) i / r); }; }
  std::shared_ptr<Sound> sound (double seconds, std::function<float (int, int64_t)> f, int sides = 2) { return std::make_shared<Sound> (std::make_unique<Made> (seconds, sides, std::move (f))); }

  Json block (const std::string& file, double start, double length, double offset = 0) { return { { "id", file + std::to_string (start) }, { "kind", "audio" }, { "fileId", file }, { "start", start }, { "offset", offset }, { "length", length } }; }
  Json track (const std::string& id, Json blocks, Json more = Json::object()) {
    Json c { { "id", id }, { "name", id }, { "to", "" }, { "type", "audio" }, { "strip", { { "volume", 0 }, { "left", -1 }, { "right", 1 }, { "stereo", true } } }, { "clips", std::move (blocks) }, { "effects", Json::array() }, { "sources", { { "audio", { { "level", 1 } } } } } };
    c.update (more, true);
    return c;
  }
  Project song (Json channels, Json more = Json::object()) {
    Json p { { "version", 24 }, { "name", "Test" }, { "volume", 1 }, { "bpm", 120 }, { "channels", std::move (channels) }, { "master", { { "effects", Json::array() } } } };
    p.update (more, true);
    return Project::from (p);
  }

  struct Sides { std::vector<float> l, r; };
  Sides whole (const Project& p, const SoundMap& s, RenderOptions o = {}) {
    Sides out;
    render (p, s, o, [&] (int, const float* a, const float* b, int n) { out.l.insert (out.l.end(), a, a + n); out.r.insert (out.r.end(), b, b + n); });
    return out;
  }

  /* A sound card that asks for sound as fast as `speed` times real time, or as fast as it can. */
  struct Card {
    explicit Card (Player& p, int blockSize = 256) : player (p), size (blockSize) {}
    Player& player; const int size;
    Sides heard;
    void run (double seconds, double speed = 0) {
      const auto start = juce::Time::getMillisecondCounterHiRes();
      const auto from = heard.l.size();
      std::vector<float> a ((size_t) size), b ((size_t) size);
      for (int64_t left = (int64_t) (seconds * RATE), done = 0; left > 0; left -= size, done += size) {
        for (int i = 0; i < 5000 && player.planned() < size / RATE + .01; i++) juce::Thread::sleep (1); // the planner and the disk think that this is a real card
        player.process (a.data(), b.data(), size);
        heard.l.insert (heard.l.end(), a.begin(), a.end()); heard.r.insert (heard.r.end(), b.begin(), b.end());
        if (speed > 0) if (const double early = start + (double) done / RATE * 1000 / speed - juce::Time::getMillisecondCounterHiRes(); early > 1) juce::Thread::sleep ((int) early);
      }
      last = from;
    }
    size_t last = 0; // where the last run began
    /* Waits until the disk has what comes first, as the first blocks after Play are silent until then. */
    size_t begin() { for (int i = 0; i < 2000; i++) { run (size / RATE); for (size_t k = last; k < heard.l.size(); k++) if (heard.l[k] != 0 || heard.r[k] != 0) return k; juce::Thread::sleep (1); } return heard.l.size(); }
  };

  class EngineTests : public juce::UnitTest {
  public:
    EngineTests() : juce::UnitTest ("Engine", "engine") {}

    void runTest() override {
      const auto only = juce::SystemStats::getEnvironmentVariable ("DAW_ONLY", {});
      const auto run = [&] (const char* which, void (EngineTests::*test)()) { if (only.isEmpty() || only == which) (this->*test)(); };
      recordings();
#define RUN(x) run (#x, &EngineTests::x)
      RUN (rooms); RUN (cores); RUN (live); RUN (instruments); RUN (loops); RUN (moves); RUN (steering); RUN (looking); RUN (goesOn); RUN (byHand); RUN (metronome); RUN (disk); RUN (rates); RUN (packed); RUN (writing); RUN (saving); RUN (older); RUN (broken); RUN (strange); RUN (demos);
#undef RUN
      inst::Recordings::use (std::make_shared<const inst::Recordings> (juce::File())); samples.deleteRecursively();
    }

  private:
    /* How far two sounds are apart, from a place in each. */
    static float apart (const std::vector<float>& a, size_t i, const std::vector<float>& b, size_t k, size_t n) {
      float most = 0;
      for (size_t x = 0; x < n; x++) most = std::max (most, std::abs ((i + x < a.size() ? a[i + x] : 0) - (k + x < b.size() ? b[k + x] : 0)));
      return most;
    }
    static size_t firstLoud (const std::vector<float>& a, size_t from = 0) { while (from < a.size() && a[from] == 0) from++; return from; }
    /* The largest step from one sample to the next. */
    static float step (const std::vector<float>& a, size_t from = 1) { float most = 0; for (size_t i = std::max<size_t> (1, from); i < a.size(); i++) most = std::max (most, std::abs (a[i] - a[i - 1])); return most; }

    /* Sixteen tracks on buses in buses, with sends, delays and lanes. */
    static Project busy() {
      Json channels = Json::array();
      for (int i = 0; i < 16; i++) channels.push_back (track ("t" + std::to_string (i), Json::array ({ block ("n" + std::to_string (i % 4), i * .013, 1.4, i % 3 * .05) }), {
        { "to", "b" + std::to_string (i % 4) }, { "strip", { { "volume", -i / 2.0 }, { "left", -1 + i / 16.0 } } },
        { "sends", Json::array ({ { { "to", "b4" }, { "level", -10 }, { "pre", i % 2 == 0 } } }) },
        { "effects", i % 5 ? Json::array() : Json::array ({ { { "id", "e" }, { "type", "eq" }, { "on", true }, { "params", { { "linear", "low" }, { "bands", Json::array() } } } } }) },
        { "lanes", Json::array ({ { { "id", "volume" }, { "points", { { 0, -20 }, { .7, 0 }, { 1.2, -30 } } } }, { { "id", "left" }, { "points", { { .1, -1 }, { .9, 1 } } } } }) } }));
      Json buses = Json::array();
      for (int i = 0; i < 5; i++) buses.push_back (track ("b" + std::to_string (i), Json::array(), { { "to", i < 3 ? "b3" : "" } }));
      return song (std::move (channels), { { "buses", std::move (buses) } });
    }

    void cores() {
      const auto p = busy();
      SoundMap s;
      for (uint32_t i = 0; i < 4; i++) s["n" + std::to_string (i)] = sound (1.6, noise (i));
      RenderOptions o; o.threads = 1; o.block = 512;
      const auto one = whole (p, s, o);
      beginTest ("Several cores give the same bits as one");
      expectGreaterThan (juce::FloatVectorOperations::findMaximum (one.l.data(), (int) one.l.size()), .05f);
      for (const int threads : { 2, 3, 4, 8 }) for (int turn = 0; turn < 3; turn++) { o.threads = threads; const auto many = whole (p, s, o); expect (many.l == one.l && many.r == one.r, juce::String (threads) + " threads"); }
      beginTest ("The size of a block changes nothing");
      o.threads = 1;
      for (const int size : { 1, 37, 128, 1000, 4096 }) { o.block = size; const auto x = whole (p, s, o); expect (x.l == one.l && x.r == one.r, "blocks of " + juce::String (size)); }
    }

    void live() {
      const auto p = busy();
      SoundMap s;
      for (uint32_t i = 0; i < 4; i++) s["n" + std::to_string (i)] = sound (1.6, noise (i));
      const auto file = whole (p, s);
      const auto start = firstLoud (file.l);
      beginTest ("Playing gives the same bits as rendering");
      for (const int size : { 64, 333, 1024 }) {
        Player player; player.prepare (RATE, size); player.open (std::make_shared<Project> (p), s);
        Card card (player, size);
        card.run (.05);
        expectEquals (juce::FloatVectorOperations::findMaximum (card.heard.l.data(), (int) card.heard.l.size()), 0.f, "silent before Play");
        player.play();
        const auto at = card.begin();
        card.run (2);
        const auto n = file.l.size() - start - 5000; // an export fades its last echo out
        expect (std::equal (file.l.begin() + (int) start, file.l.begin() + (int) (start + n), card.heard.l.begin() + (int) at) && std::equal (file.r.begin() + (int) start, file.r.begin() + (int) (start + n), card.heard.r.begin() + (int) at), "blocks of " + juce::String (size) + ": off by " + juce::String (apart (file.l, start, card.heard.l, at, n)));
        expectEquals (player.gaps(), 0);
      }
      beginTest ("Playing stops by itself after the end, and begins again at the start");
      Player player; player.prepare (RATE, 256); player.open (std::make_shared<Project> (song (Json::array ({ track ("a", Json::array ({ block ("x", 0, .5) })) }))), { { "x", sound (.5, noise (9)) } });
      Card card (player);
      player.play(); card.begin(); card.run (1);
      expect (player.playing());
      expectWithinAbsoluteError (player.position(), 1.0, .05);
      card.run (4);
      expect (! player.playing());
      player.play(); card.begin();
      expectLessThan (player.position(), .1);
    }

    static Json player (const std::string& id, const std::string& type, Json source, Json list, Json more = Json::object()) {
      auto c = track (id, Json::array ({ { { "id", id }, { "kind", "notes" }, { "start", .05 }, { "offset", 0 }, { "length", 2 }, { "notes", std::move (list) }, { "ctl", { { "bend", { { 0, 0 }, { .5, 2 }, { 1, 0 } } }, { "sustain", { { .3, 1 }, { 1.1, 0 } } } } } } }), std::move (more));
      c["type"] = type; c["sources"] = Json { { type, std::move (source) } };
      return c;
    }
    static Json preset (const char* type, size_t i) { return Json { { "params", Schema::catalog().at ("sources").at (type).at ("presets").at (i).at ("params") } }; }
    static Json effect (const std::string& id, const char* type, Json more) { Json e { { "id", id }, { "type", type }, { "on", true }, { "params", Json::object() } }; e.update (more, true); return e; }

    /* A band of instruments with effects, two of which react to each other. */
    static Project band() {
      const auto notes = [] (int n, int first, int step, double each, double lasts) { Json all = Json::array(); for (int i = 0; i < n; i++) all.push_back ({ { "t", i * each }, { "d", lasts }, { "note", first + i * step % 24 }, { "vel", 70 + i * 7 % 50 } }); return all; };
      Json pads = Schema::catalog().at ("sources").at ("drums").at ("kits").at ("Analog kit");
      for (size_t i = 0; i < pads.size(); i++) pads[i]["id"] = "d" + std::to_string (i);
      pads[0]["out"] = "room"; pads[1]["sends"] = Json::array ({ { { "to", "room" }, { "level", -6 } } });
      return song (Json::array ({
        player ("synth", "synth", preset ("synth", 12), notes (6, 45, 5, .3, .5), { { "effects", Json::array ({ effect ("a", "compressor", { { "key", "drums" }, { "params", { { "threshold", -40 }, { "ratio", 6 } } } }) }) }, { "lanes", Json::array ({ { { "id", "snd.synth.cutoff" }, { "points", { { 0, 300 }, { 1.5, 6000 } } } } }) } }),
        player ("additive", "additive", preset ("additive", 7), notes (5, 57, 7, .4, .4), { { "effects", Json::array ({ effect ("b", "delay", { { "params", { { "mix", .4 } } } }) }) }, { "to", "room" } }),
        player ("wave", "waveform", preset ("waveform", 6), notes (4, 60, 4, .5, .6)),
        player ("midi", "midi", preset ("midi", 4), notes (8, 48, 3, .2, .3)),
        player ("strings", "strings", preset ("strings", 1), notes (6, 45, 5, .25, .4)),
        player ("bowed", "strings", { { "params", { { "kind", "bowed" }, { "exciter", "bow" }, { "body", "cello" }, { "strings", 2 } } } }, notes (3, 50, 7, .6, .5)),
        player ("sampler", "sampler", { { "params", { { "instrument", "wurlitzer" }, { "tremolo", .6 }, { "tremPan", 1 }, { "endless", .5 } } } }, notes (8, 50, 7, .2, .3)),
        player ("drums", "drums", { { "pads", pads } }, notes (12, 36, 2, .15, .1), { { "effects", Json::array ({ effect ("c", "compressor", { { "key", "synth" }, { "params", { { "threshold", -30 } } } }) }) } }) }),
        { { "volume", .5 }, { "buses", Json::array ({ track ("room", Json::array(), { { "effects", Json::array ({ effect ("d", "reverb", Json::object()), effect ("e", "eq", { { "linear", "low" } }) }) } }) }) } });
    }
    void instruments() {
      const auto p = band();
      RenderOptions o; o.threads = 1; o.to = 2.5;
      const auto one = whole (p, {}, o);
      beginTest ("Instruments and effects give the same bits on several cores and in blocks of any size");
      expectGreaterThan (juce::FloatVectorOperations::findMaximum (one.l.data(), (int) one.l.size()), .05f);
      for (const int threads : { 2, 4 }) for (const int size : { 100, 512, 2000 }) { o.threads = threads; o.block = size; const auto x = whole (p, {}, o); expect (x.l == one.l && x.r == one.r, juce::String (threads) + " threads, blocks of " + juce::String (size)); }
      beginTest ("Instruments and effects play as they are rendered");
      const auto start = firstLoud (one.l), n = one.l.size() - start - 5000;
      for (const int size : { 64, 700 }) {
        Player player; player.prepare (RATE, size); player.open (std::make_shared<Project> (p), {});
        Card card (player, size);
        player.play();
        const auto at = card.begin();
        card.run (2.6);
        const auto k = firstLoud (card.heard.l, at);
        expect (apart (one.l, start, card.heard.l, k, n) == 0 && apart (one.r, start, card.heard.r, k, n) == 0, "blocks of " + juce::String (size) + ": off by " + juce::String (apart (one.l, start, card.heard.l, k, n)));
        expectEquals (player.gaps(), 0);
        for (int i = 0; i < 40; i++) { if (i % 3) player.seek (i * .05); else player.open (std::make_shared<Project> (p), {}); if (i % 5 == 0) { player.stop(); player.play(); } card.run (.003 * (i % 9)); } // nothing may be left behind or be used after it is gone
        player.stop(); card.run (.3);
        expectEquals (card.heard.l.back(), 0.f, "silent after Stop");
      }
    }

    void loops() {
      const auto p = song (Json::array ({ track ("a", Json::array ({ block ("x", 0, 3), block ("y", .9, .3) })), track ("b", Json::array ({ block ("y", 1.4, .4, .1) })) }), { { "loop", { { "start", .5 }, { "end", 1.61 }, { "on", true } } } });
      const SoundMap s { { "x", sound (3, noise (1)) }, { "y", sound (3, noise (2)) } };
      RenderOptions o; o.from = .5; o.to = 1.61;
      const auto once = whole (p, s, o);
      beginTest ("A loop goes round without a gap");
      Player player; player.prepare (RATE, 480); player.setLoop (true); player.open (std::make_shared<Project> (p), s); player.seek (.5); player.play();
      Card card (player, 480);
      const auto at = card.begin() - firstLoud (once.l);
      card.run (6);
      const auto length = (size_t) (std::llround (1.61 * RATE) - std::llround (.5 * RATE));
      expectWithinAbsoluteError ((double) once.l.size(), (double) length, 1.0);
      for (size_t round = 0; round < 5; round++) expectLessThan (apart (once.l, 0, card.heard.l, at + round * length, length - 1), 1e-6f, "round " + juce::String (round + 1));
      const double place = player.position();
      expect (place >= .5 && place <= 1.61);
      beginTest ("Turning the loop off lets the song go on");
      player.setLoop (false); card.run (1.8);
      expectGreaterThan (player.position(), 1.7);
      beginTest ("A very short loop, many times in one block");
      const auto tiny = song (Json::array ({ track ("a", Json::array ({ block ("x", 0, 3) })) }), { { "loop", { { "start", 1 }, { "end", 1.1 }, { "on", true } } } });
      player.setLoop (true); player.prepare (RATE, 8192); player.open (std::make_shared<Project> (tiny), s); player.play();
      Card big (player, 8192);
      const auto first = big.begin();
      big.run (2);
      expectLessThan (apart (big.heard.l, first, big.heard.l, first + 4410 * 9, 4410 * 5), 1e-6f);
    }

    /* Made-up recordings of the Wurlitzer, but not all of them. */
    void recordings() {
      const auto& kit = inst::Recordings::kit ("wurlitzer");
      const auto at = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("daw-samples-" + juce::Uuid().toString()), to = at.getChildFile ("samples/wurlitzer");
      to.createDirectory();
      const auto file = [&] (const inst::Recordings::Zone& z) { return to.getChildFile (juce::String (z.key) + "-" + juce::String (z.layer) + ".mp3"); };
      size_t n = 0;
      for (const auto& z : kit.zones) if (z.layer == 1) {
        WavWriter w (file (z), 44100, 16);
        const auto length = (int) (44100 * (z.loop ? z.loop->second + .05 : 2));
        std::vector<float> x ((size_t) length);
        for (int i = 0; i < length; i++) x[(size_t) i] = .5f * (float) (std::sin (2 * std::numbers::pi * inst::hzOf (z.key) * i / 44100.) * std::pow (10, -z.fall * std::min (i / 44100., z.loop ? z.loop->first : 9.) / 20));
        w.write (x.data(), x.data(), length); w.close(); n++;
      }
      beginTest ("Recordings are found, read and chosen");
      for (const auto& place : { at, at.getChildFile ("samples"), to }) {
        const inst::Recordings all (place);
        expect (all.has (kit) && ! all.has (inst::Recordings::kit ("grand")) && std::abs (all.there (kit) - (double) n / (double) kit.zones.size()) < 1e-9 && all.loaded (kit) == 0, place.getFileName());
        const auto* z = all.zone (kit, 60, 3);
        expect (z && z->layer == 1 && std::abs (z->key - 60) < 4, "another layer plays what is missing");
        expect (! all.trouble (kit).empty() && ! all.trouble (inst::Recordings::kit ("grand")).empty());
        all.load (kit); for (int i = 0; i < 6000 && all.loaded (kit) < 1; i++) juce::Thread::sleep (5);
        expect (all.loaded (kit) == 1); const auto s = z ? all.sample (*z) : nullptr;
        expect (s && s->rate == 44100 && s == all.sample (*z));
      }
      const auto& first = *std::ranges::find (kit.zones, 1, &inst::Recordings::Zone::layer);
      const auto had = file (first); had.replaceWithText ("no sound");
      { const inst::Recordings all (at); expect (all.sample (first) == nullptr && juce::String (all.trouble (kit)).contains ("could not be read")); }
      beginTest ("A Sampler without recordings is silent and says so");
      const auto p = song (Json::array ({ player ("a", "sampler", { { "params", { { "instrument", "wurlitzer" } } } }, Json::array ({ { { "t", 0 }, { "d", 1 }, { "note", 60 }, { "vel", 90 } } })) }));
      inst::Recordings::use (std::make_shared<const inst::Recordings> (juce::File()));
      const auto quiet = whole (p, {});
      expect (juce::FloatVectorOperations::findMaximum (quiet.l.data(), (int) quiet.l.size()) < 1e-6f && p.missing().size() == 1 && juce::String (p.missing()[0]).contains ("recordings"));
      inst::Recordings::use (std::make_shared<const inst::Recordings> (at));
      const auto loud = whole (p, {});
      expect (juce::FloatVectorOperations::findMaximum (loud.l.data(), (int) loud.l.size()) > .01f && p.missing().empty());
      samples = at;
    }
    juce::File samples; // the folder with them, until the tests are over

    /* What belongs to an effect that this version doesn't have, or doesn't know, must not get to anything else. */
    void strange() {
      beginTest ("Automation of an effect that is missing here changes nothing");
      const auto notes = Json::array ({ { { "id", "n" }, { "kind", "notes" }, { "start", 0 }, { "offset", 0 }, { "length", 2 }, { "notes", Json::array ({ { { "t", 0 }, { "d", 2 }, { "note", 57 }, { "vel", 100 } } }) } } });
      const auto line = [] (const std::string& id, double a, double b) { return Json { { "id", id }, { "points", Json::array ({ Json::array ({ 0, a }), Json::array ({ 2, b }) }) } }; };
      for (const auto* type : { "waveform", "synth", "additive", "strings", "sampler", "midi", "drums", "audio" }) for (const auto* lost : { "room", "from tomorrow" }) {
        const bool drums = type == std::string ("drums"), plain = type == std::string ("audio");
        const auto of = [&] (bool with) {
          Json one = track ("a", plain ? Json::array ({ block ("x", 0, 2) }) : notes, { { "type", type } });
          if (type == std::string ("sampler")) one["sources"]["sampler"] = { { "params", { { "instrument", "wurlitzer" } } } };
          if (drums) one["sources"]["drums"] = { { "pads", Json::array ({ { { "id", "p" }, { "name", "Kick" }, { "note", 57 }, { "kind", "synth" }, { "effects", with ? Json::array ({ effect ("e2", lost, Json::object()) }) : Json::array() } } }) } };
          if (with) { one["effects"] = Json::array ({ effect ("e1", lost, Json::object()) }); one["lanes"] = Json::array ({ line ("fx.e1.pedal", 0, 1), line ("fx.e1.mix", 0, 1), line ("fx.e1.cutoff", 50, 9000), line ("fx.e1.level", 0, .1), line ("snd.drums.p.fx.e2.mix", 0, 1), line ("snd.drums.p.fx.e2.pedal", 0, 1) }); }
          return song (Json::array ({ one }));
        };
        const SoundMap s { { "x", sound (2, sine (100)) } };
        const auto a = whole (of (false), s), b = whole (of (true), s);
        expect (a.l.size() == b.l.size() && a.l == b.l && a.r == b.r, juce::String (type) + ", " + lost);
        expectGreaterThan (juce::FloatVectorOperations::findMaximum (b.l.data(), (int) b.l.size()), .001f, type);
      }
      beginTest ("Says why a song cannot be played, until one is opened that can");
      const SoundMap s { { "x", sound (20, sine (100)) } };
      const auto good = std::make_shared<Project> (song (Json::array ({ track ("a", Json::array ({ block ("x", 0, 20) })) })));
      Player player; player.prepare (RATE, 256);
      player.open ([]() -> std::shared_ptr<const Project> { throw std::runtime_error ("too odd"); }, 1, s);
      for (int i = 0; i < 3000 && player.refused().empty(); i++) juce::Thread::sleep (1);
      expectEquals (juce::String (player.refused()), juce::String ("too odd"));
      player.open (good, s); player.play();
      Card card (player); card.begin(); card.run (.1);
      expect (player.refused().empty() && player.position() > .05);
    }

    /* Every demo song plays from any place on, through the same door as in the app. */
    /* A room's answer, of any length, is what it is on paper: the work is only done at other times. */
    void rooms() {
      constexpr int Q = audio::QUANTUM, LONG = 300 * Q;
      {
        beginTest ("A sound that begins in its middle begins at the same sample as in Chrome, also by a hair");
        auto sound = std::make_shared<audio::Sample>(); sound->rate = RATE; auto& x = sound->sides.emplace_back();
        for (int i = 0; i < 1000; i++) x.push_back ((float) i);
        for (const auto& [from, first] : { std::pair (700.4, 700.f), { 700.4990, 700.f }, { 700.4997, 701.f }, { 700.5, 701.f } }) {
          audio::Context ctx (RATE);
          auto& tape = ctx.make<audio::Tape> (sound); tape.setLoop (true); tape.start (0, from / RATE); ctx.commit();
          ctx.begin(); expectEquals (tape.pull().side (0)[0], first, juce::String (from, 4)); ctx.end();
        }
      }
      for (const int length : { 1, 64, 65, 700, 1024, 1025, 5000, 8192, 8193, 30000 }) for (const int sides : { 1, 2, 4 }) {
        if (sides == 4 && length != 30000) continue;
        beginTest ("A room of " + juce::String (length) + " samples and " + juce::String (sides) + " sides");
        auto answer = std::make_shared<audio::Sample>(); answer->rate = RATE;
        for (int s = 0; s < sides; s++) { const auto f = noise ((uint32_t) (20 + s)); auto& x = answer->sides.emplace_back(); for (int i = 0; i < length; i++) x.push_back (f (0, i)); }
        audio::Context ctx (RATE);
        auto& in = ctx.make<audio::Inlet>(); auto& room = ctx.make<audio::Convolver> (answer, false);
        in.connect (room); ctx.commit();
        const auto sound_ = noise (9);
        for (const int from : { 0, LONG }) { // and once more after everything is forgotten
          std::vector<float> heard[2];
          for (int at = 0; at < LONG; at += Q) {
            ctx.begin();
            in.bus().silent = false;
            for (int c = 0; c < 2; c++) for (int i = 0; i < Q; i++) in.bus().side (c)[i] = sound_ (c, from + at + i);
            auto& out = room.pull();
            for (int c = 0; c < 2; c++) heard[c].insert (heard[c].end(), out.side (c), out.side (c) + Q);
            ctx.end();
          }
          double off = 0;
          for (int c = 0; c < 2; c++) for (int i = c; i < LONG; i += 97) {
            double sum = 0;
            for (int k = 0; k < length && k <= i; k++) {
              if (sides == 4) sum += (double) sound_ (0, from + i - k) * answer->sides[(size_t) c][(size_t) k] + (double) sound_ (1, from + i - k) * answer->sides[(size_t) (2 + c)][(size_t) k];
              else sum += (double) sound_ (c, from + i - k) * answer->sides[(size_t) (c % sides)][(size_t) k];
            }
            off = std::max (off, std::abs (sum - heard[c][(size_t) i]));
          }
          expectLessThan (off, 3e-6);
          ctx.clear(); room.clear();
        }
      }
    }

    void demos() {
      for (const auto& x : Json::parse (juce::File (DAW_DEMOS).getChildFile ("demos.json").loadFileAsString().toStdString())) {
        beginTest (juce::String ("The demo song ") + x["name"].get<std::string>() + " plays");
        ProjectFile file (juce::File (DAW_DEMOS).getChildFile (juce::String (x["id"].get<std::string>()) + ".zip"));
        const auto p = std::make_shared<const Project> (file.project);
        Player player; player.prepare (RATE, 512); player.open (p, file.sounds (RATE)); player.play();
        Card card (player, 512);
        const double length = p->end();
        for (const double at : { 0., length * .25, length * .5, length * .8 }) {
          if (at > 0) player.seek (at);
          for (int i = 0; i < 5000 && player.position() < at + .001 && player.refused().empty(); i++) { card.run (card.size / RATE); juce::Thread::sleep (1); }
          card.run (2);
          expectEquals (juce::String (player.refused()), juce::String());
          expectWithinAbsoluteError (player.position(), at + 2, .1);
          expectGreaterThan (juce::FloatVectorOperations::findMaximum (card.heard.l.data() + card.last, (int) (card.heard.l.size() - card.last)), .005f, "it is heard");
        }
      }
    }

    void moves() {
      const auto p = std::make_shared<Project> (song (Json::array ({ track ("a", Json::array ({ block ("x", 0, 60) })) })));
      const SoundMap s { { "x", sound (60, sine (100)) } };
      const float smooth = .5f * 2 * std::numbers::pi_v<float> * 100 / (float) RATE + .5f / 100; // a step of the tone, and of a fade that takes a hundred samples
      Player player; player.prepare (RATE, 256); player.open (p, s);
      Card card (player);
      beginTest ("Stopping, jumping and changing the song do not click");
      player.play(); card.begin(); card.run (.2);
      player.stop(); card.run (.1);
      expectEquals (card.heard.l.back(), 0.f);
      const double stopped = player.position();
      card.run (.1); expectEquals (player.position(), stopped);
      expectWithinAbsoluteError (stopped, .2, .03);
      player.play(); card.begin(); card.run (.1);
      player.seek (10);
      for (int i = 0; i < 2000 && player.position() <= 10; i++) { card.run (card.size / RATE); juce::Thread::sleep (1); } // the song waits for what comes first there, on a busy computer for longer
      expectWithinAbsoluteError (player.position(), 10.0, .02, "it goes on where it was sent");
      const double there = player.position(); card.run (.3, 1);
      expectWithinAbsoluteError (player.position(), there + .3, .02);
      player.open (std::make_shared<Project> (song (Json::array ({ track ("a", Json::array ({ block ("x", 0, 60) })), track ("b", Json::array ({ block ("x", 0, 60) })) }))), s);
      const auto loudest = [&] { return juce::FloatVectorOperations::findMaximum (card.heard.l.data() + card.heard.l.size() - 4410, 4410); };
      const double before = player.position(); double ran = 0;
      do { card.run (.3, 1); ran += .3; } while (ran < 9 && std::abs (loudest() - 1) > .01f); // until the song with both tracks is ready
      expectWithinAbsoluteError (player.position(), before + ran, .08, "the song goes on where it was");
      expectWithinAbsoluteError (loudest(), 1.f, .01f, "with the second track");
      player.stop(); card.run (.1);
      expectLessThan (step (card.heard.l), 2 * smooth);
      beginTest ("Songs can be changed over and over while one plays");
      player.play(); card.begin();
      for (int i = 0; i < 200; i++) { player.open (p, s); if (i % 7 == 0) player.seek (i * .01); card.run (.004 * (i % 5)); }
      for (int i = 0; i < 5000; i++) { player.open (p, s); card.run (card.size / RATE); } // so fast that the disk's thread is met at every point of its round
      const auto last = [&] { return juce::FloatVectorOperations::findMaximum (card.heard.l.data() + card.heard.l.size() - 4410, 4410); };
      for (int i = 0; i < 200 && (i < 2 || std::abs (last() - .5f) > .01f); i++) { card.run (.2); juce::Thread::sleep (10); } // this card is faster than any, and the songs before have to be cleared away meanwhile
      expectWithinAbsoluteError (last(), .5f, .01f, "the last song is the one that is heard");
      expectLessThan (step (card.heard.l), 2 * smooth);
    }

    static Levels levelsOf (const Project& p) {
      Levels x; x.master = p.volume;
      for (const auto& c : p.channels) { Levels::One o { c.id, c.strip, {} }; for (const auto& s_ : c.sends) o.sends.emplace_back (s_.to, s_.level); x.strips.push_back (o); }
      return x;
    }
    /* The gain of the last tenth of a second, of a sound that is 1 all the while. */
    static double tail (const Card& card, bool right = false) { const auto& x = right ? card.heard.r : card.heard.l; return x[x.size() - 4410] == x.back() ? x.back() : -1; }

    void steering() {
      const SoundMap s { { "x", sound (60, [] (int side, int64_t) { return side ? .25f : .5f; }) } };
      const auto p = song (Json::array ({ track ("a", Json::array ({ block ("x", 0, 60) }), { { "to", "bus" }, { "sends", Json::array ({ { { "to", "fx" }, { "level", 0 } } }) } }),
        track ("b", Json::array ({ block ("x", 0, 60) }), { { "strip", { { "mute", true } } } }),
        track ("c", Json::array ({ block ("x", 0, 60) }), { { "strip", { { "volume", -200 } } }, { "lanes", Json::array ({ { { "id", "volume" }, { "points", { { 0, -60 }, { 50, -60 } } } } }) } }) }),
        { { "buses", Json::array ({ track ("bus", Json::array()), track ("fx", Json::array(), { { "strip", { { "volume", -60 } } } }) }) } });
      Player player; player.prepare (RATE, 256); player.open (std::make_shared<Project> (p), s);
      Card card (player);
      player.play(); card.begin(); card.run (.3);
      beginTest ("Faders, pans, mutes and solos act while it plays, without a click");
      auto x = levelsOf (p);
      const auto turn = [&] (bool can, double left, double right, const juce::String& what) {
        expect (player.steer (x) == can, what);
        card.run (.4);
        expectWithinAbsoluteError (tail (card), left, 1e-6, what); expectWithinAbsoluteError (tail (card, true), right, 1e-6, what);
      };
      const double half = gainOf (-6);
      turn (true, .5, .25, "as it was");
      x.strips[0].strip.volume = -6; turn (true, .5 * half, .25 * half, "a fader");
      x.master = .5; turn (true, .25 * half, .125 * half, "the master");
      x.strips[0].strip.mute = true; turn (true, 0, 0, "mute");
      x.strips[0].strip.mute = false; turn (true, .25 * half, .125 * half, "and back");
      x.strips[3].strip.solo = true; turn (true, .25 * half, .125 * half, "solo of the bus that it plays into");
      x.strips[4].strip.solo = true; x.strips[3].strip.solo = false; turn (true, 0, 0, "solo of the bus that it only sends to, which is turned down");
      x.strips[4].strip.volume = 0; turn (true, .25 * half, .125 * half, "and turned up");
      x.strips[0].sends[0].second = -6; x.strips[4].strip.solo = false; turn (true, .25 * half + .25 * half * half, .125 * half + .125 * half * half, "a send");
      x.strips[0].strip.left = 0; x.strips[0].strip.right = 0; player.steer (x); card.run (.4);
      expectWithinAbsoluteError (tail (card), tail (card, true), 1e-5, "both sides in the middle");
      const auto up = [&] { float most = 0; for (size_t i = 1; i < card.heard.l.size(); i++) most = std::max (most, std::abs (card.heard.l[i] - card.heard.l[i - 1])); return most; };
      card.heard = {}; for (int i = 0; i < 20; i++) { x.strips[0].strip.volume = i % 2 ? 0 : -60; x.strips[0].strip.mute = i % 3 == 0; player.steer (x); card.run (.01); }
      expectLessThan (up(), .01f, "steps");
      expect (player.peak ("a").first > 0 && player.peak ({}).first > 0 && player.peak ("b").first == 0);

      beginTest ("What was left out, or is moved by a lane, takes a new graph");
      x = levelsOf (p); x.strips[1].strip.mute = false; expect (! player.steer (x));
      x = levelsOf (p); x.strips[2].strip.volume = -3; expect (player.steer (x), "the lane goes on as it does");
      x = levelsOf (p); x.strips[0].strip.stereo = false; expect (! player.steer (x));
      x = levelsOf (p); x.strips[0].strip.volume = -6; player.steer (x);
      player.setLoop (true); player.setRange (1, 40); card.run (.5); juce::Thread::sleep (50); card.run (.5);
      expectWithinAbsoluteError (tail (card), .5 * half, 1e-6, "a new graph has what was turned before");
    }

    /* A song with echoes, compressors and held notes that is opened again and again must sound as if it had been left alone. */
    void goesOn() {
      beginTest ("After an edit, echoes and notes go on without a gap");
      const auto chirp = [] (int, int64_t i) { const double t = (double) (i % 22050) / RATE; return (float) (.4 * std::exp (-20 * t) * std::sin (2 * std::numbers::pi * 300 * t)); };
      const SoundMap s { { "x", sound (20, chirp) } };
      const auto held = Json::array ({ { { "id", "n" }, { "kind", "notes" }, { "start", .5 }, { "offset", 0 }, { "length", 9 }, { "notes", Json::array ({ { { "t", .1 }, { "d", .3 }, { "note", 50 }, { "vel", 90 } }, { { "t", 2.1 }, { "d", .2 }, { "note", 45 }, { "vel", 90 } }, { { "t", 3.5 }, { "d", .2 }, { "note", 47 }, { "vel", 90 } } }) } } });
      const auto p = song (Json::array ({ track ("a", Json::array ({ block ("x", 0, 20) }), { { "effects", Json::array ({ effect ("d", "delay", { { "params", { { "sync", "free" }, { "time", .15 }, { "feedback", .3 }, { "mix", .5 } } } }) }) } }), track ("w", held, { { "type", "waveform" }, { "sources", { { "waveform", preset ("waveform", 0) } } } }) }));
      Player player; player.prepare (RATE, 256);
      Sides one;
      for (const bool edits : { false, true }) {
        player.open (std::make_shared<Project> (p), s, 0.);
        Card card (player);
        player.play();
        const auto at = card.begin();
        for (int i = 0; i < 24; i++) { if (edits && i % 5 == 4) player.open (std::make_shared<Project> (p), s); card.run (.25, edits ? 1 : 3); } // what goes on has to be made beside what plays, so at the speed of a real card
        player.stop();
        if (edits) {
          double off = 0; size_t where = 0;
          for (size_t i = 0; i < 5 * (size_t) RATE; i++) if (const double d = std::abs (one.l[i] - card.heard.l[at + i]); d > off) { off = d; where = i; }
          expectLessThan (off, .02, "at " + juce::String ((double) where / RATE, 3));
        } else one.l.assign (card.heard.l.begin() + (std::ptrdiff_t) at, card.heard.l.end());
        expectEquals (player.gaps(), 0);
        card.run (.1);
      }
    }

    /* Notes that are played while the song stands still, and while it plays. */
    /* What pictures show, and what somebody hears who listens to one part of an effect. */
    void looking() {
      const auto level = [] (const std::vector<float>& x, double hz, size_t from, size_t n) { double a = 0, b = 0; for (size_t i = from; i < from + n; i++) { const double w = 2 * std::numbers::pi * hz * (double) i / RATE; a += x[i] * std::cos (w); b += x[i] * std::sin (w); } return 2 * std::hypot (a, b) / (double) n; };
      const auto made = [] (const std::string& type, Json params, Json more = Json::object()) { Json e { { "id", "fx1" }, { "type", type }, { "on", true }, { "params", std::move (params) } }; e.update (more); return e; };
      const auto of = [] (const Json& e) { return std::make_shared<const Project> (song (Json::array ({ track ("a", Json::array ({ block ("x", 0, 30) }), { { "effects", Json::array ({ e }) } }), track ("b", Json::array ({ block ("y", 0, 30) })) }))); };
      const SoundMap s { { "x", sound (30, [low = sine (100, .25f), high = sine (5000, .25f)] (int c, int64_t i) { return low (c, i) + high (c, i); }) }, { "y", sound (30, sine (700, .01f)) } };
      struct Try { const char* what; Json effect; std::string listen; double low, high; }; // how loud each tone is then
      Json bands = Json::array(); for (int i = 0; i < 12; i++) bands.push_back (Json::object());
      bands[5] = { { "freq", 5000 }, { "gain", 6 }, { "q", 8 } };
      const Json multi { { "on1", "on" }, { "low1", 1000 }, { "high1", 20000 }, { "threshold1", -40 }, { "range1", -12 }, { "ratio1", 20 }, { "on2", "none" }, { "on3", "none" }, { "on4", "none" }, { "on5", "none" }, { "on6", "none" } };
      const Json gate { { "threshold", -6 }, { "close", 0 }, { "range", 20 }, { "low", 1000 } };
      for (const auto& t : std::vector<Try> { { "a band of the EQ", made ("eq", Json::object(), { { "bands", bands }, { "gain", 0 } }), "5", 0, .25 }, { "a band of the EQ that is off", made ("eq", Json::object(), { { "bands", bands }, { "on", false } }), "5", 0, .25 },
                                              { "a band of the Multiband", made ("multiband", multi), "1", 0, .0625 }, { "what a band reacts to", made ("multiband", multi), "1 key", 0, .25 },
                                              { "what a gate reacts to", made ("gate", gate), "key", 0, .25 }, { "what a gate takes away", made ("gate", gate), "taken", .225, .225 },
                                              { "what an Envelope Filter reacts to", made ("envelope", { { "low", 1000 }, { "mix", 0 } }), "key", 0, .25 },
                                              { "a band of the Width", made ("width", Json::object()), "3", 0, .25 }, { "the sides alone in Phase Control", made ("phase", { { "delay", 1 } }), "side", 0, 0 }, { "a neutral Phase Control in mono", made ("phase", Json::object()), "mono", .25, .25 },
                                              { "the same loudness of a Maximizer", made ("maximizer", { { "gain", 12 }, { "ceiling", 0 } }), "same", .25 * .5, .25 * .5 } }) {
        beginTest (juce::String ("Listens to ") + t.what);
        const auto p = of (t.effect);
        const auto with = [&] (const std::string& listen) { auto x = p->channels[0].effects[0]; x.data["listen"] = listen; return std::vector<Turned> { { "a", x } }; };
        Player player; player.prepare (RATE, 256); player.open (p, s); player.play();
        player.glass.look ("fx1", "b");
        Card card (player); card.begin(); card.run (1.2);
        const size_t n = (size_t) (RATE / 5);
        const auto tones = [&] { const auto to = card.heard.l.size(); return std::pair (level (card.heard.l, 100, to - n, n), level (card.heard.l, 5000, to - n, n)); };
        const auto [low, high] = tones();
        const auto seen = player.glass.count();
        expectGreaterThan ((double) seen, RATE, "nothing was seen");
        float in = 0, beside = 0; for (int64_t i = seen - 2000; i < seen; i++) { in = std::max (in, player.glass.at (Glass::inL, i)); beside = std::max (beside, player.glass.at (Glass::otherR, player.glass.others() - 2000 + i - seen + 1999)); }
        expectWithinAbsoluteError (in, .5f, .02f, "what comes in"); expectWithinAbsoluteError (beside, .01f, .001f, "the track beside it");
        player.tweak (with (t.listen), [p, e = with (t.listen)[0].effect] { auto x = std::make_shared<Project> (*p); x->channels[0].effects[0] = e; return x; });
        const auto at = card.heard.l.size();
        for (int i = 0; i < 60; i++) { card.run (.3); if (tones().first < t.low + .03 && i > 3) break; juce::Thread::sleep (10 + 5 * i); } // one that did nothing takes another show, which is soon there
        const auto [a, b] = tones();
        if (t.listen == "same") { expect (b < high * .4 && a < low * .4, "it is not turned down: " + juce::String (a) + ", " + juce::String (b)); }
        else { expectWithinAbsoluteError (a, t.low, .03, "the low tone"); expectWithinAbsoluteError (b, t.high, t.high * .3 + .003, "the high tone"); }
        player.tweak (with (""), [p] { return p; });
        card.run (1.4);
        const auto [c, d] = tones();
        expectWithinAbsoluteError (c, low, .002, "the low tone afterwards"); expectWithinAbsoluteError (d, high, .002, "the high tone afterwards");
        expectLessThan (step (card.heard.l, at), 1.2f, "clicks");
      }
      beginTest ("De-Bleed takes another track away, and can be heard without that, or only what it takes");
      {
        constexpr int TAPS = 8192, PRE = 882, LATE = 100; // what it has learned: the other track comes half as loud and 100 samples later
        std::vector<uint8_t> bytes (TAPS * 2); bytes[(PRE + LATE) * 2] = 0xff; bytes[(PRE + LATE) * 2 + 1] = 0x7f;
        const auto flat = [] (double v) { auto a = Json::array(); for (int i = 0; i < fx::BLEED_BANDS; i++) a.push_back (v); return a; };
        const Json learned { { "rate", RATE }, { "refs", 1 }, { "sides", 1 }, { "first", flat (-6) }, { "left", flat (-40) }, { "fall", 30 }, { "clean", 5 }, { "level", -6 }, { "arrive", LATE / RATE }, { "high", .5 }, { "data", juce::Base64::toBase64 (bytes.data(), bytes.size()).toStdString() } };
        const auto fx1 = [&] (bool knows) { auto e = made ("debleed", { { "duck", 0 } }, { { "key", "b" } }); if (knows) e["learned"] = learned; return e; };
        const auto songOf = [&] (const Json& e) { return song (Json::array ({ track ("a", Json::array ({ block ("x", 0, 30) }), { { "effects", Json::array ({ e }) } }), track ("b", Json::array ({ block ("y", 0, 30) }), { { "strip", { { "volume", -60 } } } }) })); };
        const SoundMap two { { "x", sound (30, [a = sine (100, .25f), b = sine (700, .1f)] (int c, int64_t i) { return a (c, i) + (i >= LATE ? b (c, i - LATE) : 0); }) }, { "y", sound (30, sine (700, .2f)) } };
        RenderOptions o; o.from = 1; o.to = 1.6;
        const auto n = (size_t) (RATE / 5);
        const auto tones = [&] (const std::vector<float>& x) { return std::pair (level (x, 100, x.size() - n, n), level (x, 700, x.size() - n, n)); };
        const auto plain = whole (songOf (made ("gain", Json::object())), two, o), waits = whole (songOf (fx1 (false)), two, o);
        double most = 0; for (size_t i = 0; i < plain.l.size(); i++) most = std::max (most, (double) std::abs (plain.l[i] - waits.l[i]));
        expect (most < 1e-5, "It changes something before it has learned: " + juce::String (most, 6));
        const auto p = std::make_shared<const Project> (songOf (fx1 (true)));
        const auto with = [&] (const std::string& listen) { auto x = p->channels[0].effects[0]; x.data["listen"] = listen; return std::vector<Turned> { { "a", x } }; };
        Player player; player.prepare (RATE, 256); player.open (std::make_shared<const Project> (songOf (fx1 (false))), two); player.play(); player.glass.look ("fx1");
        Card card (player); card.begin(); card.run (.5);
        player.tweak ({ { "a", p->channels[0].effects[0] } }, [p] { return p; }); // now it has learned
        std::pair<double, double> first; for (int i = 0; i < 60; i++) { card.run (.3); first = tones (card.heard.l); if (first.second < .003 && i > 2) break; juce::Thread::sleep (10 + 5 * i); }
        const auto [low, bleed] = first;
        expectWithinAbsoluteError (low, .25, .003, "what this microphone has of its own"); expectLessThan (bleed, .003, "the bleed");
        float ear = 0; const auto seen = player.glass.count(); for (int64_t i = seen - 2000; i < seen; i++) ear = std::max (ear, player.glass.at (Glass::earL, i)); expectWithinAbsoluteError (ear, .2f, .01f, "the other microphone");
        for (const auto& [what, a, b] : { std::tuple ("taken", 0., .1), std::tuple ("point2", 0., .1), std::tuple ("aside", .25, .1), std::tuple ("", .25, 0.) }) {
          auto now = with (what)[0]; if (what == std::string ("point2")) now.effect.data["params"]["freq2"] = 700;
          player.tweak ({ now }, [p, e = now.effect] { auto x = std::make_shared<Project> (*p); x->channels[0].effects[0] = e; return x; });
          std::pair<double, double> got; for (int i = 0; i < 60; i++) { card.run (.3); got = tones (card.heard.l); if (std::abs (got.first - a) < .01 && std::abs (got.second - b) < .01 && i > 2) break; juce::Thread::sleep (10 + 5 * i); }
          expectWithinAbsoluteError (got.first, a, .01, juce::String ("its own sound, ") + what); expectWithinAbsoluteError (got.second, b, .01, juce::String ("the bleed, ") + what);
        }
      }
      beginTest ("Shows what an instrument plays, and when its last note began");
      {
        const auto notes = Json::array ({ { { "id", "n" }, { "kind", "notes" }, { "start", 0 }, { "offset", 0 }, { "length", 9 }, { "notes", Json::array ({ { { "t", .5 }, { "d", 3 }, { "note", 57 }, { "vel", 100 } }, { { "t", 6 }, { "d", 1 }, { "note", 69 }, { "vel", 100 } } }) } } });
        const auto lead = track ("lead", notes, { { "type", "synth" }, { "sources", { { "synth", { { "params", { { "oscAShape", "sine" }, { "sustain", 1 }, { "reverb", 0 } } } } } } }, { "strip", { { "volume", -30 } } } });
        for (const bool effect : { false, true }) {
          auto one = lead; if (effect) one["effects"] = Json::array ({ made ("gain", { { "gain", -24 } }) });
          Player player; player.prepare (RATE, 256); player.open (std::make_shared<const Project> (song (Json::array ({ one }))), {}); player.play();
          player.glass.look (Glass::instrument ("lead"), "lead");
          Card card (player); card.begin(); card.run (1.5);
          const auto seen = player.glass.count(), also = player.glass.others();
          expectGreaterThan ((double) seen, RATE, "nothing was seen");
          std::vector<float> sound_, after; for (int64_t i = 8000; i > 0; i--) { sound_.push_back (player.glass.at (Glass::inL, seen - i)); after.push_back (player.glass.at (Glass::otherL, also - i)); }
          const double a = level (sound_, 220, 0, 8000), b = level (after, 220, 0, 8000);
          expectGreaterThan (a, .05, "its sound"); expectWithinAbsoluteError (b, effect ? a * .063 : a, a * .03, "and what its effects make of it");
          expectWithinAbsoluteError (player.glass.value (0, seen - 1), (float) (player.position() - .5), .1f, "the time since the note");
          player.glass.leave ("something else"); card.run (.1); expect (player.glass.count() > seen, "it goes on"); const auto there = player.glass.count();
          player.glass.leave (Glass::instrument ("lead")); card.run (.1); expect (player.glass.count() == there, "it ends");
        }
      }
      beginTest ("Shows which notes sound, and how a string stands");
      for (const auto* type : { "sampler", "strings" }) {
        const bool strings = type == std::string ("strings");
        const auto list = Json::array ({ { { "t", .2 }, { "d", 1 }, { "note", 57 }, { "vel", 100 } }, { { "t", .4 }, { "d", 1.5 }, { "note", 64 }, { "vel", 30 } } });
        const Json source { { "params", strings ? Json { { "kind", "fretted" }, { "release", .05 }, { "reverb", 0 } } : Json { { "instrument", "wurlitzer" }, { "release", .05 }, { "reverb", 0 } } } };
        Player player; player.prepare (RATE, 256); player.open (std::make_shared<const Project> (song (Json::array ({ EngineTests::player ("lead", type, source, list) }))), {}); player.play();
        player.glass.look (Glass::instrument ("lead"), "lead");
        Card card (player); card.begin();
        const auto now = [&] { const auto at = player.glass.count() - 1; std::vector<int> out; for (int k = 2; k < Glass::MANY; k++) if (const auto x = (int) player.glass.value (k, at)) out.push_back (x); return out; };
        const auto until = [&] (double t) { while (player.position() < t) card.run (.02); };
        until (.35); expect (now() == std::vector<int> { 57 * 128 + 100 }, juce::String (type) + ", the first");
        until (.6); expect (now() == std::vector<int> { 64 * 128 + 30, 57 * 128 + 100 }, juce::String (type) + ", both, the newest first");
        int shapes = 0; float far = 0;
        for (int64_t at = player.glass.count() - Glass::STEP * 100; at < player.glass.count(); at += Glass::STEP) if (player.glass.value (1, at) > 0) { shapes++; for (int i = 0; i < 97; i++) far = std::max (far, std::abs (player.glass.at (Glass::earL, at - at % Glass::STEP + i))); }
        expect (strings ? shapes > 5 && shapes < 40 && far > 1e-5f : shapes == 0, juce::String (type) + ": " + juce::String (shapes) + " shapes, up to " + juce::String (far, 6));
        until (1.8); expect (now() == std::vector<int> { 64 * 128 + 30 }, juce::String (type) + ", the other one is over");
        until (2.9); expect (now().empty(), juce::String (type) + ", both are over");
        player.hands.on ("lead", 60, 90); // the same for a key that is pressed
        bool seen_ = false; for (int i = 0; i < 200 && ! seen_; i++) { card.run (.02); seen_ = now() == std::vector<int> { 60 * 128 + 90 }; juce::Thread::sleep (2); }
        expect (seen_, juce::String (type) + ", by hand");
        bool stood = ! strings; for (int i = 0; i < 100 && ! stood; i++) { card.run (.02); for (int64_t at = player.glass.count() - Glass::STEP * 8; at < player.glass.count(); at += Glass::STEP) stood = stood || player.glass.value (1, at) > 0; }
        expect (stood, "how its string stands");
        player.hands.off ("lead", 60);
        for (int i = 0; i < 200 && seen_; i++) { card.run (.05); seen_ = ! now().empty(); juce::Thread::sleep (2); }
        expect (! seen_, juce::String (type) + ", and not any more once it is let go of");
      }
      beginTest ("Hears every strip at once, and how far others turn them down");
      {
        const auto p = of (made ("compressor", { { "threshold", -40 }, { "ratio", 20 }, { "key", "b" } }));
        Player player; player.prepare (RATE, 256); player.open (p, { { "x", sound (30, sine (700, .25f)) }, { "y", sound (30, sine (700, .25f)) } }); player.play();
        player.glass.ears.listen ({ Glass::of ("a"), Glass::of ("b") }, { Glass::of ("fx1") });
        Card card (player); card.begin(); card.run (1.2);
        const auto *a = player.glass.ears.ear (Glass::of ("a")), *b = player.glass.ears.ear (Glass::of ("b")); const auto* tale = player.glass.ears.tale (Glass::of ("fx1"));
        expect (a && b && tale && ! player.glass.ears.ear (Glass::of ("c")), "Who is heard");
        if (a && b && tale) {
          const auto loudest = [] (const Ears::Ear& e) { float m = 0; const auto n = e.written.load(); for (int64_t i = n - 4000; i < n; i++) m = std::max (m, std::abs (e.l[(size_t) (i & (Ears::LONG - 1))].load())); return m; };
          const float down = tale->values[0].load();
          expect (a->written.load() > (int64_t) RATE && a->written.load() == b->written.load(), "both for as long");
          expectWithinAbsoluteError (loudest (*b), .25f, .01f, "the one without effects"); expectLessThan (down, -10.f, "it is turned down");
          expectWithinAbsoluteError (loudest (*a), (float) (.25 * std::pow (10, down / 20)), .03f, "and sounds like it");
          const auto was = a->written.load(); player.glass.ears.listen ({ Glass::of ("b") }, {}); card.run (.2);
          expect (a->written.load() == was && b->written.load() > was, "one may be left out");
        }
      }
      beginTest ("Shows where an effect that moves is");
      struct Move { Json effect; int turn; double hz; };
      for (const auto& t : std::vector<Move> { { made ("phaser", { { "rate", .8 } }), 0, .8 }, { made ("flanger", { { "rate", 1.5 } }), 0, 1.5 }, { made ("chorus", { { "rate", 2 } }), 0, 2 }, { made ("ring", { { "rate", 1.2 }, { "depth", .5 }, { "mix", 1 } }), 0, 1.2 },
                                               { made ("rotary", { { "speed", "slow" }, { "slow", 1 }, { "drum", .5 } }), 0, 1 }, { made ("rotary", { { "speed", "slow" }, { "slow", 1 }, { "drum", .5 } }), 2, .5 } }) {
        Player player; player.prepare (RATE, 256); player.open (of (t.effect), s); player.play(); player.glass.look ("fx1");
        Card card (player); card.begin(); card.run (1.6);
        const auto n = player.glass.count(), past = (int64_t) (RATE * .3); const double by = player.glass.value (t.turn, n - 1) - player.glass.value (t.turn, n - 1 - past), goes = t.hz * (double) past / RATE;
        expectWithinAbsoluteError (std::remainder (by - goes, 1.), 0., .03, juce::String (t.effect["type"].get<std::string>()) + " goes " + juce::String (by) + " and not " + juce::String (goes));
      }
      beginTest ("Finds what brings two sounds together");
      {
        juce::Random chance (3); constexpr size_t N = 16384; std::vector<float> all (N + 200); for (auto& v : all) v = chance.nextFloat() - .5f;
        fx::Sums sums (N * 2); std::vector<float> a (all.begin() + 100, all.begin() + 100 + N), b (N); for (size_t i = 0; i < N; i++) b[i] = -all[i + 100 - 37]; // turned over, and 37 samples later
        fx::compare (a.data(), b.data(), N, sums);
        const auto found = fx::solve (sums, RATE);
        expect (found.has_value() && found->flip, "It is not turned over"); if (found) { expectWithinAbsoluteError (found->delay, 37 / RATE * 1000, .02, "the time"); expectGreaterThan (found->match, .9); }
        // the same with two tracks, as Phase Control shows them, whether or not it holds the sound back
        const auto early = [&] (int c, int64_t i) { juce::ignoreUnused (c); juce::Random r (i * 7919 + 11); return (r.nextFloat() - .5f) * .3f; };
        const SoundMap two { { "x", sound (5, early) }, { "y", sound (5, [&] (int c, int64_t i) { return -early (c, i - 37); }) } };
        for (const bool late : { false, true }) {
          const auto e = made ("phase", late ? Json { { "rotate", 1 } } : Json::object(), { { "key", "b" } });
          Player player; player.prepare (RATE, 256); player.open (of (e), two); player.play(); player.glass.look ("fx1");
          Card card (player); card.begin(); card.run (1.5);
          const auto n = player.glass.count(), held = Effect::from (e).latency (RATE); expect ((held > 0) == late);
          for (size_t i = 0; i < N; i++) { a[i] = player.glass.at (Glass::inL, n - (int64_t) N - held + (int64_t) i); b[i] = player.glass.at (Glass::earR, n - (int64_t) N + (int64_t) i); }
          fx::Sums both (N * 2); fx::compare (a.data(), b.data(), N, both); const auto fits = fx::solve (both, RATE);
          expect (fits && fits->flip && std::abs (fits->delay - 37 / RATE * 1000) < .02, late ? "two tracks, held back" : "two tracks");
        }
        for (size_t i = 0; i < N; i++) b[i] = chance.nextFloat() - .5f;
        fx::Sums none (N * 2); fx::compare (a.data(), b.data(), N, none); const auto strange = fx::solve (none, RATE); expect (! strange || strange->match < .2, "It finds something in two that have nothing in common");
      }
      beginTest ("Shows how far an effect turns down");
      struct Down { Json effect; int value; double scale; };
      for (const auto& t : std::vector<Down> { { made ("compressor", { { "threshold", -30 }, { "ratio", 4 }, { "knee", 0 }, { "makeup", 0 }, { "lowCut", 20 } }), 0, 1 }, { made ("compressor", { { "flavor", "opto" }, { "threshold", -30 }, { "ratio", 4 }, { "knee", 0 }, { "makeup", 0 }, { "color", 0 } }), 0, 1 },
                                               { made ("gate", { { "threshold", 0 }, { "range", 20 } }), 0, 1 }, { made ("multiband", multi), 0, 1 } }) {
        Player player; player.prepare (RATE, 256); player.open (of (t.effect), s); player.play();
        player.glass.look ("fx1");
        Card card (player); card.begin(); card.run (1.5);
        const auto n = player.glass.count(), many = (int64_t) (RATE / 5);
        std::vector<float> in, out; for (auto i = n - many; i < n; i++) { in.push_back (player.glass.at (Glass::inL, i)); out.push_back (player.glass.at (Glass::outL, i)); }
        const double down = 20 * std::log10 (level (out, 5000, 0, in.size()) / level (in, 5000, 0, in.size()));
        expectWithinAbsoluteError ((double) player.glass.value (t.value, n - 1), down, 1.2, juce::String (t.effect["type"].get<std::string>()));
        expectLessThan (down, -6.);
      }
    }

    void byHand() {
      Json tone = preset ("waveform", 0);
      tone["params"].update (Json { { "shape", "sine" }, { "attack", .002 }, { "sustain", 1 }, { "decay", .01 }, { "release", .02 }, { "level", 1 }, { "octave", 0 }, { "semi", 0 }, { "fine", 0 } });
      const Json plays { { "type", "waveform" }, { "sources", { { "waveform", tone } } } };
      const auto p = std::make_shared<Project> (song (Json::array ({ track ("w", Json::array(), plays), track ("a", Json::array ({ block ("x", 2, 20) })) })));
      const SoundMap s { { "x", sound (20, [] (int, int64_t) { return 0.f; }) } };
      Player player; player.prepare (RATE, 256); player.open (p, s);
      Card card (player);
      const auto pause = [&] (double t) { card.run (t, 1); };
      const auto level = [&] (double back, double t) { float most = 0; const auto end = card.heard.l.size() - (size_t) (back * RATE); for (auto i = end - (size_t) (t * RATE); i < end; i++) most = std::max (most, std::abs (card.heard.l[i])); return most; };
      const auto pitch = [&] (double t) { int ups = 0; for (auto i = card.heard.l.size() - (size_t) (t * RATE); i < card.heard.l.size(); i++) ups += card.heard.l[i - 1] < 0 && card.heard.l[i] >= 0; return ups / t; };

      beginTest ("A note that is played by hand is heard soon, also while the song stands still");
      player.hands.ready ("w"); pause (.4);
      expectEquals (level (0, .1), 0.f);
      std::vector<double> late;
      for (int i = 0; i < 12; i++) {
        const auto before = card.heard.l.size();
        player.hands.on ("w", 69, 100); pause (.08 + .003 * i); player.hands.off ("w", 69); pause (.1);
        late.push_back ((double) (firstLoud (card.heard.l, before) - before) / RATE);
      }
      expectLessThan (*std::ranges::max_element (late), .03, "seconds until a note is heard");
      expectLessThan (*std::ranges::max_element (late) - *std::ranges::min_element (late), .009, "and how much that differs");
      expectEquals (level (0, .02), 0.f);

      beginTest ("A held note goes on without a click when the song begins, is changed, and stops");
      card.heard = {};
      player.hands.on ("w", 57, 100); pause (.3);
      const float loud = level (0, .1), steps = 1.3f * step (card.heard.l);
      expect (loud > .05f);
      for (const auto& [what, act] : std::vector<std::pair<const char*, std::function<void()>>> { { "play", [&] { player.play(); } }, { "an edit", [&] { player.open (p, s); } }, { "seek", [&] { player.seek (4); } }, { "stop", [&] { player.stop(); } }, { "an edit after that", [&] { player.open (p, s); } }, { "play again", [&] { player.play(); } }, { "stop again", [&] { player.stop(); } } }) {
        const auto before = card.heard.l.size();
        act(); pause (.4);
        expectLessThan (step (card.heard.l, before), steps, what);
        for (double t = 0; t < .38; t += .02) expectWithinAbsoluteError (level (t, .02), loud, loud * .1f, juce::String (what) + ", " + juce::String (t, 2) + " s before the end");
      }
      expectWithinAbsoluteError (pitch (.3), 220., 7.);

      beginTest ("The wheels bend and hold what is played by hand");
      player.hands.turn ("w", Hands::Wheel::bend, 12); pause (.4); expectWithinAbsoluteError (pitch (.3), 440., 7.);
      player.hands.turn ("w", Hands::Wheel::bend, 0); pause (.4); expectWithinAbsoluteError (pitch (.3), 220., 7.);
      player.hands.turn ("w", Hands::Wheel::sustain, 1); player.hands.off ("w", 57); pause (.3); expectWithinAbsoluteError (level (0, .1), loud, loud * .1f, "the pedal holds it");
      player.hands.turn ("w", Hands::Wheel::sustain, 0); pause (.3); expectEquals (level (0, .1), 0.f, "and lets go");
      player.hands.on ("w", 57, 100); player.hands.on ("w", 60, 100); pause (.2); expect (level (0, .1) > loud); player.hands.silence(); pause (.2); expectEquals (level (0, .1), 0.f, "silence");

      beginTest ("A note that is held while its instrument changes rings out");
      player.hands.on ("w", 57, 100); pause (.2);
      auto other = tone; other["params"]["octave"] = 1;
      const auto higher = std::make_shared<Project> (song (Json::array ({ track ("w", Json::array(), { { "type", "waveform" }, { "sources", { { "waveform", other } } } }) })));
      player.open (higher, {}); pause (.3); expectWithinAbsoluteError (pitch (.2), 220., 7.);
      player.hands.off ("w", 57); pause (.2); expectEquals (level (0, .1), 0.f);
      player.hands.on ("w", 57, 100); pause (.4); expectWithinAbsoluteError (pitch (.2), 440., 7.);
      player.hands.off ("w", 57); pause (.2);

      beginTest ("What lanes move is where it belongs while the song stands still");
      const auto moving = std::make_shared<Project> (song (Json::array ({ track ("w", Json::array(), { { "type", "waveform" }, { "sources", { { "waveform", tone } } }, { "lanes", Json::array ({ { { "id", "volume" }, { "points", { { 0, 0 }, { 10, 0 }, { 10, -20 } } } }, { { "id", "snd.waveform.octave" }, { "points", { { 0, 0 }, { 20, 1 } } } } }) } }) })));
      player.open (moving, {}, 5.); pause (.2); player.hands.on ("w", 57, 100); pause (.4);
      expectWithinAbsoluteError (level (0, .1), loud, loud * .1f); expectWithinAbsoluteError (pitch (.2), 220., 7.);
      player.seek (15); pause (.4); expectWithinAbsoluteError (level (0, .1), loud * .1f, loud * .02f);
      player.hands.silence(); player.seek (25); pause (.4); player.hands.on ("w", 57, 100); pause (.4); expectWithinAbsoluteError (pitch (.2), 440., 7.);
      player.hands.silence(); pause (.1);

      beginTest ("Dragging the playhead sounds the recordings that are there");
      player.open (std::make_shared<Project> (song (Json::array ({ track ("a", Json::array ({ block ("x", 0, 20), block ("y", 40, 40) })) }))), { { "x", sound (20, sine (1000)) }, { "y", sound (40, sine (500)) } }, 0.);
      pause (.2);
      for (int i = 0; i < 12; i++) { player.hands.scrub (3 + i * .1); pause (.045); }
      expect (level (0, .1) > .2f); expectWithinAbsoluteError (pitch (.2), 1000., 30.);
      pause (.3); expectEquals (level (0, .05), 0.f);
      for (int i = 0; i < 12; i++) { player.hands.scrub (50 + i * .1); pause (.045); }
      expectWithinAbsoluteError (pitch (.2), 500., 30.);

      beginTest ("Says where the song was when somebody played a note");
      expect (! player.heard (juce::Time::getHighResolutionTicks(), 0));
      player.seek (1); player.play(); pause (1);
      /* The song goes on from where the last block began, and that was between these two moments. A busy computer can put a while between them. */
      const auto second = juce::Time::getHighResolutionTicksPerSecond();
      const auto block = [&] { const auto before = juce::Time::getHighResolutionTicks(); pause (256 / RATE); const auto after = juce::Time::getHighResolutionTicks(); return std::pair { after, (double) (after - before) / (double) second }; };
      const auto between = [&] (std::optional<double> x, double from, double held) { expect (x.has_value()); if (x) expect (*x > from - 1e-4 && *x < from + held + 1e-4, juce::String (*x, 4) + " is not between " + juce::String (from, 4) + " and " + juce::String (from + held, 4)); };
      auto [at, held] = block();
      const auto now = player.heard (at, .02);
      between (now, player.position() - 256 / RATE - .02, held);
      expectWithinAbsoluteError (player.heard (at + second / 2, .02).value_or (0), now.value_or (0) + .5, 1e-6);
      player.stop(); pause (.1); player.seek (4); pause (.1);
      player.play (true); pause (.5);
      std::tie (at, held) = block();
      between (player.heard (at, 0), 2 + std::ceil (.5 * RATE / 256) * 256 / RATE, held); // two seconds of count-in began half a second ago, in whole blocks
      expectEquals (player.gaps(), 0);
    }

    void metronome() {
      beginTest ("The metronome is on the beat, also after a loop and when the effects are late");
      for (const bool late : { false, true }) {
        const auto p = song (Json::array ({ track ("a", Json::array ({ block ("x", 0, 20) }), late ? Json { { "effects", Json::array ({ effect ("e", "eq", { { "linear", "low" } }) }) } } : Json::object()) }), { { "bpm", 120 }, { "meter", Json::array ({ { { "bar", 0 }, { "beats", 4 }, { "unit", 4 } }, { { "bar", 1 }, { "beats", 3 }, { "unit", 8 } } }) } });
        Player player; player.prepare (RATE, 300);
        player.setMetronome (true); player.setLoop (true); player.setRange (1, 2.75);
        player.open (std::make_shared<Project> (p), { { "x", sound (20, [] (int, int64_t) { return 0.f; }) } }, 0.);
        Card card (player, 300);
        while (! player.ready()) juce::Thread::sleep (1);
        player.play (true); card.run (6);
        std::vector<int> hits; // beats begin after at least 50 ms of silence, or right after the one before
        for (size_t i = 1, quiet = 10000; i < card.heard.l.size(); i++) { if (card.heard.l[i] != 0) { if (quiet > 1000) hits.push_back ((int) i - 1); quiet = 0; } else quiet++; }
        // a bar of quarters, and then the loop, which is half of the first bar and half of one of three eighths and a bit more
        const std::vector<double> beats { 0, .5, 1, 1.5, 2, 2.5, 3, 3.25, 3.5, 3.75, 4.25, 4.75, 5, 5.25 };
        expect (hits.size() >= beats.size(), juce::String ((int) hits.size()));
        if (hits.size() >= beats.size()) for (size_t i = 0; i < beats.size(); i++) expectWithinAbsoluteError ((double) (hits[i] - hits[0]) / RATE, beats[i], 1.5 / RATE, "beat " + juce::String ((int) i + 1));
        expect (! player.counting());
      }
    }

    void disk() {
      beginTest ("A long sound comes from the disk in time, and only a little of it stays in memory");
      const auto p = song (Json::array ({ track ("a", Json::array ({ block ("x", 0, 100) })), track ("b", Json::array ({ block ("x", 1, 60, 35.5) })) }));
      const auto x = sound (100, noise (5));
      expect (x->streamed);
      Player player; player.prepare (RATE, 512); player.open (std::make_shared<Project> (p), { { "x", x } }); player.play();
      Card card (player, 512);
      const auto at = card.begin();
      int most = 0;
      for (int i = 0; i < 12; i++) { card.run (1, 12); int here = 0; for (int k = 0; k < x->count(); k++) here += x->at (k) != nullptr; most = std::max (most, here); }
      expectEquals (player.gaps(), 0);
      expectLessThan (most, 40); // of 68, at twelve times the speed
      const auto n = noise (5);
      float off = 0;
      for (int64_t i = 200; i < 40000; i++) off = std::max (off, std::abs (card.heard.l[at + (size_t) i] - n (0, i + 1))); // the very first sample is silent, since the block fades in
      expectLessThan (off, 1e-6f);
      player.seek (70);
      for (int i = 0; i < 2000 && player.position() <= 70; i++) { card.run (512 / RATE); juce::Thread::sleep (1); } // until the disk is there
      const double place = player.position();
      expectWithinAbsoluteError (place, 70.0, .1);
      card.run (2, 12);
      expectEquals (player.gaps(), 0);
      expectWithinAbsoluteError (player.position(), place + 2, .05);
    }

    void rates() {
      beginTest ("Sounds are brought to another sample rate");
      for (const auto& [from, to] : std::vector<std::pair<double, double>> { { 48000, 44100 }, { 44100, 48000 }, { 96000, 44100 }, { 22050, 44100 }, { 44100, 96000 }, { 192000, 44100 } }) {
        const auto what = juce::String (from / 1000) + " to " + juce::String (to / 1000) + " kHz";
        const double top = std::min (from, to) * .45;
        for (const double hz : { 50.0, 997.0, top }) {
          const auto s = atRate (std::make_unique<Made> (1, 1, sine (hz, .5f, from), from), to);
          expectWithinAbsoluteError ((double) s->length, to, 1.0, what);
          std::vector<float> x ((size_t) to);
          float* const out[1] { x.data() };
          s->read (out, 0, (int) to);
          const auto want = sine (hz, .5f, to);
          double off = 0;
          for (int64_t i = (int64_t) (to * .1); i < (int64_t) (to * .9); i++) off = std::max (off, (double) std::abs (x[(size_t) i] - want (0, i)));
          expectLessThan (off, 5e-5, what + " at " + juce::String (hz) + " Hz");
        }
        if (to < from) { // nothing of what is too high for the new rate may come back as another tone
          const auto s = atRate (std::make_unique<Made> (1, 1, sine (to * .56, .5f, from), from), to);
          std::vector<float> x ((size_t) to);
          float* const out[1] { x.data() };
          s->read (out, 0, (int) to);
          float most = 0;
          for (size_t i = (size_t) (to * .1); i < (size_t) (to * .9); i++) most = std::max (most, std::abs (x[i]));
          expectLessThan (most, 5e-5f, what);
        }
      }
      const auto reading = atRate (std::make_unique<Made> (2, 2, noise (3), 48000), 44100);
      std::vector<float> a (20000), b (20000), c (20000), d (20000);
      float* const all[2] { a.data(), b.data() };
      reading->read (all, 1000, 20000);
      for (int at = 0; at < 20000; at += 777) { float* const some[2] { c.data() + at, d.data() + at }; reading->read (some, 1000 + at, std::min (777, 20000 - at)); }
      expect (a == c && b == d, "in parts it is the same as at once");
    }

    /* One second of a tone that rises from 200 Hz to 6 kHz, the right side half as loud. Made with ffmpeg 6 from such a WAV:
         tagged.mp3  -c:a libmp3lame -b:a 128k                 says how much silence its encoder added
         bare.mp3    the same with -write_xing 0               does not, so the sound comes later, in Chrome as well
         varied.mp3  -c:a libmp3lame -write_xing 0 -q:a 4      frames of different sizes
         low.mp3     -c:a libmp3lame -ar 22050 -b:a 64k
         chirp.*     -c:a libvorbis -q:a 4, flac, libopus -b:a 96k, aac -b:a 128k */
    void packed() {
      const juce::File folder (juce::SystemStats::getEnvironmentVariable ("DAW_SOUNDS", DAW_SOUNDS));
      const auto tone = [] (int64_t i) { const double t = (double) i / RATE; return i < 0 || t >= 1 ? 0.f : .5f * (float) std::sin (2 * std::numbers::pi * (200 * t + 2900 * t * t)); };
      struct Case { const char* name; int64_t length; int late; float most; };
      std::vector<Case> cases { { "tagged.mp3", 44100, 0, .1f }, { "bare.mp3", 46080, 1105, .1f }, { "varied.mp3", 46080, 1105, .1f }, { "low.mp3", 44100, 0, .1f }, { "chirp.ogg", 44100, 0, .1f }, { "chirp.flac", 44100, 0, 2e-5f }, { "chirp.opus", 44100, 0, .1f } };
     #if JUCE_LINUX
      if (juce::File ("/usr/bin/ffmpeg").existsAsFile() || juce::File ("/usr/local/bin/ffmpeg").existsAsFile()) cases.push_back ({ "chirp.m4a", 44100, 0, .1f });
      else logMessage ("M4A was not tried, since there is no ffmpeg here.");
     #else
      cases.push_back ({ "chirp.m4a", 44100, 0, .1f });
     #endif
      const auto temporary = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("daw-test", {}, false);
      for (const auto& k : cases) {
        beginTest (juce::String ("Reads ") + k.name + " as Chrome does");
        try {
          const auto s = atRate (openFile (folder.getChildFile (k.name), { false, temporary }), RATE);
          expectEquals (s->sides, 2);
          expectWithinAbsoluteError ((double) s->length, (double) k.length, 1.0);
          std::vector<float> l (46080), r (46080);
          float* const out[2] { l.data(), r.data() };
          s->read (out, 0, 46080);
          // the place where it fits best
          std::pair<double, int> best { 1e9, 0 };
          for (int late = -2400; late <= 2400; late++) { double off = 0; for (int i = 5000; i < 5400; i++) off += std::abs (l[(size_t) (i + late)] - tone (i)); best = std::min (best, { off, late }); }
          expectEquals (best.second, k.late);
          float off = 0, sides = 0;
          for (int i = 3000; i < 30000; i++) { off = std::max (off, std::abs (l[(size_t) (i + k.late)] - tone (i))); sides = std::max (sides, std::abs (r[(size_t) i] - l[(size_t) i] / 2)); }
          expectLessThan (off, k.most); expectLessThan (sides, k.most);
        } catch (const std::exception& e) { expect (false, e.what()); }
      }
      temporary.deleteRecursively();
    }

    void writing() {
      const auto temporary = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("daw-test", {}, false);
      temporary.createDirectory();
      const auto n = noise (4);
      std::vector<float> l (3000), r (3000);
      for (int i = 0; i < 3000; i++) { l[(size_t) i] = n (0, i) * 6; r[(size_t) i] = i < 1000 ? 0 : n (1, i); } // the left goes over full scale
      for (const int bits : { 16, 24, 32 }) {
        beginTest ("Writes WAV files with " + juce::String (bits) + " bits");
        const auto f = temporary.getChildFile (juce::String (bits) + ".wav");
        { WavWriter w (f, 48000, bits); w.write (l.data(), r.data(), 1000); w.write (l.data() + 1000, r.data() + 1000, 2000); w.close(); }
        expectEquals (f.getSize(), (juce::int64) (44 + 3000 * 2 * bits / 8));
        const auto s = openFile (f, {});
        expectEquals (s->length, (int64_t) 3000); expectEquals (s->rate, 48000.0); expectEquals (s->sides, 2);
        std::vector<float> a (3000), b (3000);
        float* const out[2] { a.data(), b.data() };
        s->read (out, 0, 3000);
        float off = 0, quiet = 0;
        for (size_t i = 0; i < 3000; i++) { off = std::max ({ off, std::abs (a[i] - (bits == 32 ? l[i] : std::clamp (l[i], -1.f, 1.f))), std::abs (b[i] - r[i]) }); if (i < 1000) quiet = std::max (quiet, std::abs (b[i])); }
        expectLessOrEqual (off, bits == 32 ? 0.f : bits == 24 ? 1.5f / 8388608 : 2.f / 32768);
        expectEquals (quiet, 0.f, "silence stays silent");
      }
      temporary.deleteRecursively();
    }

    void saving() {
      const auto temporary = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("daw-test", {}, false);
      const auto folder = temporary.getChildFile ("Made up");
      folder.getChildFile ("Audio").createDirectory();
      const auto accented = juce::String::fromUTF8 ("Caf\xc3\xa9 1.wav"), apartName = juce::String::fromUTF8 ("Cafe\xcc\x81 1.wav");
      { const std::vector<float> x (500, .25f); WavWriter w (folder.getChildFile ("Audio").getChildFile (apartName), RATE, 24); w.write (x.data(), x.data(), 500); w.close(); }
      Json p { { "version", 24 }, { "name", "Made up" }, { "volume", .5 }, { "bpm", 91.5 }, { "channels", Json::array ({ track ("a", Json::array ({ block ("x", 0, .01), block ("gone", 1, 1) }), { { "later", "something that only a newer version knows" }, { "sources", { { "synth", { { "cutoff", 1234.5 } } } } } }) }) }, { "master", { { "effects", Json::array() } } }, { "stage", { 1, 2, 3 } } };
      const Json index { { "app", "Homemade DAW" }, { "format", 1 }, { "name", "Made up" }, { "saved", "2026-01-01T00:00:00.000Z" }, { "files", Json::array ({ { { "id", "x" }, { "name", accented.toStdString() }, { "file", accented.toStdString() } }, { { "id", "gone" }, { "name", "gone.wav" }, { "missing", true } } }) }, { "project", p } };
      const auto text = index.dump();
      folder.getChildFile ("project.json").replaceWithData (text.data(), text.size());

      beginTest ("Finds sounds whose names are written another way");
      expect (decomposed (accented) == decomposed (apartName) && decomposed (accented) != decomposed ("Cafe 1.wav"));
      ProjectFile file (folder);
      const auto sounds = file.sounds (RATE);
      expectEquals ((int) sounds.size(), 1);
      expect (file.lost == std::vector<std::string> { "gone.wav" });

      beginTest ("Saves a project with everything in it, also what it does not know");
      const auto to = temporary.getChildFile (juce::String::fromUTF8 ("Another n\xc3\xa4me"));
      file.saveTo (to);
      ProjectFile again (to);
      expect (again.project.name == to.getFileName().toStdString());
      auto a = file.index, b = again.index;
      for (auto* j : { &a, &b }) { j->erase ("saved"); j->erase ("name"); (*j)["project"].erase ("name"); }
      expect (a == b && a.dump() == b.dump(), "nothing changed but the name and the time");
      expectEquals ((int) again.sounds (RATE).size(), 1);
      expectEquals (to.getChildFile ("Audio").getNumberOfChildFiles (juce::File::findFiles), 1);
      again.saveTo (to); // over itself
      expectEquals ((int) ProjectFile (to).sounds (RATE).size(), 1);

      beginTest ("Opens zips, with or without a folder in them");
      for (const juce::String top : { "", "Made up/" }) {
        juce::ZipFile::Builder zip;
        zip.addEntry (std::make_unique<juce::MemoryInputStream> ("x", 1, true), 5, "__MACOSX/" + top + "project.json", juce::Time());
        zip.addFile (folder.getChildFile ("project.json"), 9, top + "project.json");
        zip.addFile (folder.getChildFile ("Audio").getChildFile (apartName), 0, top + "Audio/" + apartName);
        const auto f = temporary.getChildFile (top.isEmpty() ? "flat.zip" : "folder.zip");
        { juce::FileOutputStream out (f); zip.writeToStream (out, nullptr); }
        ProjectFile z (f);
        expect (z.project.name == "Made up");
        expectEquals ((int) z.sounds (RATE).size(), 1);
      }
      temporary.deleteRecursively();
    }

    void older() {
      beginTest ("Opens projects from before there were buses, lanes, sends, colors and fades");
      /* What versions 1 to 5 of the Chrome version wrote: a strip with less in it or none, no effects, and nothing about the rest. */
      const auto old = [] (int version, Json strip) {
        Json c { { "id", "a" }, { "name", "a" }, { "type", "audio" }, { "clips", Json::array ({ { { "id", "k" }, { "kind", "audio" }, { "fileId", "x" }, { "start", 0 }, { "offset", 0 }, { "length", 1 } } }) }, { "sources", { { "audio", { { "params", { { "level", .5 } } } } } } } };
        if (! strip.is_null()) c["strip"] = std::move (strip);
        return Project::from ({ { "version", version }, { "bpm", 90 }, { "channels", Json::array ({ c }) } });
      };
      const SoundMap sounds { { "x", sound (1, sine (100)) } };
      const auto at = [] (const Sides& s) { return std::pair (s.l[10000], s.r[10000]); };
      const auto a = at (whole (old (1, nullptr), sounds)), b = at (whole (old (2, { { "volume", -6 }, { "pan", 0 }, { "spread", 1 } }), sounds)), c = at (whole (old (2, { { "volume", 0 }, { "pan", 0 }, { "spread", 0 } }), sounds));
      const float x = .8f * .5f * .5f * std::sin (2 * 3.14159265f * 100 * 10000 / 44100);
      expectWithinAbsoluteError (a.first, x, 1e-5f, "without a strip"); expectEquals (a.first, a.second);
      expectWithinAbsoluteError (b.first, x * .50119f, 1e-5f, "at -6 dB"); expectWithinAbsoluteError (b.second, x * .50119f, 1e-5f);
      expectWithinAbsoluteError (c.first, c.second, 1e-6f, "with no spread, which is mono"); expect (std::abs (c.first) > .05f);
      const auto p = old (3, { { "volume", 0 }, { "left", -1 }, { "right", 1 } });
      expectEquals ((int) p.meter.size(), 1); expectEquals (p.meter[0].beats, 4); expectEquals (p.channels[0].blocks[0].fadeIn, 0.0); expectEquals (p.volume, .8); // the fader as it was then
      try { Project::from ({ { "version", 25 }, { "channels", Json::array() } }); expect (false, "a project of a newer version was opened"); } catch (const std::runtime_error&) {}
    }

    void broken() {
      beginTest ("Says what is wrong with a file instead of falling over");
      const auto temporary = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("daw-test", {}, false);
      temporary.createDirectory();
      const auto refused = [&] (const juce::String& what, const juce::File& f) { try { ProjectFile p (f); expect (false, what + " was opened"); } catch (const std::runtime_error& e) { expect (juce::String (e.what()).endsWithChar ('.'), e.what()); } };
      refused ("nothing", temporary.getChildFile ("none"));
      refused ("an empty folder", temporary);
      const auto f = temporary.getChildFile ("a.zip");
      f.replaceWithText ("not a zip"); refused ("text", f);
      { juce::ZipFile::Builder zip; zip.addEntry (std::make_unique<juce::MemoryInputStream> ("x", 1, true), 5, "readme.txt", juce::Time()); f.deleteFile(); juce::FileOutputStream out (f); zip.writeToStream (out, nullptr); }
      refused ("a zip of something else", f);
      const auto index = temporary.getChildFile ("project.json");
      for (const char* text : { "", "{", "[]", "{\"app\":\"Homemade DAW\"}", "{\"app\":\"Homemade DAW\",\"files\":[],\"project\":5}", "{\"app\":\"Homemade DAW\",\"format\":2,\"files\":[],\"project\":{\"channels\":[]}}", "{\"app\":\"Other\",\"files\":[],\"project\":{\"channels\":[]}}" }) { index.replaceWithText (text); refused (text, temporary); }

      beginTest ("Mends a project with impossible values in it");
      const auto p = song (Json::array ({ track ("a", Json::array ({ block ("x", -5, 2), block ("x", 1, -1), { { "kind", "audio" } }, 7, block ("x", 0, 1) }), { { "to", "nowhere" }, { "strip", { { "volume", 1e9 }, { "left", "far" } } }, { "sends", Json::array ({ 3, { { "to", "nobody" } } }) } }), 5 }), { { "buses", Json::array ({ track ("b", Json::array(), { { "to", "c" } }), track ("c", Json::array(), { { "to", "b" } }) }) } });
      const auto out = whole (p, { { "x", sound (1, noise (1)) } });
      for (float x : out.l) if (! std::isfinite (x) || std::abs (x) > 100) { expect (false, "it comes out as " + juce::String (x)); break; }
      expectGreaterThan ((int) out.l.size(), 40000);

      beginTest ("A sound that ends in the middle of its file is played as far as it goes");
      const auto wav = temporary.getChildFile ("cut.wav");
      { const std::vector<float> x (44100, .5f); WavWriter w (wav, RATE, 24); w.write (x.data(), x.data(), 44100); w.close(); }
      juce::MemoryBlock bytes; wav.loadFileAsData (bytes); bytes.setSize (100000); wav.replaceWithData (bytes.getData(), bytes.getSize());
      try { const auto s = openFile (wav, {}); std::vector<float> a (44100), b (44100); float* const to[2] { a.data(), b.data() }; s->read (to, 0, 44100); expectWithinAbsoluteError (a[10000], .5f, 1e-4f); expectEquals (a[30000], 0.f); }
      catch (const std::exception& e) { expect (false, e.what()); }
      temporary.deleteRecursively();
    }
  };
  EngineTests engineTests;
}
