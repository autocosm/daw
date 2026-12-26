#include "Show.h"

#include <algorithm>
#include <cmath>

namespace daw {

using audio::QUANTUM;

namespace {
  constexpr double STEP = .1, SOON = STEP * 2.5; // seconds: between two times to plan, and how far each goes
  double rangeEnd (const Project& p, const ShowOptions& o) { return o.range ? o.range->second : p.loop.end; }
}

Show::Show (const Project& p, const SoundMap& sounds, double r, int most, double from, const ShowOptions& o)
  : graph (p, sounds, r, most, from, o.silence), rate (r), options (o), loopStart (o.range ? o.range->first : p.loop.start), loopEnd (o.loop && rangeEnd (p, o) - loopStart >= SHORTEST && from < rangeEnd (p, o) ? rangeEnd (p, o) : FOREVER),
    lead ((int64_t) whole (LEAD * r) / QUANTUM * QUANTUM), begins ((int) ((int64_t) whole (LEAD * r) % QUANTUM)) {
  Pass first;
  first.clock = lead + begins; first.song = (int64_t) whole (from * rate);
  add (first);
  edge = (double) first.song / rate;
  warm();
}

/* A pass over the song, from its first sample. It ends with the song, or with the loop. */
void Show::add (const Pass& p) {
  Pass x = p;
  const double pos = (double) x.song / rate, end = loopEnd < FOREVER && pos < loopEnd ? loopEnd : options.until;
  if (end < FOREVER) {
    x.until = end;
    if (loopEnd < FOREVER) {
      x.end = x.song + (int64_t) whole (((double) x.clock / rate + end - pos) * rate) - x.clock;
      x.again = (int64_t) whole (loopStart * rate);
    }
  }
  const auto n = count.load (std::memory_order_relaxed);
  x.round = n;
  passes[(size_t) n % passes.size()] = x;
  count.store (n + 1, std::memory_order_release);
  for (auto* rack : graph.racks()) rack->enter (x);
}

/* Hands over all that begins until the clock is at `to`: Transport.tick, or renderTo. */
void Show::schedule (double to) {
  for (;;) {
    const Pass p = passes[(size_t) (count.load (std::memory_order_relaxed) - 1) % passes.size()];
    const double t0 = (double) p.clock / rate, pos = (double) p.song / rate, until = std::min (pos + to - t0, p.until);
    if (until <= edge) return;
    for (auto* rack : graph.racks()) rack->plan (edge, until);
    edge = until;
    if (until < p.until) return;
    for (auto* rack : graph.racks()) rack->leave (until);
    if (p.end == INT64_MAX) return; // the song is over
    Pass next;
    next.clock = p.clock + p.end - p.song; next.song = p.again;
    add (next);
    edge = (double) next.song / rate;
  }
}

void Show::plan() {
  const auto at_ = [this] (int64_t k) { return (int64_t) std::ceil ((double) k * STEP * rate - 1e-6); };
  const auto now = at_ (step), next = at_ (++step);
  for (auto* rack : graph.racks()) rack->advance (now);
  schedule ((double) (step - 1) * STEP + SOON);
  for (auto* rack : graph.racks()) { rack->advance (next - 1); rack->commit(); }
  planned.store (next / QUANTUM * QUANTUM, std::memory_order_release);
}

bool Show::turn (const Turned& t, int64_t after) { return graph.turn (t, clock.load (std::memory_order_relaxed) + after); }

/* The time before the song, when nothing is heard yet. */
void Show::warm() {
  while (clock < lead) {
    while (planned - clock < QUANTUM) plan();
    process ((int) std::min<int64_t> ({ graph.maxBlock, lead - clock, planned - clock }));
  }
}

void Show::process (int n, Crew* crew, bool wait) noexcept {
  std::array<Stretch, 8> parts;
  int many = 0;
  const auto now = clock.load (std::memory_order_relaxed);
  const auto known = count.load (std::memory_order_acquire);
  for (int from = 0; from < n && many < (int) parts.size(); many++) {
    while (at + 1 < known && passes[(size_t) (at + 1) % passes.size()].clock <= now + from) ++at;
    const Pass& p = passes[(size_t) at % passes.size()];
    auto& s = parts[(size_t) many];
    s.at = from; s.from = p.song + now + from - p.clock; s.begun = p.song; s.start = (double) p.song / rate; s.round = p.round;
    s.stop = std::min (p.until, 1e300); s.n = n - from;
    if (p.end != INT64_MAX) { s.until = p.end; s.next = p.again; s.n = (int) std::min<int64_t> (s.n, p.end - s.from); }
    from += s.n;
  }
  graph.process (parts.data(), many, n, crew, wait);
  clock.store (now + n, std::memory_order_relaxed);
}

int64_t Show::song (int64_t sample) const {
  const auto now = sample + lead;
  const auto known = count.load (std::memory_order_acquire);
  for (auto i = known - 1; i >= std::max<int64_t> (0, known - (int64_t) passes.size() / 2); i--) if (const auto& p = passes[(size_t) i % passes.size()]; p.clock <= now) return p.song + now - p.clock;
  return passes[0].song + now - passes[0].clock;
}

} // namespace daw
