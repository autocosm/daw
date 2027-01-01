#include "ProjectFile.h"
#include "Names.h"

#include <set>
#include <stdexcept>

namespace daw {

bool haveFolder (const juce::File& f) { for (int i = 0; i < 8; i++) if (f.createDirectory().wasOk() || f.isDirectory()) return true; return false; } // each try makes at least one more of them

namespace {
  constexpr int FORMAT = 1;
  const char* const INDEX = "project.json";
  const char* const SOUNDS = "Audio";

  std::string text (const Json& d, const char* key) { const auto it = d.find (key); return it == d.end() ? std::string() : it->is_string() ? it->get<std::string>() : it->is_number_integer() ? std::to_string (it->get<int64_t>()) : std::string(); }
  juce::String str (const std::string& s) { return juce::String::fromUTF8 (s.data(), (int) s.size()); }

  /* Unpacks project.json and the sounds beside it. A zip may hold other things too, such as what the Finder adds. */
  void unpack (const juce::File& file, const juce::File& to) {
    juce::ZipFile zip (file);
    if (! zip.getNumEntries()) throw std::runtime_error ("This is not a zip file.");
    juce::String index;
    for (int i = 0; i < zip.getNumEntries(); i++) {
      const auto& name = zip.getEntry (i)->filename;
      if ((name == INDEX || name.endsWith (juce::String ("/") + INDEX)) && ! name.startsWith ("__MACOSX") && (index.isEmpty() || name.length() < index.length())) index = name;
    }
    if (index.isEmpty()) throw std::runtime_error ("There is no project in this zip.");
    const auto top = index.dropLastCharacters ((int) std::strlen (INDEX));
    for (int i = 0; i < zip.getNumEntries(); i++) {
      const auto& name = zip.getEntry (i)->filename;
      if (! name.startsWith (top)) continue;
      const auto rest = name.substring (top.length()).replaceCharacter ('\\', '/');
      const bool sound = rest.startsWith (juce::String (SOUNDS) + "/") && ! rest.substring ((int) std::strlen (SOUNDS) + 1).containsChar ('/') && ! rest.endsWithChar ('/');
      if (rest != INDEX && ! sound) continue;
      const auto target = to.getChildFile (rest);
      haveFolder (target.getParentDirectory());
      const std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (i));
      juce::FileOutputStream out (target);
      if (! in || ! out.openedOk() || out.writeFromInputStream (*in, -1) != zip.getEntry (i)->uncompressedSize || ! out.getStatus().wasOk()) throw std::runtime_error ("There is not enough room on the disk to unpack this zip, or it is damaged.");
    }
  }
}

ProjectFile::ProjectFile (const juce::File& file, const juce::File& unpackInto)
  : place (file.getFileName() == INDEX ? file.getParentDirectory() : file),
    temporary (juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("daw-project-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()), {}, false)) {
  if (! place.exists()) throw std::runtime_error ("There is nothing at " + place.getFullPathName().toStdString() + ".");
  haveFolder (temporary);
  try {
    if (place.isDirectory()) base = place;
    else { base = unpackInto == juce::File() ? temporary.getChildFile ("project") : unpackInto; haveFolder (base); unpack (place, base); }
    const auto file_ = base.getChildFile (INDEX);
    if (! file_.existsAsFile()) throw std::runtime_error ("There is no project in this folder.");
    juce::MemoryBlock bytes;
    file_.loadFileAsData (bytes);
    index = Json::parse (bytes.begin(), bytes.end(), nullptr, false);
    if (! index.is_object() || text (index, "app") != "Homemade DAW" || ! index.contains ("files") || ! index["files"].is_array() || ! index.contains ("project")) throw std::runtime_error ("This is not a Homemade DAW project.");
    if (index.value ("format", 0) > FORMAT) throw std::runtime_error ("This project was saved by a newer version of the app. Update the app to open it.");
    project = Project::from (index["project"]);
    if (const auto name = text (index, "name"); ! name.empty()) project.name = name;
    // the folder's name wins when somebody renamed it
    if (place.isDirectory() && decomposed (fileName (str (project.name), "Untitled")) != decomposed (place.getFileName())) project.name = place.getFileName().toStdString();
  } catch (...) { temporary.deleteRecursively(); throw; }
}
ProjectFile::~ProjectFile() { temporary.deleteRecursively(); }

juce::File ProjectFile::audio (const std::string& name) const {
  if (name.empty() || name.find_first_of ("/\\") != std::string::npos) return {};
  const auto folder = base.getChildFile (SOUNDS);
  if (const auto exact = folder.getChildFile (str (name)); exact.existsAsFile()) return exact;
  // letters with accents can be written in two ways, and a Mac's zip has the other one
  const auto wanted = decomposed (str (name));
  for (const auto& entry : juce::RangedDirectoryIterator (folder, false)) if (decomposed (entry.getFile().getFileName()) == wanted) return entry.getFile();
  return {};
}

SoundMap ProjectFile::sounds (double rate, bool likeChrome, const std::function<void (const std::string&)>& told) {
  const Reading how { likeChrome, temporary.getChildFile ("sounds") };
  const auto entry = [this] (const std::string& id) -> const Json* { for (const auto& f : index["files"]) if (f.is_object() && text (f, "id") == id) return &f; return nullptr; };
  /* A sound at the engine's rate, whatever it is made of. */
  const std::function<std::unique_ptr<Source> (const std::string&, int)> open = [&] (const std::string& id, int depth) -> std::unique_ptr<Source> {
    const auto* f = entry (id);
    if (! f || depth > 8) throw std::runtime_error ("missing");
    if (f->contains ("pair") && (*f)["pair"].is_array() && (*f)["pair"].size() == 2) return pairOf (open (juce::String ((*f)["pair"][0].get<std::string>()).toStdString(), depth + 1), open ((*f)["pair"][1].get<std::string>(), depth + 1));
    if (const auto back = text (*f, "back"); ! back.empty()) return backward (open (back, depth + 1));
    const auto file = audio (text (*f, "file"));
    if (file == juce::File()) throw std::runtime_error ("missing");
    return atRate (openFile (file, how), rate);
  };

  std::set<std::string> ids;
  for (const auto& c : project.channels) { for (const auto& b : c.blocks) ids.insert (b.fileId); for (auto& id : c.files()) ids.insert (id); }
  SoundMap out;
  lost.clear();
  int n = 0;
  for (const auto& id : ids) {
    const auto* f = entry (id);
    const auto name = f && ! text (*f, "name").empty() ? text (*f, "name") : std::string ("A sound");
    if (told) told ("Opening sound " + std::to_string (++n) + " of " + std::to_string (ids.size()) + ", " + name);
    try { out[id] = std::make_shared<Sound> (open (id, 0)); }
    catch (const std::exception&) { lost.push_back (name); }
  }
  return out;
}

void ProjectFile::saveTo (const juce::File& folder) const {
  const auto to = folder.getChildFile (SOUNDS);
  if (! haveFolder (to)) throw std::runtime_error ("Nothing can be saved in " + folder.getFullPathName().toStdString() + ".");
  for (const auto& f : index["files"]) {
    const auto name = text (f, "file");
    const auto from = audio (name), target = to.getChildFile (str (name));
    if (from == juce::File() || from == target || (target.existsAsFile() && target.getSize() == from.getSize())) continue;
    if (! from.copyFileTo (target)) throw std::runtime_error ("There is no room for " + name + ".");
  }
  Json saved = index;
  saved["name"] = folder.getFileName().toStdString();
  saved["saved"] = juce::Time::getCurrentTime().toISO8601 (true).toStdString();
  saved["project"]["name"] = saved["name"];
  const auto text_ = saved.dump();
  // beside it first, so that the old one is not lost if this goes wrong half-way
  juce::TemporaryFile fresh (folder.getChildFile (INDEX));
  if (! fresh.getFile().replaceWithData (text_.data(), text_.size()) || ! fresh.overwriteTargetFileWithTemporary()) throw std::runtime_error ("Nothing can be saved in " + folder.getFullPathName().toStdString() + ".");
}

} // namespace daw
