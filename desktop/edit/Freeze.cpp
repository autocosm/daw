#include "Freeze.h"
#include "../engine/Render.h"
#include "Bench.h"
#include "Drums.h"
#include "Routes.h"

#include <cmath>
#include <set>

namespace daw::edit {

namespace {
  constexpr float SILENT = 3e-5f, SAME = 1e-5f;
  const std::string MARK = "ice-", ALL = "all", ALONE = "pad-"; // MARK begins the ids of recordings, as in the Chrome version

  std::string text (const Json& x, const char* key) { if (! x.is_object()) return {}; const auto it = x.find (key); return it != x.end() && it->is_string() ? it->get<std::string>() : std::string(); }
  double number (const Json& x, const char* key, double other = 0) { if (! x.is_object()) return other; const auto it = x.find (key); return it != x.end() && it->is_number() ? it->get<double>() : other; }
  bool flag (const Json& x, const char* key) { if (! x.is_object()) return false; const auto it = x.find (key); return it != x.end() && it->is_boolean() && it->get<bool>(); }
  Json lanesOf (const Track& t, const std::function<bool (const std::string&)>& keep) { auto out = Json::array(); if (t.lanes->is_array()) for (const auto& l : *t.lanes) if (keep (text (l, "id"))) out.push_back (l); return out.empty() ? Json() : out; }
  bool ofSound (const std::string& lane) { return lane.starts_with ("snd."); }
  std::vector<Clip> notesOf (const Track& t) { std::vector<Clip> out; for (const auto& k : t.clips) if (! k.sound) out.push_back (k); return out; }
  Json padsOf (const Track& t) { const auto* s = t.type == "drums" ? t.source ("drums") : nullptr; return s && s->is_object() && s->contains ("pads") && (*s)["pads"].is_array() ? (*s)["pads"] : Json::array(); }
  bool ownWay (const Json& pad) { return ! text (pad, "out").empty() || (pad.contains ("sends") && ! pad["sends"].empty()); }
  std::string names (const std::vector<std::string>& all) { std::string out; for (size_t i = 0; i < all.size(); i++) out += (i == 0 ? "" : i + 1 < all.size() ? ", " : all.size() > 2 ? ", and " : " and ") + all[i]; return out; }

  /* Takes the sound of one recording as it comes and writes the bars that are not silent, each run of them into a file. */
  class Cutter {
  public:
    struct Run { double start; int64_t length = 0; std::string id; juce::File file; };
    Cutter (Meter m, double from, double hz, juce::File f) : bars (std::move (m)), rate (hz), begun (from), at (from), folder (std::move (f)) { more(); }
    ~Cutter() { if (! kept) { close(); for (const auto& x : runs) { x.file.deleteFile(); twin (x).deleteFile(); } } }
    void add (const float* left, const float* right, int n) {
      for (int i = 0; i < n; ) {
        const int k = (int) std::min<int64_t> (n - i, end - given - (int64_t) l.size());
        l.insert (l.end(), left + i, left + i + k); r.insert (r.end(), right + i, right + i + k); i += k;
        if (given + (int64_t) l.size() == end) bar();
      }
    }
    bool silent() const { return runs.empty(); }
    /* The runs, in files with one side or two. */
    const std::vector<Run>& finish() {
      if (! l.empty()) bar();
      close();
      for (const auto& x : runs) if (wide) twin (x).deleteFile(); else if (! twin (x).moveFileTo (x.file)) throw std::runtime_error ("There is no room for the recording.");
      kept = true;
      return runs;
    }
  private:
    static juce::File twin (const Run& x) { return x.file.getSiblingFile (x.file.getFileName() + ".mono"); } // until it is clear whether both sides are the same
    void more() { const double next = bars.barAfter (at + .001); start = at; at = next; end = std::max (given + 1, (int64_t) std::llround ((next - begun) * rate)); }
    void close() { both.reset(); one.reset(); }
    void bar() {
      const auto loud = [] (const std::vector<float>& x) { return std::ranges::any_of (x, [] (float v) { return std::abs (v) > SILENT; }); };
      if (loud (l) || loud (r)) {
        for (size_t i = 0; i < l.size() && ! wide; i++) wide = std::abs (l[i] - r[i]) >= SAME;
        if (! both) {
          const auto id = MARK + newId();
          runs.push_back ({ start, 0, id, folder.getChildFile (juce::String (id) + ".wav") });
          both = std::make_unique<WavWriter> (runs.back().file, rate, 32, 2);
          l[0] = r[0] = 0; // a sound that begins with nothing is played without a fade, which would take the edge off a hit here
          if (! wide) one = std::make_unique<WavWriter> (twin (runs.back()), rate, 32, 1);
        }
        both->write (l.data(), r.data(), (int) l.size());
        if (wide) one.reset(); else one->write (l.data(), l.data(), (int) l.size());
        runs.back().length += (int64_t) l.size();
      } else close();
      given += (int64_t) l.size();
      l.clear(); r.clear();
      more();
    }
    const Meter bars;
    const double rate, begun;
    double at, start = 0;          // of the bar that comes next, and of this one
    const juce::File folder;
    int64_t given = 0, end = 0;    // samples that have been through, and where the bar ends
    std::vector<float> l, r;       // what there is of it
    std::vector<Run> runs;
    std::unique_ptr<WavWriter> both, one;
    bool wide = false, kept = false;
  };
}

bool canFreeze (const Track& t) { return ! t.bus && t.type != "audio" && ! t.isFrozen() && std::ranges::any_of (t.clips, [] (const Clip& k) { return ! k.sound && ! k.notes->empty(); }); }

Recording::Recording (const Song& s, const std::string& strip, const Pool& pool, double r, const juce::File& to) : single (Place (strip).drum), rate (r), folder (to) {
  const auto id = Place (strip).track;
  const Track& from = *s.track (id);
  was = Shared<Track> (from);
  const auto hears = [&] (const std::vector<Fx>& list, const std::string& who) {
    for (const auto& e : list) {
      Json d = *e.data; d["id"] = e.id; d["type"] = e.type; d["on"] = e.on;
      for (const auto& key : Effect::from (d).heeds()) if (key.starts_with (id + "/")) for (const auto& p : padsOf (from)) if (key == id + "/" + text (p, "id") && problem.empty())
        problem = "An effect on " + who + " listens to " + text (p, "name") + " alone. " + from.name + " can\u2019t be frozen until it listens to all of " + from.name + ", because a recording has the drums in one piece.";
    }
  };
  if (single.empty()) {
    hears (s.effects, "the master");
    for (const auto* all : { &s.tracks, &s.buses }) for (const auto& t : *all) {
      hears (t->effects, t->name);
      if (t->id != id) for (const auto& [drum, list] : t->kit) hears (list, s.stripName (t->id + "/" + drum));
    }
  }

  song.bpm = s.bpm; song.meter = s.meter; song.volume = 1;
  Track t;
  t.id = id; t.name = from.name; t.type = from.type; t.clips = notesOf (from); t.lanes = lanesOf (from, ofSound); t.strip = stripOf (Json::object());
  for (const auto& x : from.sources) if (x.first == from.type) t.sources.push_back (x);
  if (from.type == "drums") t.kit = from.kit;
  auto pads = padsOf (from);
  const bool some = std::ranges::any_of (pads, [] (const auto& p) { return flag (p, "solo"); });
  for (auto& p : pads) {
    const bool mine = text (p, "id") == single;
    if (mine) { p["mute"] = false; p["solo"] = some; }
    if (single.empty() ? ownWay (p) : mine) { const auto pad = text (p, "id"); apart.emplace_back (pad, text (p, "name")); p["out"] = ALONE + pad; } else p["out"] = "";
    p["sends"] = Json::array();
  }
  if (! apart.empty()) {
    for (auto& x : t.sources) if (x.first == "drums") x.second.edit()["pads"] = pads;
    t.to = ALL;
    const auto bus = [&] (const std::string& name) { Track b; b.id = b.name = name; b.bus = true; b.strip = stripOf (Json::object()); song.buses.push_back (std::move (b)); };
    bus (ALL);
    for (const auto& p : apart) bus (ALONE + p.first);
  }
  song.tracks.push_back (std::move (t));
  if (const auto lost = Project::from (song.json()).missing(); ! lost.empty() && problem.empty())
    problem = from.type == "sampler" ? "The recordings that " + from.name + " plays are not on this computer, so there is nothing to freeze." : "This app can\u2019t play the sound of " + from.name + " yet. Freeze it in the Chrome version, and it plays here as well.";
  for (const auto& x : soundsOf (song)) if (auto o = pool.opener (x)) openers[x] = std::move (o);
}

bool Recording::holds (const Song& s) const {
  const auto* t = s.track (was->id);
  if (! t || s.bpm != song.bpm || t->type != was->type || t->isFrozen()) return false;
  const auto sound = [] (const Track& x) { const auto* d = x.source (x.type); Json out = d ? *d : Json(); if (out.is_object()) out.erase ("now"); return out; };
  return sound (*t) == sound (*was) && (t->type != "drums" || t->kit == was->kit) && notesOf (*t) == notesOf (*was) && lanesOf (*t, ofSound) == lanesOf (*was, ofSound);
}

Recording::Done Recording::run (const std::function<bool (double)>& progress) const {
  if (! problem.empty()) throw std::runtime_error (problem);
  if (! haveFolder (folder)) throw std::runtime_error ("Nothing can be written to " + folder.getFullPathName().toStdString() + ".");
  const auto& clips = song.tracks[0]->clips;
  SoundMap sounds;
  for (const auto& [id, open] : openers) { try { if (auto source = open()) sounds[id] = std::make_shared<Sound> (atRate (std::move (source), rate)); } catch (const std::exception&) {} } // it is left out, as when it plays
  RenderOptions o;
  o.rate = rate; o.progress = progress; o.threads = beside ? 1 : 0;
  o.from = std::ranges::min (clips, {}, &Clip::start).start;
  if (! apart.empty()) { o.parts.push_back (ALL); for (const auto& p : apart) o.parts.push_back (ALONE + p.first); }
  std::vector<std::unique_ptr<Cutter>> cutters;
  for (size_t i = 0; i < std::max<size_t> (1, o.parts.size()); i++) cutters.push_back (std::make_unique<Cutter> (song.bars(), o.from, rate, folder));
  render (Project::from (song.json()), sounds, o, [&] (int part, const float* l, const float* r, int n) { cutters[(size_t) part]->add (l, r, n); });

  Done out;
  for (size_t i = single.empty() ? 0 : 1; i < cutters.size(); i++) {
    for (const auto& x : cutters[i]->finish()) {
      std::string name = song.tracks[0]->name;
      for (const auto& k : clips) if (k.start <= x.start + .001 && k.end() > x.start) name = k.name;
      const double seconds = (double) x.length / rate;
      Json k { { "id", newId() }, { "kind", "audio" }, { "name", i ? apart[i - 1].second : name }, { "fileId", x.id }, { "start", x.start }, { "offset", 0 }, { "length", seconds } };
      if (i) k["pad"] = apart[i - 1].first;
      out.sounds.push_back ({ Entry { x.id, k["name"].get<std::string>(), x.file, {}, {} }, seconds });
      out.bytes += x.file.getSize();
      out.clips.push_back (std::move (k));
    }
  }
  if (out.clips.empty()) throw std::runtime_error ((single.empty() ? song.tracks[0]->name : apart[0].second) + " makes no sound, so there is nothing to record.");
  return out;
}

std::string sizeText (int64_t bytes) { const double mb = (double) bytes / 1e6; return juce::String (mb, mb < 10 ? 1 : 0).toStdString() + " MB"; }
int64_t weightOf (const Track& t, const Pool& pool) {
  std::set<std::string> ids;
  if (t.isFrozen()) for (const auto& k : *t.frozen) if (k.is_object()) ids.insert (text (k, "fileId"));
  int64_t bytes = 0;
  for (const auto& id : ids) if (const auto* i = pool.get (id)) bytes += i->file.getSize();
  return bytes;
}

// ---------- accepting
namespace {
  std::vector<Clip> blocksOf (const Json& frozen, const std::string& pad) {
    std::vector<Clip> out;
    for (const auto& x : frozen) if (x.is_object() && text (x, "pad") == pad) {
      Clip k;
      k.id = newId(); k.name = text (x, "name"); k.fileId = text (x, "fileId"); k.sound = true;
      k.start = number (x, "start"); k.offset = number (x, "offset"); k.length = number (x, "length");
      out.push_back (std::move (k));
    }
    return out;
  }
  /* Makes a track play these, with what it has of sound already. */
  void settle (Track& t, std::vector<Clip> made) {
    std::erase_if (t.clips, [] (const Clip& k) { return ! k.sound; });
    const bool had = ! t.clips.empty();
    const auto first = made.empty() ? std::string() : made[0].fileId;
    t.clips.insert (t.clips.end(), std::make_move_iterator (made.begin()), std::make_move_iterator (made.end()));
    t.frozen = Json();
    t.lanes = lanesOf (t, [] (const std::string& id) { return ! ofSound (id); }); // it is in the recording
    setKind (t, "audio");
    if (! had) for (auto& [type, s] : t.sources) if (type == "audio") { auto& x = s.edit(); x["params"]["level"] = 1; x["fileId"] = first; }
  }
  /* A drum on a track by itself, that goes where the drum went: Project.splitDrum in src/freeze.js. It plays the blocks `made`, or its notes. */
  std::string alone (Song& s, const Track& c, const Json& pad, std::optional<std::vector<Clip>> made, int at) {
    const auto limit = [] (double v) { return std::clamp (v, -60., 6.); };
    const auto plus = [&] (double a, double b) { const auto gain = [] (double v) { return v <= -60 ? 0 : std::pow (10, v / 20); }; return limit (20 * std::log10 (gain (a) + gain (b) + 1e-9)); };
    const auto out = text (pad, "out");
    const double level = number (pad, "volume"), volume = level <= -60 ? 0 : level;
    Track t = c;
    // before the drum's fader is before the new track's, and the sound there has the drum's volume in it
    std::vector<Send> sends;
    if (pad.contains ("sends")) for (const auto& x : pad["sends"]) { const bool pre = flag (x, "pre"); sends.push_back ({ text (x, "to"), limit (number (x, "level", -12) - (pre ? volume : out.empty() ? 0 : -c.strip.volume)), pre }); }
    if (! out.empty()) { t.to = out; t.effects = { freshEffect ("eq") }; t.strip = stripOf (Json::object()); t.strip.mute = c.strip.mute; t.strip.solo = c.strip.solo; t.lanes = Json(); }
    else for (const auto& x : c.sends) {
      const auto twin = std::ranges::find (sends, x.to, &Send::to);
      if (twin == sends.end()) { sends.push_back (x); continue; }
      if (twin->pre != x.pre) { twin->level += twin->pre ? -c.strip.volume : c.strip.volume; twin->pre = x.pre; }
      twin->level = plus (twin->level, x.level);
    }
    t.sends = std::move (sends);
    t.strip.mute = t.strip.mute || flag (pad, "mute");
    const auto mine = text (pad, "id"), lane = "snd.drums." + mine + ".";
    if (made) { t.clips.clear(); t.sources.clear(); t.kit.clear(); settle (t, std::move (*made)); }
    else {
      Json own = *c.source ("drums"), p = pad;
      p.erase ("hue");
      p["out"] = ""; p["sends"] = Json::array(); p["mute"] = p["solo"] = false;
      own["preset"] = ""; own["pads"] = Json::array ({ p }); own["now"] = mine;
      t.sources = { { "drums", std::move (own) } };
      std::erase_if (t.kit, [&] (const auto& x) { return x.first != mine; });
      t.frozen = Json();
      std::vector<Clip> clips;
      for (auto k : notesOf (c)) { k.name = text (pad, "name"); std::erase_if (k.notes.edit(), [&, note = (int) number (pad, "note", 36)] (const Note& n) { return n.note != note; }); if (! k.notes->empty()) clips.push_back (std::move (k)); }
      t.clips = std::move (clips);
      t.lanes = lanesOf (c, [&] (const std::string& x) { return ofSound (x) ? x == "snd.drums.level" || (x.starts_with (lane) && ! x.starts_with (lane + "send.")) : out.empty(); });
      unfold (t, false);
    }
    const auto id = addCopy (s, t, at);
    auto& now = *s.edit (id);
    const auto name = text (pad, "name");
    now.name.clear();
    now.name = std::ranges::any_of (s.tracks, [&] (const auto& x) { return x->id != id && x->name == name; }) ? nameAfter (s, name) : name;
    heedInstead (s, { c.id + "/" + text (pad, "id") }, id); // what listened to the drum listens to its track
    return id;
  }
}

std::string splitDrum (Song& s, const std::string& strip, const Json* recording) {
  const Place at (strip);
  const auto* t = s.track (at.track);
  const auto* pad = t ? t->drum (at.drum) : nullptr;
  if (! pad || t->isFrozen() || t->drums().size() < 2) return {};
  const Track c = *t;
  const Json p = *pad;
  const auto id = alone (s, c, p, recording ? std::optional (blocksOf (*recording, at.drum)) : std::nullopt, s.place (at.track) + 1);
  drums::remove (s, strip);
  return id;
}

std::vector<std::string> acceptFreeze (Song& s, const std::string& id) {
  const auto* t = s.track (id);
  if (! t || ! t->isFrozen()) return {};
  const Track c = *t;
  std::vector<std::string> made { id };
  int at = s.place (id) + 1;
  for (const auto& p : padsOf (c)) if (auto list = blocksOf (*c.frozen, text (p, "id")); ! list.empty()) made.push_back (alone (s, c, p, std::move (list), at++));
  auto rest = blocksOf (*c.frozen, {});
  if (rest.empty() && made.size() > 1 && std::ranges::none_of (c.clips, &Clip::sound)) { removeTracks (s, { id }); made.erase (made.begin()); return made; }
  settle (*s.edit (id), std::move (rest));
  return made;
}

// ---------- in the background
std::optional<double> Freezer::making (std::string_view id) const {
  if (run) for (size_t i = run->at; i < run->list.size(); i++) if (run->list[i].id == id) return i == run->at ? run->part.load() : 0;
  if (run && run->reading) for (const auto& x : run->list) if (x.id == id && x.done) return 1;
  return {};
}
void Freezer::stop() { if (! run) return; run->ends = true; run.reset(); if (changed) changed(); }

void Freezer::press (const std::string& id) {
  const auto& s = desk.song();
  const auto* t = s.track (id);
  if (run) { stop(); if (desk.say) desk.say ("Stopped freezing."); return; }
  if (! t) return;
  std::vector<std::string> list, who;
  for (const auto& x : s.tracks) if (x->id == id || (desk.isMarked (id) && desk.isMarked (x->id))) if (t->isFrozen() ? x->isFrozen() : canFreeze (*x)) { list.push_back (x->id); who.push_back (x->name); }
  if (t->isFrozen()) {
    desk.change ([&] (Song& x) { for (const auto& i : list) x.edit (i)->frozen = Json(); });
    if (desk.say) desk.say (names (who) + (list.size() == 1 ? " plays its" : " play their") + " notes again.");
    return;
  }
  if (list.empty()) { if (desk.say) desk.say (t->name + (t->type == "audio" ? " plays audio already, so there is nothing to freeze." : " has no notes to record yet.")); return; }
  run = std::make_shared<Run>();
  run->song = s.id;
  for (size_t i = 0; i < list.size(); i++) run->list.push_back ({ list[i], who[i], nullptr, {} });
  next();
}
void Freezer::next() {
  auto& x = run->list[run->at];
  const auto go_on = [this] { if (! run->drum.empty()) { finish(); return; } if (++run->at < run->list.size()) next(); else finish(); };
  if (! desk.song().track (x.id)) { go_on(); return; }
  x.how = std::make_shared<Recording> (desk.song(), Place (x.id, run->drum).id(), desk.pool, desk.cardRate(), desk.room());
  x.how->beside = desk.player.playing();
  run->part = 0; run->told = -1;
  if (changed) changed();
  worker.add ([this, mine = run, how = x.how, go_on]() -> Worker::After {
    std::optional<Recording::Done> done;
    std::string wrong;
    try { if (! mine->ends) done = how->run ([&] (double p) { mine->part = p; return ! mine->ends && ! worker.ending(); }); } catch (const std::exception& e) { wrong = e.what(); }
    return [this, mine, done, wrong, go_on] {
      if (mine != run) { if (done) for (const auto& f : done->sounds) f.first.file.deleteFile(); return; }
      if (done) run->list[run->at].done = done; else run->problems.push_back (wrong);
      go_on();
    };
  });
}
/* Everything is recorded. It plays once the sounds have been read, so that no track is silent in between. */
void Freezer::finish() {
  std::vector<std::string> ids;
  for (const auto& x : run->list) if (x.done) for (const auto& [e, seconds] : x.done->sounds) { desk.pool.put (e, seconds); ids.push_back (e.id); }
  desk.pool.want (ids);
  run->reading = true;
}
void Freezer::tick() {
  worker.tick();
  if (! run) return;
  if (desk.song().id != run->song) { stop(); return; }
  if (! run->reading) {
    const auto& x = run->list[run->at];
    const int part = (int) std::lround (run->part * 100);
    if (part != run->told && desk.say) { run->told = part; desk.say ((run->drum.empty() ? "Freezing " : "Recording ") + x.name + (run->list.size() > 1 ? " (" + std::to_string (run->at + 1) + " of " + std::to_string (run->list.size()) + ")" : std::string()) + ": " + std::to_string (part) + "%"); }
    return;
  }
  for (const auto& x : run->list) if (x.done) for (const auto& f : x.done->sounds) if (const auto* i = desk.pool.get (f.first.id); ! i || (! i->sound && ! i->missing)) return;
  const auto mine = std::exchange (run, nullptr);
  std::vector<std::string> who;
  int64_t bytes = 0;
  for (auto& x : mine->list) if (x.done) {
    if (x.how->holds (desk.song())) { who.push_back (x.name); bytes += x.done->bytes; }
    else { if (desk.song().track (x.id)) mine->problems.push_back (x.name + " changed while it was being recorded, so it still plays its notes. Try again."); x.done.reset(); }
  }
  std::string said;
  if (! mine->drum.empty()) { if (! who.empty()) { const auto& clips = mine->list[0].done->clips; moved (Place (mine->list[0].id, mine->drum).id(), &clips); } }
  else if (! who.empty()) {
    desk.change ([&] (Song& s) { for (const auto& x : mine->list) if (x.done) s.edit (x.id)->frozen = x.done->clips; });
    said = names (who) + (who.size() == 1 ? " is" : " are") + " frozen, using " + sizeText (bytes) + " of the disk. Press the snowflake again to go back to the notes.";
  }
  for (const auto& p : mine->problems) said += (said.empty() ? "" : " ") + p;
  if (desk.say && ! said.empty()) desk.say (said);
  if (changed) changed();
}

void Freezer::split (const std::string& strip, bool sound) {
  const Place at (strip);
  const auto& s = desk.song();
  const auto* t = s.track (at.track);
  const auto* pad = t ? t->drum (at.drum) : nullptr;
  if (! pad || t->isFrozen() || t->drums().size() < 2) return;
  if (run) { if (desk.say) desk.say ("Wait until the recording under way is done."); return; }
  if (! sound) { moved (strip, nullptr); return; }
  const int note = (int) number (*pad, "note", 36);
  if (std::ranges::none_of (t->clips, [&] (const auto& k) { return ! k.sound && std::ranges::count (*k.notes, note, &Note::note) > 0; })) { if (desk.say) desk.say (text (*pad, "name") + " has no hits yet, so there is nothing to record."); return; }
  run = std::make_shared<Run>();
  run->song = s.id; run->drum = at.drum;
  run->list.push_back ({ at.track, text (*pad, "name"), nullptr, {} });
  next();
}
void Freezer::moved (const std::string& strip, const Json* recording) {
  const Place at (strip);
  const auto& c = *desk.song().track (at.track);
  const auto* pad = c.drum (at.drum);
  if (! pad) return;
  const auto from = c.name;
  std::vector<std::string> cut; // it cannot cut these off any more
  if (const int group = (int) number (*pad, "group")) for (const auto& p : c.drums()) if (&p != pad && (int) number (p, "group") == group) cut.push_back (text (p, "name"));
  std::string id;
  desk.change ([&] (Step& s) { s.sounds.push_back (at.track); }, [&] (Song& s) { id = splitDrum (s, strip, recording); });
  if (id.empty()) return;
  desk.show (id);
  if (desk.say) desk.say (desk.song().stripName (id) + " is now " + (recording ? "an audio" : "a MIDI") + " track of its own." + (! recording && ! cut.empty() ? " It and " + names (cut) + " no longer cut each other off." : "") + " Undo puts it back into " + from + ".");
}

void Freezer::accept (const std::string& id) {
  const auto* t = desk.song().track (id);
  if (! t || ! t->isFrozen()) return;
  std::vector<std::string> made, who;
  desk.change ([&] (Step& s) { s.sounds.push_back (id); }, [&] (Song& s) { made = acceptFreeze (s, id); });
  for (const auto& x : made) who.push_back (desk.song().track (x)->name);
  if (! desk.song().track (id) && ! made.empty()) desk.show (made[0]);
  if (desk.say) desk.say (names (who) + (made.size() > 1 ? " are now audio tracks. Undo brings the notes back." : " is now an audio track. Undo brings its notes back."));
}

} // namespace daw::edit
