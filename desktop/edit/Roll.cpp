#include "Roll.h"

#include <algorithm>
#include <cmath>

namespace daw::edit {

namespace {
  constexpr double NEAR = 1e-6, TIGHT = .01;
  const Json* listOf (const Track& t) {
    if (t.type != "midi") return nullptr;
    const auto* s = t.source ("midi");
    if (! s || ! s->is_object()) return nullptr;
    const auto it = s->find ("parts");
    return it != s->end() && it->is_array() && it->size() > 1 ? &*it : nullptr;
  }
  std::string text (const Json& o, const char* key) { const auto it = o.find (key); return it != o.end() && it->is_string() ? it->get<std::string>() : std::string(); }
}

std::vector<Part> partsOf (const Track& t) {
  std::vector<Part> out;
  if (const auto* list = listOf (t)) for (const auto& p : *list) if (p.is_object()) { const auto name = text (p, "name"); out.push_back ({ text (p, "id"), name.empty() ? text (p, "preset") : name }); }
  return out;
}
std::string partNow (const Track& t) {
  const auto all = partsOf (t);
  if (all.empty()) return {};
  const auto now = text (*t.source ("midi"), "now");
  return std::ranges::find (all, now, &Part::id) != all.end() ? now : all.front().id;
}

const Clip* Roll::clip() const { const auto f = desk.song().find (id); return f && ! f->clip->sound ? f->clip : nullptr; }
const Track* Roll::track() const { const auto f = desk.song().find (id); return f ? f->track : nullptr; }

void Roll::show (const std::string& block) {
  if (block == id) { sync(); return; }
  id = block; picks.clear(); seen = {};
  if (const auto* k = clip()) seen = k->notes;
}
void Roll::sync() {
  const auto* k = clip();
  if (! k) { picks.clear(); seen = {}; return; }
  if (seen.same (k->notes)) return;
  Places still;
  const auto& now = *k->notes;
  std::vector<bool> used (now.size());
  for (const auto i : picks) if (i < seen->size()) { // a note that is the same, near where it was
    const auto& n = (*seen)[i];
    for (size_t j = 0; j < now.size(); j++) { const auto at = (i + j) % now.size(); if (! used[at] && now[at] == n) { used[at] = true; still.push_back (at); break; } }
  }
  picks = std::move (still);
  seen = k->notes;
}

Roll::Places Roll::visible() const {
  Places out;
  if (const auto* k = clip()) for (size_t i = 0; i < k->notes->size(); i++) if (const auto t = note (i).t; t >= k->offset - NEAR && t < k->offset + k->length) out.push_back (i);
  return out;
}
void Roll::pick (Places p) {
  std::ranges::sort (p);
  p.erase (std::unique (p.begin(), p.end()), p.end());
  if (p == picks) return;
  picks = std::move (p);
  if (desk.heard) desk.heard();
}

double Roll::step (double least) const { const auto bars = desk.song().bars(); return bars.step (bars.at (clip()->start), least); }
double Roll::snap (double t, double least, bool down) const { const auto* k = clip(); const double shift = k->start - k->offset; return desk.song().bars().snap (t + shift, least, down) - shift; }

// ---------- changes
void Roll::put (Notes added) {
  const auto first = clip()->notes->size(), many = added.size();
  desk.change ([&] (Song& s) { auto f = s.find (id); auto& to = s.edit (f->track->id)->clip (id)->notes.edit(); to.insert (to.end(), added.begin(), added.end()); });
  sync();
  Places p;
  for (size_t i = 0; i < many; i++) p.push_back (first + i);
  pick (std::move (p));
}
void Roll::remove() {
  if (! clip() || picks.empty()) return;
  const auto gone = picks;
  desk.change ([&] (Song& s) {
    auto& all = s.edit (s.find (id)->track->id)->clip (id)->notes.edit();
    for (auto i = gone.rbegin(); i != gone.rend(); ++i) all.erase (all.begin() + (std::ptrdiff_t) *i);
  });
  picks.clear();
  sync();
}

std::optional<CopiedNotes> Roll::copied() const {
  const auto* k = clip();
  if (! k || picks.empty()) return {};
  CopiedNotes out;
  for (const auto i : picks) out.notes.push_back (note (i));
  std::ranges::stable_sort (out.notes, {}, &Note::t);
  const double first = out.notes.front().t;
  out.at = first - k->offset;
  for (auto& n : out.notes) n.t -= first;
  return out;
}
void Roll::paste (const CopiedNotes& c, std::optional<double> time) {
  const auto* k = clip();
  if (! k || c.notes.empty()) return;
  const auto parts = partsOf (*track());
  const auto now = partNow (*track());
  const double at = time.value_or (desk.player.position()), end = k->offset + k->length, start = k->start, stop = k->end();
  const bool over = at >= start && at < stop - TIGHT;
  const double from = k->offset + (over ? at - start : c.at);
  Notes list;
  double last = 0;
  for (auto n : c.notes) {
    last = std::max (last, n.t + n.d);
    n.t += from;
    if (std::ranges::find (parts, n.part, &Part::id) == parts.end()) n.part = now;
    if (n.t < end - TIGHT) list.push_back (std::move (n));
  }
  const auto say = [&] (const std::string& t) { if (desk.say) desk.say (t); };
  if (list.empty()) { say ("There is no room for these notes in this block. Drag its end on the timeline to make it longer."); return; }
  const auto left = c.notes.size() - list.size();
  put (std::move (list));
  if (over && ! desk.player.playing()) desk.seek (std::min (stop, at + last));
  if (left > 0) say (std::to_string (left) + " of the notes did not fit in this block.");
}
void Roll::duplicate (double least) {
  const auto* k = clip();
  if (! k || picks.empty()) return;
  double first = 1e300, last = 0;
  for (const auto i : picks) { first = std::min (first, note (i).t); last = std::max (last, note (i).t + note (i).d); }
  const double g = step (least), by = std::max (g, std::ceil ((last - first) / g - .1) * g);
  Notes copies;
  for (const auto i : picks) { auto n = note (i); n.t += by; if (n.t < k->offset + k->length - TIGHT) copies.push_back (std::move (n)); }
  if (copies.empty()) { if (desk.say) desk.say ("There is no room after them in this block. Drag its end on the timeline to make it longer."); return; }
  put (std::move (copies));
}
void Roll::add (double t, int pitch) {
  const auto* k = clip();
  if (! k || t >= k->offset + k->length) return;
  Note n;
  n.t = std::max (k->offset, t); n.d = std::min (length.value_or (desk.song().beat()), k->offset + k->length - n.t); n.note = std::clamp (pitch, 0, 127); n.vel = velocity; n.part = partNow (*track());
  put ({ std::move (n) });
}
void Roll::setPart (const std::string& part) {
  if (! clip() || part.empty()) return;
  if (! picks.empty()) { begin(); write ([&] (Note& n, const Note&) { n.part = part; }); desk.end(); return; }
  desk.turn ([&, t = track()->id] (Song& s) { for (auto& [type, d] : s.edit (t)->sources) if (type == "midi") d.edit()["now"] = part; });
}

void Roll::begin() { loud = velocityShown(); was = clip() ? *clip()->notes : Notes(); desk.begin(); }
void Roll::write (const std::function<void (Note&, const Note&)>& f) {
  desk.keep ([&] (Song& s) { auto& all = s.edit (s.find (id)->track->id)->clip (id)->notes.edit(); for (const auto i : picks) if (i < was.size()) f (all[i], was[i]); });
  if (const auto* k = clip()) seen = k->notes; // the same notes, so they stay chosen
}
double Roll::velocityShown() const {
  if (picks.empty() || ! clip()) return velocity;
  double sum = 0;
  for (const auto i : picks) sum += note (i).vel;
  return std::round (sum / (double) picks.size());
}
void Roll::setVelocity (double v) {
  if (picks.empty() || ! clip()) { velocity = v; return; }
  if (! desk.holding()) begin();
  write ([&] (Note& n, const Note& w) { n.vel = std::clamp (w.vel + v - loud, 1., 127.); });
}
void Roll::move (double by, int up) {
  const auto* k = clip();
  if (! k || picks.empty()) return;
  double first = 1e300, last = -1e300;
  int low = 127, high = 0;
  for (const auto i : picks) { const auto& n = was[i]; first = std::min (first, n.t); last = std::max (last, n.t); low = std::min (low, n.note); high = std::max (high, n.note); }
  by = std::max (std::min (by, k->offset + k->length - LEAST - last), k->offset - first);
  up = std::max (std::min (up, 127 - high), -low);
  write ([&] (Note& n, const Note& w) { n.t = w.t + by; n.note = w.note + up; });
}
void Roll::size (double by) {
  const auto* k = clip();
  if (! k) return;
  const double end = k->offset + k->length;
  write ([&] (Note& n, const Note& w) { n.d = std::max (LEAST, std::min (w.d + by, end - w.t)); });
}

bool Roll::arrow (int side, int up, bool far, double least) {
  const auto* k = clip();
  if (! k || (! side && ! up)) return false;
  if (picks.empty()) {
    auto all = visible();
    if (all.empty()) return false;
    pick ({ *std::ranges::min_element (all, {}, [&] (size_t i) { return note (i).t; }) });
    return true;
  }
  const double g = step (least), end = k->offset + k->length, start = k->offset;
  const int by = up * (far ? 12 : 1);
  if (up && std::ranges::any_of (picks, [&] (size_t i) { const int n = note (i).note + by; return n < 0 || n > 127; })) return false;
  if (side && ! far && std::ranges::any_of (picks, [&] (size_t i) { const double t = note (i).t + side * g; return t < start - NEAR || t >= end; })) return false;
  begin();
  write ([&] (Note& n, const Note& w) {
    if (up) n.note = w.note + by;
    else if (far) n.d = std::max (std::min (g, LEAST), std::min (w.d + side * g, end - w.t));
    else n.t = w.t + side * g;
    n.t = std::clamp (n.t, start, std::max (start, end - LEAST));
  });
  desk.end();
  return true;
}

} // namespace daw::edit
