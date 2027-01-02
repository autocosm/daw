#include "Kits.h"
#include "Drums.h"

namespace daw::edit {

namespace {
  std::string text (const Json& o, const char* key) { const auto it = o.is_object() ? o.find (key) : o.end(); return o.is_object() && it != o.end() && it->is_string() ? it->get<std::string>() : std::string(); }
  bool same (const std::string& a, const std::string& b) { return juce::String::fromUTF8 (a.c_str()).equalsIgnoreCase (juce::String::fromUTF8 (b.c_str())); }
  /* A name that came with the list must not lead out of the folder. */
  juce::File inside (const juce::File& folder, const std::string& name) { const auto f = name.empty() ? juce::File() : folder.getChildFile (juce::File::createLegalFileName (juce::String::fromUTF8 (name.c_str()))); return f.getParentDirectory() == folder ? f : juce::File(); }
}

void Kits::read() {
  all = Json::array();
  try {
    const auto list = Json::parse (folder.getChildFile ("kits.json").loadFileAsString().toStdString());
    if (list.is_array()) for (const auto& k : list) if (! text (k, "name").empty() && k.contains ("pads") && k["pads"].is_array() && ! k["pads"].empty() && std::ranges::all_of (k["pads"], [] (const auto& p) { return p.is_object(); })) all.push_back (k);
  } catch (const std::exception&) {}
}
bool Kits::write() {
  std::stable_sort (all.begin(), all.end(), [] (const Json& a, const Json& b) { return juce::String::fromUTF8 (text (a, "name").c_str()).compareNatural (juce::String::fromUTF8 (text (b, "name").c_str())) < 0; });
  return folder.createDirectory().wasOk() && folder.getChildFile ("kits.json").replaceWithText (juce::String::fromUTF8 (all.dump (1, ' ', false, Json::error_handler_t::replace).c_str()), false, false, "\n");
}
std::vector<std::string> Kits::names() const { std::vector<std::string> out; for (const auto& k : all) out.push_back (text (k, "name")); return out; }
std::optional<std::string> Kits::find (const std::string& name) const { for (const auto& k : all) if (same (text (k, "name"), name)) return text (k, "name"); return {}; }

bool Kits::save (const std::string& name, const Json& pads, const Pool& pool) {
  read(); // another window may have saved some
  if (folder.createDirectory().failed()) return false;
  Json kit { { "name", name }, { "pads", Json::array() }, { "sounds", Json::array() } };
  std::vector<std::string> ids;
  for (const auto& p : pads) {
    kit["pads"].push_back (drums::soundOf (p));
    if (text (p, "kind") == "file" && p.contains ("file")) if (auto id = text (p["file"], "fileId"); ! id.empty()) ids.push_back (std::move (id));
  }
  for (const auto& e : pool.entries (ids)) {
    Json x { { "id", e.id }, { "name", e.name } };
    if (e.isPair()) x["pair"] = { e.pair[0], e.pair[1] };
    else if (! e.back.empty()) x["back"] = e.back;
    else if (! e.file.existsAsFile()) continue; // missing here too
    else {
      const auto to = inside (folder, e.id + e.file.getFileExtension().toStdString());
      if (to == juce::File() || (to != e.file && ! e.file.copyFileTo (to))) return false;
      x["file"] = to.getFileName().toStdString();
    }
    kit["sounds"].push_back (std::move (x));
  }
  std::erase_if (all.get_ref<Json::array_t&>(), [&] (const Json& k) { return same (text (k, "name"), name); });
  all.push_back (std::move (kit));
  return write();
}
bool Kits::remove (const std::string& name) {
  read();
  std::set<std::string> mine, used;
  const auto filesOf = [] (const Json& k, std::set<std::string>& out) { if (k.contains ("sounds") && k["sounds"].is_array()) for (const auto& x : k["sounds"]) if (const auto f = text (x, "file"); ! f.empty()) out.insert (f); };
  for (const auto& k : all) filesOf (k, text (k, "name") == name ? mine : used);
  std::erase_if (all.get_ref<Json::array_t&>(), [&] (const Json& k) { return text (k, "name") == name; });
  if (! write()) return false;
  for (const auto& f : mine) if (! used.contains (f)) if (const auto x = inside (folder, f); x.existsAsFile()) x.deleteFile();
  return true;
}
Json Kits::open (const std::string& name, Pool& pool, const juce::File& room) const {
  for (const auto& k : all) if (text (k, "name") == name) {
    if (k.contains ("sounds") && k["sounds"].is_array()) for (const auto& x : k["sounds"]) {
      const auto id = text (x, "id");
      if (const auto* had = pool.get (id); id.empty() || (had && ! had->missing)) continue;
      Entry e { id, text (x, "name"), {}, {}, text (x, "back") };
      if (x.contains ("pair") && x["pair"].is_array() && x["pair"].size() == 2) for (size_t i = 0; i < 2; i++) if (x["pair"][i].is_string()) e.pair[i] = x["pair"][i].get<std::string>();
      if (const auto from = inside (folder, text (x, "file")); from.existsAsFile()) {
        const auto to = room.getChildFile (from.getFileName());
        e.file = room.createDirectory().wasOk() && (to.existsAsFile() || from.copyFileTo (to)) ? to : from;
      }
      pool.put (std::move (e));
    }
    return k["pads"];
  }
  return {};
}

} // namespace daw::edit
