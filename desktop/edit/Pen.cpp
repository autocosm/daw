#include "Pen.h"
#include "Routes.h"

#include <algorithm>

namespace daw::edit {

using namespace moving;

namespace {
  constexpr double REST = .12, STEP = .02;  // seconds without a change that count as holding still, and between the last of them and the next change
  constexpr juce::uint32 PAUSE = 500;       // milliseconds after which a knob that is turned without a mouse button counts as let go
  std::string text (const Json& o, const char* key) { if (! o.is_object()) return {}; const auto it = o.find (key); return it != o.end() && it->is_string() ? it->get<std::string>() : std::string(); }
  const Json& in (const Json& o, const char* key) { static const Json none = Json::object(); if (! o.is_object()) return none; const auto it = o.find (key); return it != o.end() ? *it : none; }
  bool preset (const Json& was, const Json& now) { const auto x = text (now, "preset"); return ! x.empty() && x != text (was, "preset"); }
  /* The names whose plain values differ. */
  void differ (const Json& a, const Json& b, const std::function<void (const std::string&)>& found) {
    if (! b.is_object()) return;
    for (const auto& [k, v] : b.items()) if (v.is_primitive()) if (const auto it = a.is_object() ? a.find (k) : a.end(); ! a.is_object() || it == a.end() || *it != v) found (k);
  }
}

std::vector<Changed> changedIn (const Song& before, const Song& now) {
  std::vector<Changed> out;
  const auto found = [&] (const std::string& strip, const std::string& id) {
    const auto [owner, lane] = laneFor (strip, id);
    if (std::ranges::any_of (out, [&] (const auto& x) { return x.owner == owner && x.id == lane; })) return;
    const auto was = read (before, owner, lane);
    if (! was.is_null() && was != read (now, owner, lane)) out.push_back ({ owner, lane, was });
  };
  const auto chain = [&] (const std::string& strip, const std::vector<Fx>& a, const std::vector<Fx>& b) {
    for (const auto& e : b) {
      const auto had = std::ranges::find (a, e.id, &Fx::id);
      if (had == a.end() || *had == e) continue;
      const auto begins = "fx." + e.id + ".";
      if (had->on != e.on) found (strip, begins + "on");
      if (had->data.same (e.data) || preset (*had->data, *e.data)) continue;
      if (e.type != "eq") { differ (in (*had->data, "params"), in (*e.data, "params"), [&] (const auto& k) { found (strip, begins + k); }); continue; }
      found (strip, begins + "gain");
      const auto& x = in (*had->data, "bands"); const auto& y = in (*e.data, "bands");
      if (x.is_array() && y.is_array()) for (size_t i = 0; i < std::min (x.size(), y.size()); i++) if (text (x[i], "place") == text (y[i], "place")) differ (x[i], y[i], [&] (const auto& k) { found (strip, begins + "b" + std::to_string (i) + "." + k); });
    }
  };
  if (before.volume != now.volume) found ({}, "volume");
  chain ({}, before.effects, now.effects);
  for (const auto& [a, b] : { std::pair { &before.tracks, &now.tracks }, { &before.buses, &now.buses } }) for (size_t i = 0; i < b->size(); i++) {
    const auto& t = (*b)[i];
    const Track* had = i < a->size() && (*a)[i]->id == t->id ? (*a)[i].get() : before.strip (t->id);
    if (! had || had == t.get()) continue;
    if (! (had->strip == t->strip) && had->strip.stereo == t->strip.stereo && had->strip.split == t->strip.split) for (const char* k : { "volume", "pan", "left", "right", "trimL", "trimR" }) if (t->strip.stereo ? std::string_view (k) != "pan" : k[0] == 'v' || k[0] == 'p') found (t->id, k);
    for (const auto& x : t->sends) if (const auto* y = sendOf (*had, x.to); y && y->level != x.level) found (t->id, "send." + x.to);
    chain (t->id, had->effects, t->effects);
    for (const auto& [drum, list] : t->kit) if (const auto it = had->kit.find (drum); it != had->kit.end()) chain (t->id + "/" + drum, it->second, list);
    const auto *x = had->source (t->type), *y = t->source (t->type);
    if (had->type != t->type || ! x || ! y || x == y || *x == *y || preset (*x, *y)) continue;
    const auto begins = "snd." + t->type + ".";
    differ (in (*x, "params"), in (*y, "params"), [&] (const auto& k) { found (t->id, begins + k); });
    for (const char* list : { "parts", "pads" }) if (const auto& now_ = in (*y, list); now_.is_array()) for (const auto& p : now_) for (const auto& q : in (*x, list)) if (const auto id = text (p, "id"); ! id.empty() && text (q, "id") == id && p != q) {
      const auto mine = begins + id + ".";
      if (list[2] == 'r') { if (! preset (q, p)) differ (in (q, "params"), in (p, "params"), [&] (const auto& k) { found (t->id, mine + k); }); continue; }
      if (text (p, "kind") != text (q, "kind")) continue;
      differ (q, p, [&] (const auto& k) { found (t->id, mine + k); });
      for (const char* part : { "synth", "file" }) if (p.contains (part) && ! preset (in (q, part), in (p, part))) differ (in (q, part), in (p, part), [&] (const auto& k) { found (t->id, mine + part + "." + k); });
      if (p.contains ("synth") && ! preset (in (q, "synth"), in (p, "synth"))) differ (in (in (q, "synth"), "params"), in (in (p, "synth"), "params"), [&] (const auto& k) { found (t->id, mine + "synth." + k); });
      if (const auto& sends = in (p, "sends"); sends.is_array()) for (const auto& d : sends) found (t->id, mine + "send." + text (d, "to"));
    }
  }
  return out;
}

Pen::Pen (Desk& d) : desk (d) {
  when = [this] (int64_t at) { return desk.player.heard (at, late); };
  ticks = [] { return juce::Time::getHighResolutionTicks(); };
  clock = [] { return juce::Time::getMillisecondCounter(); };
  desk.jumps[this] = [this] { finish(); };
  desk.edits = [this] (const Song& before, bool step) { edited (before, step); };
  desk.midway = [this] { return ! all.empty(); };
  desk.settled = [this] { finish(); };
}
Pen::~Pen() { desk.jumps.erase (this); desk.edits = nullptr; desk.midway = nullptr; desk.settled = nullptr; }

/* The sound card is late, so that shortly after a loop has begun again its end is still heard. */
double Pen::time() const {
  const auto x = running() ? when (ticks()) : std::nullopt;
  double t = x.value_or (desk.player.position());
  if (const auto& l = desk.song().loop; x && l.on && l.has()) {
    const double len = l.end - l.start;
    if (t >= l.end && far && *far < l.end) t -= len;
    if (t < l.start && far && *far >= l.start) t += len;
  }
  return std::max (0., t);
}

void Pen::write (bool yes) { if (on == yes) return; finish(); on = yes; }

bool Pen::could (const std::string& strip, const std::string& id) const {
  const auto [owner, lane] = laneFor (strip, id);
  const auto p = pointsOf (desk.song(), owner, lane);
  return p.empty() || (on && running()) || std::ranges::all_of (p, [&] (const auto& q) { return q.second == p.front().second; });
}
bool Pen::may (const std::string& strip, const std::string& id) {
  const auto [owner, lane] = laneFor (strip, id);
  auto old = pointsOf (desk.song(), owner, lane);
  if (old.empty()) return true;
  auto spec = specOf (desk.song(), owner, lane);
  if (! spec || ! could (strip, id)) return false;
  const bool write = on && running();
  const double t = time();
  const int number = write ? (pass ? pass : pass = ++count) : ++count;
  const auto v = at (*spec, old, t);
  const Song before = desk.song();
  desk.gather (number, before, false);
  deaf = true;
  desk.turn ([&, o = owner, l = lane] (Song& s) { put (s, o, l, {}); moving::write (s, o, l, v); });
  deaf = false;
  all.push_back ({ owner, lane, std::move (*spec), write, false, { { t, v } }, std::move (old), clock(), number });
  return true;
}

void Pen::edited (const Song& before, bool step) {
  if (deaf) return;
  const auto list = changedIn (before, desk.song());
  if (list.empty()) return;
  const bool write = on && running();
  const double t = time();
  for (const auto& x : list) {
    auto it = std::ranges::find_if (all, [&] (const auto& h) { return h.owner == x.owner && h.id == x.id; });
    if (it == all.end()) {
      auto spec = specOf (desk.song(), x.owner, x.id);
      if (! spec) continue;
      turned = { x.owner, x.id };
      if (! write || ! pointsOf (desk.song(), x.owner, x.id).empty()) continue;
      if (! pass) pass = ++count;
      all.push_back ({ x.owner, x.id, std::move (*spec), true, false, { { t, x.was } }, {}, 0, pass });
      it = all.end() - 1;
    }
    turned = { x.owner, x.id };
    it->at = clock();
    desk.gather (it->number, before, step);
    step = false;
    if (! it->write) continue;
    const auto v = read (desk.song(), x.owner, x.id);
    auto& p = it->played;
    if (! it->spec.hold() && t - p.back().first > REST) p.emplace_back (t - STEP, p.back().second);
    if (p.back().first >= t && p.size() > 1) p.back().second = v; else p.emplace_back (t, v);
  }
}

void Pen::release (Hold h, double end) {
  if (! specOf (desk.song(), h.owner, h.id)) return;
  auto points = h.old;
  if (h.write) points = recorded (h.spec, h.old, h.played, end, h.held);
  else for (const auto v = read (desk.song(), h.owner, h.id); auto& p : points) p.second = v;
  if (points.empty()) return;
  const Song before = desk.song();
  deaf = true;
  desk.gather (h.number, before, false);
  desk.turn ([&] (Song& s) { put (s, h.owner, h.id, points); });
  deaf = false;
  desk.ungather (h.number);
}

void Pen::tick (bool button) {
  const bool up = down && ! button;
  down = button;
  if (! running()) {
    far.reset();
    if (std::ranges::any_of (all, &Hold::write)) { finish(); return; }
  } else if (on) {
    const double t = time();
    const auto& l = desk.song().loop;
    if (far && l.on && l.has() && t < *far - (l.end - l.start) / 2) { // round again with this in somebody's hand
      far = t;
      auto had = std::exchange (all, {});
      for (auto& h : had) {
        if (! h.write) { all.push_back (std::move (h)); continue; }
        const auto v = h.played.back().second;
        release (h, l.end);
        auto next = h;
        next.old = pointsOf (desk.song(), h.owner, h.id);
        next.played = { { l.start, v } }; next.held = true;
        deaf = true;
        desk.turn ([&] (Song& s) { put (s, h.owner, h.id, {}); moving::write (s, h.owner, h.id, v); });
        deaf = false;
        all.push_back (std::move (next));
      }
    } else if (! far || t > *far) far = t;
  }
  if (desk.holding()) return;
  const auto now = clock();
  for (size_t i = 0; i < all.size(); ) if (up || (! down && now - all[i].at > PAUSE)) { auto h = std::move (all[i]); all.erase (all.begin() + (std::ptrdiff_t) i); release (std::move (h), time()); } else i++;
}

void Pen::finish() {
  const double t = time();
  while (! all.empty()) { auto h = std::move (all.back()); all.pop_back(); release (std::move (h), t); }
  pass = 0; far.reset();
}

} // namespace daw::edit
