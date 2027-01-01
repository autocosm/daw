#include "Blocks.h"
#include "../engine/Render.h"
#include "Steering.h"

#include <algorithm>
#include <cmath>

namespace daw::edit::blocks {

void setFade (Clip& k, bool in, double v) {
  double &mine = in ? k.fadeIn : k.fadeOut, &bend = in ? k.bendIn : k.bendOut;
  v = std::min (v, k.length - (in ? k.fadeOut : k.fadeIn));
  if (v < LEAST) mine = bend = 0; else mine = v;
}
void setBend (Clip& k, bool in, double v) { if ((in ? k.fadeIn : k.fadeOut) > 0) (in ? k.bendIn : k.bendOut) = whole (std::clamp (v, -1., 1.) * 100) / 100; }
void setGain (Clip& k, double dB) { k.gain = whole (std::clamp (dB, QUIETEST, LOUDEST) * 100) / 100; }
void fit (Clip& k) { if (k.fadeIn > 0) setFade (k, true, k.fadeIn); if (k.fadeOut > 0) setFade (k, false, k.fadeOut); }

// ---------- the gain line
namespace { constexpr double NEAR = .003; } // seconds: a point this close to an edge is on it
double dbAt (const Clip& k, double t) { return slopeAt (k.curve, k.gain, k.offset + t); }
Block shapeOf (const Clip& k) { Block b; b.offset = k.offset; b.length = k.length; b.gain = k.gain; b.curve = k.curve; b.fadeIn = k.fadeIn; b.fadeOut = k.fadeOut; b.bendIn = k.bendIn; b.bendOut = k.bendOut; return b; }
Slope points (const Clip& k) { auto out = k.curve; for (auto& p : out) p.second += k.gain; return out; }
std::vector<Corner> corners (const Clip& k) {
  const double a = k.offset, b = k.offset + k.length;
  std::vector<Corner> out { { a, dbAt (k, 0), Corner::Edge::left } };
  for (const auto& [t, v] : points (k)) if (t > a + NEAR && t < b - NEAR) out.push_back ({ t, v });
  out.push_back ({ b, dbAt (k, k.length), Corner::Edge::right });
  return out;
}
void setLine (Clip& k, Slope all) {
  for (auto& p : all) p.second = std::clamp (p.second, QUIETEST, LOUDEST);
  std::ranges::stable_sort (all, {}, &std::pair<double, double>::first);
  const double first = all.empty() ? k.gain : all[0].second;
  setGain (k, first);
  if (all.size() <= 2 && std::ranges::none_of (all, [&] (const auto& p) { return std::abs (p.second - first) > .005; })) all.clear();
  for (auto& p : all) p.second = whole ((p.second - k.gain) * 100) / 100;
  k.curve = std::move (all);
}
std::pair<Slope, size_t> withPoint (const Clip& k, double at) {
  auto list = points (k);
  const auto near = [] (double t) { return [t] (const auto& p) { return std::abs (p.first - t) <= NEAR; }; };
  const auto put = [&] (double t) { if (std::ranges::none_of (list, near (t))) list.emplace_back (t, dbAt (k, t - k.offset)); };
  if (list.empty()) { put (k.offset); put (k.offset + k.length); }
  put (at);
  std::ranges::stable_sort (list, {}, &std::pair<double, double>::first);
  const auto i = (size_t) (std::ranges::find_if (list, near (at)) - list.begin());
  return { std::move (list), i };
}
std::string sayDb (double v) { v = whole (v * 10) / 10; if (v == 0) return "0"; char text[32]; std::snprintf (text, sizeof text, "%.1f", std::abs (v)); return (v > 0 ? "+" : "\u2212") + std::string (text); }
std::string sayGain (const Clip& k) {
  const auto all = corners (k);
  const auto [lo, hi] = std::ranges::minmax (all, {}, &Corner::dB);
  const auto a = sayDb (lo.dB), b = sayDb (hi.dB);
  return a == b ? a : a + " to " + b;
}

std::vector<Crossing> crossed (const Track& t) {
  std::vector<Crossing> out;
  for (const auto& a : t.clips) for (const auto& b : t.clips) {
    const double over = a.end() - b.start;
    if (a.sound && b.sound && &a != &b && a.start < b.start && over > 0 && std::abs (a.fadeOut - over) < LEAST && std::abs (b.fadeIn - over) < LEAST) out.push_back ({ a.id, b.id, a.bendOut, b.bendIn });
  }
  return out;
}

void recross (Song& s, const std::vector<Crossing>& pairs) {
  for (const auto& pair : pairs) {
    const auto one = s.find (pair.earlier), two = s.find (pair.later);
    if (! one || ! two) continue;
    const bool together = one->track == two->track && one->clip->start < two->clip->start && two->clip->end() > one->clip->end();
    const double over = together ? one->clip->end() - two->clip->start : 0;
    const std::string first = one->track->id, second = two->track->id;
    auto& a = *s.edit (first)->clip (pair.earlier);
    setFade (a, false, 0); if (over >= LEAST) { setFade (a, false, over); a.bendOut = pair.bendOut; }
    auto& b = *s.edit (second)->clip (pair.later);
    setFade (b, true, 0); if (over >= LEAST) { setFade (b, true, over); b.bendIn = pair.bendIn; }
  }
}

double crossfade (Track& t, const std::string& earlier, const std::string& later, double from, double to, const Length& length) {
  auto *a = t.clip (earlier), *b = t.clip (later);
  if (! a || ! b) return 0;
  const auto most = [&] (const Clip& k) { const double all = length ? length (k.fileId) : 0; return all > 0 ? all : k.offset + k.length; };
  const bool same = a->fileId == b->fileId && std::abs (a->start - a->offset - b->start + b->offset) < SAME;
  const double least = std::max ({ a->start + a->fadeIn, b->start - b->offset, 0. }), lo = std::max (least, std::min (b->end() - .01, from)), hi = std::min ({ to, a->start + most (*a) - a->offset, b->end() - b->fadeOut });
  if (hi - lo < LEAST) return 0;
  const bool had = a->fadeOut > 0 && b->fadeIn > 0;
  const double bends[] { had ? a->bendOut : same ? 0 : EVEN, had ? b->bendIn : same ? 0 : EVEN }; // the two halves of one sound add up, two sounds do not
  b->offset += lo - b->start; b->length += b->start - lo; b->start = lo;
  a->length = hi - a->start;
  setFade (*a, false, hi - lo); setFade (*b, true, hi - lo);
  setBend (*a, false, bends[0]); setBend (*b, true, bends[1]);
  return hi - lo;
}

std::vector<std::pair<std::string, std::string>> meeting (const Track& t, const Ids& ids) {
  std::vector<const Clip*> list;
  for (const auto& k : t.clips) if (k.sound && std::ranges::find (ids, k.id) != ids.end()) list.push_back (&k);
  std::ranges::stable_sort (list, {}, &Clip::start);
  std::vector<std::pair<std::string, std::string>> out;
  for (size_t i = 1; i < list.size(); i++) if (const auto &a = *list[i - 1], &b = *list[i]; b.start - a.end() < .02 && b.end() > a.end() && b.start > a.start) out.emplace_back (a.id, b.id);
  return out;
}

// ---------- cutting
std::optional<Clip> slice (const Clip& k, double from, double to) {
  const double a = std::max (from, k.start), b = std::min (to, k.end());
  if (b - a < .001) return {};
  Clip out = k;
  out.id = newId(); out.start = a; out.offset = k.offset + a - k.start; out.length = b - a;
  if (a > k.start) setFade (out, true, 0);
  if (b < k.end()) setFade (out, false, 0);
  fit (out);
  return out;
}

std::string split (Song& s, const std::string& id, double time, double rate) {
  const auto found = s.find (id);
  if (! found) return {};
  const auto& was = *found->clip;
  const double at = was.sound && rate > 0 ? whole ((time - was.start) * rate) / rate : time - was.start;
  if (at < .01 || at > was.length - .01) return {};
  auto& t = *s.edit (found->track->id);
  auto& left = *t.clip (id);
  Clip right = left;
  right.id = newId(); right.start = left.start + at; right.offset = left.offset + at; right.length = left.length - at;
  left.length = at;
  if (left.sound) { setFade (left, false, 0); setFade (right, true, 0); fit (left); fit (right); }
  const auto made = right.id;
  t.clips.push_back (std::move (right));
  return made;
}

Ids isolate (Song& s, const Ids& tracks, double from, double to, double rate) {
  Ids out;
  for (const auto& id : tracks) {
    const auto* t = s.track (id);
    if (! t || t->isFrozen()) continue;
    for (const double at : { from, to }) {
      Ids over;
      for (const auto& k : s.track (id)->clips) if (k.start < at && k.end() > at) over.push_back (k.id);
      for (const auto& k : over) split (s, k, at, rate);
    }
    for (const auto& k : s.track (id)->clips) if (k.start > from - .011 && k.end() < to + .011) out.push_back (k.id); // `split` does not cut off slivers
  }
  return out;
}

void remove (Song& s, const Ids& ids) { for (const auto& id : ids) if (const auto f = s.find (id)) std::erase_if (s.edit (f->track->id)->clips, [&] (const auto& k) { return k.id == id; }); }
void shift (Track& t, double from, double by) { for (auto& k : t.clips) if (k.start > from - SAME) k.start = std::max (0., k.start + by); }
void removeAndClose (Song& s, const Ids& ids) {
  struct Gone { std::string id, track; double end, length, start; };
  std::vector<Gone> list;
  for (const auto& id : ids) if (const auto f = s.find (id)) list.push_back ({ id, f->track->id, f->clip->end(), f->clip->length, f->clip->start });
  std::ranges::stable_sort (list, std::greater(), &Gone::start);
  for (const auto& x : list) { remove (s, { x.id }); shift (*s.edit (x.track), x.end, -x.length); }
}

// ---------- somewhere else
bool takes (const Track& t, const Clip& k) { return ! t.bus && ! t.isFrozen() && (! k.sound || t.type == "audio"); }

namespace {
  const Json* partsOf (const Track& t) { const auto* s = t.source ("midi"); if (! s || ! s->is_object()) return nullptr; const auto it = s->find ("parts"); return it != s->end() && it->is_array() && ! it->empty() ? &*it : nullptr; }
  std::string idOf (const Json& part) { return part.is_object() ? part.value ("id", std::string()) : std::string(); }
  const Json& settingsOf (const Json& part) { static const Json none; if (! part.is_object()) return none; const auto it = part.find ("params"); return it == part.end() ? none : *it; }
}

bool adopt (Clip& k, const Track& from, Track& to) {
  const auto *mine = partsOf (from), *there = to.type == "midi" ? partsOf (to) : nullptr;
  const bool named = std::ranges::any_of (*k.notes, [] (const auto& n) { return ! n.part.empty(); });
  if (! mine || ! there || k.sound || (there->size() < 2 && ! named) || (from.type != "midi" && ! named)) return true;
  constexpr size_t MOST = 16;
  std::map<std::string, std::string> went; // from what a note names to what it is called there, or nothing if there was no room
  bool all = true;
  auto notes = *k.notes;
  for (auto& n : notes) {
    const auto own = std::ranges::find_if (*mine, [&] (const auto& p) { return idOf (p) == n.part; });
    const Json& p = own == mine->end() ? (*mine)[0] : *own;
    const auto id = idOf (p);
    if (! went.contains (id)) {
      const auto& parts = *partsOf (to);
      auto twin = std::ranges::find_if (parts, [&] (const auto& q) { return idOf (q) == id; });
      if (twin == parts.end()) twin = std::ranges::find_if (parts, [&] (const auto& q) { return settingsOf (q) == settingsOf (p); });
      if (twin != parts.end()) went[id] = idOf (*twin);
      else if (parts.size() < MOST) {
        Json fresh = p;
        fresh["id"] = newId();
        if (fresh.value ("name", std::string()).empty()) fresh["name"] = from.name;
        went[id] = idOf (fresh);
        for (auto& [type, s] : to.sources) if (type == "midi") s.edit()["parts"].push_back (std::move (fresh));
      } else { went[id] = {}; all = false; }
    }
    n.part = went[id];
  }
  k.notes = std::move (notes);
  return all;
}

std::string place (Track& t, const Clip& k, const Track& from, double start) {
  Clip copy = k;
  copy.id = newId(); copy.start = std::max (0., start);
  if (from.id != t.id) adopt (copy, from, t);
  const auto id = copy.id;
  t.clips.push_back (std::move (copy));
  return id;
}

// ---------- several as one
std::string apart (const Song& s, const Ids& ids, const std::function<bool (const std::string&)>& there) {
  std::vector<Song::Found> list;
  for (const auto& id : ids) if (const auto f = s.find (id)) list.push_back (*f);
  if (list.size() < 2) return "Select two or more blocks on one track to join them.";
  for (const auto& x : list) if (x.track != list[0].track) return "Only blocks on the same track can be joined.";
  for (const auto& x : list) if (x.clip->sound != list[0].clip->sound) return "Audio and notes can\u2019t be joined in one block.";
  for (const auto& x : list) if (x.clip->sound && ! there (x.clip->fileId)) return "One of these blocks has lost its sound.";
  return {};
}

namespace {
  /* Whether `b` goes on exactly where `a` ends. */
  bool goesOn (const Clip& a, const Clip& b) {
    return a.sound && b.sound && a.fileId == b.fileId && std::abs (a.end() - b.start) < SAME && std::abs (a.offset + a.length - b.offset) < SAME && ! a.mute && ! b.mute && a.fadeOut == 0 && b.fadeIn == 0 && a.gain == b.gain && a.curve == b.curve;
  }
}

Joined fuse (std::vector<Clip> all) {
  std::ranges::stable_sort (all, {}, &Clip::start);
  Joined out;
  const auto &first = all.front(), &last = all.back();
  const bool quiet = std::ranges::all_of (all, &Clip::mute);
  std::vector<Clip> heard;
  for (const auto& k : all) if (quiet || ! k.mute) heard.push_back (k);
  auto& b = out.block;
  b.id = newId(); b.name = first.name; b.sound = first.sound; b.start = first.start; b.mute = quiet;
  for (const auto& k : all) b.length = std::max (b.length, k.end() - first.start);
  if (! first.sound) {
    Notes notes;
    Steering ctl;
    for (const auto& k : heard) {
      const double at = k.start - b.start;
      for (const auto& n : *k.notes) if (n.t >= k.offset - 1e-6 && n.t < k.offset + k.length) { auto x = n; x.t = at + n.t - k.offset; x.d = std::min (n.d, k.offset + k.length - n.t); notes.push_back (std::move (x)); }
      const auto cut = Steering::of (k).cut (k.offset, k.offset + k.length);
      for (size_t i = 0; i < 3; i++) { // each block begins with what its own pedal and wheels did
        Bend mine;
        for (const auto& [t, v] : cut.lists[i]) mine.emplace_back (t + at, v);
        auto& so = ctl.lists[i];
        const double was = so.empty() ? 0 : so.back().second;
        if (was != 0 && (mine.empty() || mine[0].first != at)) mine.insert (mine.begin(), { at, 0 });
        if (was != 0 && i != Steering::sustain) mine.insert (mine.begin(), { at - 1e-3, was });
        if (mine.empty()) continue;
        std::erase_if (so, [&] (const auto& p) { return p.first >= at - 1e-3; });
        so.insert (so.end(), mine.begin(), mine.end());
      }
    }
    std::ranges::stable_sort (notes, {}, &Note::t);
    b.notes = std::move (notes);
    ctl.put (b);
    return out;
  }
  bool whole_ = true;
  for (size_t i = 1; i < all.size(); i++) whole_ = whole_ && goesOn (all[i - 1], all[i]);
  if (whole_) {
    const auto id = b.id; const double length = b.length;
    b = first; b.id = id; b.length = length;
    b.fadeOut = last.fadeOut; b.bendOut = last.bendOut;
    fit (b);
    return out;
  }
  out.heard = std::move (heard);
  return out;
}

void mix (const std::vector<Clip>& heard, double start, double length, double rate, const std::function<std::unique_ptr<Source> (const std::string&)>& open, const juce::File& to) {
  constexpr double FADE = .003; // seconds: as long as the engine takes at the edges of a block, so that they do not click
  constexpr int MANY = 1 << 14;
  struct One { const Clip* k; std::unique_ptr<Source> sound; int64_t at, from, long_; double seconds, in, out; };
  std::vector<One> list;
  int sides = 1;
  for (const auto& k : heard) {
    auto s = atRate (open (k.fileId), rate);
    if (! s) throw std::runtime_error (k.name + " is missing.");
    sides = std::max (sides, s->sides);
    const double seconds = std::min (k.length, (double) s->length / rate - k.offset), edge = std::min (FADE, seconds / 2);
    const bool before = std::ranges::any_of (heard, [&] (const auto& x) { return goesOn (x, k); }), after = std::ranges::any_of (heard, [&] (const auto& x) { return goesOn (k, x); });
    float start_[2] {}; float* const into[2] { start_, start_ + 1 };
    s->read (into, 0, 1);
    const bool clean = whole (k.offset * rate) == 0 && std::abs (start_[0]) < .001; // a file that starts from silence keeps its first hit whole, as when it plays
    if (seconds > 0) list.push_back ({ &k, std::move (s), (int64_t) whole ((k.start - start) * rate), (int64_t) whole (k.offset * rate), (int64_t) whole (seconds * rate), seconds, before || clean ? 0 : edge, after ? 0 : edge });
  }
  const auto all = std::max<int64_t> (1, (int64_t) whole (length * rate));
  to.getParentDirectory().createDirectory();
  WavWriter file (to, rate, 32, sides);
  std::vector<float> sum[2], part[2];
  for (auto* v : { sum, part }) for (int c = 0; c < 2; c++) v[c].resize (MANY);
  for (int64_t at = 0; at < all; at += MANY) {
    const int n = (int) std::min<int64_t> (MANY, all - at);
    for (auto& v : sum) std::fill (v.begin(), v.end(), 0.f);
    for (auto& x : list) {
      const auto a = std::max (at, x.at), b = std::min (at + n, x.at + x.long_);
      if (b <= a) continue;
      float* const into[2] { part[0].data(), part[1].data() };
      x.sound->read (into, x.from + a - x.at, (int) (b - a));
      const auto& k = *x.k;
      const auto shape = shapeOf (k);
      const bool plain = shape.plain();
      for (int64_t i = a; i < b; i++) {
        const double t = (double) (i - x.at) / rate;
        double g = plain ? 1 : shape.level (t);
        if (t < x.in) g *= t / x.in;
        if (x.seconds - t < x.out) g *= std::max (0., (x.seconds - t) / x.out);
        for (int c = 0; c < sides; c++) sum[c][(size_t) (i - at)] += (float) (g * part[x.sound->sides > 1 ? c : 0][(size_t) (i - a)]);
      }
    }
    file.write (sum[0].data(), sum[sides - 1].data(), n);
  }
  file.close();
}

// ---------- what a block plays
std::pair<double, double> slack (const Clip& k, const Length& length) {
  double most = k.offset;
  if (k.sound) most = std::max (most, (length ? length (k.fileId) : 0) - k.length); else for (const auto& n : *k.notes) most = std::max (most, n.t);
  return { 0, most };
}
double peak (const Clip& k, const Peaks* p, bool shaped) {
  if (! p) return 0;
  const double per = p->rate / Peaks::STEP;
  const auto a = (size_t) std::max (0., std::floor (k.offset * per)), b = (size_t) std::max (0., std::ceil ((k.offset + k.length) * per));
  float top = 0;
  for (int c = 0; c < p->sides; c++) for (size_t i = a; i < std::min (b, p->side[c].size()); i++) top = std::max (top, std::max (p->side[c][i].hi, -p->side[c][i].lo) * (shaped ? (float) std::pow (10., dbAt (k, (double) i / per - k.offset) / 20) : 1));
  return top;
}
bool normalize (Clip& k, const Peaks* p) { if (peak (k, p) < 1e-4) return false; setGain (k, k.gain - 20 * std::log10 (peak (k, p, true))); return true; }
void reverse (Clip& k, const std::string& fileId, double length) {
  if (! k.curve.empty()) { auto line = points (k); for (auto& x : line) x.first = length - x.first; setLine (k, std::move (line)); }
  k.offset = std::max (0., length - k.offset - k.length); k.fileId = fileId;
}

} // namespace daw::edit::blocks
