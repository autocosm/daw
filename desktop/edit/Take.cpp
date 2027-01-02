#include "Take.h"

#include <algorithm>

namespace daw::edit {

namespace {
  constexpr double EARLY = .12; // seconds before the count-in ends from which on a note counts, as somebody who is just ahead of the beat
  constexpr double SOON = .8;   // seconds before a loop goes round when the player gets what is new, so that it is ready for the next round
}

Take::Take (Desk& d) : desk (d) {
  when = [this] (int64_t at) { return desk.player.heard (at, late); };
  ticks = [] { return juce::Time::getHighResolutionTicks(); };
  desk.jumps[this] = [this] { finish(); };
}
Take::~Take() { desk.player.setEndless (false); desk.also = nullptr; desk.jumps.erase (this); }

double Take::loopLength() const { const auto& l = desk.song().loop; return l.on && l.has() ? l.end - l.start : 0; }

void Take::start (const std::string& track, bool steering) {
  if (on() || ! desk.song().track (track)) return;
  id = track; block = newId(); only = steering;
  notes.clear(); open.clear(); played.clear(); closed = known = 0; round = 0;
  const auto& l = desk.song().loop;
  begun = desk.player.position();
  const bool playing = desk.player.playing();
  if (! playing && loopLength() > 0 && (begun < l.start || begun >= l.end - 1e-3)) begun = l.start; // where Play goes
  far = begun;
  if (! only) desk.player.setEndless (true);
  if (! playing) desk.playPause();
}

/* Where the song was, and how many times round. The sound card is late, so that shortly after a loop has begun again its end is still heard. */
std::optional<Take::Spot> Take::spot (int64_t at) {
  const auto x = when (at);
  if (! x) return {};
  double t = *x;
  const double len = loopLength();
  const auto& l = desk.song().loop;
  int r = round;
  if (len > 0 && begun < l.end) {
    if (t >= l.end) t -= len;
    if (t < l.start && far >= l.start + 1e-3) t += len;
    if (t < far - len / 2) r = round + 1;
    else if (round > 0 && t > far + len / 2) r = round - 1;
  }
  return Spot { t, r };
}
/* The song has gone round: the pedal is still down in the new one, and wheels begin anew. */
void Take::rounds (Spot s) {
  if (s.round <= round) { if (s.round == round) far = std::max (far, s.t); return; }
  const double end = desk.song().loop.end;
  for (auto& r : played) if (r.number == round) for (auto& list : r.lists) if (! list.empty()) {
    const bool mod = &list == &r.lists[Steering::mod];
    const double v = list.back().second;
    if (v != 0 && end > list.back().first) list.emplace_back (end, v);
    if (v != 0 && ! mod) list.emplace_back (end + 1e-3, 0);
  }
  round = s.round; far = s.t;
  if (now[Steering::sustain] != 0) point (Steering::sustain, desk.song().loop.start, 1);
}

void Take::close (int pitch, Spot s) {
  const auto it = open.find (pitch);
  if (it == open.end()) return;
  auto& n = notes[it->second.first];
  const double end = it->second.second != s.round ? desk.song().loop.end : s.t; // held past the end of the loop
  n.d = std::max (end - n.t, .02);
  open.erase (it);
  closed++;
}
void Take::note (bool down, int pitch, double velocity, int64_t at) {
  if (! on() || only) return;
  auto s = spot (at);
  if (! s || (round == 0 && s->t < begun - EARLY)) return;
  if (s->round == 0) s->t = std::max (s->t, begun);
  rounds (*s);
  close (pitch, *s);
  if (! down) return;
  Note n;
  n.t = std::max (0., s->t); n.note = pitch; n.vel = velocity;
  if (const auto* t = desk.song().track (id)) n.part = partNow (*t);
  open[pitch] = { notes.size(), s->round };
  notes.push_back (std::move (n));
}
void Take::point (Steering::Kind k, double t, double value) {
  if (played.empty() || played.back().number != round) played.push_back ({ round, {} });
  auto& list = played.back().lists[k];
  if (! list.empty() && list.back().first >= t) list.back().second = value; else list.emplace_back (t, value);
}
void Take::turn (Steering::Kind k, double value, int64_t at) {
  now[k] = value;
  if (! on()) return;
  const auto s = spot (at);
  if (! s || (round == 0 && s->t < begun - EARLY)) return;
  rounds (*s);
  point (k, std::max (0., s->t), value);
}

Steering Take::over() const {
  Steering all;
  for (const auto& r : played) for (size_t i = 0; i < 3; i++) all.lists[i] = Steering::lay ((Steering::Kind) i, all.lists[i], r.lists[i]);
  return all;
}
/* It runs from the bar line before the first note to the one after the last. */
std::optional<Clip> Take::made (double end) const {
  Notes list;
  for (const auto& n : notes) if (n.d > 0) list.push_back (n);
  const auto* t = desk.song().track (id);
  if (list.empty() || ! t) return {};
  std::ranges::stable_sort (list, {}, &Note::t);
  const auto all = over();
  const auto bars = desk.song().bars();
  double last = 0;
  for (const auto& n : list) last = std::max (last, all.held (n.t + n.d, std::max (end, n.t + n.d)));
  const auto at = bars.where (list.front().t);
  Clip k;
  k.id = block; k.start = at.start; k.length = std::max (bars.barAfter (last), at.start + at.span->len) - at.start;
  k.name = t->name;
  if (const auto* s = t->source (t->type); s && s->is_object()) {
    const Json* from = s;
    if (const auto it = s->find ("parts"); it != s->end() && it->is_array() && ! it->empty()) { from = &it->front(); const auto part = partNow (*t); for (const auto& p : *it) if (p.is_object() && p.value ("id", std::string()) == part) from = &p; }
    if (const auto it = from->find ("preset"); it != from->end() && it->is_string() && ! it->get<std::string>().empty()) k.name = it->get<std::string>();
  }
  for (auto& n : list) n.t -= k.start;
  k.notes = Shared<Notes> (std::move (list));
  all.cut (k.start, k.end()).put (k);
  return k;
}

/* Has the player know what has been played so far. */
void Take::hear() {
  known = closed;
  desk.also = [k = made (far), t = id] (Song& s) { if (auto* x = k ? s.edit (t) : nullptr) x->clips.push_back (*k); };
  desk.again();
}
void Take::tick() {
  if (! on()) return;
  if (! desk.player.playing() || ! desk.song().track (id)) { finish(); return; }
  const auto s = spot (ticks());
  if (! s) return;
  const int was = round;
  rounds (*s);
  const double len = loopLength();
  if (len <= 0 || known == closed) return;
  const double left = desk.song().loop.end - s->t;
  if (round != was || (left > 0 && left < std::min (SOON, len / 2))) hear();
}

bool Take::lay (Song& s) const {
  auto* t = s.edit (id);
  if (! t) return false;
  double from = 1e300, to = -1e300;
  for (const auto& r : played) for (const auto& l : r.lists) for (const auto& p : l) { from = std::min (from, p.first); to = std::max (to, p.first); }
  bool any = false;
  for (auto& k : t->clips) {
    if (k.sound || k.start >= to || k.end() <= from) continue;
    any = true;
    const double shift = k.offset - k.start, a = k.offset, b = k.offset + k.length;
    auto mine = Steering::of (k);
    for (const auto& r : played) for (size_t i = 0; i < 3; i++) {
      Bend list;
      std::optional<double> before;
      for (const auto& [at, v] : r.lists[i]) { const double x = at + shift; if (x <= a) before = v; else if (x <= b) list.emplace_back (x, v); }
      if (before) list.insert (list.begin(), { a, *before });
      if (! list.empty()) mine.lists[i] = Steering::lay ((Steering::Kind) i, mine.lists[i], list);
    }
    mine.put (k);
  }
  return any;
}

void Take::finish() {
  if (! on()) return;
  const auto s = spot (ticks()).value_or (Spot { far, round });
  rounds (s);
  while (! open.empty()) close (open.begin()->first, { s.round < open.begin()->second.second ? far : s.t, std::max (s.round, open.begin()->second.second) });
  if (! played.empty()) for (size_t i = 0; i < 3; i++) if (auto& list = played.back().lists[i]; ! list.empty() && list.back().second != 0) {
    const double v = list.back().second;
    if (s.t > list.back().first) list.emplace_back (s.t, v);
    if (i != Steering::mod) list.emplace_back (list.back().first + 1e-3, 0);
  }
  desk.player.setEndless (false);
  const auto k = made (s.t);
  const auto track = std::exchange (id, {});
  desk.also = nullptr;
  const auto say = [&] (const std::string& t) { if (desk.say) desk.say (t); };
  if (k) {
    desk.change ([&] (Song& x) { if (auto* t = x.edit (track)) t->clips.push_back (*k); });
    desk.pick ({ k->id });
    const auto ctl = Steering::of (*k);
    std::vector<std::string> more;
    for (size_t i = 0; i < 3; i++) if (! ctl.lists[i].empty()) more.push_back (std::array { "sustain pedal", "pitch bend", "mod wheel" }[i]);
    std::string list;
    for (size_t i = 0; i < more.size(); i++) list += (i == 0 ? " with " : i + 1 == more.size() ? (more.size() > 2 ? ", and " : " and ") : ", ") + more[i];
    say ("Recorded " + std::to_string (k->notes->size()) + (k->notes->size() == 1 ? " note" : " notes") + list + ".");
  } else {
    id = track;
    bool some = false;
    if (! played.empty()) desk.change ([&] (Song& x) { some = lay (x); });
    id.clear();
    desk.again();
    if (some) { const auto* t = desk.song().track (track); say ("Recorded the pedal and wheels into the blocks on " + (t ? t->name : std::string()) + "."); }
    else say (only ? "The pedal and the wheels are kept in blocks of notes, and there was none." : "Nothing was played, so nothing was recorded.");
  }
}

std::optional<Take::Shown> Take::shown() const {
  if (! on() || only) return {};
  Shown x { begun, far, notes };
  for (auto& n : x.notes) { x.start = std::min (x.start, n.t); if (n.d <= 0) n.d = std::max (.02, (far >= n.t ? far : desk.song().loop.end) - n.t); x.far = std::max (x.far, n.t + n.d); }
  return x;
}

} // namespace daw::edit
