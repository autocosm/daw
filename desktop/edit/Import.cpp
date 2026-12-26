#include "Import.h"
#include "../engine/Catalog.h"
#include "Edits.h"

#include <algorithm>
#include <cmath>
#include <regex>

namespace daw::edit {

namespace {
  constexpr size_t MOST = 16; // instruments on a track
  bool letter (char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); }
  char small (char c) { return c >= 'A' && c <= 'Z' ? (char) (c + 32) : c; }
  std::string lower (std::string s) { std::ranges::transform (s, s.begin(), small); return s; }
  /* Not in the middle of a letter. */
  std::string cut (std::string s, size_t most) { size_t n = 0, i = 0; for (; i < s.size(); i++) if (((unsigned char) s[i] & 0xc0) != 0x80 && n++ == most) break; s.resize (i); return s; }
}

std::string stemOf (const std::string& name) {
  const auto dot = name.find_last_of ('.');
  return dot == std::string::npos || dot + 1 == name.size() || ! std::ranges::all_of (name.substr (dot + 1), [] (char c) { return letter (c) || c == '_'; }) ? name : name.substr (0, dot);
}

Read readFiles (const std::vector<juce::File>& files, const juce::File& cache) {
  Read out;
  for (const auto& f : files) {
    const auto name = f.getFileName().toStdString();
    const bool midi = f.hasFileExtension ("mid;midi");
    try {
      if (midi) {
        juce::MemoryBlock bytes;
        if (! f.loadFileAsData (bytes)) throw std::runtime_error ("It could not be read.");
        out.list.push_back ({ stemOf (name), {}, 0, readMidi (bytes.getData(), bytes.getSize()) });
      } else {
        const auto s = openFile (f, { false, cache });
        if (s->length < 1) throw std::runtime_error (name + " has no sound in it.");
        const auto id = newId();
        out.sounds.push_back ({ id, name, f, {}, {} });
        out.list.push_back ({ name, id, (double) s->length / s->rate, {} });
      }
    } catch (const std::exception& e) { out.problems.push_back (midi ? name + ": " + e.what() : e.what()); }
  }
  return out;
}

std::vector<Sides> findSides (const std::vector<std::string>& names) {
  struct Part { char side = 0; std::string key, name; };
  std::vector<Part> parts;
  for (const auto& n : names) {
    const auto stem = stemOf (n), type = n.substr (stem.size());
    size_t at = std::string::npos, size = 0;
    for (size_t i = 0; i < stem.size();) { // the last word that is one of these
      if (! letter (stem[i])) { i++; continue; }
      size_t e = i;
      while (e < stem.size() && letter (stem[e])) e++;
      if (const auto w = lower (stem.substr (i, e - i)); w == "left" || w == "right" || w == "l" || w == "r") { at = i; size = e - i; }
      i = e;
    }
    if (at == std::string::npos) for (const char* end : { "Left", "Right", "L", "R" }) if (const std::string x = end; stem.size() > x.size() && stem.ends_with (x) && ((stem[stem.size() - x.size() - 1] >= 'a' && stem[stem.size() - x.size() - 1] <= 'z') || (stem[stem.size() - x.size() - 1] >= '0' && stem[stem.size() - x.size() - 1] <= '9'))) { at = stem.size() - x.size(); size = x.size(); break; }
    Part p;
    if (at != std::string::npos) {
      auto rest = stem.substr (0, at) + " " + stem.substr (at + size);
      rest = std::regex_replace (rest, std::regex (R"(\(\s*\)|\[\s*\])"), " ");
      rest = std::regex_replace (rest, std::regex (R"([\s.,_-]+$)"), "");
      rest = std::regex_replace (rest, std::regex (R"(^[\s.,_-]+)"), "");
      rest = std::regex_replace (rest, std::regex (R"([\s._-]*\s[\s._-]*)"), " ");
      p = { small (stem[at]), lower (rest + type), (rest.empty() ? "Stereo" : rest) + type };
    }
    parts.push_back (std::move (p));
  }
  std::vector<Sides> out;
  for (size_t l = 0; l < parts.size(); l++) if (parts[l].side == 'l') for (size_t r = 0; r < parts.size(); r++) if (parts[r].side == 'r' && parts[r].key == parts[l].key) { parts[r].side = 0; out.push_back ({ l, r, parts[l].name }); break; }
  return out;
}

std::vector<Voice> pour (Track& t, std::vector<Voice> voices, const std::vector<Clip>& blocks, bool fresh) {
  setKind (t, "midi");
  Json* source = nullptr;
  for (auto& [type, s] : t.sources) if (type == "midi") source = &s.edit();
  if (! source->is_object()) *source = Json::object();
  auto have = ! fresh && source->contains ("parts") && (*source)["parts"].is_array() ? (*source)["parts"] : Json::array();
  const bool full = have.size() + voices.size() > MOST;
  std::vector<Voice> left;
  std::vector<Voice::Of> notes;
  for (auto& v : voices) {
    std::string id;
    if (full) for (const auto& p : have) if (p.is_object() && p.value ("params", Json()) == v.part.value ("params", Json())) { id = p.value ("id", std::string()); break; }
    if (id.empty()) {
      if (have.size() >= MOST) { left.push_back (std::move (v)); continue; }
      id = newId();
      Json p { { "id", id } };
      for (const auto& [key, x] : v.part.items()) if (key != "id") p[key] = x;
      have.push_back (std::move (p));
    }
    for (auto& n : v.notes) { n.note.part = id; notes.push_back (std::move (n)); }
  }
  const bool several = have.size() > 1;
  if (fresh) (*source).erase ("now");
  (*source)["parts"] = std::move (have);
  for (size_t i = 0; i < blocks.size(); i++) {
    Notes own;
    for (const auto& n : notes) if (n.block == i) { own.push_back (n.note); if (! several) own.back().part.clear(); }
    if (own.empty()) continue;
    std::ranges::stable_sort (own, {}, &Note::t);
    Clip k = blocks[i];
    k.id = newId(); k.notes = std::move (own);
    t.clips.push_back (std::move (k));
  }
  return left;
}

namespace {
  /* The instruments and notes of a part, for block `k`. With `alone` the block is this part's own and can hold its pedal and wheel. Several parts in
     one block each keep their pedal as longer notes. */
  std::vector<Voice> voicesOf (const MidiPart& p, size_t k, bool alone) {
    std::vector<Voice> out;
    const auto& presets = Schema::catalog().at ("sources").at ("midi").at ("presets");
    for (size_t i = 0; i < p.voices.size(); i++) {
      const auto& v = p.voices[i];
      Voice x;
      x.part = freshSource ("midi")["parts"][0];
      x.part["name"] = cut (p.name, 40);
      for (const auto& q : presets) if (q.at ("params").at ("program") == v.program) x.part["preset"] = q.at ("name");
      x.part["params"]["program"] = v.program; x.part["params"]["level"] = std::min (1.5, .8 * v.level);
      for (const auto& n : p.notes) if (n.voice == i) { auto note = n.note; if (! alone && ! p.steering.none()) note.d = p.heldTo (note) - note.t; x.notes.push_back ({ std::move (note), k }); }
      out.push_back (std::move (x));
    }
    return out;
  }
  bool unnamed (const std::string& name) { return name.starts_with ("Channel ") && name.size() > 8 && std::all_of (name.begin() + 8, name.end(), [] (char c) { return c >= '0' && c <= '9'; }); }
}

Landed land (Song& s, const std::vector<Arrival>& list, const Landing& how) {
  Landed out;
  const auto used = [&] (const std::string& id) { return std::ranges::find (out.tracks, id) != out.tracks.end(); };
  const auto place = [&] (const std::string& type, const std::string& name) -> Track& {
    const auto free = [&] (const Track* t) { return t && ! t->isFrozen() && ! used (t->id) && t->clips.empty() && (t->type == type || t->id == how.row); };
    const auto* row = s.track (how.row);
    std::string id;
    if (row && ! row->isFrozen() && ! used (row->id) && (row->type == type || free (row))) id = row->id;
    else if (free (s.track (how.shown))) id = how.shown;
    else for (const auto& t : s.tracks) if (free (t.get())) { id = t->id; break; }
    if (id.empty()) id = addTrack (s, type, cut (name, 40));
    auto& t = *s.edit (id);
    if (t.type != type) setKind (t, type);
    if (unnamed (t.name)) t.name = cut (name, 40);
    out.tracks.push_back (id);
    return t;
  };
  if (s.clips() == 0) for (const auto& a : list) if (a.midi) { s.bpm = std::clamp (a.midi->bpm, 20., 300.); s.meter = Meter::clean (a.midi->meter); break; }
  const auto bars = s.bars();
  /* How long a block at `from` must be to hold every note of these parts and end on a bar line. */
  const auto wide = [&] (const std::vector<const MidiPart*>& parts, double from) { double last = 0; for (const auto* p : parts) for (const auto& n : p->notes) last = std::max (last, p->heldTo (n.note)); return bars.barAfter (from + last) - from; };
  const auto all = [] (const MidiSong& m) { std::vector<const MidiPart*> p; for (const auto& x : m.parts) p.push_back (&x); return p; };
  const auto block = [] (const std::string& name, double start, double length, const Steering* played) { Clip k; k.name = name; k.start = start; k.length = length; if (played) played->put (k); return k; };
  /* Fills a track, and more like it for what does not fit on it. */
  const auto fill = [&] (std::string id, std::vector<Voice> voices, const std::vector<Clip>& blocks, bool fresh, const std::string& name) {
    int more = 0;
    while (! (voices = pour (*s.edit (id), std::move (voices), blocks, fresh)).empty()) { id = addTrack (s, "midi", cut (name, 40)); fresh = true; more++; }
    return more;
  };

  std::vector<const Arrival*> midis;
  for (const auto& a : list) {
    if (a.midi) { midis.push_back (&a); if (how.one) continue; }
    if (! a.midi) {
      auto& t = place ("audio", stemOf (a.name));
      if (a.sound.find ('+') != std::string::npos && t.clips.empty()) { t.strip.stereo = true; t.strip.left = -1; t.strip.right = 1; }
      Clip k;
      k.id = newId(); k.name = a.name; k.fileId = a.sound; k.sound = true; k.start = how.time; k.length = a.seconds;
      t.clips.push_back (std::move (k));
      for (auto& [type, x] : t.sources) if (type == "audio" && x->is_object() && x->value ("fileId", std::string()).empty()) x.edit()["fileId"] = a.sound;
    } else for (const auto& p : a.midi->parts) {
      auto& t = place ("midi", p.name);
      const bool fresh = t.clips.empty();
      if (fresh && p.pan != 0) { const double side = 1 - std::abs (p.pan); if (t.strip.stereo) { t.strip.left = p.pan - side; t.strip.right = p.pan + side; } else t.strip.pan = p.pan; }
      out.spilled += fill (t.id, voicesOf (p, 0, true), { block (p.name, how.time, wide ({ &p }, how.time), &p.steering) }, fresh, p.name);
    }
  }
  if (how.one && ! midis.empty()) {
    std::vector<Clip> blocks;
    std::vector<Voice> voices;
    const auto name = midis.size() == 1 ? midis[0]->name : std::to_string (midis.size()) + " MIDI files";
    const auto played = [] (const MidiSong& m) { return m.parts.size() == 1 ? &m.parts[0].steering : nullptr; };
    double at = how.time, longest = 0;
    for (size_t i = 0; i < midis.size(); i++) {
      const auto& m = *midis[i]->midi;
      for (const auto& p : m.parts) for (auto& v : voicesOf (p, how.chain ? i : 0, m.parts.size() == 1 && (how.chain || midis.size() == 1))) voices.push_back (std::move (v));
      const double length = wide (all (m), how.chain ? at : how.time);
      longest = std::max (longest, length);
      if (how.chain) { blocks.push_back (block (midis[i]->name, at, length, played (m))); at += length; }
    }
    if (! how.chain) blocks.push_back (block (name, how.time, longest, midis.size() == 1 ? played (*midis[0]->midi) : nullptr));
    const auto& t = place ("midi", name);
    out.spilled += fill (t.id, std::move (voices), blocks, t.clips.empty(), name);
  }
  return out;
}

} // namespace daw::edit
