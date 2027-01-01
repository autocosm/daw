/* Phase Control: turns, flips and shifts the waves of a sound without changing how loud any frequency is: src/phase.js.

   `place` says what is worked on: all of it, one side, what the sides share or where they differ. The rest stays as it is.
   - Polarity, time and width need no more than gains and delays, and take no time.
   - Turning the phase, everywhere (`rotate`) or around four points (`turn1` to `turn4`), and Mono below are one recorded answer (see
     LongFilter). That makes the sound late by half its length, and the rest of the song waits for it.
   - Earlier than it was played is only possible by having everything else wait, for EARLY. */
#include "Curves.h"
#include "Kinds.h"

#include <array>

namespace daw::fx {
namespace {

constexpr double EARLY = .03, RAD = std::numbers::pi / 180;
using Four = std::array<double, 4>; // from left to left, from left to right, from right to left, from right to right
/* The same after the width, as the part that stays and the part that is multiplied by the width. */
struct Spread { double a, b; };
std::array<Spread, 4> spread (const Four& m) { std::array<Spread, 4> out; for (size_t i = 0; i < 4; i++) out[i] = { (m[i] + m[i ^ 1]) / 2, (m[i] - m[i ^ 1]) / 2 }; return out; }

struct Turn { double by, hz, q; };
std::array<Turn, 4> turnsOf (const Settings& p) { return { { { p["turn1"], p["freq1"], 1 }, { p["turn2"], p["freq2"], p["q2"] }, { p["turn3"], p["freq3"], p["q3"] }, { p["turn4"], p["freq4"], 1 } } }; }
/* By how many degrees a frequency is turned, all points together. */
double turned (const std::array<Turn, 4>& all, double x, double f) {
  for (size_t i = 0; i < 4; i++) if (all[i].by != 0) {
    const double r = f / all[i].hz, away = all[i].q * (r - 1 / r);
    x += all[i].by / (1 + (i == 0 ? std::pow (r, 3) : i == 3 ? std::pow (r, -3) : away * away));
  }
  return x;
}

class Phase final : public ParamEffect {
public:
  Phase (Hand& h, const daw::Effect& saved) : ParamEffect (h, saved), gate (gain (1)), whole_ (gain (1)), open (gain (1)), own (gain (1)), other (gain (1)) {
    body.sides (2); // a mono sound fills both sides
    // everything meets here on its way out, so that it can be measured, and heard in mono
    dry.disconnect(); wet.disconnect();
    dry.connect (whole_); wet.connect (whole_); meets = &whole_;
    whole_.connect (open).connect (output);
    own.sides (1); other.sides (1);
    whole_.connect (own); keyIn.connect (other);
    gate.connect (wet);
    auto& sides = ctx.make<Splitter>();
    body.connect (sides);
    for (auto& w : ways) { // one for what is worked on and one for the rest, each with a gain from side to side
      auto& to = ctx.make<Merger>();
      w.late = &wide (.1);
      for (int i = 0; i < 4; i++) { auto& g = gain (0); sides.connect (g, i >> 1); g.connect (to, 0, i & 1); w.cells[(size_t) i] = &g; }
      to.connect (*w.late).connect (gate);
    }
  }
  bool active() const override { return on && (! key.empty() || ! listening.empty() || p.is ("flip", "on") || p["delay"] != 0 || p["width"] != 1 || needs()); }
  bool widens() const override { return engaged() && (p.is ("place", "left") || p.is ("place", "right")); }
  double tail() const override { return .12 + latency() * 2; }
  /* The two sounds that are compared: left and right, or this track and the other. */
  void show (Glass::Now& to) noexcept override {
    to.values[0] = 1;
    if (! keyNode) { ear (to, whole_); return; }
    const auto &a = own.pull(), &b = other.pull();
    to.ear[0] = a.silent ? nullptr : a.side (0); to.ear[1] = b.silent ? nullptr : b.side (0);
  }

  void apply() override {
    check();
    const double rate = ctx.rate, sign = p.is ("flip", "on") ? -1 : 1;
    const Four takes = place();
    early = p["delay"] < 0 ? EARLY : 0;
    for (size_t k = 0; k < 2; k++) {
      auto& w = ways[k];
      Four m = takes;
      if (k) for (size_t i = 0; i < 4; i++) m[i] = (i == 0 || i == 3 ? 1 : 0) - takes[i];
      const double t = whole ((early + (k ? 0 : p["delay"] / 1000)) * rate) / rate;
      const auto cells = spread (m);
      for (size_t i = 0; i < 4; i++) aim (w.cells[i]->gain, (k ? 1 : sign) * (cells[i].a + cells[i].b * p["width"]));
      if (w.t && std::abs (*w.t - t) < EARLY / 2) aim (w.late->time, t); else hand.put (w.late->time, t);
      w.t = t;
    }
    if (needs() && ! fir) {
      fir = std::make_unique<LongFilter> (hand, LongFilter::taps (p.text ("quality"), rate));
      body.connect (fir->input);
      fir->output.connect (wet);
      gate.disconnect();
    }
    if (fir) bend();
    if (! past && latency() > 0) { past = &wide (1); past->time.set (latency()); input.disconnect (dry); input.connect (*past).connect (dry); } // what goes past it has to come as late
  }

protected:
  bool instead() const override { return false; }

private:
  /* To hear what is the same on both sides, or only what differs. */
  void check() {
    const bool mono = listening == "mono", side = listening == "side";
    if ((mono || side) && ! heard) {
      auto& sides = ctx.make<Splitter>();
      heard = &gain (0); turned_ = &gain (.5);
      whole_.connect (sides);
      sides.connect (gain (.5), 0).connect (*heard); sides.connect (*turned_, 1); turned_->connect (*heard);
      heard->connect (output);
    }
    aim (open.gain, mono || side ? 0 : 1);
    if (! heard) return;
    aim (heard->gain, mono || side ? 1 : 0);
    if (mono || side) aim (turned_->gain, side ? -.5 : .5);
  }
  bool needs() const {
    bool any = p["mono"] > 20 || moves ({ "mono" });
    for (const char* k : { "rotate", "turn1", "turn2", "turn3", "turn4" }) any = any || p[k] != 0 || moves ({ k });
    return any;
  }
  /* What a place takes of the two sides. */
  Four place() const {
    if (p.is ("place", "left")) return { 1, 0, 0, 0 };
    if (p.is ("place", "right")) return { 0, 0, 0, 1 };
    if (p.is ("place", "mid")) return { .5, .5, .5, .5 };
    if (p.is ("place", "side")) return { .5, -.5, -.5, .5 };
    return { 1, 0, 0, 1 };
  }
  void bend() {
    std::vector<double> now { early, (double) p.is ("flip", "on") };
    for (const char* k : { "delay", "rotate", "mono", "width", "turn1", "freq1", "turn2", "freq2", "q2", "turn3", "freq3", "q3", "turn4", "freq4" }) now.push_back (p[k]);
    if (now == sought) return;
    sought = std::move (now);
    fir->change ([this] { return sounds(); });
  }
  /* All of it as sounds for the filter. What is worked on and what stays stand at different times, so each is worked out by itself. */
  LongFilter::Sounds sounds() const {
    const double rate = ctx.rate, late = p["delay"] / 1000 * rate, width = p["width"], mono = p["mono"], sign = p.is ("flip", "on") ? -1 : 1;
    const int N = LongFilter::taps (p.text ("quality"), rate), shift = (int) whole (late), base = (int) whole (early * rate);
    const double rest = late - shift;
    const size_t n = (size_t) N + 1;
    const auto turns = turnsOf (p);
    std::vector<float> c (n), s (n), wide (n);
    for (int k = 0; k <= N; k++) {
      const double f = k * rate / 2 / N, a = turned (turns, p["rotate"], std::max (f, 1.)) * RAD - std::numbers::pi * k / N * rest;
      c[(size_t) k] = (float) (sign * std::cos (a)); s[(size_t) k] = (float) (sign * std::sin (a));
      wide[(size_t) k] = (float) (mono > 20 ? width / std::sqrt (1 + std::pow (mono / std::max (f, 1.), 8)) : width);
    }
    const Four takes = place();
    Four others;
    for (size_t i = 0; i < 4; i++) others[i] = (i == 0 || i == 3 ? 1 : 0) - takes[i];
    const bool flat = mono <= 20, simple = width == 1 && flat, apart = p.is ("place", "mid") || p.is ("place", "side");
    const std::vector<size_t> cells = simple && p.is ("place", "both") ? std::vector<size_t> { 0 } : simple && ! apart ? std::vector<size_t> { 0, 3 } : std::vector<size_t> { 0, 1, 2, 3 };
    const auto shifted = spread (takes), still = spread (others);
    struct Job { size_t to; int at; };
    std::vector<Job> jobs;
    std::vector<Answer> parts;
    LongFilter::Sounds out;
    for (const size_t i : cells) {
      const size_t to = out.size();
      auto& d = out.emplace_back ((size_t) (N + base + std::max (0, shift)));
      const auto [a, b] = shifted[i];
      const auto [x, y] = still[i];
      const auto scaled = [&] (const std::vector<float>& v) { std::vector<float> r (n); for (size_t k = 0; k < n; k++) r[k] = (float) (v[k] * (a + b * (flat ? width : wide[k]))); return r; };
      if (a != 0 || b != 0) { jobs.push_back ({ to, base + shift }); parts.push_back ({ scaled (c), scaled (s) }); }
      if (flat) { auto& z = d[(size_t) (N / 2 + base)]; z = (float) (z + x + y * width); } // nothing happens to it
      else if (x != 0 || y != 0) { std::vector<float> r (n); for (size_t k = 0; k < n; k++) r[k] = (float) (x + y * wide[k]); jobs.push_back ({ to, base }); parts.push_back ({ std::move (r), {} }); }
    }
    const auto all = answers (N, parts);
    for (size_t j = 0; j < all.size(); j++) for (int i = 0; i < N; i++) if (i + jobs[j].at >= 0) out[jobs[j].to][(size_t) (i + jobs[j].at)] += all[j][(size_t) i];
    return out;
  }

  struct Way { std::array<Gain*, 4> cells; DelayLine* late; std::optional<double> t; };
  Gain &gate, &whole_, &open, &own, &other;
  Gain *heard = nullptr, *turned_ = nullptr;
  std::array<Way, 2> ways;
  std::unique_ptr<LongFilter> fir;
  std::vector<double> sought;
  DelayLine* past = nullptr;
  double early = 0;
};

} // namespace
double phaseTurn (const Settings& p, double f) { return turned (turnsOf (p), p["rotate"], f); }
std::unique_ptr<Effect> makePhase (Hand& h, const daw::Effect& e) { return std::make_unique<Phase> (h, e); }
} // namespace daw::fx
