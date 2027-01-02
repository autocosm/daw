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
    struct To { Stereo* sound; float gain; };
    std::vector<To> to {}; // where it plays. The recording of a single drum may go several ways
    std::vector<double> cuts {}; // seconds into the block: where a fade or a slope of its gain line begins or ends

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

    /* A part of a fade or of a gain line: from `a` to `c`, with the levels it has there. */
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
    };

    /* The gain of its edges and of its own fades, for `n` samples from the sample `i` of what it plays. */
    void gains (float* out, int64_t i, int n, double rate) const {
      for (int k = 0; k < n; k++) out[k] = 1;
      for (int64_t k = i; k < i + n && (double) k < rise; k++) out[k - i] = (float) ((double) k / rise);
      if (fall > 0) for (int64_t k = std::max (i, (int64_t) std::floor ((double) length - fall)); k < i + n; k++) if ((double) k > (double) length - fall) out[k - i] = (float) ((double) (length - k) / fall);
      if (block.plain()) return;

      /* Blocks.ride: a straight fade is a straight line, and a bent one many short ones. */
      const Block& b = block;
      if (! b.curve.empty()) { slope (out, i, n, rate); return; }
      const double end = into + (double) length / rate, z = b.length - b.fadeOut, inEnd = std::min (b.fadeIn, end), outStart = std::max (into, z);
      const bool hasIn = into < b.fadeIn && inEnd - into >= SAME, hasOut = b.fadeOut > 0 && end > z, outMoves = hasOut && end - outStart >= SAME;
      Leg in (b, into, inEnd, b.bendIn), leave (b, outStart, end, b.bendOut);
      const float held = (float) (hasIn ? in.last : in.first); // between the two
      for (int k = 0; k < n; k++) {
        const double t = into + (double) (i + k) / rate;
        out[k] *= hasOut && t >= outStart ? outMoves ? leave.at (t) : (float) leave.first : hasIn && t < inEnd ? in.at (t) : held;
      }
    }
    /* The same for a block with a gain line: a leg from each of `cuts` to the next. Where neither bends it stays as it is. */
    void slope (float* out, int64_t i, int n, double rate) const {
      const Block& b = block;
      const double end = into + (double) length / rate, z = b.length - b.fadeOut;
      double a = into;
      float held = (float) b.level (into);
      int k = 0;
      const auto leg = [&] (double c) {
        if (c - a < SAME) return;
        const double mid = (a + c) / 2, bend = mid < b.fadeIn ? b.bendIn : mid > z ? b.bendOut : 0;
        const bool fades = mid < b.fadeIn || mid > z, slopes = std::abs (slopeAt (b.curve, b.gain, b.offset + c) - slopeAt (b.curve, b.gain, b.offset + a)) > 1e-6;
        const auto stop = std::min<int64_t> (n, (int64_t) std::ceil ((c - into) * rate) - i); // the first sample that is not in it any more
        if (fades || slopes) {
          if (k < stop) { Leg way (b, a, c, slopes || bend != 0 ? 1 : 0); for (; k < stop; k++) out[k] *= way.at (into + (double) (i + k) / rate); }
          held = (float) b.level (c);
        } else for (; k < stop; k++) out[k] *= held;
        a = c;
      };
      for (const double c : cuts) if (c > into + SAME && c < end - SAME) leg (c);
      leg (end);
      for (; k < n; k++) out[k] *= held;
    }
  };
}

/* A gain that somebody turns while it sounds. It goes to where it should be without a click, and until then it is exactly what it was. */
struct Turn {
  std::atomic<float> aim { 1 };
  float now = 1;
  Turn() = default;
  explicit Turn (float v) : aim (v), now (v) {}
  Turn (Turn&& x) noexcept : aim (x.aim.load()), now (x.now) {}
  void set (float v, bool at_once) { aim = v; if (at_once) now = v; }
  /* The gains of `n` samples, or false if it stands still at `now`. */
  bool fill (float* out, int n, float soft) {
    const float to = aim.load (std::memory_order_relaxed);
    if (now == to) return false;
    for (int i = 0; i < n; i++) { now += (to - now) * soft; out[i] = now; }
    if (std::abs (to - now) < 5e-5f) now = to; // it would never get there
    return true;
  }
  void jump() { now = aim.load (std::memory_order_relaxed); } // while nothing is heard
};

struct Graph::Node {
  struct Out { Curve level; bool open = false; bool pre = false; Delay hold; Stereo sound; Turn turn, gate; };
  struct Way { Curve level; bool open = false; Delay hold; Stereo raw, sound; Turn turn, gate; }; // of a drum by itself. `raw` is before its level
  struct Feed { const Stereo* sound; bool sent; }; // `sent`: by way of a send

  std::vector<Take> takes;
  std::vector<Feed> feeds;
  std::vector<Node*> next; // who waits for this one
  int comers = 0;          // how many nodes this one waits for
  std::atomic<int> open { 0 }; // how many of them are not done yet
  bool master = false, passes = true; // `passes`: not muted
  Moves moves;
  std::vector<std::string> pads; // the ids of its drums
  std::unique_ptr<Rack> rack; // what is made of audio blocks, which holds the sound back by itself. Otherwise `late` does
  Delay late, align;
  std::vector<Out> sends;
  std::vector<Way> ways;
  std::vector<Stereo*> apart; // what the rack gives of each of them
  std::vector<const Stereo*> heard; // for the ears of the rack
  const Stereo* lent = nullptr;
  Stereo in, aux, out;     // `aux`: what is sent to an effects bus
  bool heeded = false;     // an effect of another strip reacts to this one,
  Stereo tap, before;      // to what comes out of its effects now, or came out a quantum ago
  struct Drum { int drum; Stereo tap, before; };
  std::deque<Drum> drums;  // the same for those of its drums that effects elsewhere react to
  std::vector<float> gain, level; // scratch
  Turn ll, rl, lr, rr, fader, gate;
  Glass::Name name = 0;    // for a glass,
  std::vector<Glass::Name> passed; // and the effects that the rack does not have, since they do nothing,
  std::vector<Glass::Name> hushed; // or since their drum plays nothing
  std::atomic<float> peaks[2] { 0, 0 };
  std::atomic<int64_t> worked { 0 }; // in high resolution ticks
};

namespace {
  /* A project without what is played. */
  Project bonesOf (const Project& p) {
    Project b;
    b.volume = p.volume; b.master.id = p.master.id; b.master.lanes = p.master.lanes;
    for (const auto& c : p.channels) { Channel x; x.id = c.id; x.kind = c.kind; x.to = c.to; x.strip = c.strip; x.sends = c.sends; x.ways = c.ways; x.frozen = c.frozen; x.lanes = c.lanes; b.channels.push_back (std::move (x)); }
    return b;
  }
}

inst::Files filesOf (const SoundMap& sounds) {
  return [sounds] (const std::string& id) -> audio::SamplePtr {
    static std::mutex lock;
    static std::map<const Sound*, std::pair<std::weak_ptr<Sound>, std::weak_ptr<const audio::Sample>>> made;
    const auto it = sounds.find (id);
    if (it == sounds.end() || ! it->second || it->second->length <= 0) return nullptr;
    auto& s = *it->second;
    const std::scoped_lock held (lock);
    std::erase_if (made, [] (const auto& x) { return x.second.first.expired(); });
    auto& kept = made[&s];
    if (auto had = kept.second.lock()) return had;
    auto out = std::make_shared<audio::Sample>();
    out->rate = s.rate;
    for (int c = 0; c < s.sides; c++) {
      auto& d = out->sides.emplace_back();
      d.reserve ((size_t) s.length);
      for (int i = 0; i < s.count(); i++) if (const auto* piece = s.need (i)) d.insert (d.end(), piece->side (c), piece->side (c) + std::min<int64_t> (Sound::SIZE, s.length - (int64_t) i * Sound::SIZE));
    }
    kept = { it->second, out };
    return out;
  };
}

Graph::Graph (const Project& p, const SoundMap& sounds, double r, int most, double from, double until) : rate (r), maxBlock ((most + audio::QUANTUM - 1) / audio::QUANTUM * audio::QUANTUM), route (p, r), begun (from), bones (bonesOf (p)), gates (bones) {
  const size_t n = p.channels.size();
  const auto chain = [&] (size_t i) -> const Chain& { return i == n ? p.master : p.channels[i]; };
  const auto way = [&] (size_t i) -> const Timing& { return i == n ? route.master : route.channels[i]; };
  const auto place = [&] (const std::string& id) { const int b = p.find (id); return b < 0 ? n : (size_t) b; }; // where there is none, it is the master

  /* Who plays into whom, and who has to be there: what comes through to the master, and what an effect of those reacts to. */
  struct Way { size_t from; int send, drum; bool sent; }; // the number of a send, or of a drum's way, or -1
  std::vector<std::vector<Way>> into (n + 1);
  for (int kind = 0; kind < 2; kind++) for (size_t i = 0; i < n; i++) {
    const auto& c = p.channels[i];
    if (kind == 0) { if (gates.channels[i].open) into[place (c.to)].push_back ({ i, -1, -1, false }); }
    else {
      for (size_t k = 0; k < c.sends.size(); k++) if (gates.channels[i].sends[k]) into[place (c.sends[k].to)].push_back ({ i, (int) k, -1, true });
      for (size_t k = 0; k < c.ways.size(); k++) if (gates.channels[i].ways[k]) into[place (c.ways[k].to)].push_back ({ i, -1, (int) k, ! c.ways[k].main });
    }
  }
  std::vector<bool> needed (n + 1);
  const std::function<void (size_t)> need = [&] (size_t i) {
    if (needed[i]) return;
    needed[i] = true;
    for (const auto& w : into[i]) need (w.from);
    const auto hears = [&] (const Chain& c) { for (const auto& e : c.effects) for (const auto& id : e.keys()) if (const int k = p.place (id).channel; k >= 0) need ((size_t) k); };
    hears (chain (i));
    if (i < n) for (const auto& d : p.channels[i].drums) hears (d);
  };
  need (n);

  const auto files = filesOf (sounds);
  const fx::Clock clock { 60 / p.bpm, LEAD, from };
  for (size_t i = 0; i <= n; i++) {
    auto& x = *nodes.emplace_back (std::make_unique<Node>());
    x.in.size (maxBlock); x.out.size (maxBlock); x.level.resize ((size_t) maxBlock); x.gain.resize ((size_t) maxBlock);
    x.late = Delay (way (i).lag + way (i).held + way (i).latency);
    if (! needed[i]) continue;
    const auto& c = chain (i);
    if (! c.effects.empty() || (i < n && ! p.channels[i].notes.empty() && ! p.channels[i].frozen)) {
      auto rack = std::make_unique<Rack> (p, i == n ? -1 : (int) i, rate, way (i), clock, files);
      if (! rack->idle) { rack->begin (from); built.push_back (rack.get()); x.rack = std::move (rack); }
      else if (i < n && p.channels[i].fx && ! rack->works()) std::erase_if (into[i], [] (auto& w) { return w.sent; });
    } else if (i < n && p.channels[i].fx) std::erase_if (into[i], [] (auto& w) { return w.sent; }); // an effects bus gets nothing while its effects do nothing
    x.name = Glass::of (c.id);
    if (! x.rack) x.passed.push_back (Glass::of (Glass::instrument (c.id)));
    for (const auto& e : c.effects) if (! x.rack || ! x.rack->has (Glass::of (e.id))) x.passed.push_back (Glass::of (e.id));
    if (i < n) for (const auto& d : p.channels[i].drums) for (const auto& e : d.effects) if (! x.rack || ! x.rack->has (Glass::of (e.id))) x.hushed.push_back (Glass::of (e.id));
  }
  auto& master = *nodes.back();
  master.master = true;
  master.moves.fader = volumeOf (p.master, p.volume, rate, from, until);
  master.fader.set (master.moves.fader.still(), true);

  for (size_t i = 0; i < n; i++) if (needed[i]) {
    const auto& c = p.channels[i];
    for (const auto& d : c.drums) nodes[i]->pads.push_back (d.pad);
    const auto& gate = gates.channels[i];
    auto& x = *nodes[i];
    x.passes = gate.open;
    x.align = Delay (way (i).align);
    x.moves = movesOf (c, rate, from, until, x.rack && x.rack->wide);
    for (const auto& [turn, curve] : { std::pair { &x.ll, &x.moves.ll }, { &x.rl, &x.moves.rl }, { &x.lr, &x.moves.lr }, { &x.rr, &x.moves.rr }, { &x.fader, &x.moves.fader } }) turn->set (curve->still(), true);
    for (const auto& b : c.blocks) if (const auto s = sounds.find (b.fileId); ! b.mute && s != sounds.end() && s->second) {
      const auto some = [&] (auto fn) { return std::ranges::any_of (c.blocks, fn); };
      x.takes.push_back ({ b, s->second, some ([&] (auto& k) { return k.joins (b); }), some ([&] (auto& k) { return b.joins (k); }) });
      if (! b.curve.empty()) {
        auto& cuts = x.takes.back().cuts;
        cuts = { b.fadeIn, b.length - b.fadeOut };
        for (const auto& [t, _] : b.curve) cuts.push_back (t - b.offset);
        std::ranges::sort (cuts);
      }
      auto& to = x.takes.back().to;
      if (std::ranges::find (c.away, b.pad) == c.away.end()) to.push_back ({ &x.in, 1 });
      if (s->second->streamed && std::ranges::count (streamed, s->second) == 0) streamed.push_back (s->second);
    }
    for (size_t s = 0; s < c.sends.size(); s++) {
      const auto to = place (c.sends[s].to);
      const bool open = needed[to] && std::ranges::any_of (into[to], [&] (auto& w) { return w.from == i && w.send == (int) s; });
      x.sends.push_back ({ x.moves.sends[s], open, c.sends[s].pre, Delay (way (i).sends[s]), {}, Turn (x.moves.sends[s].still()), {} });
      x.sends.back().sound.size (open ? maxBlock : 0);
    }
    for (size_t w = 0; w < c.ways.size(); w++) {
      const auto to = place (c.ways[w].to);
      const bool open = needed[to] && std::ranges::any_of (into[to], [&] (auto& k) { return k.from == i && k.drum == (int) w; });
      x.ways.push_back ({ x.moves.ways[w], open, Delay (way (i).ways[w]), {}, {}, Turn (x.moves.ways[w].still()), {} });
      x.ways.back().raw.size (maxBlock); x.ways.back().sound.size (open ? maxBlock : 0);
    }
    for (size_t w = 0; w < c.ways.size(); w++) {
      x.apart.push_back (&x.ways[w].raw);
      for (auto& t : x.takes) if (t.block.pad == c.ways[w].pad) t.to.push_back ({ &x.ways[w].raw, c.ways[w].pre ? (float) (1 / std::max (.001, x.moves.volumes[w])) : 1 }); // its volume is in the recording
    }
  }

  /* Whoever needs something comes after it. */
  const auto after = [&] (Node& first, Node& second) { if (std::ranges::find (first.next, &second) == first.next.end()) { first.next.push_back (&second); second.comers++; } };
  for (size_t to = 0; to <= n; to++) if (needed[to]) for (const auto& w : into[to]) {
    auto& x = *nodes[w.from];
    nodes[to]->feeds.push_back ({ w.send >= 0 ? &x.sends[(size_t) w.send].sound : w.drum >= 0 ? &x.ways[(size_t) w.drum].sound : &x.out, w.sent });
    after (*nodes[w.from], *nodes[to]);
  }
  const std::function<bool (const Node&, const Node&)> reaches = [&] (const Node& a, const Node& b) { return std::ranges::any_of (a.next, [&] (const Node* x) { return x == &b || reaches (*x, b); }); };
  for (auto& x : nodes) if (x->rack) for (const auto& ear : x->rack->ears) {
    auto& other = *nodes[(size_t) ear.place.channel];
    const bool turns = reaches (*x, other);
    if (ear.place.drum < 0) { other.heeded = true; x->heard.push_back (turns ? &other.before : &other.tap); }
    else {
      auto drum = std::ranges::find (other.drums, ear.place.drum, &Node::Drum::drum);
      if (drum == other.drums.end()) {
        other.drums.push_back ({ ear.place.drum, {}, {} }); drum = other.drums.end() - 1;
        if (other.rack) { other.rack->ways.push_back (other.rack->tap ((size_t) ear.place.drum)); other.apart.push_back (&drum->tap); }
      }
      x->heard.push_back (turns ? &drum->before : &drum->tap);
    }
    if (! turns) after (other, *x);
    else if (std::ranges::find (round, &other) == round.end()) round.push_back (&other);
  }
  if (! round.empty()) maxBlock = audio::QUANTUM;
  for (auto& x : nodes) {
    if (x->heeded) { x->tap.size (maxBlock); x->before.size (maxBlock); }
    for (auto& d : x->drums) { d.tap.size (maxBlock); d.before.size (maxBlock); }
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
  for (auto* x : round) { std::swap (x->tap, x->before); for (auto& d : x->drums) std::swap (d.tap, d.before); }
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
    const auto from = juce::Time::getHighResolutionTicks();
    render (x);
    x.worked.fetch_add (juce::Time::getHighResolutionTicks() - from, std::memory_order_relaxed);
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
    for (auto& out : take.to) if (auto& s_ = *out.sound; s_.silent) { std::fill_n (s_.l.data(), size, 0.f); std::fill_n (s_.r.data(), size, 0.f); s_.silent = false; }
    for (int i = 0; i < n; ) {
      const int64_t from = take.offset + a + i;
      const int piece = (int) (from >> Sound::BITS), in = (int) (from & (Sound::SIZE - 1)), run = std::min (n - i, Sound::SIZE - in);
      if (const auto* data = wait ? take.sound->need (piece) : take.sound->at (piece)) {
        float had = 1;
        for (const auto& out : take.to) {
          if (out.gain != had) { mix::scale (gain + i, out.gain / had, run); had = out.gain; }
          mix::add (out.sound->l.data() + to + i, data->side (0) + in, gain + i, run);
          mix::add (out.sound->r.data() + to + i, data->side (take.sound->sides - 1) + in, gain + i, run);
        }
      } else missed.fetch_add (1, std::memory_order_relaxed);
      i += run;
    }
  }
}

void Graph::render (Node& x) noexcept {
  const int jump = (int) (JUMP * rate);
  x.in.silent = x.aux.silent = true;
  for (auto& w : x.ways) w.raw.silent = true;
  for (int i = 0; i < count; i++) play (x, stretches[i]);
  for (const auto& f : x.feeds) (f.sent && x.rack ? x.aux : x.in).add (*f.sound, size);
  if (x.lent) x.in.add (*x.lent, size);
  if (x.rack) x.rack->run (x.in, &x.aux, x.heard.data(), x.apart.data(), size, glass); else x.late.run (x.in, size);
  if (glass) {
    const float *const l = x.in.silent ? nullptr : x.in.l.data(), *const r = x.in.silent ? nullptr : x.in.r.data();
    for (const auto e : x.passed) if (glass->sees (e)) for (int at = 0; at < size; at += Glass::STEP) glass->add (l ? l + at : l, r ? r + at : r, l ? l + at : l, r ? r + at : r, {});
    for (const auto e : x.hushed) if (glass->sees (e)) for (int at = 0; at < size; at += Glass::STEP) glass->add (nullptr, nullptr, nullptr, nullptr, {});
    if (x.name && glass->seesBeside (x.name)) glass->addBeside (l, r, size);
    glass->ears.add (x.name, l, r, size);
  }
  if (x.heeded) { x.tap.silent = true; x.tap.add (x.in, size); }

  /* Multiplies one or both sides by a gain that may move, through the song or by hand. With `add` it comes on top of what is there. */
  struct Way { const float* from; float* to; bool add = false; };
  float* const scratch = x.gain.data();
  const auto times = [&] (std::initializer_list<Way> ways, int at, int n, bool still) {
    for (const auto& w : ways) {
      const float* from = w.from + at;
      float* to = w.to + at;
      if (still && w.add) mix::add (to, from, scratch[0], n);
      else if (still) mix::scale (to, from, scratch[0], n);
      else if (w.add) mix::add (to, from, scratch, n);
      else mix::scale (to, from, scratch, n);
    }
  };
  const float soft = 1 - std::exp (-1 / (.01f * (float) rate)), softer = 1 - std::exp (-1 / (.008f * (float) rate));
  const auto turn = [&] (const Curve& c, Turn& by, std::initializer_list<Way> ways) {
    if (! c.moves()) { const bool still = ! by.fill (scratch, size, soft); if (still) scratch[0] = by.now; times (ways, 0, size, still); return; }
    for (int i = 0; i < count; i++) { const auto& s = stretches[i]; times (ways, s.at, s.n, c.fill (scratch, s, jump)); }
  };
  /* A mute. Open, it leaves the sound alone. */
  const auto gate = [&] (Turn& by, Stereo& s) {
    if (s.silent) { by.jump(); return; }
    if (by.fill (scratch, size, softer)) times ({ { s.l.data(), s.l.data() }, { s.r.data(), s.r.data() } }, 0, size, false);
    else if (by.now != 1) s.silent = true;
  };
  const auto peak = [&] (const Stereo& s) {
    if (s.silent) return;
    for (int c = 0; c < 2; c++) {
      const auto range = juce::FloatVectorOperations::findMinAndMax ((c ? s.r : s.l).data(), size);
      if (const float p = std::max (-range.getStart(), range.getEnd()); p > x.peaks[c].load (std::memory_order_relaxed)) x.peaks[c].store (p, std::memory_order_relaxed);
    }
  };
  const bool silent = x.out.silent = x.in.silent;
  float *const inL = x.in.l.data(), *const inR = x.in.r.data(), *const l = x.out.l.data(), *const r = x.out.r.data();
  if (silent) for (auto* t : { &x.ll, &x.rl, &x.lr, &x.rr, &x.fader }) t->jump();
  if (x.master) { if (! silent) turn (x.moves.fader, x.fader, { { inL, l }, { inR, r } }); peak (x.out); return; }

  if (! silent) {
    turn (x.moves.ll, x.ll, { { inL, l } }); turn (x.moves.rl, x.rl, { { inR, l, true } });
    turn (x.moves.lr, x.lr, { { inL, r } }); turn (x.moves.rr, x.rr, { { inR, r, true } });
  }
  const auto send = [&] (Node::Out& s) {
    if (! s.open) return;
    s.sound.silent = silent;
    if (! silent) turn (s.level, s.turn, { { l, s.sound.l.data() }, { r, s.sound.r.data() } }); else s.turn.jump();
    s.hold.run (s.sound, size);
    gate (s.gate, s.sound);
  };
  for (auto& s : x.sends) if (s.pre) send (s);
  if (! silent) turn (x.moves.fader, x.fader, { { l, l }, { r, r } });
  for (auto& s : x.sends) if (! s.pre) send (s);
  for (auto& w : x.ways) if (w.open) {
    w.sound.silent = w.raw.silent;
    if (! w.raw.silent) turn (w.level, w.turn, { { w.raw.l.data(), w.sound.l.data() }, { w.raw.r.data(), w.sound.r.data() } }); else w.turn.jump();
    w.hold.run (w.sound, size);
    gate (w.gate, w.sound);
  }
  x.align.run (x.out, size);
  if (! x.passes) x.out.silent = true;
  gate (x.gate, x.out);
  peak (x.out);
}

bool Graph::steer (const Levels& levels, bool now) {
  bool all = true;
  if (auto& m = *nodes.back(); ! m.moves.fader.moves()) m.fader.set ((float) levels.master, now); // a lane goes on as it does
  bool any = false;
  for (const auto& to : levels.strips) {
    const int i = bones.find (to.id);
    if (i < 0) continue;
    auto& c = bones.channels[(size_t) i];
    const Strip was = c.strip;
    auto sends = c.sends;
    for (auto& s : sends) for (const auto& [bus, level] : to.sends) if (bus == s.to) s.level = level;
    if (was == to.strip && std::ranges::equal (sends, c.sends, {}, &Send::level, &Send::level)) continue;
    all = all && was.stereo == to.strip.stereo;
    auto& x = *nodes[(size_t) i];
    const auto gains = [&] { return movesOf (c, rate, begun, begun, x.rack && x.rack->wide); }; // in the same way as when it was made
    const auto before = gains();
    c.strip = to.strip; c.sends = std::move (sends);
    const auto after = gains();
    any = true;
    if (x.moves.sends.size() != after.sends.size()) continue; // it is not heard here
    const auto move = [&] (const Curve& is, const Curve& had, const Curve& to_, Turn& by) {
      if (had.still() == to_.still()) return;
      if (is.moves()) all = false; else by.set (to_.still(), now); // where a lane goes into the same gain, that has to be made anew
    };
    move (x.moves.fader, before.fader, after.fader, x.fader);
    move (x.moves.ll, before.ll, after.ll, x.ll); move (x.moves.rl, before.rl, after.rl, x.rl); move (x.moves.lr, before.lr, after.lr, x.lr); move (x.moves.rr, before.rr, after.rr, x.rr);
    for (size_t s = 0; s < x.sends.size(); s++) move (x.moves.sends[s], before.sends[s], after.sends[s], x.sends[s].turn);
    for (size_t w = 0; w < x.ways.size(); w++) move (x.moves.ways[w], before.ways[w], after.ways[w], x.ways[w].turn);
  }
  if (! any) return all;
  /* A gate that was open when this was made can close and open again. One that was shut has nothing behind it. */
  const Gates open (bones);
  for (size_t i = 0; i < bones.channels.size(); i++) {
    const auto &to = open.channels[i], &had = gates.channels[i];
    auto& x = *nodes[i];
    const auto set = [&] (bool is, bool was, Turn& by) { if (was) by.set (is ? 1.f : 0.f, now); else all = all && ! is; };
    set (to.open, had.open, x.gate);
    for (size_t s = 0; s < to.sends.size(); s++) { if (s < x.sends.size()) set (to.sends[s], had.sends[s], x.sends[s].gate); else all = all && (! to.sends[s] || had.sends[s]); }
    for (size_t w = 0; w < to.ways.size(); w++) { if (w < x.ways.size()) set (to.ways[w], had.ways[w], x.ways[w].gate); else all = all && (! to.ways[w] || had.ways[w]); }
  }
  return all;
}

bool Graph::turn (const Turned& t, int64_t frame) {
  const int i = t.strip.empty() ? (int) nodes.size() - 1 : bones.find (std::string_view (t.strip).substr (0, t.strip.find ('/')));
  if (i < 0) return false;
  auto& x = *nodes[(size_t) i];
  if (std::ranges::find (order, &x) == order.end()) return true; // nobody hears it
  if (t.place) { if (x.rack) x.rack->turn (t.strip.substr (t.strip.find ('/') + 1), t.place->first, t.place->second, frame); return true; }
  return x.rack ? x.rack->turn (t.effect, frame) : t.effect.idle();
}

void Graph::lend (std::string_view id, const Stereo& s) noexcept { if (const int i = bones.find (id); i >= 0) nodes[(size_t) i]->lent = &s; }
void Graph::take() noexcept { for (auto& x : nodes) x->lent = nullptr; }

std::pair<float, float> Graph::peak (std::string_view id) {
  const auto slash = id.find ('/');
  const int i = id.empty() ? (int) nodes.size() - 1 : bones.find (id.substr (0, slash));
  if (i < 0) return {};
  auto& x = *nodes[(size_t) i];
  if (slash != id.npos) { const auto at = std::ranges::find (x.pads, id.substr (slash + 1)); return x.rack && at != x.pads.end() ? x.rack->peak ((size_t) (at - x.pads.begin())) : std::pair<float, float>(); }
  return { x.peaks[0].exchange (0), x.peaks[1].exchange (0) };
}

double Graph::worked (std::string_view id) {
  const int i = id.empty() ? (int) nodes.size() - 1 : bones.find (id);
  return i < 0 ? 0 : (double) nodes[(size_t) i]->worked.exchange (0) / (double) juce::Time::getHighResolutionTicksPerSecond();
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
