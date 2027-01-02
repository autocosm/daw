#include "Learn.h"
#include "../engine/Render.h"
#include "../engine/effects/Bleed.h"
#include "Routes.h"

#include <cmath>
#include <set>

namespace daw::edit {

namespace {
  constexpr double LONGEST = 120, SHORTEST = .5; // seconds
  const std::string NOWHERE = "nowhere";
  std::string text (const Json& x, const char* key) { if (! x.is_object()) return {}; const auto it = x.find (key); return it != x.end() && it->is_string() ? it->get<std::string>() : std::string(); }
  void forget (std::vector<Fx>& list) { for (auto& e : list) if (e.type == "debleed" && e.data->is_object() && e.data->contains ("learned")) e.data.edit().erase ("learned"); }
  void forget (Track& t) { forget (t.effects); for (auto& [drum, list] : t.kit) forget (list); t.strip.mute = t.strip.solo = false; }
  std::vector<std::string> heard (const std::vector<Fx>& list) {
    std::vector<std::string> out;
    for (const auto& e : list) { Json d = *e.data; if (! d.is_object()) d = Json::object(); d["id"] = e.id; d["type"] = e.type; d["on"] = e.on; for (const auto& k : Effect::from (d).keys()) if (! k.empty()) out.push_back (k); }
    return out;
  }
  /* A track by itself: without its way out, and without the drums that play elsewhere. */
  void single (Track& t, bool& elsewhere) {
    t.to.clear(); t.sends.clear();
    if (t.lanes->is_array()) { auto keep = Json::array(); for (const auto& l : *t.lanes) if (const auto id = text (l, "id"); id.starts_with ("snd.") || id.starts_with ("fx.")) keep.push_back (l); t.lanes = keep.empty() ? Json() : keep; }
    for (auto& [type, s] : t.sources) if (type == "drums" && s->is_object() && s->contains ("pads") && (*s)["pads"].is_array()) for (auto& p : s.edit()["pads"]) if (p.is_object()) {
      const bool away = ! text (p, "out").empty();
      p["out"] = away ? NOWHERE : ""; p["sends"] = Json::array(); elsewhere = elsewhere || away;
    }
  }
}

Lesson::Lesson (const Song& s, const std::string& strip, const std::string& id, const Pool& pool, double r) : effect (id), rate (r) {
  const auto* e = effectOf (s, strip, id);
  const auto host = Place (strip).track, other = Place (e ? text (*e->data, "key") : std::string()).track;
  std::set<std::string> cast { host, other };
  std::vector<std::string> left { host, other };
  bool alone = true;
  while (! left.empty()) {
    const auto x = left.back(); left.pop_back();
    const auto* t = s.track (x);
    if (! t) { alone = alone && ! x.empty() && ! s.strip (x); if (x == host || x == other) alone = false; continue; } // what is gone is heard by nobody, and a bus or the master needs all that plays into it
    auto all = heard (t->effects);
    for (const auto& [drum, list] : t->kit) { const auto more = heard (list); all.insert (all.end(), more.begin(), more.end()); }
    for (const auto& k : all) if (const auto it = Place (k).track; cast.insert (it).second) left.push_back (it);
  }
  song.bpm = s.bpm; song.meter = s.meter; song.volume = 1;
  if (alone) {
    bool elsewhere = false;
    for (const auto& t : s.tracks) if (cast.contains (t->id)) { song.tracks.push_back (t); auto& x = song.tracks.back().edit(); forget (x); single (x, elsewhere); }
    if (elsewhere) { Track b; b.id = b.name = NOWHERE; b.bus = true; b.strip = stripOf (Json::object()); song.buses.push_back (std::move (b)); }
  } else {
    song = s;
    for (auto* list : { &song.tracks, &song.buses }) for (auto& t : *list) forget (t.edit());
    forget (song.effects);
  }

  const double end = s.end();
  if (s.loop.on && s.loop.has()) { from = s.loop.start; to = s.loop.end; }
  else {
    std::vector<std::pair<double, double>> spans;
    for (const auto& x : { host, other }) if (spans.empty()) if (const auto* t = s.track (x)) {
      for (const auto& k : t->clips) if (! k.mute) spans.emplace_back (k.start, k.end());
      if (t->isFrozen()) for (const auto& k : *t->frozen) if (k.is_object() && ! k.value ("mute", false)) spans.emplace_back (k.value ("start", 0.), k.value ("start", 0.) + k.value ("length", 0.));
    }
    double first = end, last = 0;
    for (const auto& [a, b] : spans) { first = std::min (first, a); last = std::max (last, b); }
    from = std::max (0., first);
    last = std::max (from, last);
    to = last > 0 ? last : end;
  }
  to = std::min (to, from + LONGEST);
  for (const auto& x : soundsOf (song)) if (auto o = pool.opener (x)) openers[x] = std::move (o);
}

std::optional<Json> Lesson::run (const std::function<bool (double)>& progress) const {
  if (! (to - from > SHORTEST)) return {};
  SoundMap sounds;
  for (const auto& [id, open] : openers) { try { if (auto source = open()) sounds[id] = std::make_shared<Sound> (atRate (std::move (source), rate)); } catch (const std::exception&) {} }
  RenderOptions o;
  o.rate = rate; o.from = from; o.to = to; o.probe = effect; o.threads = beside ? 1 : 0;
  o.progress = [&] (double x) { return progress (x * .5); };
  fx::TwoSides own, other;
  render (Project::from (song.json()), sounds, o, [&] (int part, const float* l, const float* r, int n) { auto& x = part ? other : own; x.l.insert (x.l.end(), l, l + n); x.r.insert (x.r.end(), r, r + n); });
  sounds.clear();
  return fx::learnBleed (own, other, rate, [&] (double x) { return progress (.5 + x * .5); });
}

bool hasLearned (const Fx& e) { return e.type == "debleed" && e.data->is_object() && fx::Bleed::of (*e.data).has_value(); }

// ---------- in the background
std::optional<double> Learner::making (std::string_view id) const { return run && run->id == id ? std::optional (run->part.load()) : std::nullopt; }
void Learner::stop() { if (! run) return; run->ends = true; run.reset(); if (changed) changed(); }
bool Learner::holds() const {
  if (desk.song().id != run->song) return false;
  const auto* e = effectOf (desk.song(), run->strip, run->id);
  return e && text (*e->data, "key") == run->key;
}
void Learner::press (const std::string& strip, const std::string& id) {
  if (run && run->id == id) stop(); else begin (strip, id);
}
void Learner::begin (const std::string& strip, const std::string& id) {
  if (run) stop();
  const auto& s = desk.song();
  const auto* e = effectOf (s, strip, id);
  if (! e || e->type != "debleed") return;
  const auto key = text (*e->data, "key");
  if (key.empty() || ! s.has (key)) { if (desk.say) desk.say ("Choose the other microphone first."); return; }
  const auto mine = run = std::make_shared<Run>();
  run->song = s.id; run->strip = strip; run->id = id; run->key = key; run->loop = s.loop.on && s.loop.has();
  auto lesson = std::make_shared<Lesson> (s, strip, id, desk.pool, desk.cardRate());
  lesson->beside = desk.player.playing();
  if (changed) changed();
  worker.add ([this, mine, lesson]() -> Worker::After {
    std::optional<Json> got;
    bool failed = false;
    try { if (! mine->ends) got = lesson->run ([&] (double p) { mine->part = p; return ! mine->ends && ! worker.ending(); }); } catch (const std::exception&) { failed = true; }
    return [this, mine, got, failed] {
      if (mine != run || ! holds()) return;
      const auto title = desk.song().stripName (mine->key);
      std::string said;
      if (failed) said = "That did not work. Press Learn to try again.";
      else if (! got) said = mine->loop ? "There is nothing to learn from in the loop. Move it to where both tracks play, or turn it off." : "There is nothing to learn from: the two tracks have too little sound at the same time.";
      else {
        desk.change ([&] (Song& x) { if (auto* fx = effectOf (x, mine->strip, mine->id)) fx->data.edit()["learned"] = *got; });
        const auto n = [&] (const char* k) { const auto it = got->find (k); return it != got->end() && it->is_number() ? it->get<double>() : 0.; };
        said = n ("clean") < 1.5 ? "Learned from " + title + ", but there was hardly a moment with only the bleed. Check that the sound you want stays whole, or loop a passage with a pause and learn again."
          : n ("high") > 0 ? "Learned from " + title + ". Where only the bleed plays, Cancel takes out " + std::to_string (std::lround (n ("fall"))) + " dB."
          : "Learned from " + title + ". Its sound arrives here a different way every time, so Cancel can\u2019t help and Duck does the work.";
      }
      run.reset();
      if (desk.say) desk.say (said);
      if (changed) changed();
    };
  });
}
void Learner::tick() {
  if (run && ! holds()) stop();
  worker.tick();
}

} // namespace daw::edit
