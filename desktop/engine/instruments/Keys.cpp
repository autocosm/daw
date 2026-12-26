/* Audio: src/audio.js. A sound of the project that is played from notes. Its blocks on the timeline are not made here, but in Graph. */
#include "Instrument.h"

#include <algorithm>

namespace daw::inst {
namespace {

double whole_ (double seconds, double rate) { return std::floor (seconds * rate + .5) / rate; } // on a sample

struct Cut { double from, to, offset, semis, peak, fadeIn, fadeOut; bool loops, shot; };

class Clip final : public Voice {
public:
  Clip (Hand& h, Node& dest, SamplePtr sound, Cut c, int key, double t) : Voice (h), src (ctx.make<Tape> (std::move (sound))), vca (ctx.make<Gain> (0)), r (c.fadeOut), shot (c.shot) {
    if (c.semis == 0) for (double* x : { &t, &c.offset, &c.from, &c.to }) *x = whole_ (*x, ctx.rate);
    const double rate = std::exp2 (c.semis / 12), lasts = (c.to - c.offset) / rate, in = std::min (c.fadeIn, lasts / 2), out = std::min (c.fadeOut, lasts / 2);
    src.rate.set (rate);
    auto& g = vca.gain;
    g.setAt (0, t);
    g.lineTo (c.peak, t + in);
    src.connect (vca).connect (dest);
    if (c.loops) { src.setLoop (true, c.from, c.to); src.start (t, c.offset); }
    else {
      g.setAt (c.peak, t + lasts - out);
      g.lineTo (0, t + lasts);
      src.start (t, c.offset, c.to - c.offset);
      ends = t + lasts + .01;
    }
    note = key;
    pitches = { &src.detune };
  }
  void release (double t) override { if (! shot) fade (t, r); }
  void kill (double t) override { fade (t, .012); }
private:
  void fade (double t, double over) {
    vca.gain.hold (t);
    vca.gain.toward (0, t, over / 5);
    src.stop (t + over * 1.4 + .01);
    ends = std::min (ends, t + over * 1.4 + .02);
  }
  Tape& src;
  Gain& vca;
  const double r;
  const bool shot;
};

class Keys final : public Instrument {
public:
  Keys (Hand& h, Files f) : Instrument (h, Schema::source ("audio")), files (std::move (f)) {}
  void load (const Json& d) override {
    if (d.is_object()) if (const auto id = d.find ("fileId"); id != d.end() && id->is_string()) sound = files (id->get<std::string>());
    Instrument::load (d);
  }
  void apply (std::string_view id) override {
    Instrument::apply (id);
    if (id == "start" && p["start"] > p["end"] - .001) p.set ("start", std::max (0., p["end"] - .001));
    if (id == "end" && p["end"] < p["start"] + .001) p.set ("end", std::min (1., p["start"] + .001));
  }
  void on (int note, double velocity, double t, const How&) override {
    if (once()) for (auto& v : voices) if (v->note == note) v->kill (t);
    Instrument::on (note, velocity, t, {});
  }
  bool struck (const How&) const override { return true; }
  VoicePtr start (int note, double velocity, double t, const How&) override {
    if (! sound) return nullptr;
    const bool pitched = p.is ("pitch", "true");
    if (once() && ! pitched) for (auto& v : voices) v->kill (t); // every key starts the same track again
    const double lasts = sound->duration(), from = p["start"] * lasts, to = std::max (p["end"] * lasts, from + .01);
    return born<Clip> (hand, output, sound, Cut { from, to, from, (pitched ? note - p["root"] : 0) + p["transpose"], std::pow (velocity / 127, 1.5), p["fadeIn"], p["fadeOut"], p.is ("mode", "loop"), once() }, note, t);
  }
private:
  bool once() const { return p.is ("mode", "once"); }
  const Files files;
  SamplePtr sound;
};

}
std::unique_ptr<Instrument> makeKeys (Hand& h, const Files& files) { return std::make_unique<Keys> (h, files); }
} // namespace daw::inst
