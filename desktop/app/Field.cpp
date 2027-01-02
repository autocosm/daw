#include "Field.h"
#include "../edit/Fields.h"
#include "../engine/effects/Curves.h"
#include "EqNodes.h"
#include "Picture.h"
#include "Routing.h"
#include "Shell.h"

#include <numeric>

namespace ui {

using namespace daw::edit;
using daw::Json;
using Band = daw::fx::Band;
using P = Placement;

std::optional<double> moving (const Desk&, const std::string&, const std::string&, const Dial&); // Effects.cpp

namespace {
  const Colour BACK { 0xff1c1a26 }, SOFT { 0xffb5b3c2 }, PLAIN { 0xffa3a6b3 };
  constexpr int MARKS[] { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 }, FEW[] { 20, 100, 1000, 10000 }; // those for a small picture
  constexpr double HEAD = 1, TURN = 12, HEAVY = 110; // decibels of room above the loudest average; the most that moving a sound up or down asks of a shelf, and the fewest pixels that takes
  constexpr float PER_DB = 4.5f, ROOM = 13 * PER_DB; // pixels a decibel in the EQ, and from its middle to either end
  constexpr int LOW_SHELF = 1, HIGH_SHELF = 6;       // the EQ's shelf bands
  const double OCT = P::ROWS / std::log2 (1000.);
  constexpr size_t N = (size_t) P::ROWS;

  Colour glow (const Track& t) { return t.color < 0 ? PLAIN : palette (t.color); }
  Colour blend (Colour c, double t) { return BACK.interpolatedWith (c, (float) std::clamp (t, 0., 1.)); }
  juce::String said (const Dial& d, double v) { return str (d.say (v)); }
  juce::String hz (double f) { static const auto d = dialOf ("eq", "b2.freq"); return said (d, f); }
  juce::String dbs (double v) { static const auto d = dialOf ("eq", "b2.gain"); return said (d, std::abs (v) < .05 ? 0 : v); }
  juce::String pans (double v) { return said (Dial::pan, v); }
  bool flat (const Band& b) { return b.hasGain() && std::abs (b.gain) < .05 && ! b.dips(); }
  bool shapes (const Band& b) { return b.on && ! flat (b); }
  double middleOf (const daw::Strip& s) { return s.stereo ? (s.left + s.right) / 2 : s.pan; }
  double tidy (double v) { return std::round (v * 1000) / 1000; }
  std::string nameOf (int i, const char* what) { return "b" + std::to_string (i) + "." + what; }
  std::vector<std::pair<int, int>> stretches (const std::function<bool (size_t)>& test) { std::vector<std::pair<int, int>> out; int a = -1; for (int i = 0; i <= P::ROWS; i++) { const bool on_ = i < P::ROWS && test ((size_t) i); if (on_ && a < 0) a = i; if (! on_ && a >= 0) { out.emplace_back (a, i - 1); a = -1; } } return out; }
  /* The rows that a band mostly works on. */
  std::pair<double, double> reachOf (const Band& b) {
    const double r = P::rowOf (b.freq), side = std::clamp (.7 / b.q, .12, 1.6) * OCT;
    using T = Band::Type;
    return b.type == T::lowshelf || b.type == T::lowcut ? std::pair (0., r) : b.type == T::highshelf || b.type == T::highcut ? std::pair (r, (double) P::ROWS) : std::pair (r - side, r + side);
  }
}

void moveBands (const Desk& d, const std::string& strip, const std::string& effect, daw::fx::Bands& bands, double& gain) {
  const auto* t = strip.empty() ? nullptr : d.song().strip (strip);
  const auto& lanes = t ? t->lanes : d.song().lanes;
  if (! lanes->is_array()) return;
  const auto mine = "fx." + effect + ".";
  for (const auto& l : *lanes) if (l.is_object()) if (const auto lane = l.value ("id", std::string()); lane.starts_with (mine)) {
    const auto f = lane.substr (mine.size());
    if (f == "on") continue;
    const auto v = moving (d, strip, lane, dialOf ("eq", f));
    if (! v) continue;
    if (f == "gain") { gain = *v; continue; }
    const auto dot = f.find ('.');
    const int i = f.size() > 1 ? std::atoi (f.c_str() + 1) : -1;
    if (dot == std::string::npos || i < 0 || i >= daw::fx::BANDS) continue;
    auto& b = bands[(size_t) i]; const auto what = f.substr (dot + 1);
    for (const auto& [name, to] : std::initializer_list<std::pair<const char*, double*>> { { "freq", &b.freq }, { "gain", &b.gain }, { "q", &b.q }, { "duck", &b.duck }, { "threshold", &b.threshold } }) if (what == name) *to = *v;
  }
}

// ---------- listening
Hearing::Hearing (Host& h) : place (h.desk().player.glass), host (h) {}
void Hearing::refresh() {
  const auto& d = host.desk();
  const auto& s = d.song();
  stale = false; moves = false;
  std::vector<P::Strip_> all;
  for (const auto* list : { &s.tracks, &s.buses }) for (const auto& t : *list) {
    P::Strip_ x;
    x.id = t->id; x.strip = t->strip; x.audible = d.audible (t->id);
    const bool led = t->lanes->is_array() && ! t->lanes->empty();
    moves = moves || led;
    if (led) { auto& w = x.strip; w.volume = heard (d, *t, "volume", w.volume); if (w.stereo) { w.left = heard (d, *t, "left", w.left); w.right = heard (d, *t, "right", w.right); } else w.pan = heard (d, *t, "pan", w.pan); }
    for (const auto& e : t->effects) if (e.on) {
      if (e.type == "eq") { P::Eq q { e.id, daw::fx::readBands (*e.data), e.data->is_object() ? e.data->value ("gain", 0.) : 0 }; if (led) moveBands (d, t->id, e.id, q.bands, q.gain); x.eqs.push_back (std::move (q)); }
      else if (e.type == "compressor") if (const auto key = valueOf (e.type, *e.data, "key"); key.is_string() && ! key.get<std::string>().empty() && s.strip (key.get<std::string>())) { const auto mix = valueOf (e.type, *e.data, "mix"); x.presses.push_back ({ e.id, mix.is_number() ? mix.get<double>() : 1 }); }
    }
    std::string to = t->to;
    while (const auto* b = to.empty() ? nullptr : s.strip (to)) { if (! b->bus || std::ranges::find (x.buses, to) != x.buses.end()) break; x.buses.push_back (to); to = b->to; }
    all.push_back (std::move (x));
  }
  place.set (std::move (all), d.cardRate());
}
void Hearing::follow() {
  if (stale || (moves && host.desk().player.playing())) refresh();
  place.listen (clock(), std::exchange (wanted, false), host.desk().player.playing());
}

// ---------- pan and EQ as one movement
/* Moving a sound up or down is a tilt: the low shelf goes one way as the high shelf goes the other. This has places for them around the sound if they are free,
   and where the sound's middle ends up for each amount of tilt. */
struct SoundField::Tilt {
  double mid = 0, bottom = 0, top = 0, min = 0, max = 0;
  struct Shelf { double freq, gain; } low {}, high {};
  struct Step { double by, at; };
  std::vector<Step> steps;
  /* The tilt that brings the middle to this row. */
  double reach (double at) const {
    for (size_t n = 0; n < steps.size(); n++) if (steps[n].at >= at) { if (! n) return min; const auto &a = steps[n - 1], &b = steps[n]; return a.by + (b.by - a.by) * (b.at > a.at ? (at - a.at) / (b.at - a.at) : 1); }
    return max;
  }
};
std::shared_ptr<SoundField::Tilt> SoundField::tilt (const std::string& strip) const {
  const auto& place = host.hearing().place;
  const auto* e = eqOf (strip);
  if (! e || ! e->on || ! place.heard (strip)) return nullptr;
  const auto bands = bandsOf (strip, *e);
  for (const int i : { LOW_SHELF, HIGH_SHELF }) if (const auto& b = bands[(size_t) i]; shapes (b) && b.place != Band::Place::both) return nullptr;
  auto t = std::make_shared<Tilt>();
  const auto& now = place.curve (strip);
  const double rate = host.desk().cardRate();
  t->mid = *place.middle (strip, now);
  const auto shelf = [&] (int i, double r) { const auto& b = bands[(size_t) i]; return shapes (b) ? Tilt::Shelf { b.freq, b.gain } : Tilt::Shelf { std::round (P::freqOf (std::clamp (r, 0., P::ROWS - 1.))), 0 }; };
  t->low = shelf (LOW_SHELF, std::min (t->mid - OCT * .6, place.below (strip, .3))); t->high = shelf (HIGH_SHELF, std::max (t->mid + OCT * .6, place.below (strip, .7)));
  t->min = std::min (0., std::max (t->low.gain - TURN, -TURN - t->high.gain)); t->max = std::max (0., std::min (t->low.gain + TURN, TURN - t->high.gain));
  const auto one = [&] (int i, Tilt::Shelf s) { Band b = bands[(size_t) i]; b.type = i == LOW_SHELF ? Band::Type::lowshelf : Band::Type::highshelf; b.freq = s.freq; b.gain = s.gain; return b; };
  P::Row base = now;
  for (const int i : { LOW_SHELF, HIGH_SHELF }) if (const auto& b = bands[(size_t) i]; b.on) for (size_t r = 0; r < N; r++) base[r] -= (float) daw::fx::bandDb (b, rate, P::freqOf ((double) r));
  for (int n = 0; n <= 16; n++) {
    const double by = t->min + (t->max - t->min) * n / 16;
    const auto l = one (LOW_SHELF, { t->low.freq, t->low.gain - by }), h = one (HIGH_SHELF, { t->high.freq, t->high.gain + by });
    auto curve = base;
    for (size_t r = 0; r < N; r++) curve[r] += (float) (daw::fx::bandDb (l, rate, P::freqOf ((double) r)) + daw::fx::bandDb (h, rate, P::freqOf ((double) r)));
    const double at = place.middle (strip, curve).value_or (t->mid);
    t->steps.push_back ({ by, n ? std::max (at, t->steps.back().at) : at }); // it only ever goes up
  }
  t->bottom = t->steps.front().at; t->top = t->steps.back().at;
  return t;
}
juce::String SoundField::apply (const std::string& strip, const Tilt& t, double by, const std::string& key) {
  const auto round_ = [] (double v) { return std::round (v * 100) / 100; };
  setBand (strip, LOW_SHELF, { { "type", "lowshelf" }, { "place", "both" }, { "freq", t.low.freq }, { "gain", round_ (t.low.gain - by) }, { "on", true } }, key);
  setBand (strip, HIGH_SHELF, { { "type", "highshelf" }, { "place", "both" }, { "freq", t.high.freq }, { "gain", round_ (t.high.gain + by) }, { "on", true } }, key);
  return "Low shelf " + hz (t.low.freq) + " " + dbs (t.low.gain - by) + ", High shelf " + hz (t.high.freq) + " " + dbs (t.high.gain + by);
}

// ---------- the song
const Fx* SoundField::eqOf (const std::string& strip) const {
  if (single) return effectOf (song(), strip, alone.effect);
  const auto* t = song().strip (strip);
  if (t) for (const auto& e : t->effects) if (e.type == "eq" && e.on) return &e;
  return nullptr;
}
daw::fx::Bands SoundField::bandsOf (const std::string& strip, const Fx& e) const { auto b = daw::fx::readBands (*e.data); double gain = 0; moveBands (host.desk(), strip, e.id, b, gain); return b; }
void SoundField::setBand (const std::string& strip, int i, const Changes& all, const std::string& key) {
  const auto* e = eqOf (strip);
  if (! e) return;
  Changes free;
  for (const auto& [f, v] : all) {
    const auto id = nameOf (i, f.c_str());
    if (f == "type" && ! eq::numbered (i)) continue; // it is what it is
    const auto lane = "fx." + e->id + "." + id;
    if ((valueOf ("eq", *e->data, id) != v || moving (host.desk(), strip, lane, dialOf ("eq", id))) && may (host, strip, lane, str (dialOf ("eq", id).label))) free.emplace_back (id, v);
  }
  if (free.empty()) return;
  put (key, {}, [&, effect = e->id] (Song& s) { if (auto* x = effectOf (s, strip, effect)) for (const auto& [f, v] : free) setField ("eq", x->data.edit(), f, v); });
  host.hearing().refresh();
}
void SoundField::needEq (const std::string& strip, const std::string& key) {
  const auto* e = eqOf (strip);
  if (e && e->on) return;
  put (key, {}, [&, id = e ? e->id : std::string()] (Song& s) { if (auto* x = effectOf (s, strip, id)) x->on = true; else addEffect (s, strip, "eq"); });
  host.hearing().refresh();
}
void SoundField::setPan (const std::string& strip, const std::function<void (daw::Strip&)>& f, const std::string& key) {
  const auto* t = song().strip (strip);
  if (! t) return;
  for (const char* lane : { "pan", "left", "right" }) if (stuck (host, strip, lane, "Pan")) return;
  if (t->strip.stereo) { for (const char* lane : { "left", "right" }) host.pen().may (strip, lane); } else host.pen().may (strip, "pan");
  put (key, [strip] (Step& s) { if (std::ranges::find (s.placed, strip) == s.placed.end()) s.placed.push_back (strip); }, [&] (Song& s) { if (auto* x = s.edit (strip)) f (x->strip); });
  host.hearing().refresh();
}
/* Pans a strip so that its middle is at `to`. The two sides of a stereo one stay as far apart as they fit. */
void SoundField::panTo (const std::string& strip, double to, const std::string& key) {
  to = std::clamp (to, -1., 1.);
  const auto* t = song().strip (strip);
  if (! t) return;
  if (! t->strip.stereo) { setPan (strip, [&] (daw::Strip& s) { s.pan = tidy (to); }, key); return; }
  const auto was = squeezed.find (strip);
  const double wide = was != squeezed.end() && was->second.first.left == t->strip.left && was->second.first.right == t->strip.right ? was->second.second : (t->strip.right - t->strip.left) / 2;
  const double room = 1 - std::abs (to), now = std::clamp (wide, -room, room);
  setPan (strip, [&] (daw::Strip& s) { s.left = tidy (to - now); s.right = tidy (to + now); }, key);
  if (const auto* x = song().strip (strip)) squeezed[strip] = { x->strip, wide };
}
std::vector<const Track*> SoundField::strips() const {
  std::vector<const Track*> out;
  if (single) { if (const auto* t = focusedTrack()) out.push_back (t); return out; }
  for (const auto& t : song().tracks) out.push_back (t.get());
  for (const auto& b : song().buses) if (b->fx) out.push_back (b.get()); // what comes out of an effects bus is heard beside the tracks
  return out;
}

// ---------- the picture
SoundField::SoundField (Host& h, bool one) : host (h), single (one) { setOpaque (! one); setWantsKeyboardFocus (true); setTitle ("Field"); } // the picture of an EQ has round corners
SoundField::~SoundField() { if (held) host.hearing().place.frozen = false; }
void SoundField::drop() { held.reset(); over.reset(); plan.reset(); host.hearing().place.frozen = false; }

void SoundField::fit() {
  const auto W = (float) getWidth(), H = (float) getHeight();
  left = 46; up = 8; high = std::max (10.f, H - 30);
  thick = std::min ({ W * .085f, H * .25f, 84.f });
  railX = W - ROOM - 14; end = railX - ROOM - 16; // the EQ has a place of its own, where no sound reaches
  across = std::max (20.f, end - left - thick * 2);
}
void SoundField::follow() {
  auto& ears = host.hearing();
  ears.look();
  const bool lively = host.desk().player.playing() || ears.place.rest() < 1 || held;
  quiet = lively ? 0 : quiet + 1;
  if (quiet > 30 && quiet % 12) return; // now and then is enough while nothing moves
  fit(); look();
  repaint();
}
/* Works out everything that is drawn, and where the handles are. */
void SoundField::look() {
  auto& ears = host.hearing();
  const auto& place = ears.place;
  bodies.clear(); still.reset(); labels.clear(); nodes.clear(); ends.clear(); grip.reset();
  const auto all = strips();
  const auto& who = focused();
  for (const auto* t : all) if (place.heard (t->id)) bodies.push_back ({ t, t->id, place.shape (t->id) });
  if (single) {
    if (const auto now = who + alone.effect; of != now) { of = now; own = {}; band = alone.pick ? alone.pick() : -1; }
    if (! held) { std::vector<std::string> ids; for (const auto& b : bodies) ids.push_back (b.id); own.follow (place, ids, ears.clock()); }
  }
  floor = (single ? own : place.scale).top + HEAD - P::RANGE;
  const auto finish = [&] (Body& b) {
    for (size_t i = 0; i < N; i++) { b.half[i] = b.s.audible ? half (b.s.level[i]) : 0; b.was[i] = b.s.audible ? half (b.s.level[i] - b.s.duck[i]) : 0; }
    b.big = *std::ranges::max_element (b.half);
    auto core = b.s; core.wide = {};
    b.core = edges (core, b.half); b.full = edges (b.s, b.half); b.ghost = edges (b.s, b.was);
  };
  for (auto& b : bodies) finish (b);
  if (const auto* b = body (who)) { still = Body { b->track, b->id, place.shape (who, 1) }; finish (*still); }
  middles(); names(); spots();
  words (all);
}
/* The left and right edges of a body: its stereo width, and `half` more for its loudness. */
SoundField::Edges SoundField::edges (const P::Shape& s, const Row& h) const {
  Edges e;
  for (size_t i = 0; i < N; i++) {
    const float w = s.wide[i] * std::min (1.f, h[i] / thick * 4); // it closes where the sound ends
    e.lo[i] = x (std::max (-1.f, s.pan[i] - w)) - h[i]; e.hi[i] = x (std::min (1.f, s.pan[i] + w)) + h[i];
  }
  return e;
}
/* A path round rows a to b between two edges, and a little further at each end, to meet the next stretch. */
juce::Path SoundField::outline (const Edges& e, int a, int b, float more) const {
  const auto at = [] (const Row& v, float r) { const int i = std::clamp ((int) std::floor (r), 0, P::ROWS - 1); const float t = std::clamp (r - (float) i, 0.f, 1.f); return v[(size_t) i] * (1 - t) + v[(size_t) std::min (P::ROWS - 1, i + 1)] * t; };
  std::vector<float> rows;
  if (a > 0) rows.push_back ((float) a - more);
  for (int r = a; r <= b; r++) rows.push_back ((float) r);
  if (b < ROWS - 1) rows.push_back ((float) b + more);
  juce::Path p; p.preallocateSpace ((int) rows.size() * 6 + 8);
  for (size_t i = 0; i < rows.size(); i++) { const juce::Point<float> to (at (e.lo, rows[i]), y (rows[i])); if (i) p.lineTo (to); else p.startNewSubPath (to); }
  for (size_t i = rows.size(); i-- > 0;) p.lineTo (at (e.hi, rows[i]), y (rows[i]));
  p.closeSubPath();
  return p;
}
void SoundField::sides (juce::Graphics& g, const Edges& e, int a, int b, Colour c, float width) const {
  g.setColour (c);
  for (const auto* v : { &e.lo, &e.hi }) { juce::Path p; for (int i = a; i <= b; i++) { const juce::Point<float> to ((*v)[(size_t) i], y (i)); if (i > a) p.lineTo (to); else p.startNewSubPath (to); } g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved)); }
}

void SoundField::paint (juce::Graphics& g) {
  if (! single) g.fillAll (BACK);
  if (getWidth() <= 120 || getHeight() <= 60) return;
  grid (g);
  drawBodies (g);
  drawNames (g, false);
  const auto* f = body (focused());
  if (f && still) handles (g);
  if (! bodies.empty() && ! (f && eqOf (f->id))) noRail (g);
  drawNames (g, true);
  if (held && ! held->text.isEmpty()) readout (g);
  if (said.isNotEmpty()) {
    if (big) { g.setColour (WHITE); g.setFont (font (16, Weight::bold)); g.drawFittedText (said, getLocalBounds().withTrimmedLeft (46).withTrimmedBottom (22).reduced (14), juce::Justification::centred, 3); }
    else { const auto f_ = font (12); const auto r = juce::Rectangle<float> (54, 8, std::min ((float) getWidth() - 60, textWidth (f_, said) + 18), 20); g.setColour (BACK.withAlpha (.85f)); g.fillRoundedRectangle (r, 9); g.setColour (Colour (0xffc9c7d4)); g.setFont (f_); g.drawText (said, r.reduced (9, 0), juce::Justification::centredLeft, true); }
  }
  if (ring && hasKeyboardFocus (false)) { g.setColour (WHITE); g.drawRect (getLocalBounds().reduced (1), 2); }
}
void SoundField::grid (juce::Graphics& g) const {
  g.setFont (font (11));
  const auto line = [&] (int f) {
    const float at = std::round (y (P::rowOf (f)));
    g.setColour (pic::white (0x16)); g.fillRect (left, at, end - left, 1.f);
    g.setColour (SOFT); g.drawText (f >= 1000 ? juce::String (f / 1000) + " kHz" : juce::String (f) + " Hz", juce::Rectangle<float> (0, std::clamp (at, 7.f, up + high - 4) - 8, left - 6, 16), juce::Justification::centredRight, false);
  };
  if (high < 170) for (const int f : FEW) line (f); else for (const int f : MARKS) line (f);
  for (const double p : { -1., -.5, 0., .5, 1. }) {
    const float at = std::round (x (p));
    g.setColour (p != 0 ? pic::white (0x16) : held && held->center ? WHITE : pic::white (0x3a)); g.fillRect (at, up, 1.f, high);
    g.setColour (SOFT); g.drawText (p != 0 ? juce::String (juce::roundToInt (std::abs (p) * 100)) + (p < 0 ? " L" : " R") : juce::String ("Center"), juce::Rectangle<float> (at - 40, up + high + 3, 80, 16), juce::Justification::centred, false);
  }
}
void SoundField::drawBodies (juce::Graphics& g) const {
  const auto& who = focused();
  const auto* f = body (who);
  const bool only = single || ! f;
  const auto* marked = single ? nullptr : host.desk().current();
  const auto* group = marked && marked->bus ? marked : nullptr; // a selected bus lights up what plays into it
  const auto inGroup = [&] (const Track& t) {
    if (&t == group || std::ranges::any_of (t.sends, [&] (const auto& s) { return s.to == group->id; })) return true;
    std::string to = t.to; for (int n = 0; n < 32 && ! to.empty(); n++) { if (to == group->id) return true; const auto* b = song().strip (to); to = b ? b->to : std::string(); } return false;
  };
  struct Ink { juce::ColourGradient fill; Colour trace, wide, faint, edge, edge2, line; };
  std::vector<Ink> inks;
  for (const auto& b : bodies) { // farther back is darker
    const auto c = glow (*b.track);
    const double dim = group ? inGroup (*b.track) ? 1 : .3 : only || b.id == who ? 1 : .3;
    juce::ColourGradient fill (BACK, 0, up + high, BACK, 0, up, false); fill.clearColours();
    for (int i = 0; i <= 24; i++) fill.addColour (i / 24., blend (c, dim * (.42 + .58 * std::pow (b.half[(size_t) juce::roundToInt (i / 24. * (ROWS - 1))] / thick, .8))));
    inks.push_back ({ fill, c.withAlpha ((float) (.3 * dim)), blend (c, .5 * dim), c.withAlpha ((float) (.2 * dim)), c, blend (c, .85 * dim), c.withAlpha (only ? .75f : .35f) });
  }
  // what others took away, behind everything
  for (size_t n = 0; n < bodies.size(); n++) { const auto& b = bodies[n]; for (const auto& [p, q] : stretches ([&] (size_t i) { return b.was[i] - b.half[i] > .7f; })) { g.setColour (inks[n].trace); g.fillPath (outline (b.ghost, p, q)); } }
  // row by row, the louder in front; the one that is worked on is in front of them all
  const size_t many = bodies.size();
  std::vector<std::array<uint16_t, N>> ranks (many);
  std::vector<size_t> sorted (many);
  for (size_t i = 0; i < N; i++) {
    std::iota (sorted.begin(), sorted.end(), size_t (0));
    const auto key = [&] (size_t n) { return &bodies[n] == f && ! single ? 1e9f : bodies[n].half[i]; };
    std::ranges::stable_sort (sorted, [&] (size_t a, size_t b) { return key (a) < key (b); });
    for (size_t n = 0; n < many; n++) ranks[sorted[n]][i] = (uint16_t) n;
  }
  for (size_t n = 0; n < many; n++) {
    if (n == many - 1 && still && host.hearing().place.rest() < 1) for (const auto& [a, b] : stretches ([&] (size_t i) { return still->half[i] > .4f; })) {
      const auto& ink = inks[(size_t) (f - bodies.data())];
      g.setColour (ink.faint); g.fillPath (outline (still->full, a, b)); sides (g, still->full, a, b, ink.edge, 1.5f);
    }
    for (size_t k = 0; k < many; k++) {
      const auto& s = bodies[k]; const auto& ink = inks[k];
      for (const auto& [a, b] : stretches ([&] (size_t i) { return ranks[k][i] == n && s.half[i] > .4f; })) {
        bool wide = false; for (int i = a; i <= b; i++) wide = wide || s.s.wide[(size_t) i] > .03f;
        if (wide) { g.setColour (ink.wide.withMultipliedAlpha (.82f)); g.fillPath (outline (s.full, a, b, .8f)); }
        g.setGradientFill (ink.fill); g.fillPath (outline (s.core, a, b, .8f));
        sides (g, s.full, a, b, wide ? ink.edge2 : BACK, 1.5f);
      }
    }
  }
  // an outline over the top, so that a sound hidden behind another can still be found
  if (! single) for (size_t k = 0; k < many; k++) if (&bodies[k] != f) for (const auto& [a, b] : stretches ([&] (size_t i) { return bodies[k].half[i] > 1.5f; })) sides (g, bodies[k].full, a, b, inks[k].line, 1);
}
/* Where each name and grip goes: the middle of the average sound, so that it does not jump about with every note. */
void SoundField::middles() {
  const double now = host.hearing().clock();
  const auto& place = host.hearing().place;
  for (const auto& b : bodies) {
    const double at = middleOf (b.track->strip);
    const int turns = place.turns (b.id);
    const auto old = places.find (b.id);
    if (old != places.end() && old->second.turns == turns && now - old->second.at < .25) { old->second.pan = at + old->second.lean; continue; }
    const double row_ = place.middle (b.id, place.curve (b.id)).value_or (0);
    const double lean = place.shape (b.id, 1).pan[(size_t) std::clamp (juce::roundToInt (row_), 0, ROWS - 1)] - at;
    const bool near = old != places.end() && old->second.turns == turns && ! held; // it glides, unless a hand is moving it
    const double to = near ? old->second.row + (row_ - old->second.row) * .3 : row_, by = std::abs (lean) < .5 ? lean : 0;
    places[b.id] = { now, to, by, at + by, turns };
  }
}
/* Finds room for the names. */
void SoundField::names() {
  if (single) return;
  const auto f = font (12, Weight::bold);
  const auto& who = focused();
  std::vector<Label> all;
  for (const auto& b : bodies) { const auto& s = places[b.id]; const auto name = str (b.track->name); const float w = std::min (190.f, textWidth (f, name) + 12); all.push_back ({ &b, w, std::clamp (x (s.pan), left + w / 2 + 2, std::max (left + w / 2 + 2, end - w / 2 - 2)), y (s.row), 18, b.id == who, name }); }
  std::ranges::stable_sort (all, {}, &Label::y);
  int own_ = -1; for (size_t i = 0; i < all.size(); i++) if (all[i].fixed) own_ = (int) i;
  if (own_ >= 0) { auto& o = all[(size_t) own_]; const Label room { nullptr, o.w, o.x, o.y - 12, 44, true, {} }; o.y -= 24; all.push_back (room); } // the grip needs room as well
  for (int n = 0; n < 16; n++) for (size_t i = 0; i < all.size(); i++) for (size_t j = 0; j < all.size(); j++) {
    auto &a = all[i], &b = all[j];
    if (i == j || (int) i == own_ || (int) j == own_ || std::abs (a.x - b.x) >= (a.w + b.w) / 2 || std::abs (a.y - b.y) >= (a.tall + b.tall) / 2) continue;
    const float by = ((a.tall + b.tall) / 2 - std::abs (a.y - b.y)) / 2 + .1f; const bool first = a.y < b.y || (a.y == b.y && i < j);
    if (! a.fixed) a.y += first ? -by : by;
    if (! b.fixed) b.y += first ? by : -by;
  }
  for (auto& l : all) if (l.of) { l.y = std::clamp (l.y, up + 9, up + high - 9); labels.push_back (l); }
}
void SoundField::drawNames (juce::Graphics& g, bool mine) const {
  const auto* f = body (focused());
  for (const auto& l : labels) if (mine == (l.of == f)) {
    const auto& t = *l.of->track;
    const float dim = f && l.of != f ? .55f : l.of->s.audible && (l.of->big > 1 || host.hearing().place.rest() > .5) ? 1.f : .55f;
    const juce::Rectangle<float> r (l.x - l.w / 2, l.y - 8.5f, l.w, 17);
    g.setColour (glow (t).withAlpha (dim)); g.fillRoundedRectangle (r, 8.5f);
    g.setColour ((l.of == f ? WHITE : BACK).withAlpha (dim)); g.drawRoundedRectangle (r, 8.5f, 1.5f);
    g.setColour ((t.color < 0 ? INK : inkOn (t.color)).withAlpha (dim)); g.setFont (font (12, Weight::bold)); g.drawText (l.name, r.reduced (5, 0), juce::Justification::centred, true);
  }
}
int SoundField::picked() const {
  const int i = single && alone.pick && band >= 0 ? alone.pick() : band;
  if (i < 0) return -1;
  const auto* e = eqOf (focused());
  return e && daw::fx::bandThere (daw::fx::readBands (*e->data), i) ? i : eq::whole (i);
}
/* Where the handles of the selected sound are. */
void SoundField::spots() {
  const auto* f = body (focused());
  if (! f || ! still) { plan.reset(); return; }
  const auto& s = places[f->id];
  grip = juce::Point<float> (x (s.pan), y (s.row));
  const auto& strip = f->track->strip;
  const float away = thick + 15;
  const double l = strip.stereo ? strip.left : strip.pan, r = strip.stereo ? strip.right : strip.pan;
  ends = { { "L", std::max (left + 10, x (l) - away), grip->y }, { "R", std::min (end - 10, x (r) + away), grip->y } };
  const double now = host.hearing().clock();
  const int turns = host.hearing().place.turns (f->id);
  if (! held && (! plan || plan->id != f->id || plan->turns != turns || now - plan->at > 1.5)) plan = Plan { f->id, turns, now, tilt (f->id) };
  if (const auto* e = eqOf (f->id)) {
    const auto bands = bandsOf (f->id, *e);
    for (int i = 0; i < daw::fx::BANDS; i++) if (daw::fx::bandThere (bands, i)) {
      const auto& b = bands[(size_t) i];
      Node n { i, railX + std::clamp ((float) (b.hasGain() ? b.gain : 0), -14.f, 14.f) * PER_DB, std::clamp (y (P::rowOf (b.freq)), up + 8, up + high - 8) };
      for (const auto& o : nodes) if (std::abs (o.y - n.y) < 14 && std::abs (o.x - n.x) < 16) n.x = o.x + 17;
      nodes.push_back (n);
    }
  }
}
/* On the selected sound: how far pan and EQ can take it, its EQ along the edge, and the grip. */
void SoundField::handles (juce::Graphics& g) const {
  const float gx = grip->x, gy = grip->y;
  const auto* t = plan ? plan->tilt.get() : nullptr;
  g.setColour (WHITE.withAlpha (.55f));
  const float dashes[] { 3, 4 };
  g.drawDashedLine ({ x (-1), gy, x (1), gy }, dashes, 2, 1);
  if (t) { g.drawDashedLine ({ gx, y (t->bottom), gx, y (t->top) }, dashes, 2, 1); for (const double r : { t->bottom, t->top }) g.drawLine (gx - 6, y (r), gx + 6, y (r), 1); }
  for (const double p : { -1., 1. }) g.drawLine (x (p), gy - 6, x (p), gy + 6, 1);
  if (eqOf (focused())) rail (g);
  spreaders (g, *still->track, gy);
  g.setColour (WHITE); g.fillEllipse (gx - 10, gy - 10, 20, 20);
  g.setColour (BACK); g.drawEllipse (gx - 10, gy - 10, 20, 20, 3);
  juce::Path arrows; // four small ones
  for (const auto& [a, b] : { std::pair { 1.f, 0.f }, { -1.f, 0.f }, { 0.f, 1.f }, { 0.f, -1.f } }) {
    const juce::Point<float> tip (gx + a * 6, gy + b * 6);
    arrows.startNewSubPath (gx, gy); arrows.lineTo (tip);
    arrows.startNewSubPath (tip.x - (a != 0 ? a * 2 : 1.8f), tip.y - (b != 0 ? b * 2 : 1.8f)); arrows.lineTo (tip); arrows.lineTo (tip.x - (a != 0 ? a * 2 : -1.8f), tip.y - (b != 0 ? b * 2 : -1.8f));
  }
  g.strokePath (arrows, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
  if (! held && over && over->part == Part::edge) { g.setColour (WHITE); g.fillEllipse (over->at.x - 4.5f, over->at.y - 4.5f, 9, 9); }
}
/* L and R, as on the pan knob. They stand outside the body, joined by a bar as long as the sound is spread. */
void SoundField::spreaders (juce::Graphics& g, const Track& t, float at) const {
  const auto& s = t.strip;
  g.setColour (glow (t)); g.drawLine (x (s.stereo ? s.left : s.pan), at, x (s.stereo ? s.right : s.pan), at, 3);
  for (const auto& e : ends) {
    const int side = *e.side == 'L' ? -1 : 1;
    const bool hot = held ? held->part == Part::spread && held->side == side : over && over->part == Part::spread && over->side == side, lit = s.stereo || hot;
    g.setColour ((lit ? WHITE : BACK).withAlpha (lit ? 1.f : .75f)); g.fillEllipse (e.x - 9, e.y - 9, 18, 18);
    g.setColour ((s.stereo ? BACK : WHITE).withAlpha (lit ? 1.f : .75f)); g.drawEllipse (e.x - 9, e.y - 9, 18, 18, 2);
    g.setColour (lit ? INK : WHITE); g.setFont (font (11, Weight::bold)); g.drawText (e.side, juce::Rectangle<float> (e.x - 9, e.y - 9, 18, 18), juce::Justification::centred, false);
  }
}
/* What stands in the EQ's place without one, so that the picture keeps its layout. */
void SoundField::noRail (juce::Graphics& g) const {
  const juce::Rectangle<float> r (railX - ROOM - 8, up, ROOM * 2 + 16, high);
  g.setColour (pic::white (0x0a)); g.fillRoundedRectangle (r, 8);
  g.setColour (SOFT); g.setFont (font (11));
  const bool some = body (focused()) != nullptr;
  g.drawText (some ? "No EQ" : "Select a sound", r.withSizeKeepingCentre (r.getWidth(), 15).translated (0, -8), juce::Justification::centred, false);
  g.drawText (some ? "on this track" : "to see its EQ", r.withSizeKeepingCentre (r.getWidth(), 15).translated (0, 7), juce::Justification::centred, false);
}
/* The EQ on its side: up is frequency, and right is louder. */
void SoundField::rail (juce::Graphics& g) const {
  const auto& who = focused();
  const auto* e = eqOf (who);
  const auto bands = bandsOf (who, *e);
  const double rate = host.desk().cardRate(), gain = e->data->is_object() ? e->data->value ("gain", 0.) : 0;
  const auto X = [&] (double db) { return railX + (float) std::clamp (db, -14., 14.) * PER_DB; };
  const int mine = picked(), under = ! held && over && over->part != Part::spread ? over->band : -1;
  // the stretch of the sound that the picked band, or the one under the mouse, works on
  for (const int i : { under == mine ? -1 : under, mine }) if (i >= 0) {
    const auto& b = bands[(size_t) i]; const auto [from, to] = reachOf (b); const auto hue = eq::DYES[i];
    for (const auto& [a, z] : stretches ([&, from = from, to = to] (size_t r) { return (double) r >= from && (double) r <= to && still->half[r] > .4f; })) { g.setColour (hue.withAlpha (i == mine ? .5f : .28f)); g.fillPath (outline (still->full, a, z)); }
    const auto r = (size_t) std::clamp (juce::roundToInt (P::rowOf (b.freq)), 0, ROWS - 1); const float at = y ((double) r);
    g.setColour (hue.withAlpha (i == mine ? 1.f : .6f)); g.drawLine (still->half[r] > .4f ? still->full.hi[r] : x (still->s.pan[r]), at, X (b.hasGain() ? b.gain : 0), at, 1.5f);
  }
  for (const int db : { -12, -6, 0, 6, 12 }) { g.setColour (pic::white (db ? 0x1c : 0x73)); g.fillRect (std::round (X (db)), up, 1.f, high); }
  // louder is to the right: a legend at the top, where a level would be written on an upright EQ
  g.setColour (Colour (0xffe4e2ec)); g.setFont (font (18, Weight::bold));
  g.drawText ("\u2212"_u, juce::Rectangle<float> (X (-9) - 12, up + 1, 24, 20), juce::Justification::centred, false); g.drawText ("+", juce::Rectangle<float> (X (9) - 12, up + 1, 24, 20), juce::Justification::centred, false);
  const auto line = [&] (eq::Part part, Colour c, float width) { juce::Path p; for (double r = 0; r < ROWS; r += 1.5) { const juce::Point<float> to (X (gain + daw::fx::bandsDb (bands, rate, P::freqOf (r), part)), y (r)); if (r > 0) p.lineTo (to); else p.startNewSubPath (to); } g.setColour (c); g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved)); };
  const auto splits = [&] (eq::Part a, eq::Part b) { for (int i = 0; i < daw::fx::BANDS; i++) if (const auto& x_ = bands[(size_t) i]; daw::fx::bandThere (bands, i) && x_.on && (x_.place == a || x_.place == b)) return true; return false; };
  bool any = false;
  for (const auto& [a, b] : { std::pair { eq::Part::left, eq::Part::right }, { eq::Part::mid, eq::Part::side } }) if (splits (a, b)) { any = true; line (a, eq::lineOf (a), 1.8f); line (b, eq::lineOf (b), 1.8f); }
  if (! any) line (eq::Part::both, WHITE, 2);
  for (const auto& n : nodes) {
    const auto& b = bands[(size_t) n.i]; const bool idle = ! shapes (b), on_ = n.i == mine; const auto hue = eq::DYES[n.i]; const float k = b.on ? 1.f : .55f, r = on_ ? 9.f : 7.5f;
    g.setColour ((idle ? BACK : hue).withAlpha (k)); g.fillEllipse (n.x - r, n.y - r, r * 2, r * 2);
    g.setColour ((on_ || n.i == under ? WHITE : idle ? hue : BACK).withAlpha (k)); g.drawEllipse (n.x - r, n.y - r, r * 2, r * 2, on_ ? 2.5f : 1.5f);
    g.setColour ((idle ? hue : INK).withAlpha (k));
    if (const auto* sign = eq::signOf (n.i)) { auto p = juce::Drawable::parseSVGPath (sign); g.strokePath (p, juce::PathStrokeType (3.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::scale (11.f / 24).translated (n.x - 5.5f, n.y - 5.5f)); }
    else { const auto name = eq::face (bands, n.i); g.setFont (font (name.length() > 1 ? 8.f : 10.5f, Weight::bold)); g.drawText (name, juce::Rectangle<float> (n.x - 10, n.y - 8, 20, 16), juce::Justification::centred, false); }
  }
  if (mine >= 0 && ! held) for (const auto& n : nodes) if (n.i == mine) { // what the picked band is set to
    const auto text = tell (who, mine); const auto f = font (12, Weight::bold); const float w = textWidth (f, text) + 14;
    const juce::Rectangle<float> r (std::clamp (n.x - w / 2, left + 2, std::max (left + 2, (float) getWidth() - w - 4)), n.y > up + 34 ? n.y - 32 : n.y + 14, w, 19);
    g.setColour (WHITE); g.fillRoundedRectangle (r, 6); g.setColour (INK); g.setFont (f); g.drawText (text, r, juce::Justification::centred, false);
  }
}
juce::String SoundField::tell (const std::string& strip, int i) const {
  const auto* e = eqOf (strip);
  if (! e || i < 0) return {};
  const auto bands = bandsOf (strip, *e); const auto& b = bands[(size_t) i];
  return eq::title (bands, i) + (! eq::numbered (i) && b.place != Band::Place::both ? " " + juce::String (eq::letter (b.place)) : juce::String()) + ": " + hz (b.freq) + (b.hasGain() ? " " + dbs (b.gain) : juce::String());
}
void SoundField::readout (juce::Graphics& g) const {
  const auto f = font (12, Weight::bold);
  float w = 0; for (const auto& l : held->text) w = std::max (w, textWidth (f, l));
  w += 18; const float h = (float) held->text.size() * 16 + 10, px = held->now.x, py = held->now.y;
  const juce::Rectangle<float> r (px + 22 + w > (float) getWidth() ? std::max (4.f, px - 22 - w) : px + 22, std::clamp (py - h / 2, 4.f, std::max (4.f, (float) getHeight() - h - 4)), w, h);
  g.setColour (WHITE); g.fillRoundedRectangle (r, 6); g.setColour (INK); g.setFont (f);
  for (int i = 0; i < held->text.size(); i++) g.drawText (held->text[i], r.withTrimmedLeft (9).withY (r.getY() + 5 + (float) i * 16).withHeight (16), juce::Justification::centredLeft, false);
}
void SoundField::words (const std::vector<const Track*>& all) {
  const std::function<bool (const Track&, int)> any = [&] (const Track& t, int deep) { // whether there is something to hear
    if (! t.bus) return ! t.clips.empty();
    if (deep > 16) return false;
    for (const auto* list : { &song().tracks, &song().buses }) for (const auto& x_ : *list) if ((x_->to == t.id || std::ranges::any_of (x_->sends, [&] (const auto& s) { return s.to == t.id; })) && any (*x_, deep + 1)) return true;
    return false;
  };
  juce::StringArray silent; bool some = false;
  for (const auto* t : all) { const bool has = any (*t, 0); some = some || has; if (has && ! body (t->id)) silent.add (str (t->name)); }
  const auto* f = focusedTrack();
  juce::String now;
  if (! some && bodies.empty()) now = single ? f && f->bus ? "Nothing plays into this bus yet." : "This track has no sound yet." : "There is nothing to show yet. Add some sounds in Arrange first.";
  else if (bodies.empty()) now = "Press Play. Each sound shows up here once it has been heard.";
  else if (! silent.isEmpty() && ! single) now = "Not heard yet: " + listed (silent);
  else if (host.hearing().place.rest() > .9) now = "Stopped. These are the averages of what has played.";
  big = bodies.empty(); said = now;
  const auto name = f && body (f->id) ? str (f->name) + ": " + pans (middleOf (f->strip)) + ". Arrow keys pan it and tilt its EQ, or change the gain of the band you picked." : juce::String ("Sounds by frequency, pan and loudness");
  if (name != getDescription()) setDescription (name);
}

// ---------- working on it
std::optional<juce::Point<float>> SoundField::find (const std::string& what) const {
  if (what == "grip") return grip;
  for (const auto& e : ends) if (what == e.side) return juce::Point<float> (e.x, e.y);
  for (const auto& n : nodes) if (what == std::to_string (n.i)) return juce::Point<float> (n.x, n.y);
  for (const auto& l : labels) if (what == l.of->id) return juce::Point<float> (l.x, l.y);
  if (what == "edge" && still) { // where there is most of it, and nothing else in the way
    std::optional<juce::Point<float>> best; float most = 0;
    for (size_t r = 0; r < N; r++) if (const juce::Point<float> p (still->full.hi[r], y ((double) r)); still->half[r] > most) if (const auto h = hit (p); h && h->part == Part::edge && h->side > 0) { best = p; most = still->half[r]; }
    return best;
  }
  return {};
}
std::optional<SoundField::Hit> SoundField::hit (juce::Point<float> p) const {
  const auto& who = focused();
  const auto* f = body (who);
  const int r = juce::roundToInt (row (p.y));
  const bool in = r >= 0 && r < ROWS; const auto R = (size_t) std::clamp (r, 0, ROWS - 1);
  const auto inside = [&] (const Body& b, float more) { const auto one = [&] (const Body& s) { return in && s.half[R] > .4f && p.x >= s.full.lo[R] - more && p.x <= s.full.hi[R] + more; }; return one (b) || (&b == f && still && one (*still)); };
  if (f && still) {
    for (const auto& e : ends) if (p.getDistanceFrom ({ e.x, e.y }) < 12) return Hit { who, Part::spread, -1, *e.side == 'L' ? -1 : 1 };
    for (const auto& n : nodes) if (p.getDistanceFrom ({ n.x, n.y }) < 11) return Hit { who, Part::node, n.i };
    if (grip && p.getDistanceFrom (*grip) < 14) return Hit { who };
  }
  for (const auto& l : labels) if (std::abs (p.x - l.x) < l.w / 2 && std::abs (p.y - l.y) < 9) return Hit { l.of->id };
  if (f && in && still) {
    const float lo = still->full.lo[R], hi = still->full.hi[R], at = p.x < (lo + hi) / 2 ? lo : hi; const int side = at == lo ? -1 : 1; const float off_ = (p.x - at) * (float) side;
    const int near = bandAt (who, r);
    if (still->half[R] > 5 && off_ < 7 && off_ > -std::min (6.f, still->half[R] * .35f)) return Hit { who, Part::edge, near, side, false, { at, p.y } };
    if (inside (*f, 0)) return Hit { who, Part::body, near, 1, true };
  }
  const Body* best = nullptr;
  for (const auto& b : bodies) if (inside (b, 4) && (! best || b.half[R] > best->half[R])) best = &b;
  return best ? std::optional (Hit { best->id }) : std::nullopt;
}
/* The band that a click at a row means: the nearest that does something there, or else the nearest at all. */
int SoundField::bandAt (const std::string& strip, double r) const {
  const auto* e = eqOf (strip);
  if (! e) return -1;
  const auto bands = bandsOf (strip, *e);
  int does = -1, gains = -1, any = -1; double a = 1e9, b = 1e9, c = 1e9;
  for (int i = 0; i < daw::fx::BANDS; i++) if (const auto& x_ = bands[(size_t) i]; daw::fx::bandThere (bands, i) && x_.on) {
    const double far = std::abs (P::rowOf (x_.freq) - r);
    if (shapes (x_) && far < 5 && far < a) { a = far; does = i; }
    if (x_.hasGain() && far < b) { b = far; gains = i; }
    if (far < c) { c = far; any = i; }
  }
  return does >= 0 ? does : gains >= 0 ? gains : any;
}
void SoundField::pickBand (int i) { band = i; if (i >= 0 && single && alone.choose) alone.choose (i); }

void SoundField::mouseDown (const juce::MouseEvent& e) {
  fit(); look(); quiet = 0;
  auto& d = host.desk();
  const auto h = hit (e.position);
  if (e.mods.isPopupMenu()) { if (! h) return; setFocus (h->id); d.show (h->id); if (song().track (h->id) && ! d.isMarked (h->id)) d.mark (h->id); host.trackMenu (h->id); return; }
  grabKeyboardFocus();
  if (! h) { band = -1; setFocus ({}); return; }
  setFocus (h->id);
  if (! single) { d.show (h->id); if (song().track (h->id) && ! d.isMarked (h->id)) d.mark (h->id); }
  const auto* t = song().strip (h->id);
  if (! t) return;
  Drag g; static_cast<Hit&> (g) = *h;
  g.from = g.now = e.position; g.pan = middleOf (t->strip); g.row = places[h->id].row; g.strip = t->strip; g.key = once();
  if (h->part == Part::node) pickBand (h->band);
  if (h->region) g.click = h->band;
  if (h->part != Part::node) g.band = -1;
  held = std::move (g);
  host.hearing().place.frozen = true;
}
void SoundField::mouseDrag (const juce::MouseEvent& e) {
  if (! held) return;
  auto& d = *held;
  const double fine = e.mods.isShiftDown() ? .15 : 1;
  d.fineX += (e.position.x - d.now.x) * fine; d.fineY += (e.position.y - d.now.y) * fine;
  d.now = e.position;
  if (! d.moved && std::hypot (d.fineX, d.fineY) < 3) return;
  d.moved = true;
  if (d.part == Part::body) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); carry(); } else if (d.part == Part::spread) widen (e.mods.isAltDown()); else sculpt();
}
void SoundField::mouseUp (const juce::MouseEvent&) {
  if (! held) return;
  const bool click = ! held->moved && held->click >= 0; const int which = held->click;
  held.reset(); plan.reset(); host.hearing().place.frozen = false; quiet = 0;
  if (click) pickBand (which);
}
void SoundField::mouseMove (const juce::MouseEvent& e) {
  using C = juce::MouseCursor;
  over = hit (e.position); quiet = 0;
  setMouseCursor (! over ? C::NormalCursor : over->part == Part::edge || over->part == Part::spread ? C::LeftRightResizeCursor : over->part == Part::node ? C::DraggingHandCursor : C::PointingHandCursor);
}
/* Back to the middle, or a band back to flat. Two clicks on one spot of the sound only pick a band. */
void SoundField::mouseDoubleClick (const juce::MouseEvent& e) {
  const auto h = hit (e.position);
  held.reset(); host.hearing().place.frozen = false;
  if (! h || h->part == Part::edge || h->region || e.mods.isPopupMenu()) return;
  const auto key = once();
  if (h->part == Part::spread) setPan (h->id, [&] (daw::Strip& s) { if (! s.stereo) { s.stereo = true; s.left = s.right = s.pan; } (h->side < 0 ? s.left : s.right) = h->side; }, key);
  else if (h->part == Part::node) { const auto* x_ = eqOf (h->id); if (! x_) return; const auto b = bandsOf (h->id, *x_)[(size_t) h->band]; setBand (h->id, h->band, { b.hasGain() ? std::pair<std::string, Json> ("gain", 0) : std::pair<std::string, Json> ("on", false) }, key); }
  else panTo (h->id, 0, key);
}
void SoundField::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) {
  const auto h = hit (e.position);
  const auto* x_ = h && h->part == Part::node ? eqOf (h->id) : nullptr;
  if (x_) if (const auto b = bandsOf (h->id, *x_)[(size_t) h->band]; b.type != Band::Type::lowshelf && b.type != Band::Type::highshelf) { // shelves have one width
    setBand (h->id, h->band, { { "q", std::clamp (b.q * std::exp (-(std::abs (w.deltaY) > 0 ? w.deltaY : w.deltaX) * (e.mods.isShiftDown() ? .15 : .8)), .1, 30.) } }, "field q" + std::to_string (h->band)); quiet = 0; return;
  }
  juce::Component::mouseWheelMove (e, w);
}
bool SoundField::keyPressed (const juce::KeyPress& k) {
  using K = juce::KeyPress; const auto m = k.getModifiers();
  if (k.isKeyCode (K::escapeKey) && band >= 0) { band = -1; quiet = 0; return true; }
  const int side = k.isKeyCode (K::rightKey) ? 1 : k.isKeyCode (K::leftKey) ? -1 : 0, up_ = k.isKeyCode (K::upKey) ? 1 : k.isKeyCode (K::downKey) ? -1 : 0;
  const auto id = focused(); const auto* t = song().strip (id);
  if (! t || (! side && ! up_) || m.isCommandDown() || m.isCtrlDown() || m.isAltDown()) return false;
  const auto key = "field key " + id; quiet = 0;
  const auto* e = eqOf (id);
  const int which = picked();
  if (side) panTo (id, middleOf (t->strip) + side * (m.isShiftDown() ? .005 : .02), key);
  else if (e && which >= 0 && bandsOf (id, *e)[(size_t) which].hasGain()) { const auto b = bandsOf (id, *e)[(size_t) which]; setBand (id, which, { { "gain", std::clamp (b.gain + up_ * (m.isShiftDown() ? .1 : .5), -24., 24.) }, { "on", true } }, key); host.say (tell (id, which)); }
  else { needEq (id, key); if (const auto x_ = tilt (id)) host.say (apply (id, *x_, std::clamp (up_ * (m.isShiftDown() ? .1 : .5), x_->min, x_->max), key)); }
  plan.reset();
  return true;
}
/* Moves the whole sound: across is pan, up and down is EQ. Each waits for a clear move its own way, so that a sound can be panned without its EQ creeping. */
void SoundField::carry() {
  auto& d = *held;
  constexpr double SLACK = 9;
  const auto past = [] (double v) { return std::abs (v) < SLACK ? 0 : v - (v > 0 ? SLACK : -SLACK); };
  if (std::abs (d.fineX) >= SLACK) d.wide = true;
  if (! d.tall && std::abs (d.fineY) >= SLACK) {
    d.tall = true; needEq (d.id, d.key); d.tilt = tilt (d.id);
    if (! d.tilt && host.hearing().place.heard (d.id)) host.say ("A shelf in the EQ of " + str (song().stripName (d.id)) + " works on one part of the sound only, so it can only be panned here.");
  }
  d.center = false;
  if (d.wide) { double to = d.pan + past (d.fineX) / across * 2; if (std::abs (to) < .025) { to = 0; d.center = true; } panTo (d.id, to, d.key); }
  if (d.tilt) { // where EQ can only take it a short way, it follows more slowly than the mouse, for a steady hand
    const double lift = -past (d.fineY) / high * ROWS, room = std::abs ((lift > 0 ? d.tilt->top : d.tilt->bottom) - d.tilt->mid);
    double by = d.tilt->reach (d.tilt->mid + lift * std::min (1., room / (HEAVY / high * ROWS)));
    if (std::abs (by) < .2) by = 0;
    d.eqText = apply (d.id, *d.tilt, by, d.key);
  }
  d.text.clear();
  if (const auto* t = song().strip (d.id); t && d.wide) d.text.add ("Pan " + (t->strip.stereo ? pans (t->strip.left) + " to " + pans (t->strip.right) : pans (t->strip.pan)));
  if (d.eqText.isNotEmpty()) { d.text.add (d.eqText.upToFirstOccurrenceOf (", ", false, false)); d.text.add (d.eqText.fromFirstOccurrenceOf (", ", false, false)); }
}
/* Moves L and R apart or together about where the sound is. With Alt held, only the one that was taken. */
void SoundField::widen (bool one) {
  auto& d = *held;
  const double by = d.fineX / across * 2;
  double l = d.strip.stereo ? d.strip.left : d.strip.pan, r = d.strip.stereo ? d.strip.right : d.strip.pan;
  if (one) (d.side < 0 ? l : r) = std::clamp ((d.side < 0 ? l : r) + by, -1., 1.);
  else { const double mid = (l + r) / 2; double wide = std::clamp ((r - l) / 2 + by * d.side, 0., 1 - std::abs (mid)); if (wide < .025) wide = 0; l = mid - wide; r = mid + wide; }
  setPan (d.id, [&] (daw::Strip& s) { s.stereo = true; s.left = tidy (l); s.right = tidy (r); }, d.key);
  if (! d.told && std::abs (by) > .1) { d.told = true; if (host.hearing().place.same (d.id)) host.say (str (song().stripName (d.id)) + " is the same on both sides, so spreading it changes nothing you can hear."); }
  d.text = { "Width " + juce::String (juce::roundToInt (std::abs (r - l) * 50)) + "%", pans (l) + " to " + pans (r) };
}
/* Pulls the edge in or out at one frequency: the gain of a band, with its frequency following up and down. */
void SoundField::sculpt() {
  auto& d = *held;
  needEq (d.id, d.key);
  const auto* e = eqOf (d.id);
  if (! e) return;
  if (d.part == Part::edge && ! d.sought) {
    d.sought = true;
    const double r = row (d.from.y);
    const auto bands = bandsOf (d.id, *e);
    int taken = -1, open = -1; double a = 1e9, b = 1e9;
    for (int i = 0; i < daw::fx::BANDS; i++) if (const auto& x_ = bands[(size_t) i]; daw::fx::bandThere (bands, i)) {
      const double far = std::abs (P::rowOf (x_.freq) - r);
      if (x_.hasGain() && x_.on && far < (i == band ? 14 : shapes (x_) ? 5 : 0) && far < a) { a = far; taken = i; }
      if (i > 1 && i < 6 && x_.place == Band::Place::both && (! x_.on || (x_.type == Band::Type::bell && flat (x_))) && far < b) { b = far; open = i; }
    }
    if (taken < 0 && open < 0) { host.say ("All four numbered EQ bands on " + str (song().stripName (d.id)) + " are in use. Drag one of them instead."); return; }
    d.band = taken >= 0 ? taken : open;
    if (taken < 0) setBand (d.id, open, { { "type", "bell" }, { "freq", P::freqOf (r) }, { "gain", 0 }, { "q", 1 }, { "duck", 0 }, { "key", "" }, { "on", true } }, d.key);
    pickBand (d.band);
    e = eqOf (d.id);
  }
  if (d.band < 0 || ! e) return;
  const auto b = bandsOf (d.id, *e)[(size_t) d.band];
  if (! d.start) d.start = { P::rowOf (b.freq), b.gain };
  double gain = d.start->second + d.fineX * (d.part == Part::edge ? d.side : 1) / PER_DB;
  if (std::abs (gain) < .3) gain = 0;
  if (std::abs (d.fineY) >= 5) d.lifted = true;
  Changes c { { "freq", P::freqOf (std::clamp (d.start->first - (d.lifted ? d.fineY : 0) / high * ROWS, 0., ROWS - 1.)) }, { "on", true } };
  if (b.hasGain()) c.emplace_back ("gain", std::clamp (gain, -24., 24.));
  setBand (d.id, d.band, c, d.key);
  d.text = { tell (d.id, d.band) };
}

} // namespace ui
