#include "Graph.h"
#include "Mix.h"

#include <algorithm>
#include <cmath>

namespace daw {

void Delay::run (Stereo& s, int n) {
  if (! length) return;
  if (s.silent) {
    if (quiet >= length) return;
    std::fill_n (s.l.data(), n, 0.f); std::fill_n (s.r.data(), n, 0.f);
    s.silent = false;
    quiet += n;
  } else quiet = 0;
  float* const old = ring.data();
  for (int i = 0; i < n; ) {
    const int run = std::min (n - i, length - at);
    for (int k = 0; k < run; k++) { std::swap (s.l[(size_t) (i + k)], old[at + k]); std::swap (s.r[(size_t) (i + k)], old[length + at + k]); }
    i += run; at = (at + run) % length;
  }
}

namespace {
  constexpr double FADE = .003, SAME = 1e-4; // seconds: how blocks begin and end, so that their edges do not click
  constexpr int POINTS = 256; // parts of a bent fade, straight in themselves

  /* A block with the sound it plays, and how it plays from where the song began. Transport.tapes and Transport.sound. */
  struct Take {
    Block block;
    std::shared_ptr<Sound> sound;
    bool after, before; // whether another block goes on into this one, or this one into another
    // for the round that is playing now
    int64_t round = -1, when = 0, offset = 0, length = 0; // samples
    double into = 0, rise = 0, fall = 0; // seconds into the block, and samples that its edges take

    void place (const Stretch& s, double rate) {
      round = s.round; length = 0;
      const Block& k = block;
      const double at = std::max (s.start, k.start), end = std::min (k.end(), s.stop);
      if (end <= s.start || k.start >= s.stop) return;
      const bool whole_ = at == k.start, last = end == k.end();
      const double from = k.offset + at - k.start, fade = last && before ? 0 : FADE, join = ! whole_ ? FADE : after ? 0 : FADE;
      when = (int64_t) whole ((LEAD + at - s.start) * rate) - (int64_t) whole (LEAD * rate) + s.begun;
      offset = (int64_t) whole (from * rate);
      length = std::min ((int64_t) whole (std::min (end - at, sound->duration() - from) * rate), sound->length - offset);
      if (length <= 0) { length = 0; return; }
      into = from - k.offset;
      rise = std::min (join * rate, (double) length / 2);
      fall = std::min (fade * rate, (double) length / 2);
      if (join == FADE && offset == 0 && std::abs (sound->first) < .001) rise = 0; // a file that starts from silence keeps its first hit whole
    }

    /* The gain of its edges and of its own fades, for `n` samples from the sample `i` of what it plays. */
    void gains (float* out, int64_t i, int n, double rate) const {
      for (int k = 0; k < n; k++) out[k] = 1;
      for (int64_t k = i; k < i + n && (double) k < rise; k++) out[k - i] = (float) ((double) k / rise);
      if (fall > 0) for (int64_t k = std::max (i, (int64_t) std::floor ((double) length - fall)); k < i + n; k++) if ((double) k > (double) length - fall) out[k - i] = (float) ((double) (length - k) / fall);
      if (block.plain()) return;

      /* Blocks.ride: a straight fade is a straight line, and a bent one many short ones. */
      const Block& b = block;
      const double end = into + (double) length / rate, z = b.length - b.fadeOut, inEnd = std::min (b.fadeIn, end), outStart = std::max (into, z);
      const bool hasIn = into < b.fadeIn && inEnd - into >= SAME, hasOut = b.fadeOut > 0 && end > z, outMoves = hasOut && end - outStart >= SAME;
      /* One of the two: from `a` to `c`, with the levels it has there. */
      struct Leg {
        const Block& b; const double a, c, bend, first, last;
        int part = -1; double lo = 0, hi = 0;
        Leg (const Block& k, double from, double to, double how) : b (k), a (from), c (to), bend (how), first ((float) k.level (from)), last ((float) k.level (to)) {}
        float at (double t) {
          if (bend == 0) return (float) (first + (last - first) * (t - a) / (c - a));
          const double x = std::min ((t - a) / (c - a - 1e-6), 1.0) * POINTS;
          if (const int now = std::min ((int) x, POINTS - 1); now != part) {
            lo = (float) b.level (a + (c - a) * now / POINTS); hi = (float) b.level (a + (c - a) * (now + 1) / POINTS);
            part = now;
          }
          return (float) (lo + (hi - lo) * (x - part));
        }
      } in (b, into, inEnd, b.bendIn), leave (b, outStart, end, b.bendOut);
      const float held = (float) (hasIn ? in.last : in.first); // between the two
      for (int k = 0; k < n; k++) {
        const double t = into + (double) (i + k) / rate;
        out[k] *= hasOut && t >= outStart ? outMoves ? leave.at (t) : (float) leave.first : hasIn && t < inEnd ? in.at (t) : held;
      }
    }
  };
}

struct Graph::Node {
  struct Out { Curve level; bool open = false; bool pre = false; Delay hold; Stereo sound; };
  struct Feed { const Node* node; int send; }; // -1 for all of it, or the number of a send

  std::vector<Take> takes;
  std::vector<Feed> feeds;
  std::vector<Node*> next; // who waits for this one
  int comers = 0;          // how many nodes this one waits for
  std::atomic<int> open { 0 }; // how many of them are not done yet
  bool master = false, passes = true; // `passes`: not muted
  Moves moves;
  std::unique_ptr<Rack> rack; // what is made of audio blocks, which holds the sound back by itself. Otherwise `late` does
  Delay late, align;
  std::vector<Out> sends;
  std::vector<const Stereo*> heard; // for the ears of the rack
  Stereo in, aux, out;     // `aux`: what is sent to an effects bus
  bool heeded = false;     // an effect of another strip reacts to this one,
  Stereo tap, before;      // to what comes out of its effects now, or came out a quantum ago
  std::vector<float> gain, level; // scratch
};

Graph::Graph (const Project& p, const SoundMap& sounds, double r, int most, double from, double until) : rate (r), maxBlock ((most + audio::QUANTUM - 1) / audio::QUANTUM * audio::QUANTUM), route (p, r) {
  const Gates gates (p);
  const size_t n = p.channels.size();
  const auto chain = [&] (size_t i) -> const Chain& { return i == n ? p.master : p.channels[i]; };
  const auto way = [&] (size_t i) -> const Route::Way& { return i == n ? route.master : route.channels[i]; };
  const auto place = [&] (const std::string& id) { const int b = p.find (id); return b < 0 ? n : (size_t) b; }; // where there is none, it is the master

  /* Who plays into whom, and who has to be there: what comes through to the master, and what an effect of those reacts to. */
  struct Way { size_t from; int send; };
  std::vector<std::vector<Way>> into (n + 1);
  for (int kind = 0; kind < 2; kind++) for (size_t i = 0; i < n; i++) {
    const auto& c = p.channels[i];
    if (kind == 0) { if (gates.channels[i].open) into[place (c.to)].push_back ({ i, -1 }); }
    else for (size_t k = 0; k < c.sends.size(); k++) if (gates.channels[i].sends[k]) into[place (c.sends[k].to)].push_back ({ i, (int) k });
  }
  std::vector<bool> needed (n + 1);
  const std::function<void (size_t)> need = [&] (size_t i) {
    if (needed[i]) return;
    needed[i] = true;
    for (const auto& w : into[i]) need (w.from);
    for (const auto& e : chain (i).effects) for (const auto& id : e.keys()) if (const int k = p.find (id); k >= 0) need ((size_t) k);
  };
  need (n);

  const fx::Clock clock { 60 / p.bpm, LEAD, from };
  for (size_t i = 0; i <= n; i++) {
    auto& x = *nodes.emplace_back (std::make_unique<Node>());
    x.in.size (maxBlock); x.out.size (maxBlock); x.level.resize ((size_t) maxBlock); x.gain.resize ((size_t) maxBlock);
    x.late = Delay (way (i).held + way (i).latency);
    if (! needed[i]) continue;
    const auto& c = chain (i);
    if (! c.effects.empty()) {
      auto rack = std::make_unique<Rack> (p, i == n ? -1 : (int) i, rate, way (i).held, clock, [&] (size_t e, const std::string& id) { const auto& w = way (i).waits[e]; const auto it = w.find (id); return it == w.end() ? 0 : it->second; });
      if (! rack->idle) { rack->begin (from); built.push_back (rack.get()); x.rack = std::move (rack); }
      else if (i < n && p.channels[i].fx && ! rack->works()) std::erase_if (into[i], [] (auto& w) { return w.send >= 0; });
    } else if (i < n && p.channels[i].fx) std::erase_if (into[i], [] (auto& w) { return w.send >= 0; }); // an effects bus gets nothing while its effects do nothing
  }
  auto& master = *nodes.back();
  master.master = true;
  master.moves.fader = volumeOf (p.master, p.volume, rate, from, until);

  for (size_t i = 0; i < n; i++) if (needed[i]) {
    const auto& c = p.channels[i];
    const auto& gate = gates.channels[i];
    auto& x = *nodes[i];
    x.passes = gate.open;
    x.align = Delay (way (i).align);
    x.moves = movesOf (c, rate, from, until, x.rack && x.rack->wide);
    for (const auto& b : c.blocks) if (const auto s = sounds.find (b.fileId); ! b.mute && s != sounds.end() && s->second) {
      const auto some = [&] (auto fn) { return std::ranges::any_of (c.blocks, fn); };
      x.takes.push_back ({ b, s->second, some ([&] (auto& k) { return k.joins (b); }), some ([&] (auto& k) { return b.joins (k); }) });
      if (s->second->streamed && std::ranges::count (streamed, s->second) == 0) streamed.push_back (s->second);
    }
    for (size_t s = 0; s < c.sends.size(); s++) {
      const auto to = place (c.sends[s].to);
      const bool open = needed[to] && std::ranges::any_of (into[to], [&] (auto& w) { return w.from == i && w.send == (int) s; });
      x.sends.push_back ({ x.moves.sends[s], open, c.sends[s].pre, Delay (way (i).sends[s]), {} });
      x.sends.back().sound.size (open ? maxBlock : 0);
    }
  }

  /* Whoever needs something comes after it. */
  const auto after = [&] (Node& first, Node& second) { if (std::ranges::find (first.next, &second) == first.next.end()) { first.next.push_back (&second); second.comers++; } };
  for (size_t to = 0; to <= n; to++) if (needed[to]) for (const auto& w : into[to]) {
    nodes[to]->feeds.push_back ({ nodes[w.from].get(), w.send });
    after (*nodes[w.from], *nodes[to]);
  }
  const std::function<bool (const Node&, const Node&)> reaches = [&] (const Node& a, const Node& b) { return std::ranges::any_of (a.next, [&] (const Node* x) { return x == &b || reaches (*x, b); }); };
  for (auto& x : nodes) if (x->rack) for (const auto& ear : x->rack->ears) {
    auto& other = *nodes[(size_t) p.find (ear.id)];
    other.heeded = true;
    const bool turns = reaches (*x, other);
    x->heard.push_back (turns ? &other.before : &other.tap);
    if (! turns) after (other, *x);
    else if (std::ranges::find (round, &other) == round.end()) round.push_back (&other);
  }
  if (! round.empty()) maxBlock = audio::QUANTUM;
  for (auto& x : nodes) {
    if (x->heeded) { x->tap.size (maxBlock); x->before.size (maxBlock); }
    if (x->rack) x->aux.size (maxBlock);
  }

  /* Those that wait for nobody first, and then whoever has everything it waits for. */
  std::map<Node*, int> left;
  for (size_t i = 0; i <= n; i++) if (needed[i]) { left[nodes[i].get()] = nodes[i]->comers; if (! nodes[i]->comers) order.push_back (nodes[i].get()); }
  for (size_t i = 0; i < order.size(); i++) for (auto* x : order[i]->next) if (--left[x] == 0) order.push_back (x);
}
Graph::~Graph() = default;

const Stereo& Graph::mix() const { return nodes.back()->out; }
const Stereo& Graph::channel (int i) const { return nodes[(size_t) i]->out; }

void Graph::process (const Stretch* s, int howMany, int n, Crew* crew, bool mayWait) noexcept {
  stretches = s; count = howMany; size = n; wait = mayWait;
  for (auto* x : round) std::swap (x->tap, x->before);
  for (auto* x : order) x->open.store (x->comers, std::memory_order_relaxed);
  next.store (0, std::memory_order_release);
  if (crew && order.size() > 3) crew->run (*this); else work();
}

void Graph::work() noexcept {
  const juce::ScopedNoDenormals fast;
  for (size_t i; (i = (size_t) next.fetch_add (1, std::memory_order_acq_rel)) < order.size(); ) {
    auto& x = *order[i];
    // whatever it waits for comes earlier in the order, so somebody is at it already
    for (int turns = 0; x.open.load (std::memory_order_acquire) > 0; ) Crew::pause (turns);
    render (x);
    for (auto* to : x.next) to->open.fetch_sub (1, std::memory_order_acq_rel);
  }
}

/* What the blocks of a track play in a stretch of the song, added to `in`. */
void Graph::play (Node& x, const Stretch& s) noexcept {
  bool levelled = false, steady = false;
  float* const gain = x.gain.data();
  for (auto& take : x.takes) {
    if (take.round != s.round) take.place (s, rate);
    const int64_t a = std::max<int64_t> (0, s.from - take.when), b = std::min (take.length, s.from + s.n - take.when);
    if (a >= b) continue;
    const int n = (int) (b - a), to = s.at + (int) (take.when + a - s.from);
    take.gains (gain, a, n, rate);
    if (! take.block.frozen) {
      if (! levelled) { steady = x.moves.level.fill (x.level.data(), s, (int) (JUMP * rate)); levelled = true; }
      if (steady) { if (x.level[0] != 1) mix::scale (gain, x.level[0], n); }
      else mix::scale (gain, x.level.data() + (to - s.at), n);
    }
    if (x.in.silent) { std::fill_n (x.in.l.data(), size, 0.f); std::fill_n (x.in.r.data(), size, 0.f); x.in.silent = false; }
    for (int i = 0; i < n; ) {
      const int64_t from = take.offset + a + i;
      const int piece = (int) (from >> Sound::BITS), in = (int) (from & (Sound::SIZE - 1)), run = std::min (n - i, Sound::SIZE - in);
      if (const auto* data = wait ? take.sound->need (piece) : take.sound->at (piece)) {
        mix::add (x.in.l.data() + to + i, data->side (0) + in, gain + i, run);
        mix::add (x.in.r.data() + to + i, data->side (take.sound->sides - 1) + in, gain + i, run);
      } else missed.fetch_add (1, std::memory_order_relaxed);
      i += run;
    }
  }
}

void Graph::render (Node& x) noexcept {
  const int jump = (int) (JUMP * rate);
  x.in.silent = x.aux.silent = true;
  for (int i = 0; i < count; i++) play (x, stretches[i]);
  for (const auto& f : x.feeds) (f.send < 0 || ! x.rack ? x.in : x.aux).add (f.send < 0 ? f.node->out : f.node->sends[(size_t) f.send].sound, size);
  if (x.rack) x.rack->run (x.in, &x.aux, x.heard.data(), size); else x.late.run (x.in, size);
  if (x.heeded) { x.tap.silent = true; x.tap.add (x.in, size); }

  /* Multiplies one or both sides by a gain that may move. With `add` it comes on top of what is there. */
  struct Way { const float* from; float* to; bool add = false; };
  float* const scratch = x.gain.data();
  const auto turn = [&] (const Curve& c, std::initializer_list<Way> ways) {
    for (int i = 0; i < count; i++) {
      const auto& s = stretches[i];
      const bool still = c.fill (scratch, s, jump);
      for (const auto& w : ways) {
        const float* from = w.from + s.at;
        float* to = w.to + s.at;
        if (still && w.add) mix::add (to, from, scratch[0], s.n);
        else if (still) mix::scale (to, from, scratch[0], s.n);
        else if (w.add) mix::add (to, from, scratch, s.n);
        else mix::scale (to, from, scratch, s.n);
      }
    }
  };
  const bool silent = x.out.silent = x.in.silent;
  float *const inL = x.in.l.data(), *const inR = x.in.r.data(), *const l = x.out.l.data(), *const r = x.out.r.data();
  if (x.master) { if (! silent) turn (x.moves.fader, { { inL, l }, { inR, r } }); return; }

  if (! silent) {
    turn (x.moves.ll, { { inL, l } }); turn (x.moves.rl, { { inR, l, true } });
    turn (x.moves.lr, { { inL, r } }); turn (x.moves.rr, { { inR, r, true } });
  }
  const auto send = [&] (Node::Out& s) {
    if (! s.open) return;
    s.sound.silent = silent;
    if (! silent) turn (s.level, { { l, s.sound.l.data() }, { r, s.sound.r.data() } });
    s.hold.run (s.sound, size);
  };
  for (auto& s : x.sends) if (s.pre) send (s);
  if (! silent) turn (x.moves.fader, { { l, l }, { r, r } });
  for (auto& s : x.sends) if (! s.pre) send (s);
  x.align.run (x.out, size);
  if (! x.passes) x.out.silent = true;
}

void Graph::pieces (double from, double to, const std::function<void (Sound&, int)>& fn) const {
  for (const auto& x : nodes) for (const auto& t : x->takes) if (t.sound->streamed) {
    const Block& k = t.block;
    const double a = std::max (from, k.start), b = std::min (to, k.end());
    if (a >= b) continue;
    const auto at = [&] (double s) { return (s - k.start + k.offset) * rate / Sound::SIZE; };
    const int last = std::min (t.sound->count(), (int) std::ceil (at (b) + 1e-3));
    for (int i = std::max (0, (int) std::floor (at (a) - 1e-3)); i < last; i++) fn (*t.sound, i);
  }
}

} // namespace daw
