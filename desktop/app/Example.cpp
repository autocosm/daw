#include "Example.h"

#include "../engine/Catalog.h"
#include "../engine/Render.h"

#include <cmath>
#include <numbers>

namespace {
  using daw::Json;
  constexpr double RATE = 44100, BEAT = .5, BAR = 4 * BEAT;
  constexpr int BARS = 30;

  double tone (double hz, double t) { return std::sin (2 * std::numbers::pi * hz * t); }
  double note (int n) { return 440 * std::exp2 ((n - 69) / 12.0); }

  template <typename F> void write (const juce::File& f, double seconds, F sound) {
    daw::WavWriter w (f, RATE, 24);
    std::vector<float> l, r;
    const auto all = (int64_t) (seconds * RATE);
    for (int64_t at = 0; at < all; ) {
      l.clear(); r.clear();
      for (; at < all && l.size() < 4096; at++) {
        const double t = (double) at / RATE, edge = std::min (1.0, (seconds - t) / .01);
        const auto [a, b] = sound (t);
        l.push_back ((float) (a * edge)); r.push_back ((float) (b * edge));
      }
      w.write (l.data(), r.data(), (int) l.size());
    }
    w.close();
  }
}

juce::File makeExample (const juce::File& folder) {
  const auto to = folder.getNonexistentChildFile ("Example song", {}, false), sounds = to.getChildFile ("Audio");
  if (! sounds.createDirectory()) throw std::runtime_error ("Nothing can be saved in " + folder.getFullPathName().toStdString() + ".");
  juce::Random random (3);
  const auto hiss = [&] { return random.nextDouble() * 2 - 1; };
  using Pair = std::pair<double, double>;
  static constexpr int roots[] { 33, 29, 36, 31 }; // A, F, C, G

  write (sounds.getChildFile ("Kick.wav"), .4, [&] (double t) { const double x = .8 * std::exp (-9 * t) * tone (45 + 30 * std::exp (-30 * t), t); return Pair { x, x }; });
  write (sounds.getChildFile ("Snare.wav"), .3, [&] (double t) { const double body = .3 * std::exp (-22 * t) * tone (190, t); return Pair { body + .35 * std::exp (-16 * t) * hiss(), body + .35 * std::exp (-16 * t) * hiss() }; });
  double old = 0;
  write (sounds.getChildFile ("Hat.wav"), .12, [&] (double t) { const double x = hiss(), high = (x - old) * .5; old = x; return Pair { .3 * std::exp (-45 * t) * high, .3 * std::exp (-45 * t) * high }; });
  write (sounds.getChildFile ("Bass.wav"), 4 * BAR, [&] (double t) {
    const int bar = std::min (3, (int) (t / BAR)); const double in = std::fmod (t, BEAT / 2), hz = note (roots[bar]);
    const double x = .45 * std::exp (-5 * in) * std::min (1.0, in / .004) * std::tanh (1.6 * (tone (hz, t) + .4 * tone (2 * hz, t)));
    return Pair { x, x };
  });
  write (sounds.getChildFile ("Chords.wav"), 4 * BAR, [&] (double t) {
    const int bar = std::min (3, (int) (t / BAR)); const double in = std::fmod (t, BAR), swell = std::min (1.0, in / .3) * std::min (1.0, (BAR - in) / .3);
    double l = 0, r = 0;
    for (const int step : { 24, 28, 31, 36 }) { const double hz = note (roots[bar] + step - (step == 28 && bar == 0 ? 1 : 0)); l += tone (hz * .998, t) + .3 * tone (hz * 1.996, t); r += tone (hz * 1.002, t) + .3 * tone (hz * 2.004, t); }
    return Pair { .05 * swell * l, .05 * swell * r };
  });
  write (sounds.getChildFile ("Air, a long file.wav"), BARS * BAR, [&, a = 0.0, b = 0.0] (double t) mutable { const double open = .02 + .015 * std::sin (t / 3); a += (hiss() - a) * open; b += (hiss() - b) * open; return Pair { .5 * a, .5 * b }; });

  Json files = Json::array(), channels = Json::array(), buses = Json::array();
  int ids = 0;
  const auto file = [&] (const char* name) { files.push_back ({ { "id", name }, { "name", std::string (name) + ".wav" }, { "file", std::string (name) + ".wav" } }); };
  for (const auto* n : { "Kick", "Snare", "Hat", "Bass", "Chords", "Air, a long file" }) file (n);
  const auto block = [&] (const char* sound, double start, double length, double offset = 0) { return Json { { "id", "k" + std::to_string (++ids) }, { "kind", "audio" }, { "name", sound }, { "fileId", sound }, { "start", start }, { "offset", offset }, { "length", length } }; };
  const auto channel = [&] (const char* name, int color, Json blocks, Json more) {
    Json c { { "id", name }, { "name", name }, { "type", "audio" }, { "color", color }, { "to", "" }, { "strip", { { "volume", 0 }, { "pan", 0 }, { "left", -1 }, { "right", 1 }, { "stereo", true }, { "mute", false }, { "solo", false } } }, { "clips", std::move (blocks) }, { "effects", Json::array() }, { "sources", { { "audio", { { "level", 1 } } } } } };
    c.merge_patch (more);
    channels.push_back (std::move (c));
  };
  const auto preset = [] (const daw::Schema& s, std::string_view name) { // all settings, with those of a preset
    Json out = Json::object();
    for (const auto& x : s.all) { if (x.standard.text.empty()) out[x.id] = x.standard.number; else out[x.id] = x.standard.text; }
    for (const auto& [as, settings] : s.presets) if (as == name) out.update (settings);
    return out;
  };
  const auto effect = [&] (const char* type, const char* name) { return Json { { "id", "e" + std::to_string (++ids) }, { "type", type }, { "on", true }, { "params", preset (daw::Schema::effect (type), name) } }; };
  const auto bus = [&] (const char* id, const char* name, double volume, Json effects, bool fx = false) { buses.push_back ({ { "id", id }, { "name", name }, { "to", "" }, { "fx", fx }, { "strip", { { "volume", volume }, { "left", -1 }, { "right", 1 }, { "stereo", true } } }, { "effects", std::move (effects) } }); };
  const auto note = [] (double beat, double beats, int key, int vel) { return Json { { "t", beat * BEAT }, { "d", beats * BEAT }, { "note", key }, { "vel", vel } }; };
  /* The same four bars of notes from one bar to another. */
  const auto phrases = [&] (int from, int to_, const Json& notes) { Json out = Json::array(); for (int bar = from; bar < to_; bar += 4) out.push_back ({ { "id", "k" + std::to_string (++ids) }, { "kind", "notes" }, { "name", "Notes" }, { "start", bar * BAR }, { "offset", 0 }, { "length", std::min (4, to_ - bar) * BAR }, { "notes", notes } }); return out; };
  const auto send = [] (double level) { return Json::array ({ { { "to", "room" }, { "level", level }, { "pre", false } } }); };
  const auto beats = [&] (const char* sound, double length, std::initializer_list<double> at) { Json out = Json::array(); for (int bar = 2; bar < BARS - 2; bar++) for (double b : at) out.push_back (block (sound, bar * BAR + b * BEAT, length)); return out; };
  const auto bars = [&] (const char* sound, int from, int to_) { Json out = Json::array(); for (int bar = from; bar < to_; bar += 4) out.push_back (block (sound, bar * BAR, std::min (4, to_ - bar) * BAR)); return out; };
  channel ("Kick", 18, beats ("Kick", .4, { 0, 2, 2.5 }), { { "to", "drums" } });
  channel ("Snare", 20, beats ("Snare", .3, { 1, 3 }), { { "to", "drums" }, { "strip", { { "volume", -4 } } } });
  channel ("Hat", 22, beats ("Hat", .12, { 0, .5, 1, 1.5, 2, 2.5, 3, 3.5 }), { { "to", "drums" }, { "strip", { { "volume", -8 }, { "left", -.2 } } } });
  channel ("Bass", 25, bars ("Bass", 2, BARS - 2), { { "strip", { { "volume", -3 } } } });
  channel ("Chords, left", 28, bars ("Chords", 0, BARS), { { "to", "wide" }, { "strip", { { "left", -1 }, { "right", .2 } } }, { "lanes", Json::array ({ { { "id", "volume" }, { "points", { { 0, -30 }, { 8, -6 }, { 50, -6 }, { 60, -40 } } } } }) } });
  channel ("Chords, right", 30, bars ("Chords", 8, BARS - 6), { { "to", "wide" }, { "strip", { { "volume", -9 }, { "left", -.2 }, { "right", 1 } } } });
  Json air = Json::array ({ block ("Air, a long file", 0, BARS * BAR) });
  air[0]["fadeIn"] = 6; air[0]["fadeOut"] = 8;
  channel ("Air", 33, air, { { "strip", { { "volume", -6 } } } });
  Json turned = Json::array ({ block ("Air, a long file", 20, 20, 30) });
  turned[0]["fadeIn"] = 3; turned[0]["fadeOut"] = 3;
  channel ("Air again", 34, turned, { { "strip", { { "volume", -10 } } }, { "lanes", Json::array ({ { { "id", "left" }, { "points", { { 20, -1 }, { 40, 1 } } } } }) } });

  Json keys = Json::array(), pluck = Json::array(), bells = Json::array(), hits = Json::array();
  for (int bar = 0; bar < 4; bar++) {
    const int root = roots[bar], third = root + (bar == 0 ? 27 : 28);
    for (const double at : { 0., 1.5, 3. }) for (const int key : { root + 24, third, root + 31 }) keys.push_back (note (bar * 4 + at, .9, key, at == 0 ? 90 : 64));
    for (int i = 0; i < 16; i++) { const int tones[] { root + 24, third, root + 31, root + 36 }; pluck.push_back (note (bar * 4 + i * .25, .2, tones[i * 3 % 4] + (i % 8 > 4 ? 12 : 0), i % 4 ? 60 : 100)); }
    bells.push_back (note (bar * 4 + 2, 2, root + 43, 70));
    for (int i = 0; i < 8; i++) hits.push_back (note (bar * 4 + i * .5 + .25, .1, i % 3 == 0 ? 46 : i % 3 == 1 ? 50 : 47, i % 2 ? 50 : 80));
  }
  const auto& synth = daw::Schema::source ("synth"); const auto& additive = daw::Schema::source ("additive"); const auto& midi = daw::Schema::source ("midi");
  Json pads = daw::Schema::catalog().at ("sources").at ("drums").at ("kits").at ("Percussion kit");
  int pad = 0;
  for (auto& x : pads) x["id"] = "d" + std::to_string (pad++);
  channel ("Piano", 3, phrases (6, BARS - 4, keys), { { "type", "midi" }, { "sources", { { "midi", { { "parts", Json::array ({ { { "id", "p" }, { "params", preset (midi, "Acoustic grand piano") } } }) } } } } }, { "strip", { { "volume", -9 }, { "left", -.8 }, { "right", .5 } } }, { "sends", send (-9) } });
  channel ("Pluck", 6, phrases (10, BARS - 8, pluck), { { "type", "synth" }, { "sources", { { "synth", { { "params", preset (synth, "Muted pluck") } } } } }, { "strip", { { "volume", -7 } } }, { "sends", send (-6) }, { "effects", Json::array ({ effect ("delay", "Ping-pong eighths") }) } });
  channel ("Bells", 9, phrases (2, BARS - 4, bells), { { "type", "additive" }, { "sources", { { "additive", { { "params", preset (additive, "Glass bell") } } } } }, { "strip", { { "volume", -8 }, { "left", 0 } } }, { "sends", send (-3) } });
  channel ("Percussion", 12, phrases (6, BARS - 4, hits), { { "type", "drums" }, { "to", "drums" }, { "sources", { { "drums", { { "pads", pads } } } } }, { "strip", { { "volume", 0 }, { "right", .3 } } } });
  bus ("drums", "Drums", -5, Json::array ({ effect ("compressor", "Drum punch") }));
  bus ("wide", "Wide", -2, Json::array ({ effect ("chorus", "Widen the pad"), effect ("phaser", "Two-bar wash") }));
  bus ("room", "Room", -4, Json::array ({ effect ("reverb", "Hall") }), true);

  const Json index { { "app", "Homemade DAW" }, { "format", 1 }, { "name", to.getFileName().toStdString() }, { "saved", juce::Time::getCurrentTime().toISO8601 (true).toStdString() }, { "files", files },
    { "project", { { "version", daw::Project::VERSION }, { "name", to.getFileName().toStdString() }, { "volume", .8 }, { "bpm", 60 / BEAT }, { "meter", Json::array ({ { { "id", "m" }, { "bar", 0 }, { "beats", 4 }, { "unit", 4 } } }) }, { "loop", { { "start", 2 * BAR }, { "end", 6 * BAR }, { "on", false } } }, { "channels", channels }, { "buses", buses }, { "master", { { "effects", Json::array ({ effect ("maximizer", "Only catch peaks") }) } } } } } };
  const auto text = index.dump();
  if (! to.getChildFile ("project.json").replaceWithData (text.data(), text.size())) throw std::runtime_error ("Nothing can be saved in " + folder.getFullPathName().toStdString() + ".");
  return to;
}
