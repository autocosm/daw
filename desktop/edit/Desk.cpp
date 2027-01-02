#include "Desk.h"
#include "Routes.h"
#include "../engine/Names.h"

#include <algorithm>

namespace daw::edit {

namespace {
  constexpr juce::uint32 GRAINS = 45;  // milliseconds between two short sounds while the playhead is dragged
  constexpr juce::uint32 PAUSE = 800;   // milliseconds after which the next turn of an effect's knob is another step
  constexpr juce::uint32 QUIET = 1000;  // milliseconds after an edit until it is kept for a rescue
  constexpr juce::uint32 PROVEN = 3000; // and after opening a project, until it is sure that it does no harm
  juce::String str (const std::string& s) { return juce::String::fromUTF8 (s.data(), (int) s.size()); }
  std::string file_ (const juce::File& f) { return f.getFileName().toStdString(); }

  std::string lostSounds (const std::vector<std::string>& names) {
    if (names.empty()) return {};
    if (names.size() == 1) return " " + names[0] + " is missing.";
    std::string list;
    const size_t many = std::min<size_t> (4, names.size());
    for (size_t i = 0; i < many; i++) list += (i == 0 ? "" : i + 1 == names.size() ? (names.size() > 2 ? ", and " : " and ") : ", ") + names[i];
    return " " + std::to_string (names.size()) + " sounds are missing: " + list + (names.size() > many ? " and more." : ".");
  }
  /* What cannot be turned while it plays, and nothing that is not heard. */
  Song bareOf (Song s) {
    s.name.clear(); s.volume = 1; s.loop = {}; s.dyed = s.dyedBuses = 0; s.more = {};
    for (auto* list : { &s.tracks, &s.buses }) for (auto& shared : *list) {
      const auto& t = *shared;
      Track x;
      x.id = t.id; x.to = t.to; x.type = t.type; x.bus = t.bus; x.fx = t.fx; x.clips = t.clips; x.effects = t.effects; x.kit = t.kit; x.sends = t.sends; x.frozen = t.frozen; x.lanes = t.lanes;
      for (auto& k : x.clips) k.name.clear();
      for (auto& d : x.sends) d.level = 0;
      if (t.isFrozen()) x.kit.clear();
      else for (const auto& d : t.sources) if (d.first == t.type) {
        x.sources.push_back (d);
        if (d.second->contains ("now")) x.sources.back().second.edit().erase ("now");
        if (t.type == "drums" && d.second->contains ("pads")) for (auto& p : x.sources.back().second.edit()["pads"]) if (p.is_object()) for (const char* looks : { "name", "color", "hue" }) p.erase (looks);
        if (t.type == "drums" && d.second->contains ("pads")) { auto& pads = x.sources.back().second.edit()["pads"]; std::sort (pads.begin(), pads.end(), [] (const Json& a, const Json& b) { return a.is_object() && b.is_object() && a.value ("id", std::string()) < b.value ("id", std::string()); }); } // and so is theirs
      }
      shared = Shared<Track> (std::move (x));
    }
    for (auto* list : { &s.tracks, &s.buses }) std::ranges::sort (*list, {}, [] (const auto& t) { return t->id; }); // the order is only for the eye
    return s;
  }
  /* Whether two such songs differ only by what is a knob of an effect or an instrument. */
  struct Knobs { std::vector<Turned> effects; bool instruments = false; };
  std::optional<Knobs> knobsOf (const Song& was, Song now) {
    Knobs out;
    const auto chain = [&] (const std::string& id, const std::vector<Fx>& a, std::vector<Fx>& b) {
      for (size_t i = 0; i < std::min (a.size(), b.size()); i++) if (a[i].id == b[i].id && a[i].type == b[i].type && ! (a[i] == b[i])) {
        Json d = *b[i].data;
        d["id"] = b[i].id; d["type"] = b[i].type; d["on"] = b[i].on;
        out.effects.push_back ({ id, Effect::from (d) });
        b[i] = a[i];
      }
    };
    chain ({}, was.effects, now.effects);
    for (const auto& [a, b] : { std::pair { &was.tracks, &now.tracks }, { &was.buses, &now.buses } }) for (size_t i = 0; i < std::min (a->size(), b->size()); i++) {
      const auto& x = *(*a)[i];
      if (x == *(*b)[i]) continue;
      auto& y = (*b)[i].edit();
      if (x.id != y.id) return {};
      chain (y.id, x.effects, y.effects);
      for (auto& [drum, list] : y.kit) if (const auto had = x.kit.find (drum); had != x.kit.end()) chain (y.id + "/" + drum, had->second, list);
      if (x.type == "drums" && y.type == "drums" && x.drums().size() == y.drums().size() && x.sources.size() == 1 && y.sources.size() == 1 && ! (x.sources == y.sources)) { // the strips of single drums
        std::vector<Turned> turned;
        Json next = *y.sources[0].second;
        for (size_t k = 0; k < x.drums().size(); k++) {
          const auto& had = x.drums()[k];
          auto& pad = next["pads"][k];
          if (! had.is_object() || ! pad.is_object() || had.value ("id", Json()) != pad.value ("id", Json())) continue;
          const auto at = [] (const Json& p, const char* key) { const auto it = p.find (key); return it != p.end() && it->is_number() ? it->get<double>() : 0.; };
          const std::pair now_ { at (pad, "volume"), at (pad, "pan") };
          if (now_ == std::pair { at (had, "volume"), at (had, "pan") }) continue;
          turned.push_back ({ y.id + "/" + pad.value ("id", std::string()), {}, now_ });
          for (const char* key : { "volume", "pan" }) if (had.contains (key)) pad[key] = had[key]; else pad.erase (key);
        }
        if (next == *x.sources[0].second) { y.sources = x.sources; out.effects.insert (out.effects.end(), turned.begin(), turned.end()); }
      }
      if (x.type == y.type && x.sources != y.sources) { out.instruments = true; y.sources = x.sources; }
    }
    return now == was ? std::optional (std::move (out)) : std::nullopt;
  }
}

Levels levelsOf (const Song& s) {
  Levels out;
  out.master = s.volume;
  for (const auto* list : { &s.tracks, &s.buses }) for (const auto& t : *list) {
    Levels::One one { t->id, t->strip, {} };
    for (const auto& x : t->sends) one.sends.emplace_back (x.to, x.level);
    out.strips.push_back (std::move (one));
  }
  return out;
}

Desk::Desk (Player& p, const juce::File& data) : player (p), pool (data.getChildFile ("Unpacked")), rescue (data.getChildFile ("Autosave")) { links[now.id] = { {}, now, false }; }
Desk::~Desk() { worker.finish(); }

// ---------- the song
void Desk::edited() { tidy(); lastEdit = juce::Time::getMillisecondCounter(); kept = false; if (! held) { pool.want (soundsOf (now)); sync(); } notify(); }

bool Desk::change (const Edit& f) { return change ({}, f); }
bool Desk::change (const std::function<void (Step&)>& about, const Edit& f) {
  if (held) end();
  turned.key.clear();
  const Song before = now;
  f (now);
  if (now == before) return false;
  auto& s = history.mark (before);
  if (about) about (s);
  for (const auto& t : now.tracks) if (t->type == "drums") if (const auto* had = before.track (t->id); had && had != t.get() && had->drums() != t->drums()) s.sounds.push_back (t->id); // names, places and ways of single drums are kept with their sounds
  edited();
  if (edits) edits (before, true);
  return true;
}
void Desk::leave() { const auto all = jumps; for (const auto& [_, f] : all) f(); }
void Desk::gather (int number, const Song& before, bool step) {
  auto* l = history.last();
  if (! step) { if (! l || l->gathered != number) history.mark (before).gathered = number; return; }
  if (auto* b = history.beforeLast(); b && b->gathered == number) {
    for (const auto list : { &Step::levels, &Step::placed, &Step::sounds }) for (const auto& x : l->*list) if (! std::ranges::count (b->*list, x)) (b->*list).push_back (x);
    history.forget();
  } else if (l) l->gathered = number;
}
void Desk::ungather (int number) { if (const auto* l = history.last(); l && l->gathered == number && l->song == now) history.forget(); }
void Desk::adjust (const std::string& key, const Edit& f) { adjust (key, {}, f); }
void Desk::adjust (const std::string& key, const std::function<void (Step&)>& about, const Edit& f, bool whole) {
  const auto at = juce::Time::getMillisecondCounter();
  if (key == turned.key && (whole || at - turned.at < PAUSE)) { if (auto* s = history.last(); about && s) about (*s); turn (f); }
  else if (! change (about, f)) return;
  turned = { key, at };
}
void Desk::turn (const Edit& f) { const Song before = now; f (now); if (now == before) return; edited(); if (edits) edits (before, false); }

void Desk::begin (const std::function<void (Step&)>& about) { if (held) end(); turned.key.clear(); held = Hold { now, now, false, about }; }
void Desk::keep (const Edit& f) {
  if (! held) begin();
  Song next = held->from;
  f (next);
  if (next == now) return;
  if (! held->step) { auto& s = history.mark (held->first); if (held->about) held->about (s); held->step = true; }
  now = std::move (next);
  edited();
}
void Desk::settle (const Edit& f) { keep (f); held->from = now; }
void Desk::end() {
  if (! held) return;
  const bool some = held->step;
  if (some && now == held->first) history.forget();
  held.reset();
  if (some) edited();
  notify();
}
void Desk::giveUp() {
  if (! held) return;
  now = held->first;
  end();
}

void Desk::step (bool back) {
  leave();
  if (held) end();
  turned.key.clear();
  const auto id = now.id;
  const auto bpm = now.bpm;
  if (! (back ? history.undo (now) : history.redo (now))) return;
  tidy();
  if (now.id != id) {
    player.stop();
    pool.want (soundsOf (now));
    sync (0);
    if (say) say ("This is " + now.name + " again.");
  } else {
    pool.want (soundsOf (now)); // a block that is back may bring a sound that was never read
    sync (now.bpm != bpm ? std::optional (player.position() * bpm / now.bpm) : std::nullopt);
  }
  lastEdit = juce::Time::getMillisecondCounter(); kept = false;
  notify();
}
void Desk::undo() { step (true); }
void Desk::redo() { step (false); }

void Desk::show (const std::string& id) {
  if (! now.has (id)) return;
  const Place at (id);
  if (! at.drum.empty()) turn ([&] (Song& s) { for (auto& [type, d] : s.edit (at.track)->sources) if (type == "drums" && (! d->contains ("now") || (*d)["now"] != at.drum)) d.edit()["now"] = at.drum; });
  if (at.track == shown && at.drum == pad) return;
  shown = at.track; pad = at.drum;
  notify();
}
void Desk::mark (const std::string& id, bool add, bool range) {
  std::vector<std::string> all;
  for (const auto* list : { &now.tracks, &now.buses }) for (const auto& t : *list) {
    all.push_back (t->id);
    if (unfolded (*t)) for (const auto& p : t->drums()) all.push_back (t->id + "/" + p.value ("id", std::string()));
  }
  const auto from = std::ranges::find (all, anchor), to = std::ranges::find (all, id);
  if (range && from != all.end() && to != all.end()) marks.assign (std::min (from, to), std::max (from, to) + 1);
  else {
    anchor = id;
    if (! add) marks = id.empty() ? std::vector<std::string>() : std::vector { id };
    else if (std::erase (marks, id) == 0) marks.push_back (id);
  }
  if (! marks.empty()) picks.clear();
  if (! id.empty()) show (id);
  notify();
}
void Desk::pick (std::vector<std::string> ids) {
  if (ids.empty() && picks.empty()) return;
  if (! ids.empty()) part.reset();
  picks = std::move (ids);
  if (! picks.empty()) { marks.clear(); if (const auto f = now.find (picks.back()); f) { shown = f->track->id; pad.clear(); } }
  notify();
}
void Desk::setArea (std::optional<Area> a) {
  if (a == part) return;
  if (a) { picks.clear(); marks.clear(); }
  part = std::move (a);
  notify();
}
const Track* Desk::at (const std::string& id) const {
  const Place place (id);
  if (place.drum.empty()) return now.strip (id);
  const auto host = std::ranges::find (now.tracks, place.track, [] (const auto& t) -> const std::string& { return t->id; });
  if (host == now.tracks.end() || ! (*host)->drum (place.drum)) return nullptr;
  const auto it = single.find (id);
  if (it == single.end()) return &single.emplace (id, std::pair { *host, drumStrip (**host, place.drum) }).first->second.second;
  if (! it->second.first.same (*host)) it->second = { *host, drumStrip (**host, place.drum) };
  return &it->second.second;
}
bool Desk::audible (const std::string& strip) const {
  const Place at (strip);
  if (! at.drum.empty()) if (const auto* t = now.track (at.track)) if (const auto* mine = t->drum (at.drum)) {
    const auto is = [] (const Json& p, const char* key) { const auto it = p.find (key); return it != p.end() && it->is_boolean() && it->get<bool>(); };
    const bool any = std::ranges::any_of (t->drums(), [&] (const auto& p) { return is (p, "solo"); });
    if (! (any ? is (*mine, "solo") : ! is (*mine, "mute"))) return false;
  }
  const auto& id = at.track;
  if (! silent) {
    silent.emplace();
    const auto quiet = [] (const auto& t) { return t->strip.mute || t->strip.solo; };
    if (std::ranges::any_of (now.tracks, quiet) || std::ranges::any_of (now.buses, quiet)) {
      Song s = now;
      for (auto& t : s.tracks) { t.edit().clips.clear(); t.edit().effects.clear(); }
      const auto p = Project::from (s.json());
      const Gates gates (p);
      for (size_t i = 0; i < p.channels.size(); i++) if (! gates.channels[i].wanted) silent->insert (p.channels[i].id);
    }
  }
  return ! silent->contains (id);
}
/* What is chosen may be gone after an edit. */
void Desk::tidy() {
  silent.reset();
  std::erase_if (single, [&] (const auto& x) { return ! now.has (x.first); });
  std::erase_if (marks, [&] (const auto& id) { return ! now.has (id); });
  if (! picks.empty()) { std::set<std::string_view> all; for (const auto& t : now.tracks) for (const auto& k : t->clips) all.insert (k.id); std::erase_if (picks, [&] (const auto& id) { return ! all.contains (id); }); }
  if (part) { std::erase_if (part->ids, [&] (const auto& id) { return ! now.track (id); }); if (part->ids.empty()) part.reset(); }
  if (! now.strip (shown)) { shown = now.tracks.empty() ? std::string() : now.tracks.front()->id; pad.clear(); }
  if (! pad.empty() && ! now.has (strip())) pad.clear();
}

// ---------- the player
void Desk::card (double r) { rate = r; pool.setRate (r); sent.reset(); pool.want (soundsOf (now)); player.setMetronome (metronome); sync (0); notify(); }

/* Hands the song to the player, and no more of it than has to be. */
void Desk::sync (std::optional<double> at) {
  if (rate <= 0) return;
  Song all = now;
  if (also) also (all);
  if (! ear.part.empty()) if (auto* e = effectOf (all, ear.strip, ear.effect)) e->data.edit()["listen"] = ear.part;
  if (now.loop.has()) player.setRange (now.loop.start, now.loop.end);
  player.setLoop (now.loop.on && now.loop.has());
  auto next = bareOf (all);
  const auto maker = [song = all] { return std::make_shared<const Project> (Project::from (song.json())); };
  const auto knobs = sent && ! at && ! reading ? knobsOf (*bare, next) : std::nullopt;
  if (knobs && (! knobs->instruments || soundsOf (*sent) == soundsOf (now))) {
    bool levels = sent->volume != now.volume;
    const auto differ = [&] (const auto& a, const auto& b) { for (size_t i = 0; i < a.size(); i++) if (! a[i].same (b[i])) return true; return false; };
    levels = levels || differ (sent->tracks, now.tracks) || differ (sent->buses, now.buses);
    sent = now;
    if (! levels || player.steer (levelsOf (now))) {
      if (! knobs->effects.empty()) player.tweak (knobs->effects, maker);
      if (knobs->instruments) player.refresh (maker);
      if (! knobs->effects.empty() || knobs->instruments) bare = std::move (next);
      return;
    }
  }
  player.open (maker, all.end(), pool.sounds (now), at);
  sent = now; bare = std::move (next); reading = false;
}

void Desk::listen (const std::string& strip, const std::string& effect, const std::string& what) {
  if (ear.strip == strip && ear.effect == effect && ear.part == what) return;
  ear = { strip, effect, what };
  sync();
}
void Desk::again (bool all) { if (all) sent.reset(); sync(); }

void Desk::setBpm (double bpm) {
  const double was = now.bpm;
  if (held) end();
  const Song before = now;
  edit::setBpm (now, bpm);
  if (now == before) return;
  history.mark (before);
  lastEdit = juce::Time::getMillisecondCounter(); kept = false;
  sync (player.position() * was / now.bpm); // the bar stays
  notify();
  std::vector<std::string> iced;
  for (const auto& t : before.tracks) if (t->isFrozen()) iced.push_back (t->name);
  if (say && ! iced.empty()) { const auto who = iced.size() == 1 ? iced[0] : std::to_string (iced.size()) + " tracks"; say (who + (iced.size() == 1 ? " was frozen at the old tempo, so it plays its" : " were frozen at the old tempo, so they play their") + " notes again."); }
}
void Desk::setLoop (double start, double end_) { turn ([&] (Song& s) { s.loop = { std::max (0., std::min (start, end_)), std::max (start, end_), true }; if (s.loop.end - s.loop.start < Show::SHORTEST) s.loop = {}; }); }
void Desk::loopOn (bool on) {
  if (on && ! now.loop.has()) { // the whole song, or its first four bars
    const auto bars = now.bars();
    turn ([&] (Song& s) { s.loop = { 0, now.end() > 0 ? bars.barAfter (now.end() - 1e-6) : bars.timeOf (4), true }; });
  } else turn ([&] (Song& s) { s.loop.on = on; });
}
void Desk::playPause() { if (player.playing()) pause(); else { player.play (countIn); notify(); } }
void Desk::pause() { if (player.playing()) { leave(); player.stop(); notify(); } }
void Desk::stop() {
  if (player.playing()) pause();
  else player.seek (now.loop.on && now.loop.has() && player.position() > now.loop.start + .001 ? now.loop.start : 0);
  notify();
}
void Desk::seek (double t) { leave(); player.seek (std::max (0., t)); notify(); }
void Desk::scrub (double t) {
  if (! dragged.on) { dragged = { true, player.playing(), false, 0 }; pause(); }
  if (t = std::max (0., t); t == player.position() && dragged.last) return;
  seek (t);
  dragged.due = true;
  grain();
}
void Desk::grain() {
  const auto now_ = juce::Time::getMillisecondCounter();
  if (! dragged.due || now_ - dragged.last < GRAINS) return;
  dragged.due = false; dragged.last = now_;
  player.hands.scrub (player.position());
}
void Desk::endScrub() { if (! dragged.on) return; const bool play = dragged.played; dragged = {}; if (play) { player.play (false); notify(); } }

// ---------- files
bool Desk::free() { if (job.empty()) return true; if (say) say ("Still working on the last one. Try again in a moment."); return false; }

juce::File Desk::savedAt() const { const auto it = links.find (now.id); return it == links.end() ? juce::File() : it->second.folder; }
juce::File Desk::folder() const { const auto f = savedAt(); return f != juce::File() && f.getChildFile ("project.json").existsAsFile() ? f : juce::File(); }
bool Desk::changed() const { const auto it = links.find (now.id); return it == links.end() || ! (it->second.saved == now); }
void Desk::rename (const std::string& name) { if (! name.empty() && name != now.name) turn ([&] (Song& s) { s.name = name; }); }

/* Puts another song in place of this one, as a step that can be undone. */
void Desk::take (Opened o, std::optional<Song> saved) {
  leave();
  if (held) end();
  player.stop();
  if (! now.tracks.empty() || ! now.buses.empty() || changed() || history.canUndo()) history.mark (now); // and not the empty one that the app begins with
  for (auto& e : o.entries) pool.put (std::move (e));
  now = std::move (o.song);
  links[now.id] = { o.folder, saved ? std::move (*saved) : now, o.folder != juce::File() };
  if (o.folder != juce::File()) { std::erase (recent, o.folder); recent.insert (recent.begin(), o.folder); if (recent.size() > 20) recent.resize (20); }
  tidy();
  pool.want (soundsOf (now));
  kept = false; lastEdit = juce::Time::getMillisecondCounter() - QUIET;
  sync (0);
  notify();
}

void Desk::create (const Fresh& f) {
  Opened o;
  auto& s = o.song;
  s.name = f.name; s.bpm = std::clamp (f.bpm, 20., 300.);
  s.meter = Meter::clean ({ { newId(), 0, f.beats, f.unit } });
  for (const auto& [type, name] : f.tracks) addTrack (s, type, name);
  take (std::move (o), {});
  if (say) say ("Started " + now.name + ". Undo goes back to the project before.");
}

void Desk::open (const juce::File& file) { resumed = false; bring ([file, room = rescue.room ({})] { return openProject (file, room); }); }
void Desk::openCopy (std::function<juce::File()> make) { resumed = false; bring ([make, room = rescue.room ({})] { auto o = openProject (make(), room); o.folder = juce::File(); return o; }); }
void Desk::bring (std::function<Opened()> get) {
  if (! free()) return;
  job = "Opening…"; notify();
  worker.add ([this, get]() -> Worker::After {
    try {
      auto o = std::make_shared<Opened> (get());
      return [this, o] {
        job.clear(); opening = true; openedAt = juce::Time::getMillisecondCounter();
        const auto name = o->song.name;
        rescue.note ({ o->song.id, o->folder, false, true }); // before the engine gets it
        take (std::move (*o), {});
        opened = "Opened " + name + ".";
      };
    } catch (const std::exception& e) { return [this, wrong = std::string (e.what())] { job.clear(); notify(); if (trouble) trouble (wrong); }; }
  });
}

void Desk::save (std::function<void (bool)> then) {
  if (! free()) { if (then) then (false); return; }
  const auto at = folder();
  if (at == juce::File()) { if (then) then (false); return; }
  const auto want = at.getSiblingFile (fileName (str (now.name), Song::UNNAMED));
  const bool other = want.getFileName() != at.getFileName() && decomposed (want.getFileName()) != decomposed (at.getFileName());
  if (! other) { write (at, std::move (then)); return; }
  const bool letters = want.getFileName().equalsIgnoreCase (at.getFileName()); // many disks take these two for the same
  if (want.exists() && ! letters) { if (trouble) trouble ("There is already something called " + file_ (want) + " in this folder. Give the project another name."); if (then) then (false); return; }
  const auto move = [&] {
    if (! letters) return at.moveFileTo (want);
    const auto between = at.getSiblingFile (at.getFileName() + " " + str (newId()));
    return at.moveFileTo (between) && between.moveFileTo (want);
  };
  unlock (move);
  if (! want.getChildFile ("project.json").existsAsFile()) { write (at, std::move (then)); return; } // it keeps the name that it has
  for (auto e : pool.entries (soundsOf (now))) if (e.file.isAChildOf (at)) { e.file = want.getChildFile (e.file.getRelativePathFrom (at)); pool.put (std::move (e)); }
  links[now.id].folder = want;
  std::erase (recent, at);
  write (want, std::move (then));
}

/* Tries something that open files may be in the way of, as they are on Windows: then the player lets go of them for a moment. */
void Desk::unlock (const std::function<bool()>& f) {
  if (f()) return;
  player.stop();
  if (rate > 0) player.open (std::make_shared<const Project> (Project::from (Song().json())), {});
  pool.release();
  for (int i = 0; i < 100 && ! f(); i++) { pool.tick(); juce::Thread::sleep (20); }
  sent.reset();
  pool.want (soundsOf (now));
}

void Desk::save (const juce::File& to, std::function<void (bool)> then) {
  if (! free()) { if (then) then (false); return; }
  write (to, std::move (then));
}
void Desk::write (const juce::File& to, std::function<void (bool)> then) {
  if (settled) settled();
  job = "Saving…"; notify();
  worker.add ([this, to, then, song = now, entries = pool.entries (soundsOf (now))]() -> Worker::After {
    try {
      auto done = saveFolder (song, entries, to);
      return [this, to, then, song, entries, done] {
        job.clear();
        for (auto e : entries) if (const auto at = done.files.find (e.id); at != done.files.end()) { e.file = at->second; pool.put (std::move (e)); }
        links[song.id] = { to, song, true };
        std::erase (recent, to); recent.insert (recent.begin(), to); if (recent.size() > 20) recent.resize (20);
        kept = false; notify();
        if (say) say ("Saved " + song.name + " in " + file_ (to.getParentDirectory()) + "." + lostSounds (done.lost));
        if (then) then (true);
      };
    } catch (const std::exception& e) { return [this, then, wrong = std::string (e.what())] { job.clear(); notify(); if (trouble) trouble (wrong); if (then) then (false); }; }
  });
}

// ---------- what is not saved
void Desk::note (bool opening_) {
  const auto it = links.find (now.id);
  const Rescue::State s { now.id, it == links.end() ? juce::File() : it->second.folder, changed(), opening_ };
  worker.add ([this, s, song = now, entries = pool.entries (soundsOf (now))]() -> Worker::After {
    if (s.unsaved) rescue.write (song, entries); // first, so that what the note says is there
    rescue.note (s);
    return {};
  });
}
std::string Desk::stuck() const {
  const auto s = rescue.state();
  return ! s.opening ? std::string() : s.folder == juce::File() ? "a project" : file_ (s.folder);
}
void Desk::resume (bool sure) {
  const auto s = rescue.state();
  if (s.id.empty() || (s.opening && ! sure)) return;
  rescue.sweep (s.id);
  if (! s.unsaved) { if (s.folder.getChildFile ("project.json").existsAsFile()) { open (s.folder); resumed = true; } return; }
  try {
    auto o = rescue.read (s);
    std::optional<Song> saved;
    if (s.folder != juce::File()) try { saved = openProject (s.folder, rescue.room ({})).song; } catch (const std::exception&) {}
    if (! saved) saved = Song(); // so that it counts as changed
    opening = true; openedAt = juce::Time::getMillisecondCounter();
    auto on = s; on.opening = true;
    rescue.note (on);
    const auto name = o.song.name;
    take (std::move (o), std::move (saved));
    resumed = true;
    opened = name + " is back as you left it, with changes that are not saved yet.";
  } catch (const std::exception& e) { if (trouble) trouble (e.what()); }
}
void Desk::close() {
  player.stop();
  worker.finish();
  worker.tick();
  const auto at = folder();
  rescue.note (at == juce::File() ? Rescue::State() : Rescue::State { now.id, at, false, false });
}

void Desk::tick() {
  worker.tick();
  grain();
  if (pool.tick()) { reading = true; notify(); }
  if (reading && ! pool.busy()) sync(); // all at once, since each time costs something
  if (! opened.empty() && ! pool.busy()) { if (say) say (opened + lostSounds (pool.lost (soundsOf (now)))); opened.clear(); if (arrived && ! resumed) arrived(); }
  if (player.playing()) if (const auto why = player.refused(); ! why.empty()) { pause(); if (say) say ("This song can’t be played. The fault is in the app, and the song is not damaged (" + why + ")."); } // or the playhead would stand still without a word
  const auto t = juce::Time::getMillisecondCounter();
  if (opening && ! pool.busy() && t - openedAt > PROVEN) { opening = false; kept = false; }
  if (! kept && ! opening && ! held && ! (midway && midway()) && t - lastEdit >= QUIET && ! worker.busy()) { kept = true; note(); }
  if (std::exchange (fresh, false) && heard) heard();
}

} // namespace daw::edit
