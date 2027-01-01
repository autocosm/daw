/* Advanced Reverb: a room whose every frequency can ring for as long as you like: src/space.js.

   Like the simple Reverb it is a convolution, but the room it plays is made here from its settings: the first echoes off the walls of a
   box, how thick and how fast the rest builds up, and a decay time for each frequency. All of that is in the recording of the room and
   costs nothing while it plays. Changing one of those settings makes a new room, and the old one rings out.

   Around the room are parts that act at once: pre-delay, thickness (a little overdrive on the way in), movement, an equalizer for what comes
   out, width, Duck and Freeze. Each is only there while it does something. */
#include "Curves.h"
#include "Kinds.h"
#include "Sweep.h"

namespace daw::fx {

const std::array<double, 13> SPACE_NOTES { 0, 1. / 32, 1. / 16, 1. / 12, .125, 1. / 6, .25, 1. / 3, .375, .5, .75, 1, 2 };
SpaceTimes spaceTimes (const Settings& p, double beat) {
  const auto time = [&] (const char* note, const char* seconds) { return p.is ("sync", "tempo") ? SPACE_NOTES[(size_t) whole (p[note])] * beat : p[seconds]; };
  return { std::min (.99, time ("preNote", "predelay")), std::clamp (time ("holdNote", "hold"), .06, 4.) };
}

namespace {

constexpr double LONGEST = 16, PI = std::numbers::pi; // seconds
enum class Shape { bell, lowshelf, highshelf, lowcut, highcut };
constexpr std::array<Shape, 6> RINGS { Shape::lowshelf, Shape::bell, Shape::bell, Shape::bell, Shape::bell, Shape::highshelf }; // how long each frequency rings
struct Post { Shape shape; double hz; };
constexpr std::array<Post, 7> POST { { { Shape::lowcut, 20 }, { Shape::lowshelf, 150 }, { Shape::bell, 400 }, { Shape::bell, 1200 }, { Shape::bell, 3500 }, { Shape::highshelf, 8000 }, { Shape::highcut, 20000 } } }; // the equalizer

// ---------- making the room

/* Where the highs begin to die sooner, the longest highs (Hz), how strong the first echoes are, how fast it builds up. */
struct Style { double soft, top, early, rise; };

struct RoomPlan {
  explicit RoomPlan (const Settings& p) : kind (p.text ("kind")), shape (p.text ("shape")), size (p["size"]), decay (p["decay"]), distance (p["distance"]), density (p["density"]), bright (p["bright"]) {
    for (size_t i = 0; i < RINGS.size(); i++) {
      const auto n = std::to_string (i + 1);
      bands[i] = { p["band" + n], p["bandFreq" + n], p.has ("bandQ" + n) ? p["bandQ" + n] : 1 };
      if (bands[i].times == 1) bands[i] = {}; // it does nothing, wherever it is
    }
  }
  std::string kind, shape;
  double size, decay, distance, density, bright, hold = 0;
  struct Ring { double times = 1, hz = 1, q = 1; bool operator== (const Ring&) const = default; };
  std::array<Ring, 6> bands;
  bool operator== (const RoomPlan&) const = default;

  bool cut() const { return shape != "open"; }
  Style style() const { return kind == "vintage" ? Style { 4200, 8500, .55, .6 } : kind == "plate" ? Style { 8500, 17000, 0, .04 } : kind == "spring" ? Style { 3600, 5200, 0, .04 } : Style { 5200, 15000, 1, 1 }; }
  /* How much longer a frequency rings by the six points, and the seconds in which it falls by 60 decibels. */
  double bandsAt (double f) const {
    double x = 0;
    for (size_t i = 0; i < bands.size(); i++) {
      const auto& b = bands[i];
      if (b.times == 1) continue;
      const double r = f / b.hz, away = b.q * (r - 1 / r);
      x += std::log2 (b.times) / (1 + (RINGS[i] == Shape::lowshelf ? std::pow (r, 4) : RINGS[i] == Shape::highshelf ? std::pow (r, -4) : away * away));
    }
    return std::pow (2., x);
  }
  double decayAt (double f) const {
    const double soft = style().soft * std::pow (4., bright), low = kind == "plate" ? 1 - .25 / (1 + (f / 160) * (f / 160)) : 1 + .12 / (1 + (f / 250) * (f / 250));
    return std::clamp (decay * bandsAt (f) * low / (1 + std::pow (f / soft, 1.6) * .6), .03, LONGEST);
  }
  /* How loud a frequency is at the start. */
  double colorAt (double f) const {
    const double top = std::min (20000., style().top * std::pow (1.8, bright));
    return 1 / std::sqrt (1 + std::pow (f / top, 6)) / std::sqrt (1 + std::pow (35 / std::max (f, 1.), 4)) * std::pow (1 + (f / 900) * (f / 900), .09 * bright);
  }
  /* Seconds that the recording of the room is long. */
  double length() const {
    if (cut()) return hold + .015;
    double most = 0;
    for (double f = 30; f < 18000; f *= 1.25) most = std::max (most, decayAt (f) * (1 + std::log10 (colorAt (f)) / 3));
    return std::min (LONGEST, most * .94 + .06);
  }
};

using Sides = std::array<std::vector<float>, 2>;
void add (float& to, double x) { to = (float) (to + x); }
void times (float& to, double x) { to = (float) (to * x); }

struct Chance {
  uint32_t seed = 20251;
  double operator()() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed / 4294967296.; }
};

/* Noise in which every frequency dies away in its own time. The real and the imaginary part of one transform are the two sides. */
void wash (const RoomPlan& p, int n, double rate, Sides& out, Chance& chance) {
  const int N = rate > 60000 ? 2048 : 1024, hop = N / 2;
  std::vector<float> re ((size_t) N), im ((size_t) N), level ((size_t) hop + 1), fall ((size_t) hop + 1), shape ((size_t) N);
  for (int i = 0; i < N; i++) shape[(size_t) i] = (float) std::sin (PI * (i + .5) / N);
  for (int k = 1; k < hop; k++) { const double f = k * rate / N; level[(size_t) k] = (float) p.colorAt (f); fall[(size_t) k] = (float) std::pow (10., -3 * hop / rate / p.decayAt (f)); }
  int top = hop - 1;
  for (int at = -hop; at < n; at += hop) {
    std::ranges::fill (re, 0.f); std::ranges::fill (im, 0.f);
    while (top > 1 && level[(size_t) top] < 2e-6) top--;
    for (int k = 1; k <= top; k++) {
      auto& l = level[(size_t) k];
      const double v = (double) l * 2;
      for (const int m : { k, N - k }) { re[(size_t) m] = (float) ((chance() - .5) * v); im[(size_t) m] = (float) ((chance() - .5) * v); }
      if (at >= 0) l *= fall[(size_t) k];
    }
    fft (re, im);
    for (int i = std::max (0, -at), end = std::min (N, n - at); i < end; i++) {
      add (out[0][(size_t) (at + i)], (double) re[(size_t) i] * shape[(size_t) i]); add (out[1][(size_t) (at + i)], (double) im[(size_t) i] * shape[(size_t) i]);
    }
  }
}
/* Springs: a wave runs up and down each of them, and its highs arrive later every time. Worked out for all frequencies at once. */
void springs (const RoomPlan& p, int n, double rate, Sides& out) {
  size_t N = 1;
  while (N < (size_t) n) N *= 2;
  std::vector<float> re (N), im (N);
  const double T = .022 + .05 * p.size, edge = p.style().top * std::pow (1.35, p.bright);
  const double lines[2][2] { { T, T * 1.173 }, { T * 1.071, T * 1.262 } };
  for (size_t k = 1; k < N / 2; k++) {
    const double f = (double) k * rate / (double) N, r = f / edge, v = p.colorAt (f) / std::sqrt (1 + std::pow (r, 14));
    if (v < 1e-5) break;
    const double D = p.decayAt (f);
    double h[4] {};
    for (int c = 0; c < 2; c++) for (const double t : lines[c]) {
      const double late = t * (1 + 1.5 * r * r), g = std::pow (10., -3 * late / D), a = -2 * PI * t * (f + .5 * f * r * r), hx = std::cos (a / 2) * v, hy = std::sin (a / 2) * v;
      const double dr = 1 + g * std::cos (a), di = g * std::sin (a), d = dr * dr + di * di; // half a way, then there and back again and again, turned over each time
      h[2 * c] += (hx * dr + hy * di) / d; h[2 * c + 1] += (hy * dr - hx * di) / d;
    }
    const auto [lr, li, rr, ri] = h;
    const size_t m = N - k;
    re[k] = (float) (lr - ri); im[k] = (float) (li + rr); re[m] = (float) (lr + ri); im[m] = (float) (rr - li);
  }
  fft (re, im);
  for (size_t i = 0; i < (size_t) n; i++) { out[0][i] += re[i]; out[1][i] += im[i]; }
}
/* The first echoes in a box-shaped room: the sound source mirrored in every wall, and mirrored again. */
void walls (const RoomPlan& p, int n, double rate, Sides& out) {
  struct Echo { double t, level, side; int times; };
  const double L = 3.2 * std::pow (18., p.size), W = L * .72, H = std::max (2.5, L * .43), far = (.12 + .62 * p.distance) * L;
  const double ear[3] { W * .47, L * .5 - far / 2, std::min (1.7, H / 2) }, from[3] { W * .56, L * .5 + far / 2, std::min (1.9, H * .6) }, box[3] { W, L, H };
  const double direct = std::hypot (ear[0] - from[0], ear[1] - from[1], ear[2] - from[2]);
  std::vector<Echo> list;
  for (int x = -2; x <= 2; x++) for (int y = -2; y <= 2; y++) for (int z = -1; z <= 1; z++) {
    const int count = std::abs (x) + std::abs (y) + std::abs (z), way[3] { x, y, z };
    if (! count || count > 3) continue;
    double at[3];
    for (int i = 0; i < 3; i++) at[i] = way[i] * box[i] + (way[i] % 2 ? box[i] - from[i] : from[i]) - ear[i];
    const double r = std::hypot (at[0], at[1], at[2]);
    list.push_back ({ (r - direct) / 343, std::pow (.78, count) / r * (z && count == 1 ? .7 : 1), at[0] / r, count });
  }
  std::ranges::stable_sort (list, {}, &Echo::t);
  if (p.kind == "vintage" && list.size() > 14) list.erase (list.begin() + 14, list.end());
  const double cutoff = 9000 * std::pow (2.2, p.bright);
  for (const auto& e : list) for (int c = 0; c < 2; c++) {
    const int at = (int) whole ((.0008 + e.t + (c ? -1 : 1) * e.side * .0003) * rate);
    const double keep = std::exp (-2 * PI * cutoff / std::pow (e.times, .7) / rate);
    double v = e.level * std::sqrt ((1 + (c ? 1 : -1) * e.side * .85) / 2) * (1 - keep) * (e.times % 2 ? 1 : -1);
    for (int i = 0; i < 40; i++, v *= keep) if (at + i >= 0 && at + i < n) add (out[(size_t) c][(size_t) (at + i)], v);
  }
}
double energy (const Sides& x) { double sum = 0; for (const auto& d : x) for (const double v : d) sum += v * v; return sum > 0 ? sum / 2 : 1; }

/* The room as a stereo recording, as loud on the whole as what goes in. */
SamplePtr room (const RoomPlan& p, double rate) {
  const int n = (int) std::ceil (p.length() * rate);
  const Sides none { std::vector<float> ((size_t) n), std::vector<float> ((size_t) n) };
  Sides late = none;
  const auto s = p.style();
  Chance chance;
  if (p.kind == "spring") {
    springs (p, n, rate, late);
    Sides soft = none;
    if (const double much = std::pow (p.density, 1.5) * .7; much > .01) {
      wash (p, n, rate, soft, chance);
      const double k = much * std::sqrt (energy (late) / energy (soft));
      for (size_t c = 0; c < 2; c++) for (size_t i = 0; i < (size_t) n; i++) add (late[c][i], soft[c][i] * k);
    }
  } else wash (p, n, rate, late, chance);
  // thin rooms start as single echoes, which get closer together until they run into one another
  const double thin = 1 - p.density, mixed = (p.kind == "plate" ? .03 : .02 + .13 * p.size) * thin * (p.kind == "vintage" ? 1.6 : 1), grain = .0011;
  if (p.kind != "spring" && thin > .1) for (auto& d : late) {
    const int end = std::min (n, (int) whole (mixed * rate)), w = (int) whole (grain * rate);
    std::vector<float> gate ((size_t) end);
    const double wide = grain * (1 + 9 * thin), soft = .3 * end;
    for (double t = 0; t < mixed; ) {
      const double gap = wide + (grain - wide) * t / mixed, level = std::sqrt (gap / grain);
      const int at = (int) whole (t * rate);
      for (int i = 0; i < w && at + i < end; i++) { auto& g = gate[(size_t) (at + i)]; g = (float) std::max ((double) g, level * std::sin (PI * i / w)); }
      t += gap * (.55 + .9 * chance());
    }
    for (int i = 0; i < end; i++) { const double blend = std::min (1., (end - i) / soft); times (d[(size_t) i], gate[(size_t) i] * blend + 1 - blend); }
  }
  // the build-up
  const double rise = (.002 + .085 * p.size * (.12 + .88 * std::pow (p.distance, 1.3))) * s.rise;
  for (auto& d : late) for (int i = 0, end = std::min (n, (int) std::ceil (rise * 4 * rate)); i < end; i++) times (d[(size_t) i], 1 - std::exp (-std::pow (i / rate / rise, 1.4)));
  // the first echoes: strong when you stand close
  if (s.early > 0) {
    Sides early = none;
    walls (p, n, rate, early);
    const double part = s.early * (.62 - .54 * p.distance) * (.65 + .35 * p.size), a = std::sqrt (part / energy (early)), b = std::sqrt ((1 - part) / energy (late));
    for (size_t c = 0; c < 2; c++) for (size_t i = 0; i < (size_t) n; i++) late[c][i] = (float) (late[c][i] * b + early[c][i] * a);
  }
  const int ends = std::min (n, (int) whole ((p.cut() ? .015 : .04 + n / rate * .1) * rate));
  for (auto& d : late) for (int i = 0; i < ends; i++) times (d[(size_t) (n - ends + i)], .5 + .5 * std::cos (PI * i / ends));
  if (p.shape == "reverse") for (auto& d : late) {
    std::ranges::reverse (d);
    for (int i = 0, m = std::min (n, (int) whole (.004 * rate)); i < m; i++) times (d[(size_t) (n - 1 - i)], (double) i / m);
  }
  const double g = 1 / std::sqrt (energy (late));
  auto out = std::make_shared<Sample>();
  out->rate = rate;
  for (auto& d : late) { for (auto& x : d) times (x, g); out->sides.push_back (std::move (d)); }
  return out;
}

// ---------- the effect

RoomPlan planOf (const Settings& p, double beat) { RoomPlan x (p); if (x.cut()) x.hold = spaceTimes (p, beat).hold; return x; }

constexpr std::array<double, 4> TANK { .1273, .1627, .2111, .2689 };
constexpr double HELD = TANK[0] + TANK[1] + TANK[2] + TANK[3];

class Space final : public ParamEffect {
public:
  Space (Hand& h, const daw::Effect& saved) : ParamEffect (h, saved),
    through (gain (1)), send (gain (0)), back (both()), door (gain (1)), wait (wide (1)), hot (gain (1)), straight (gain (.75)), mono (gain (.25)),
    rooms (h, false), ring (both()), plain (both()), air (both()), heard (both()), spread (gain (1)) {
    body.sides (2);
    body.connect (through).connect (wet);
    wait.time.set (.02); wait.time.aimed = .02;
    auto& sum = both();
    mono.sides (1); // a sound on one side is heard from the whole room
    body.connect (door).connect (wait).connect (hot); // `door` is closed while frozen
    hot.connect (straight).connect (sum); hot.connect (mono).connect (sum);
    sum.connect (rooms.input);
    rooms.output.connect (ring);
    ring.connect (heard).connect (plain).connect (air); // `heard`: the room, and what Freeze holds of it. `plain` and `air`: without and with the moving voices
    // the equalizer: the low and high cut for both, the rest apart for what both sides share and what they do not
    for (auto& r : rows) { r.from = &gain(); r.to = &gain(); r.from->connect (*r.to); }
    air.connect (*rows[0].from);
    auto& split = ctx.make<Splitter>();
    auto& join = ctx.make<Merger>();
    auto &l = gain(), &r = gain();
    rows[0].to->connect (split);
    split.connect (l, 0); split.connect (r, 1);
    for (int i = 0; i < 2; i++) { auto& row = rows[(size_t) i + 1]; l.connect (gain (.5)).connect (*row.from); r.connect (gain (i ? -.5 : .5)).connect (*row.from); }
    rows[2].to->connect (spread);
    auto &left = gain(), &right = gain();
    rows[1].to->connect (left); rows[1].to->connect (right); spread.connect (left); spread.connect (gain (-1)).connect (right);
    left.connect (join, 0, 0); right.connect (join, 0, 1);
    join.connect (back).connect (send).connect (wet);
  }
  bool active() const override { return on && p["mix"] > 0; }
  void show (Glass::Now& to) noexcept override { Effect::ear (to, back); }
  bool widens() const override { return engaged() && (p["width"] > 0 || moves ({ "width" })); }
  double tail() const override {
    if (on && (frozen() || moves ({ "freeze" }))) return 3600; // it holds until somebody lets go
    return delayed() + plan().length() + (tank ? p["decay"] * 1.5 : 0) + .15 + 2 / p["eqFreq1"];
  }
  void follow (const Clock& c) override { clock = c; if (sweep) sweep->align (c, sweep->speed() * c.pos); }

  void apply() override {
    const double m = p["mix"];
    aim (through.gain, std::min (1., 2 - 2 * m)); // dry stays full up to half way
    aim (send.gain, std::min (1., 2 * m));
    aim (wait.time, delayed());
    aim (spread.gain, p["width"]);
    aim (door.gain, frozen() ? 0 : 1);
    heat (std::max (0., p["density"] - .6) / .4);
    move (p["motion"]);
    equalize();
    duck();
    hold();
    auto now = plan();
    if (made && *made == now) return;
    rooms.change (room (now, ctx.rate));
    made = std::move (now);
  }
  using ParamEffect::move;

private:
  struct Slot { int id; Biquad* node; };
  struct Row { Gain *from, *to; std::vector<Slot> list; };
  struct Voice { DelayLine* late; Gain *by, *level; };
  struct Line { Gain* again; double t; };
  struct Tank { Gain *into, *out; std::vector<Line> lines; };

  bool frozen() const { return p.is ("freeze", "on"); }
  double delayed() const { return spaceTimes (p, clock.beat).wait; } // seconds before the room answers
  RoomPlan plan() const { return planOf (p, clock.beat); }

  /* Overdrive on the way into the room, for the upper part of Thickness. */
  void heat (double much) {
    if (much > 0 && ! into) {
      into = &gain (.05); undo = &gain (20);
      hot.disconnect();
      hot.connect (*into).connect (ctx.make<Shaper> (audio::wave (curve (4097, [] (double x) { return std::tanh (4 * x); })))).connect (*undo);
      undo->connect (straight); undo->connect (mono);
    }
    const double k = .2 * std::pow (9., much);
    if (! into || heated == k) return;
    heated = k; // these two undo each other
    hand.put (into->gain, k / 4); hand.put (undo->gain, std::pow (1.12, much) / k);
  }
  /* Voices that drift a little early and late, so that the tail is never still. */
  void move (double much) {
    if (much > 0 && ! sweep) {
      sweep = std::make_unique<Sweep> (hand, .43, output);
      for (const auto& [ahead, base] : { std::pair { 0., .0113 }, std::pair { .31, .0171 } }) {
        auto& tap = sweep->tap (ahead);
        const Voice v { &wide (.05), &gain (0), &gain (0) };
        v.late->time.set (base);
        tap.output->connect (*v.by); v.by->connect (v.late->time);
        heard.connect (*v.late).connect (*v.level).connect (air);
        voices.push_back (v);
      }
      sweep->align (clock, sweep->speed() * clock.pos);
    }
    const double a = much * PI / 4;
    aim (plain.gain, std::cos (a));
    for (const auto& v : voices) { aim (v.level->gain, std::sin (a) / std::numbers::sqrt2); aim (v.by->gain, .0002 + .0042 * std::pow (much, 1.3)); }
  }
  /* A filter that is at 0 dB lets everything through as it is, so it can come and go without a click. */
  void equalize() {
    constexpr std::array<const char*, 3> names { "cut", "mid", "side" };
    for (size_t r = 0; r < rows.size(); r++) {
      auto& row = rows[r];
      std::vector<Slot> want;
      for (size_t i = 0; i < POST.size(); i++) {
        const auto [shape, off] = POST[i];
        const bool edge = shape == Shape::lowcut || shape == Shape::highcut;
        if (edge != (r == 0)) continue;
        const auto n = std::to_string (i + 1);
        const double f = p["eqFreq" + n], dB = edge || (! p.is ("eqPlace" + n, "both") && ! p.is ("eqPlace" + n, names[r])) ? 0 : p["eqGain" + n];
        const bool used = edge ? f != off || moves ({ "eqFreq" + n }) : dB != 0 || moves ({ "eqGain" + n, "eqPlace" + n });
        for (int k = 0; k < (edge && p.is ("eqSlope" + n, "24") ? 2 : 1); k++) {
          const int number = (int) (i + 1) * 10 + k;
          const auto had = std::ranges::find (row.list, number, &Slot::id);
          const bool fresh = had == row.list.end();
          if (! used && fresh) continue;
          using T = Biquad::Type;
          const double q = edge ? FLAT : p.has ("eqQ" + n) ? p["eqQ" + n] : 1;
          auto& node = fresh ? filter (shape == Shape::lowcut ? T::highpass : shape == Shape::highcut ? T::lowpass : shape == Shape::bell ? T::peaking : shape == Shape::lowshelf ? T::lowshelf : T::highshelf, f, q) : *had->node;
          if (! fresh) { aim (node.frequency, f); aim (node.q, q); }
          if (! edge) aim (node.gain, dB);
          want.push_back ({ number, &node });
        }
      }
      if (std::ranges::equal (want, row.list, {}, &Slot::id, &Slot::id)) continue;
      row.from->disconnect();
      for (auto& x : row.list) x.node->disconnect();
      Node* from = row.from;
      for (auto& x : want) from = &from->connect (*x.node);
      from->connect (*row.to);
      row.list = std::move (want);
    }
  }
  /* Turns the reverb down by how loud the sound going in is. */
  void duck() {
    if (! ear) {
      if (p["duck"] <= 0 && ! moves ({ "duck" })) return;
      ear = std::make_unique<Follower> (hand);
      ear->set ({ -36, 6, 12, .01, .3 });
      body.connect (ear->input);
      ducked = &gain (0);
      ear->output.connect (*ducked).connect (back.gain);
    }
    aim (back.gain, 1 - p["duck"]); aim (ducked->gain, p["duck"]);
  }
  /* Freeze: what is ringing goes round in four long loops that feed one another and lose nothing. Let go, it fades as the room does. */
  void hold() {
    if (frozen() && ! tank) {
      tank.emplace (Tank { &gain (0), &gain (0), {} });
      auto& all = gain (-.5); // together with the straight way round this mixes the four without loss
      ring.connect (*tank->into);
      for (const double t : TANK) {
        auto& late = wide (.5);
        auto &again = gain (0), &sum = both();
        late.time.set (whole (t * ctx.rate) / ctx.rate - LOOP_LAG / ctx.rate);
        tank->into->connect (sum); sum.connect (late).connect (again).connect (sum); again.connect (all); all.connect (sum); late.connect (*tank->out);
        tank->lines.push_back ({ &again, t });
      }
      tank->out->connect (heard);
    }
    if (! tank) return;
    aim (tank->into->gain, frozen() ? .5 : 0);
    aim (tank->out->gain, std::min (2., std::sqrt (13.8 * HELD / 4 / p["decay"])));
    for (const auto& l : tank->lines) aim (l.again->gain, frozen() ? 1 : std::pow (10., -3 * l.t / p["decay"]));
  }

  Gain &through, &send, &back, &door;
  DelayLine& wait;
  Gain &hot, &straight, &mono;
  Rooms rooms;
  Gain &ring, &plain, &air, &heard, &spread;
  std::array<Row, 3> rows; // both, mid and side
  Gain *into = nullptr, *undo = nullptr;
  double heated = 0;
  std::unique_ptr<Sweep> sweep;
  std::vector<Voice> voices;
  std::unique_ptr<Follower> ear;
  Gain* ducked = nullptr;
  std::optional<Tank> tank;
  std::optional<RoomPlan> made;
};

} // namespace
Curve spaceDecay (const Settings& p) { return [x = RoomPlan (p)] (double f) { return x.decayAt (f); }; }
Curve spaceBands (const Settings& p) { return [x = RoomPlan (p)] (double f) { return x.bandsAt (f); }; }
Curve spaceEq (const Settings& p, bool side, double rate) {
  using T = Biquad::Type;
  struct Part { Stage stage; double times; };
  std::vector<Part> all;
  for (size_t i = 0; i < POST.size(); i++) {
    const auto [shape, off] = POST[i];
    const auto n = std::to_string (i + 1);
    const double f = p["eqFreq" + n];
    if (shape == Shape::lowcut || shape == Shape::highcut) { if (f != off) all.push_back ({ { shape == Shape::lowcut ? T::highpass : T::lowpass, f, 0, HALF }, p.is ("eqSlope" + n, "24") ? 2. : 1. }); }
    else if (p["eqGain" + n] != 0 && (p.is ("eqPlace" + n, "both") || p.is ("eqPlace" + n, side ? "side" : "mid")))
      all.push_back ({ { shape == Shape::bell ? T::peaking : shape == Shape::lowshelf ? T::lowshelf : T::highshelf, f, p["eqGain" + n], p.has ("eqQ" + n) ? p["eqQ" + n] : 1 }, 1 });
  }
  return [all, rate] (double f) { double dB = 0; for (const auto& x : all) dB += stageDb (x.stage, rate, f) * x.times; return dB; };
}
SamplePtr spaceRoom (const Settings& p, double beat, double rate) { return room (planOf (p, beat), rate); }
std::unique_ptr<Effect> makeSpace (Hand& h, const daw::Effect& e) { return std::make_unique<Space> (h, e); }
} // namespace daw::fx
