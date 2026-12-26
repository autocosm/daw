#include "Example.h"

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
  const auto bus = [&] (const char* id, const char* name, double volume) { buses.push_back ({ { "id", id }, { "name", name }, { "to", "" }, { "strip", { { "volume", volume }, { "left", -1 }, { "right", 1 }, { "stereo", true } } }, { "effects", Json::array() } }); };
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
  bus ("drums", "Drums", -5);
  bus ("wide", "Wide", -2);

  const Json index { { "app", "Homemade DAW" }, { "format", 1 }, { "name", to.getFileName().toStdString() }, { "saved", juce::Time::getCurrentTime().toISO8601 (true).toStdString() }, { "files", files },
    { "project", { { "version", daw::Project::VERSION }, { "name", to.getFileName().toStdString() }, { "volume", .8 }, { "bpm", 60 / BEAT }, { "meter", Json::array ({ { { "id", "m" }, { "bar", 0 }, { "beats", 4 }, { "unit", 4 } } }) }, { "loop", { { "start", 2 * BAR }, { "end", 6 * BAR }, { "on", false } } }, { "channels", channels }, { "buses", buses }, { "master", { { "effects", Json::array() } } } } } };
  const auto text = index.dump();
  if (! to.getChildFile ("project.json").replaceWithData (text.data(), text.size())) throw std::runtime_error ("Nothing can be saved in " + folder.getFullPathName().toStdString() + ".");
  return to;
}
