#include "Drums.h"
#include "../engine/Catalog.h"
#include "Routes.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace daw::edit::drums {

namespace {
  constexpr int HUES = 18, LEAST = 18, HEADS = 214; // LEAST: the narrowest step, in pixels, that still is easy to hit. HEADS: what stands beside the steps
  constexpr double SOFT = .3, NEAR = 1e-6;          // SOFT: where a roll that grows begins
  constexpr const char* SOUND[] { "name", "note", "kind", "volume", "pan", "tune", "decay", "group", "bank", "synth", "file" };

  std::string text (const Json& x, const char* key) { if (! x.is_object()) return {}; const auto it = x.find (key); return it != x.end() && it->is_string() ? it->get<std::string>() : std::string(); }
  double number (const Json& x, const char* key, double other = 0) { if (! x.is_object()) return other; const auto it = x.find (key); return it != x.end() && it->is_number() ? it->get<double>() : other; }
  bool flag (const Json& x, const char* key) { if (! x.is_object()) return false; const auto it = x.find (key); return it != x.end() && it->is_boolean() && it->get<bool>(); }
  const Json& machine() { return Schema::catalog().at ("sources").at ("drums"); }
  int noteOf (const Json& pad) { return (int) number (pad, "note", 36); }
  Json* settingsOf (Song& s, const std::string& track) { const auto* t = s.track (track); if (! t || t->type != "drums") return nullptr; for (auto& [type, d] : s.edit (track)->sources) if (type == "drums") return &d.edit(); return nullptr; }
  std::string letterName (int n) { return std::string (1, (char) ('A' + n % 26)) + (n > 25 ? std::to_string (n / 26 + 1) : std::string()); }
  void drop (Track& t, const std::string& drum) {
    t.kit.erase (drum);
    if (! t.lanes->is_array()) return;
    auto rest = Json::array();
    for (const auto& l : *t.lanes) if (! text (l, "id").starts_with ("snd.drums." + drum + ".")) rest.push_back (l);
    if (rest.size() != t.lanes->size()) t.lanes = rest.empty() ? Json() : std::move (rest);
  }

  /* All that a drum has, as the Chrome version writes it. */
  Json whole (const Json& d) {
    const auto& sound = machine().at ("sounds").at ("synth")[0];
    Json params = freshSource ("synth")["params"];
    const Json given = d.contains ("synth") && d["synth"].contains ("params") ? d["synth"]["params"] : sound.at ("params");
    for (const auto& [k, v] : given.items()) params[k] = v;
    Json out { { "id", newId() }, { "name", "Drum" }, { "note", 36 }, { "kind", "bank" }, { "volume", 0 }, { "pan", 0 }, { "tune", 0 }, { "decay", 4 }, { "group", 0 }, { "mute", false }, { "solo", false }, { "out", "" }, { "sends", Json::array() } };
    for (const auto& [k, v] : d.items()) out[k] = v;
    Json bank { { "program", 128 }, { "key", 38 }, { "preset", "Snare" } }, synth { { "preset", sound.at ("name") }, { "key", sound.at ("key") }, { "drop", sound.at ("drop") }, { "dropTime", sound.at ("dropTime") } }, file { { "fileId", "" }, { "name", "" }, { "start", 0 }, { "end", 1 } };
    for (auto [key, x] : { std::pair { "bank", &bank }, { "synth", &synth }, { "file", &file } }) { if (d.contains (key)) for (const auto& [k, v] : d[key].items()) (*x)[k] = v; }
    synth["params"] = std::move (params);
    out["bank"] = std::move (bank); out["synth"] = std::move (synth); out["file"] = std::move (file);
    return out;
  }
  std::string put (Song& s, const std::string& track, Json pad, int at = -1) {
    auto* x = settingsOf (s, track);
    if (! x || (*x)["pads"].size() >= MOST) return {};
    std::set<int> taken;
    for (const auto& p : (*x)["pads"]) taken.insert (noteOf (p));
    std::vector<int> wanted { 36, 38, 42, 46, 39, 45, 50, 49, 51, 56, 37, 41, 43, 47, 48, 54, 70, 75 };
    for (int n = 0; n < 128; n++) wanted.push_back (n);
    const int note = *std::ranges::find_if (wanted, [&] (int n) { return ! taken.contains (n); });
    const auto& names = machine().at ("names");
    const auto name = names.value (std::to_string (note), std::string());
    Json d { { "name", name.empty() ? "Drum" : name }, { "note", note } };
    if (! name.empty()) d["bank"] = { { "program", 128 }, { "key", note }, { "preset", name } };
    for (const auto& [k, v] : pad.items()) if (k != "id" && k != "note") d[k] = v;
    d = whole (d);
    const auto id = text (d, "id");
    auto& pads = (*x)["pads"];
    pads.insert (at < 0 ? pads.end() : pads.begin() + std::min (at, (int) pads.size()), std::move (d));
    (*x)["now"] = id;
    return id;
  }
}

// ---------- which drums
int colorOf (const Track& t, std::string_view drum) {
  const auto& all = t.drums();
  for (size_t i = 0; i < all.size(); i++) if (text (all[i], "id") == drum) {
    if (const double own = number (all[i], "color", -1); own >= 0 && own < 4 * HUES) return (int) own;
    return (std::max (0, t.color) + (int) number (all[i], "hue", (double) i)) % HUES;
  }
  return t.color;
}
std::string add (Song& s, const std::string& track) { return put (s, track, Json::object()); }
std::string twin (Song& s, const std::string& strip) {
  const Place at (strip);
  const auto* t = s.track (at.track);
  const auto* had = t ? t->drum (at.drum) : nullptr;
  if (! had || t->drums().size() >= MOST) return {};
  const Json pad = *had;
  auto stem = text (pad, "name");
  if (const auto space = stem.find_last_of (' '); space != stem.npos && space + 1 < stem.size() && std::all_of (stem.begin() + (std::ptrdiff_t) space + 1, stem.end(), [] (char c) { return c >= '0' && c <= '9'; })) stem.resize (space);
  std::set<std::string> all;
  int place = 0;
  for (size_t i = 0; i < t->drums().size(); i++) { all.insert (text (t->drums()[i], "name")); if (text (t->drums()[i], "id") == at.drum) place = (int) i; }
  int n = 2;
  while (all.contains (stem + " " + std::to_string (n))) n++;
  Json d = pad;
  d["name"] = stem + " " + std::to_string (n);
  d.erase ("hue");
  auto* x = settingsOf (s, at.track);
  if (auto& pads = (*x)["pads"]; std::ranges::any_of (pads, [] (const auto& p) { return p.contains ("hue"); })) for (size_t i = 0; i < pads.size(); i++) if (! pads[i].contains ("hue")) pads[i]["hue"] = i;
  const auto id = put (s, at.track, std::move (d), place + 1);
  auto& now = *s.edit (at.track);
  const int from = noteOf (pad), to = noteOf (*now.drum (id));
  if (const auto it = now.kit.find (at.drum); it != now.kit.end()) { auto list = it->second; for (auto& e : list) e.id = newId(); now.kit[id] = std::move (list); }
  for (auto& k : now.clips) if (! k.sound && std::ranges::count (*k.notes, from, &Note::note)) {
    auto& notes = k.notes.edit();
    Notes more;
    for (const auto& x_ : notes) if (x_.note == from) { more.push_back (x_); more.back().note = to; }
    notes.insert (notes.end(), more.begin(), more.end());
    std::ranges::stable_sort (notes, {}, &Note::t);
  }
  return id;
}
void remove (Song& s, const std::string& strip) {
  const Place at (strip);
  const auto* t = s.track (at.track);
  const auto* pad = t ? t->drum (at.drum) : nullptr;
  if (! pad || t->drums().size() < 2) return;
  const int note = noteOf (*pad);
  for (auto& k : s.edit (at.track)->clips) if (! k.sound && std::ranges::count (*k.notes, note, &Note::note)) std::erase_if (k.notes.edit(), [&] (const Note& n) { return n.note == note; });
  auto& pads = (*settingsOf (s, at.track))["pads"];
  for (size_t i = 0; i < pads.size(); i++) if (! pads[i].contains ("hue")) pads[i]["hue"] = i; // the others keep their colors
  pads.erase (std::ranges::find_if (pads, [&] (const auto& p) { return text (p, "id") == at.drum; }));
  drop (*s.edit (at.track), at.drum);
}
int hitsOf (const Track& t, std::string_view drum) {
  const auto* pad = t.drum (drum);
  std::ptrdiff_t n = 0;
  if (pad) for (const auto& k : t.clips) if (! k.sound) n += std::ranges::count (*k.notes, noteOf (*pad), &Note::note);
  return (int) n;
}
std::vector<std::string> kits() { std::vector<std::string> out; for (const auto& [name, _] : machine().at ("kits").items()) out.push_back (name); return out; }
int loadKit (Song& s, const std::string& track, const std::string& name, const Json* given) {
  auto* x = settingsOf (s, track);
  const auto& all = machine().at ("kits");
  const Json* from = given ? given : all.contains (name) ? &all.at (name) : nullptr;
  if (! x || ! from || ! from->is_array() || from->empty()) return 0;
  auto& t = *s.edit (track);
  std::map<int, std::vector<Fx>> effects; // those of a drum go on to the one that takes its place
  std::vector<std::string> gone;
  for (const auto& p : t.drums()) { const auto id = text (p, "id"); gone.push_back (id); if (const auto it = t.kit.find (id); it != t.kit.end()) effects[noteOf (p)] = it->second; }
  for (const auto& id : gone) drop (t, id);
  auto pads = Json::array();
  for (const auto& p : *from) if (p.is_object() && pads.size() < MOST) {
    auto d = whole (p);
    d["id"] = newId();
    if (const auto it = effects.find (noteOf (d)); it != effects.end()) { t.kit[text (d, "id")] = it->second; effects.erase (it); }
    pads.push_back (std::move (d));
  }
  std::set<int> there, lost;
  for (const auto& p : pads) there.insert (noteOf (p));
  (*x)["now"] = text (pads[0], "id"); (*x)["preset"] = name; (*x)["pads"] = std::move (pads);
  for (const auto& k : t.clips) if (! k.sound) for (const auto& n : *k.notes) if (! there.contains (n.note)) lost.insert (n.note);
  return (int) lost.size();
}
Json soundOf (const Json& pad) { Json out = Json::object(); for (const auto* k : SOUND) if (pad.contains (k)) out[k] = pad[k]; return out; }
void mute (Song& s, const std::string& strip, bool on) { if (auto* p = s.editDrum (strip)) (*p)["mute"] = on; }
void solo (Song& s, const std::string& strip, bool on) {
  auto* p = s.editDrum (strip);
  if (! p) return;
  (*p)["solo"] = on;
  auto& t = *s.edit (Place (strip).track);
  t.strip.solo = std::ranges::any_of (t.drums(), [] (const auto& x) { return flag (x, "solo"); });
}
void setNote (Song& s, const std::string& strip, int note) {
  auto* p = s.editDrum (strip);
  if (! p) return;
  const int was = noteOf (*p);
  (*p)["note"] = note;
  for (auto& k : s.edit (Place (strip).track)->clips) if (! k.sound && std::ranges::count (*k.notes, was, &Note::note)) for (auto& n : k.notes.edit()) if (n.note == was) n.note = note;
}

// ---------- patterns
namespace {
  using Hit = std::tuple<int64_t, int, double, int>; // when, which note, how hard, and its place in a roll
  using Key = std::pair<int64_t, std::vector<Hit>>;
  int rollOf (const Note& n) { return n.more ? (int) number (*n.more, "roll") : 0; }
  void setRoll (Note& n, int k) { Json more = n.more ? *n.more : Json::object(); if (k) more["roll"] = k; else more.erase ("roll"); n.more = more.empty() ? nullptr : std::make_shared<const Json> (std::move (more)); }
  int64_t near (double v) { return std::llround (v * 1e4); }
  Key keyOf (const Clip& k) {
    Key out { near (k.length), {} };
    for (const auto& n : *k.notes) if (n.t >= k.offset - NEAR && n.t < k.offset + k.length - NEAR) out.second.emplace_back (near (n.t - k.offset), n.note, n.vel, rollOf (n));
    std::ranges::sort (out.second);
    return out;
  }
}
std::vector<Lettered> patterns (const Track& t) {
  struct One { const Clip* clip; Key key; std::string own; };
  std::vector<One> blocks;
  for (const auto& k : t.clips) if (! k.sound) {
    const auto n = k.name.size();
    const bool lettered = n && k.name[n - 1] >= 'A' && k.name[n - 1] <= 'Z' && (n == 1 || k.name[n - 2] == ' ');
    blocks.push_back ({ &k, keyOf (k), lettered ? k.name.substr (n - 1) : std::string() });
  }
  std::ranges::stable_sort (blocks, {}, [] (const One& x) { return x.clip->start; });
  std::map<Key, std::string> seen;
  std::vector<std::pair<std::string, std::vector<std::pair<const Key*, int>>>> votes; // how many of the blocks called by a letter play which pattern
  for (const auto& x : blocks) if (! x.own.empty()) {
    auto v = std::ranges::find (votes, x.own, [] (const auto& y) { return y.first; });
    if (v == votes.end()) v = votes.insert (v, { x.own, {} });
    const auto it = std::ranges::find_if (v->second, [&] (const auto& y) { return *y.first == x.key; });
    if (it == v->second.end()) v->second.emplace_back (&x.key, 1); else it->second++;
  }
  std::set<std::string> letters;
  for (const auto& [l, v] : votes) if (const auto best = std::ranges::max_element (v, {}, [] (const auto& y) { return y.second; }); ! seen.contains (*best->first)) { seen[*best->first] = l; letters.insert (l); }
  std::vector<Lettered> out;
  for (const auto& x : blocks) {
    auto& l = seen[x.key];
    for (int n = 0; l.empty(); n++) if (const auto free = letterName (n); ! letters.contains (free)) { l = free; letters.insert (free); }
    out.push_back ({ x.clip->id, l });
  }
  return out;
}
std::vector<std::string> twins (const std::vector<Lettered>& all, std::string_view clip) {
  const auto mine = std::ranges::find (all, clip, &Lettered::clip);
  std::vector<std::string> out;
  if (mine != all.end()) for (const auto& x : all) if (x.letter == mine->letter && x.clip != clip) out.push_back (x.clip);
  return out;
}

// ---------- the steps of one block
double Steps::timeOf (int i) const {
  const double rel = i * length(), k = rel / (beat_ / 4);
  const bool swung = (grid_ == 4 || grid_ == 8) && ((int) std::floor (k + NEAR) & 1) && std::abs (k - std::round (k)) < NEAR;
  return clip.offset + rel + (swung ? late() : 0);
}
double Steps::straight (double rel) const { const double s = beat_ / 4, k = std::round (rel / s); return ((int64_t) k & 1) && rel - k * s > late() / 2 ? rel - late() : rel; }
int Steps::stepOf (const Note& n) const { return (int) std::lround (straight (n.t - clip.offset) / length()); }
std::vector<Steps::Group> Steps::strikes (std::optional<int> note, bool all) const {
  const auto& notes = *clip.notes;
  Group mine;
  for (size_t i = 0; i < notes.size(); i++) if ((! note || notes[i].note == *note) && (all || heard (notes[i]))) mine.push_back (i);
  std::ranges::stable_sort (mine, {}, [&] (size_t i) { return notes[i].t; });
  std::vector<Group> out;
  std::map<int, size_t> last;
  for (const size_t i : mine) {
    const auto& n = notes[i];
    const int r = rollOf (n);
    if (const auto it = last.find (n.note); r && it != last.end() && r > rollOf (notes[out[it->second].back()]) && n.t - notes[out[it->second].back()].t < beat_) out[it->second].push_back (i);
    else { last[n.note] = out.size(); out.push_back ({ i }); }
  }
  return out;
}
std::vector<double> Steps::at (int note, int step) const { std::vector<double> out; for (const auto& g : strikes (note)) if (stepOf ((*clip.notes)[g[0]]) == step) for (const size_t i : g) out.push_back ((*clip.notes)[i].vel); return out; }
void Steps::order() { std::ranges::stable_sort (clip.notes.edit(), {}, &Note::t); }
void Steps::put (int note, int step, bool yes, double velocity) {
  std::set<size_t> had;
  for (const auto& g : strikes (note)) if (stepOf ((*clip.notes)[g[0]]) == step) had.insert (g.begin(), g.end());
  if (yes ? ! had.empty() : had.empty()) return;
  auto& notes = clip.notes.edit();
  if (yes) { notes.push_back ({ timeOf (step), length() * .9, note, velocity, {}, {} }); order(); return; }
  size_t i = 0;
  std::erase_if (notes, [&] (const Note&) { return had.contains (i++); });
}
void Steps::roll (int note, int a, int b, int many, Shape shape, double velocity) {
  const int last = (b - a + 1) * many - 1;
  for (int i = a; i <= b; i++) {
    put (note, i, false);
    const double t = timeOf (i), gap = spanOf (i) / many;
    for (int k = 0; k < many; k++) {
      const double x = last ? (double) ((i - a) * many + k) / last : 1, part = shape == Shape::even ? 1 : SOFT + (1 - SOFT) * (shape == Shape::up ? x : 1 - x);
      Note n { t + k * gap, gap * .9, note, std::clamp (std::round (velocity * part), 1., 127.), {}, {} };
      setRoll (n, k);
      clip.notes.edit().push_back (std::move (n));
    }
  }
  order();
}
void Steps::level (int note, int step, double velocity) {
  for (const auto& g : strikes (note)) if (stepOf ((*clip.notes)[g[0]]) == step) {
    double top = 1;
    for (const size_t i : g) top = std::max (top, (*clip.notes)[i].vel);
    for (const size_t i : g) { auto& n = clip.notes.edit()[i]; n.vel = std::clamp (std::round (n.vel * velocity / top), 1., 127.); }
  }
}
Notes Steps::lift (int note) const { Notes out; for (auto n : *clip.notes) if (n.note == note && heard (n)) { n.t -= clip.offset; out.push_back (std::move (n)); } return out; }
void Steps::lay (int note, const Notes& list) {
  auto& notes = clip.notes.edit();
  std::erase_if (notes, [&] (const Note& n) { return n.note == note && heard (n); });
  for (auto n : list) if (n.t < clip.length - NEAR) { n.t += clip.offset; n.note = note; notes.push_back (std::move (n)); }
  order();
}
/* Moves a group so that it starts at `from` and, if it is a roll, fills the time until `to`. */
void Steps::fit (Notes& notes, const Group& g, double from, double to) const {
  const double gap = (to - from) / (double) g.size();
  if (g.size() == 1) { notes[g[0]].t = from; return; }
  for (size_t k = 0; k < g.size(); k++) { auto& n = notes[g[k]]; n.t = from + (double) k * gap; n.d = gap * .9; }
}
void Steps::shift (int note, int by) {
  const auto all = strikes (note);
  if (all.empty()) return;
  const int many = count();
  auto& notes = clip.notes.edit();
  for (const auto& g : all) {
    const int i = stepOf (notes[g[0]]), to = ((i + by) % many + many) % many;
    const double t = std::clamp (notes[g[0]].t + timeOf (to) - timeOf (i), clip.offset, clip.offset + clip.length - .001);
    fit (notes, g, t, t + spanOf (to));
  }
  order();
}
void Steps::fill (int note, int every) { Notes list; for (int i = 0; i < count(); i += every) list.push_back ({ timeOf (i) - clip.offset, length() * .9, note, 100, {}, {} }); lay (note, list); }
void Steps::clear() { clip.notes = Notes(); }
void Steps::swing (double v) {
  const auto all = strikes ({}, true);
  const double quarter = beat_ / 4, now = v * beat_ / 12;
  const auto moved = [&] (double t) { const double rel = straight (t); const auto i = (int64_t) std::round (rel / quarter); return rel + ((i & 1) && std::abs (rel - (double) i * quarter) < beat_ / 48 ? now : 0); };
  auto& notes = clip.notes.edit();
  for (const auto& g : all) {
    const double a = notes[g[0]].t - clip.offset, b = a + (notes[g.back()].t - notes[g[0]].t) * (double) g.size() / (double) std::max<size_t> (1, g.size() - 1);
    fit (notes, g, clip.offset + moved (a), clip.offset + moved (b));
  }
  swing_ = v;
}

double swingOf (const Track& t) { const auto* s = t.source ("drums"); return s && s->is_object() && s->contains ("params") ? std::clamp (number ((*s)["params"], "swing"), 0., 1.) : 0; }
Steps stepsOf (const Song& s, const Track& t, const Clip& k, int grid) { return { k, s.beat(), grid, swingOf (t) }; }

void change (Song& s, const std::string& track, const Clip& block, int grid, bool alone, const std::function<void (Steps&)>& f) {
  const auto* t = s.track (track);
  if (! t) return;
  const auto others = alone ? std::vector<std::string>() : twins (patterns (*t), block.id);
  const auto* had = t->clip (block.id);
  auto steps = stepsOf (s, *t, had ? *had : block, grid);
  f (steps);
  auto& now = *s.edit (track);
  if (auto* k = now.clip (block.id)) k->notes = steps.clip.notes; else now.clips.push_back (steps.clip);
  const auto& mine = steps.clip;
  const auto inside = [] (const Clip& k, const Note& n) { return n.t >= k.offset - NEAR && n.t < k.offset + k.length - NEAR; };
  for (const auto& id : others) {
    auto& k = *now.clip (id);
    Notes list;
    for (const auto& n : *k.notes) if (! inside (k, n)) list.push_back (n);
    for (auto n : *mine.notes) if (inside (mine, n)) { n.t += k.offset - mine.offset; list.push_back (std::move (n)); }
    std::ranges::stable_sort (list, {}, &Note::t);
    k.notes = std::move (list);
  }
}
void setSwing (Song& s, const std::string& track, double v) {
  const auto* t = s.track (track);
  if (! t || t->type != "drums") return;
  const double was = swingOf (*t);
  for (auto& k : s.edit (track)->clips) if (! k.sound && ! k.notes->empty()) { Steps x (k, s.beat(), 4, was); x.swing (v); k.notes = x.clip.notes; }
  (*settingsOf (s, track))["params"]["swing"] = v;
}
namespace { double twoBars (const Meter& m, double t) { return m.barAfter (m.barAfter (t + .001) + .001); } }
Clip fresh (const Song& s, const Track& t, double start) { Clip k; k.id = newId(); k.name = t.name; k.start = start; k.length = twoBars (s.bars(), start) - start; return k; }
double roomFor (const Song& s, const Track& t, double time) {
  const auto m = s.bars();
  const double bar = m.where (time).start, after = twoBars (m, bar);
  double last = 0;
  bool taken = false;
  for (const auto& k : t.clips) { taken = taken || (k.start < after - .001 && k.end() > bar + .001); last = std::max (last, k.end()); }
  const double at = m.where (last + .001).start;
  return ! taken ? bar : last - at < .002 ? at : m.barAfter (last);
}
bool twice (Song& s, const std::string& track, const std::string& id) {
  const auto* t = s.track (track);
  const auto* k = t ? t->clip (id) : nullptr;
  if (! k || std::ranges::any_of (t->clips, [&] (const Clip& x) { return x.id != id && x.start >= k->end() - .001 && x.start < k->start + 2 * k->length - .001; })) return false;
  auto& c = *s.edit (track)->clip (id);
  Notes list;
  for (const auto& n : *c.notes) if (n.t < c.offset + c.length - NEAR) list.push_back (n);
  for (auto n : *c.notes) if (n.t >= c.offset - NEAR && n.t < c.offset + c.length - NEAR) { n.t += c.length; list.push_back (std::move (n)); }
  std::ranges::stable_sort (list, {}, &Note::t);
  c.notes = std::move (list);
  c.length *= 2;
  return true;
}

// ---------- what of the song is on show
Window windowOf (const Song& s, const Track& t, const Clip& clip, int grid, double spot, int had, int before, double wide) {
  const auto m = s.bars();
  const double length = s.beat() / grid;
  const auto bar = [&] (double x) { return m.where (x + 1e-4).bar; };
  const auto last = [&] (const Clip& k) { return bar (std::max (k.start, k.end() - .003)); };
  std::vector<const Clip*> list;
  for (const auto& k : t.clips) if (! k.sound && k.id != clip.id) list.push_back (&k);
  std::ranges::stable_sort (list, {}, [] (const Clip* k) { return k->start; });
  list.insert (list.begin(), &clip);
  int lead = bar (clip.start), stop = last (clip);
  for (const auto* k : list) { lead = std::min (lead, bar (k->start)); stop = std::max (stop, last (*k)); }
  const int most = stop - lead + 1, to = last (clip), at = bar (std::clamp (spot, clip.start, std::max (clip.start, clip.end() - .003)));
  const auto span = [&] (int b, int n) { return std::max (1, (int) std::lround ((m.timeOf (b + n) - m.timeOf (b)) / length)); };
  Window w;
  w.from = bar (clip.start); w.many = 8;
  while (w.many > 1 && ((wide - HEADS) / span (at, w.many) < LEAST || (w.many > 2 && w.many / 2 >= most))) w.many /= 2;
  const int many = w.many;
  w.paged = to - w.from + 1 > many;
  const auto seen = [&] (int b) { return at >= b && at < b + many && (w.paged || (w.from >= b && to < b + many)); };
  w.first = had;
  if (had < 0 || many != before || ! seen (had)) { // pages count from the first block, so that a song turns evenly
    const int page = lead + (w.from - lead) / many * many;
    w.first = w.paged ? w.from + (at - w.from) / many * many : seen (page) ? page : w.from;
  }
  w.start = m.timeOf (w.first); w.end = m.timeOf (w.first + many);
  w.columns.resize ((size_t) span (w.first, many));
  for (const auto* k : list) {
    const int count = std::max (1, (int) std::lround (k->length / length)), off = (int) std::lround ((k->start - w.start) / length);
    for (int i = std::max (0, -off); i < count && i + off < (int) w.columns.size(); i++) if (auto& c = w.columns[(size_t) (i + off)]; ! c.clip) c = { k, i };
  }
  for (int i = 0; i < many; i++) w.bars.push_back ((int) std::lround ((m.timeOf (w.first + i) - w.start) / length));
  w.pages = w.paged ? (to - w.from + many) / many : 1;
  return w;
}
Clip between (const Song& s, const Track& t, double time, int grid) {
  double start = s.bars().where (time + 1e-4).start, next = 1e300;
  for (const auto& k : t.clips) { if (k.end() <= time + s.beat() / grid / 2) start = std::max (start, k.end()); if (k.start > time) next = std::min (next, k.start); }
  auto k = fresh (s, t, start);
  k.length = std::min (k.length, next - start);
  return k;
}

} // namespace daw::edit::drums
