#include "Bench.h"
#include "Dial.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace daw::edit {

using blocks::Ids;

std::string count (size_t n, const std::string& what) { return std::to_string (n) + " " + what + (n == 1 ? "" : "s"); }
std::string seconds (double v) { static const Dial dial = [] { Dial d; d.unit = "s"; return d; }(); return dial.say (v); }

namespace {
  bool holds (const Clip& k, double t) { return t > k.start + .01 && t < k.end() - .01; }
  void each (Song& s, const Ids& ids, const std::function<void (Clip&)>& f) { for (const auto& id : ids) if (const auto x = s.find (id)) f (*s.edit (x->track->id)->clip (id)); }
}

std::optional<std::pair<double, double>> Bench::span() const {
  if (desk.area()) return std::pair { desk.area()->from, desk.area()->to };
  std::optional<std::pair<double, double>> out;
  for (const auto& id : desk.blocks()) if (const auto f = desk.song().find (id)) out = out ? std::pair { std::min (out->first, f->clip->start), std::max (out->second, f->clip->end()) } : std::pair { f->clip->start, f->clip->end() };
  return out;
}
bool Bench::covers (const Track& t, double at) const { const auto& a = desk.area(); return a && at >= a->from && at <= a->to && ! t.isFrozen() && std::ranges::find (a->ids, t.id) != a->ids.end(); }
Ids Bench::open (const Ids& ids) const { Ids out; for (const auto& id : ids) if (const auto f = desk.song().find (id); f && ! f->track->isFrozen()) out.push_back (id); return out; }
Ids Bench::open() const { return open (desk.blocks()); }
bool Bench::inside() const { const double at = desk.player.position(); return std::ranges::any_of (open(), [&] (const auto& id) { return holds (*desk.song().find (id)->clip, at); }); }
void Bench::cold (const Track& t) const { say (t.name + " is frozen. Unfreeze it to change its notes."); }
void Bench::choose (const Ids& ids) { Ids out; for (const auto& id : ids) if (desk.song().find (id)) out.push_back (id); desk.pick (out); }

Ids Bench::take (Song& s) const {
  if (const auto& a = desk.area()) return blocks::isolate (s, a->ids, a->from, a->to, desk.cardRate());
  return open();
}
/* Says why when there is nothing to change. */
bool Bench::ready (const Test& want, const std::string& why) const {
  std::vector<Song::Found> all;
  const auto& s = desk.song();
  if (const auto& a = desk.area()) { for (const auto& id : a->ids) if (const auto* t = s.track (id)) for (const auto& k : t->clips) if (k.start < a->to && k.end() > a->from) all.push_back ({ t, &k }); }
  else for (const auto& id : desk.blocks()) if (const auto f = s.find (id)) all.push_back (*f);
  std::vector<Song::Found> free;
  for (const auto& x : all) if (! x.track->isFrozen()) free.push_back (x);
  if (free.empty()) { if (! all.empty()) cold (*all[0].track); else if (desk.area()) say ("There is no block inside the marquee."); return false; }
  if (! want || std::ranges::any_of (free, [&] (const auto& x) { return want (*x.clip); })) return true;
  if (! why.empty()) say (why);
  return false;
}
void Bench::edit (const std::function<std::optional<Ids> (Song&, const Ids&)>& f) {
  Ids after;
  desk.change ([&] (Song& s) { const auto got = take (s); after = f (s, got).value_or (got); });
  desk.setArea ({});
  choose (after);
}

void Bench::remove (bool close) {
  if (! ready()) return;
  const auto area = desk.area();
  size_t n = 0;
  edit ([&] (Song& s, const Ids& got) {
    n = got.size();
    if (! close) blocks::remove (s, got);
    else if (area) { blocks::remove (s, got); for (const auto& id : area->ids) if (! s.track (id)->isFrozen()) blocks::shift (*s.edit (id), area->to, area->from - area->to); }
    else blocks::removeAndClose (s, got);
    return Ids();
  });
  if (n) say ("Deleted " + count (n) + ". Undo brings " + (n == 1 ? "it" : "them") + " back.");
}

void Bench::split() {
  if (desk.area()) { if (ready()) edit ([] (Song&, const Ids&) { return std::optional<Ids>(); }); return; }
  const double at = desk.player.position();
  if (! ready ([&] (const Clip& k) { return holds (k, at); }, "Place the playhead inside the selected block to split it.")) return;
  Ids made;
  desk.change ([&] (Song& s) { for (const auto& id : take (s)) if (const auto right = blocks::split (s, id, at, desk.cardRate()); ! right.empty()) made.push_back (right); });
  choose (made);
}
void Bench::trimTo (bool start) {
  const double at = desk.player.position();
  if (! ready ([&] (const Clip& k) { return holds (k, at); }, "Place the playhead inside the selected block first.")) return;
  edit ([&] (Song& s, const Ids& got) {
    Ids out;
    for (const auto& id : got) { const auto right = blocks::split (s, id, at, desk.cardRate()); if (! right.empty()) blocks::remove (s, { start ? id : right }); out.push_back (start && ! right.empty() ? right : id); }
    return out;
  });
}
void Bench::crop() {
  if (! desk.area() || ! ready()) return;
  const auto area = *desk.area();
  Ids kept;
  desk.change ([&] (Song& s) {
    for (const auto& id : area.ids) if (! s.track (id)->isFrozen()) for (auto& k : s.edit (id)->clips) if (auto part = blocks::slice (k, area.from, area.to)) { part->id = k.id; k = std::move (*part); kept.push_back (k.id); }
  });
  desk.setArea ({});
  choose (kept);
}

std::optional<Copied> Bench::copied() const {
  Copied out;
  const auto& s = desk.song();
  const auto shared = [&] (const std::string& id) { return s.tracks[(size_t) s.place (id)]; };
  double end = 0;
  out.start = std::numeric_limits<double>::infinity();
  if (const auto& a = desk.area()) {
    for (const auto& t : s.tracks) if (std::ranges::find (a->ids, t->id) != a->ids.end()) for (const auto& k : t->clips) if (auto part = blocks::slice (k, a->from, a->to)) out.items.push_back ({ std::move (*part), t });
    out.start = a->from; end = a->to;
  } else for (const auto& id : desk.blocks()) if (const auto f = s.find (id)) { out.items.push_back ({ *f->clip, shared (f->track->id) }); out.start = std::min (out.start, f->clip->start); end = std::max (end, f->clip->end()); }
  if (out.items.empty()) return {};
  out.length = end - out.start;
  return out;
}
void Bench::duplicate() {
  if (! ready()) return;
  const auto what = copied();
  if (! what) return;
  Ids made;
  desk.change ([&] (Song& s) { for (const auto& x : what->items) if (! x.from->isFrozen()) made.push_back (blocks::place (*s.edit (x.from->id), x.clip, *x.from, x.clip.start + what->length)); });
  if (auto a = desk.area()) { a->from += what->length; a->to += what->length; desk.setArea (a); } else choose (made);
}
std::optional<double> Bench::paste (const Copied& what, const std::string& on, double at) {
  const auto& s = desk.song();
  const bool one = std::ranges::all_of (what.items, [&] (const auto& x) { return x.from->id == what.items[0].from->id; });
  const auto to = [&] (const Copied::Item& x) { return s.track (one ? on : x.from->id); };
  const auto fits = [&] (const Copied::Item& x) { const auto* t = to (x); return t && blocks::takes (*t, x.clip); };
  const auto fit = (size_t) std::ranges::count_if (what.items, fits);
  if (! fit) {
    const auto* t = s.track (on);
    if (one && ! t) say ("A bus holds no blocks. Select a track first.");
    else if (one && t->isFrozen()) cold (*t);
    else say (one ? t->name + " can\u2019t play audio blocks. Select an Audio track first." : "The tracks these blocks came from can\u2019t take them now.");
    return {};
  }
  Ids made;
  desk.change ([&] (Song& x) { for (const auto& i : what.items) { const auto id = one ? on : i.from->id; if (const auto* t = x.track (id); t && blocks::takes (*t, i.clip)) made.push_back (blocks::place (*x.edit (id), i.clip, *i.from, at + i.clip.start - what.start)); } });
  desk.setArea ({});
  choose (made);
  if (fit < what.items.size()) say ("Pasted " + std::to_string (fit) + " of " + count (what.items.size()) + ". The others\u2019 tracks can\u2019t take them now.");
  return at + what.length;
}

void Bench::hush() {
  if (! ready()) return;
  std::string said;
  edit ([&] (Song& s, const Ids& got) {
    if (got.empty()) return got;
    const bool off = std::ranges::any_of (got, [&] (const auto& id) { return ! s.find (id)->clip->mute; });
    each (s, got, [&] (Clip& k) { k.mute = off; });
    said = (got.size() > 1 ? count (got.size()) + " are " : s.find (got[0])->clip->name + " is ") + (off ? "muted." : "heard again.");
    return got;
  });
  if (! said.empty()) say (said);
}
void Bench::hush (const Ids& given) {
  const auto ids = open (given);
  const auto& s = desk.song();
  if (ids.empty()) { if (! given.empty()) if (const auto f = s.find (given[0])) cold (*f->track); return; }
  const bool off = std::ranges::any_of (ids, [&] (const auto& id) { return ! s.find (id)->clip->mute; });
  desk.change ([&] (Song& x) { each (x, ids, [&] (Clip& k) { k.mute = off; }); });
  say ((ids.size() > 1 ? count (ids.size()) + " are " : s.find (ids[0])->clip->name + " is ") + (off ? "muted." : "heard again."));
}

void Bench::join (const Ids& given) {
  const auto all = open (given);
  const auto& s = desk.song();
  struct Group { std::string track; Ids ids; std::vector<Clip> was; blocks::Joined made; Entry sound; double length = 0; };
  std::vector<Group> groups;
  for (const auto& id : all) {
    const auto f = *s.find (id);
    auto g = std::ranges::find (groups, f.track->id, &Group::track);
    if (g == groups.end()) { groups.push_back ({ f.track->id, {}, {}, {}, {} }); g = groups.end() - 1; }
    g->ids.push_back (id); g->was.push_back (*f.clip);
  }
  const auto there = [&] (const std::string& id) { const auto* x = desk.pool.get (id); return x && ! x->missing; };
  if (std::ranges::none_of (groups, [] (const auto& g) { return g.ids.size() > 1; })) { say (blocks::apart (s, all, there)); return; }
  std::erase_if (groups, [] (const auto& g) { return g.ids.size() < 2; });
  for (const auto& g : groups) if (const auto why = blocks::apart (s, g.ids, there); ! why.empty()) { say (why); return; }
  std::map<std::string, Pool::Opener> from;
  bool write = false;
  for (auto& g : groups) {
    g.made = blocks::fuse (g.was);
    if (g.made.heard.empty()) continue;
    write = true;
    for (const auto& k : g.made.heard) from[k.fileId] = desk.pool.opener (k.fileId);
    const auto id = newId();
    g.sound = { id, g.made.block.name, desk.room().getChildFile (juce::String (id) + ".wav"), {}, {} };
    g.made.block.fileId = id;
  }
  const auto finish = [this] (const std::vector<Group>& list) {
    for (const auto& g : list) for (size_t i = 0; i < g.ids.size(); i++) if (const auto f = desk.song().find (g.ids[i]); ! f || f->track->id != g.track || ! (*f->clip == g.was[i])) { say ("The blocks changed meanwhile, so they were not joined."); return; }
    for (const auto& g : list) if (! g.made.heard.empty()) desk.pool.put (g.sound, g.length);
    Ids made;
    size_t n = 0;
    desk.change ([&] (Song& x) { for (const auto& g : list) { blocks::remove (x, g.ids); x.edit (g.track)->clips.push_back (g.made.block); made.push_back (g.made.block.id); n += g.ids.size(); } });
    choose (made);
    say ("Joined " + count (n) + " into " + (made.size() == 1 ? "one" : std::to_string (made.size())) + ". Undo takes " + (made.size() == 1 ? "it" : "them") + " apart again.");
  };
  if (! write) { finish (groups); return; }
  say ("Joining\u2026");
  desk.inBackground ([this, groups, from, finish, rate = desk.cardRate()]() mutable -> Worker::After {
    try {
      for (auto& g : groups) if (! g.made.heard.empty()) {
        const auto open_ = [&] (const std::string& id) { const auto it = from.find (id); return it != from.end() && it->second ? it->second() : nullptr; };
        blocks::mix (g.made.heard, g.made.block.start, g.made.block.length, rate, open_, g.sound.file);
        g.length = g.made.block.length;
      }
      return [groups, finish] { finish (groups); };
    } catch (const std::exception& e) { return [this, why = std::string (e.what())] { say ("The blocks could not be joined. " + why); }; }
  });
}

std::vector<std::pair<std::string, std::string>> Bench::pairs() const {
  const auto ids = open();
  std::vector<std::pair<std::string, std::string>> out;
  for (const auto& t : desk.song().tracks) for (auto& p : blocks::meeting (*t, ids)) out.push_back (std::move (p));
  return out;
}
void Bench::cross() {
  const auto list = pairs();
  if (list.empty()) { say ("Select two audio blocks that touch or overlap to crossfade them."); return; }
  double least = std::numeric_limits<double>::infinity();
  desk.change ([&] (Song& s) {
    for (const auto& [one, two] : list) {
      auto& t = *s.edit (s.find (one)->track->id);
      const auto &a = *t.clip (one), &b = *t.clip (two);
      const double end = a.end(), start = b.start, mid = (end + start) / 2;
      const bool over = end - start > .002;
      if (const double long_ = blocks::crossfade (t, one, two, over ? start : mid - .05, over ? end : mid + .05, length()); long_ > 0) least = std::min (least, long_);
    }
  });
  say (std::isfinite (least) ? "Crossfaded over " + seconds (least) + ". Drag its handles to make it longer or shorter." : "Neither file goes on past the cut, so they can\u2019t fade into each other.");
}
void Bench::unfade() { if (ready()) edit ([] (Song& s, const Ids& got) { each (s, got, [] (Clip& k) { blocks::setFade (k, true, 0); blocks::setFade (k, false, 0); }); return got; }); }
void Bench::normalize() {
  if (! ready ([] (const Clip& k) { return k.sound; }, "Only audio blocks have a gain.")) return;
  std::string name; double gain = 0; size_t done = 0;
  edit ([&] (Song& s, const Ids& got) {
    each (s, got, [&] (Clip& k) { const auto* x = desk.pool.get (k.fileId); if (k.sound && x && blocks::normalize (k, x->peaks.get())) { done++; name = k.name; gain = k.gain; } });
    return got;
  });
  static const Dial decibels = [] { Dial d; d.unit = "dB"; d.bipolar = true; return d; }();
  say (! done ? "There is no sound in this block." : done > 1 ? "The peaks of " + count (done) + " are at 0 dB now." : "The peak of " + name + " is at 0 dB now, with a gain of " + decibels.say (gain) + ".");
}
void Bench::tellGain (const std::string& id, size_t all) const {
  if (const auto f = desk.song().find (id)) say ("Gain of " + f->clip->name + ": " + blocks::sayGain (*f->clip) + " dB" + (all > 1 ? ", and " + std::to_string (all - 1) + " more changed with it" : ""));
}
void Bench::louder (std::optional<double> by) {
  if (! ready ([] (const Clip& k) { return k.sound; }, "Only audio blocks have a gain.")) return;
  if (! by && ! std::ranges::any_of (open(), [&] (const auto& id) { const auto f = desk.song().find (id); return f && f->clip->sound && (f->clip->gain != 0 || ! f->clip->curve.empty()); })) return;
  blocks::Ids done;
  edit ([&] (Song& s, const Ids& got) {
    each (s, got, [&] (Clip& k) { if (! k.sound) return; if (! by) k.curve.clear(); blocks::setGain (k, by ? k.gain + *by : 0); done.push_back (k.id); });
    return got;
  });
  if (! done.empty()) tellGain (std::ranges::find (done, desk.blocks().empty() ? std::string() : desk.blocks().back()) != done.end() ? desk.blocks().back() : done[0], done.size());
}
void Bench::reverse() {
  if (! ready ([] (const Clip& k) { return k.sound; }, "Only audio blocks can be reversed.")) return;
  std::string name; size_t done = 0;
  edit ([&] (Song& s, const Ids& got) {
    each (s, got, [&] (Clip& k) { const double long_ = k.sound ? desk.pool.length (k.fileId) : 0; if (long_ <= 0) return; blocks::reverse (k, desk.pool.reverse (k.fileId, k.name), long_); done++; name = k.name; });
    return got;
  });
  say (! done ? "This block has lost its sound." : (done > 1 ? count (done) + " play" : name + " plays") + " backward now. Reverse again to turn " + (done > 1 ? "them" : "it") + " back.");
}
void Bench::selectAll() {
  Ids all;
  for (const auto& t : desk.song().tracks) for (const auto& k : t->clips) all.push_back (k.id);
  desk.setArea ({});
  const auto n = all.size();
  desk.pick (std::move (all));
  if (n) say ("Selected " + count (n) + ".");
}
void Bench::selectAfter (const std::string& id) {
  const auto f = desk.song().find (id);
  if (! f) return;
  std::vector<const Clip*> list;
  for (const auto& k : f->track->clips) if (k.start >= f->clip->start - 1e-6) list.push_back (&k);
  std::ranges::stable_sort (list, std::greater(), &Clip::start);
  Ids ids;
  for (const auto* k : list) ids.push_back (k->id);
  desk.pick (std::move (ids));
}
void Bench::loop() { if (const auto s = span()) desk.setLoop (s->first, s->second); }

} // namespace daw::edit
