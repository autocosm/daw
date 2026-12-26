#include "Store.h"
#include "../engine/Names.h"

#include <stdexcept>

namespace daw::edit {

namespace {
  constexpr const char *INDEX = "project.json", *SOUNDS = "Audio", *STATE = "now.json";
  juce::String str (const std::string& s) { return juce::String::fromUTF8 (s.data(), (int) s.size()); }
  std::string text (const Json& d, const char* key) { if (! d.is_object()) return {}; const auto it = d.find (key); return it != d.end() && it->is_string() ? it->get<std::string>() : it != d.end() && it->is_number_integer() ? std::to_string (it->get<int64_t>()) : std::string(); }

  /* Beside the old one first, so that this is not lost if something goes wrong half-way. */
  bool replace (const juce::File& file, const Json& d) {
    const auto all = d.dump (-1, ' ', false, Json::error_handler_t::replace);
    juce::TemporaryFile fresh (file);
    return fresh.getFile().replaceWithData (all.data(), all.size()) && fresh.overwriteTargetFileWithTemporary();
  }
  Json load (const juce::File& file) {
    juce::MemoryBlock bytes;
    if (! file.existsAsFile() || ! file.loadFileAsData (bytes)) return {};
    return Json::parse (bytes.begin(), bytes.end(), nullptr, false);
  }
  Json entryOf (const Entry& e) {
    Json x { { "id", e.id }, { "name", e.name } };
    if (e.isPair()) x["pair"] = { e.pair[0], e.pair[1] };
    else if (! e.back.empty()) x["back"] = e.back;
    return x;
  }
  Json indexOf (const Song& s, Json files) {
    return { { "app", "Homemade DAW" }, { "format", 1 }, { "name", s.name }, { "saved", juce::Time::getCurrentTime().toISO8601 (true).toStdString() }, { "files", std::move (files) }, { "project", s.json() } };
  }
  Entry entryFrom (const Json& f) {
    Entry e { text (f, "id"), text (f, "name"), {}, {}, text (f, "back") };
    if (f.contains ("pair") && f["pair"].is_array() && f["pair"].size() == 2) for (size_t i = 0; i < 2; i++) if (f["pair"][i].is_string()) e.pair[i] = f["pair"][i].get<std::string>();
    if (e.name.empty()) e.name = "A sound";
    return e;
  }
}

Saved saveFolder (const Song& song, const std::vector<Entry>& entries, const juce::File& folder, const std::function<void (const std::string&)>& told) {
  const auto to = folder.getChildFile (SOUNDS);
  const auto cannot = [&] { return std::runtime_error ("Nothing can be saved in " + folder.getParentDirectory().getFullPathName().toStdString() + ". Choose another folder, or see whether the disk is full."); };
  if (! to.createDirectory()) throw cannot();
  Saved out;
  std::set<juce::String> used; // names that are taken, in small letters since most disks take those for the same
  for (const auto& f : juce::RangedDirectoryIterator (to, false)) used.insert (decomposed (f.getFile().getFileName()).toLowerCase());
  const auto before = load (folder.getChildFile (INDEX));
  const auto had = [&] (const std::string& id) { if (before.is_object() && before.contains ("files") && before["files"].is_array()) for (const auto& f : before["files"]) if (text (f, "id") == id) return str (text (f, "file")); return juce::String(); };

  Json files = Json::array();
  int n = 0;
  for (const auto& e : entries) {
    ++n;
    auto x = entryOf (e);
    if (! e.isPair() && e.back.empty()) {
      juce::File at = e.file;
      if (! at.existsAsFile()) { x["missing"] = true; out.lost.push_back (e.name); files.push_back (std::move (x)); continue; }
      if (at.getParentDirectory() != to) {
        auto name = had (e.id);
        if (name.isEmpty() || name.containsAnyOf ("/\\") || to.getChildFile (name).getSize() != at.getSize()) {
          if (told) told ("Saving sound " + std::to_string (n) + " of " + std::to_string (entries.size()));
          auto end = str (e.name).fromLastOccurrenceOf (".", true, false);
          if (end.length() < 3 || end.length() > 5 || ! end.substring (1).containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")) end = {};
          const auto stem = fileName (str (e.name).dropLastCharacters (end.length()), "Sound");
          if (end.isEmpty()) end = at.getFileExtension().isEmpty() ? juce::String (".wav") : at.getFileExtension();
          name = stem + end;
          for (int i = 2; used.contains (decomposed (name).toLowerCase()); i++) name = stem + " " + juce::String (i) + end;
          used.insert (decomposed (name).toLowerCase());
          juce::TemporaryFile fresh (to.getChildFile (name)); // so that no half of a sound can ever be taken for the whole
          if (! at.copyFileTo (fresh.getFile()) || ! fresh.overwriteTargetFileWithTemporary()) throw std::runtime_error ("There is no room for " + e.name + ".");
        }
        at = to.getChildFile (name);
      }
      x["file"] = at.getFileName().toStdString();
      out.files[e.id] = at;
    }
    files.push_back (std::move (x));
  }
  auto index = indexOf (song, std::move (files));
  index["project"].erase ("id");
  if (! replace (folder.getChildFile (INDEX), index)) throw cannot();
  return out;
}

Opened openProject (const juce::File& file, const juce::File& room) {
  Opened out;
  const auto id = newId();
  const ProjectFile from (file, file.isDirectory() ? juce::File() : room.getChildFile (juce::String (id)).getChildFile ("Unpacked"));
  out.song = Song::from (from.index["project"]);
  out.song.id = id; out.song.name = from.project.name;
  if (from.place.isDirectory()) out.folder = from.place;
  for (const auto& f : from.index["files"]) if (f.is_object()) { auto e = entryFrom (f); if (! e.isPair() && e.back.empty()) e.file = from.audio (text (f, "file")); out.entries.push_back (std::move (e)); }
  return out;
}

// ---------- what is not saved yet
void Rescue::write (const Song& s, const std::vector<Entry>& entries) const {
  const auto to = room (s.id);
  to.createDirectory();
  Json files = Json::array();
  for (const auto& e : entries) { auto x = entryOf (e); if (e.file != juce::File()) x["path"] = e.file.getFullPathName().toStdString(); files.push_back (std::move (x)); }
  replace (to.getChildFile (INDEX), indexOf (s, std::move (files)));
}
void Rescue::note (const State& s) const {
  place.createDirectory();
  replace (place.getChildFile (STATE), { { "id", s.id }, { "folder", s.folder.getFullPathName().toStdString() }, { "unsaved", s.unsaved }, { "opening", s.opening } });
}
Rescue::State Rescue::state() const {
  const auto d = load (place.getChildFile (STATE));
  State s;
  if (! d.is_object()) return s;
  s.id = text (d, "id");
  if (s.id.find_first_not_of ("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_") != std::string::npos) s.id.clear();
  if (const auto p = str (text (d, "folder")); juce::File::isAbsolutePath (p)) s.folder = p;
  s.unsaved = d.value ("unsaved", false); s.opening = d.value ("opening", false);
  return s;
}
Opened Rescue::read (const State& s) const {
  const auto d = load (room (s.id).getChildFile (INDEX));
  if (! d.is_object() || ! d.contains ("project")) throw std::runtime_error ("The project that was open could not be read.");
  Opened out;
  out.song = Song::from (d["project"]);
  out.folder = s.folder;
  if (d.contains ("files") && d["files"].is_array()) for (const auto& f : d["files"]) if (f.is_object()) { auto e = entryFrom (f); if (const auto p = str (text (f, "path")); juce::File::isAbsolutePath (p)) e.file = p; out.entries.push_back (std::move (e)); }
  return out;
}
void Rescue::sweep (const std::string& keep) const {
  const auto old = juce::Time::getCurrentTime() - juce::RelativeTime::days (14); // so that somebody can still be helped who gave one up by mistake
  for (const auto& f : place.findChildFiles (juce::File::findDirectories, false)) if (f.getFileName() != juce::String (keep) && f.getChildFile (INDEX).getLastModificationTime() < old) f.deleteRecursively();
}

} // namespace daw::edit
