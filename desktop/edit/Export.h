#pragma once
/* A song as finished files: what the Export window of the Chrome version does (src/export.js), without the window. */
#include "Pool.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace daw::edit {

/* How loud to make a finished mix, and what each level is good for. */
struct Level { const char *id, *name; std::optional<double> lufs; const char* use; };
const std::vector<Level>& levels();

struct ExportPlan {
  bool each = false;         // a file for each bus, and one for the tracks that are on none
  bool mp3 = false;
  int bits = 24, kbps = 320; // of a WAV, or of an MP3
  double rate = 44100;
  bool loop = false;         // only the loop range
  bool effects = true;       // or all of them bypassed
  std::string level = "mix";
};

/* The files that come of one for each bus: an id for `render` and a name. */
std::vector<std::pair<std::string, std::string>> partsOf (const Song&);
/* What to know about them before. */
std::string aboutParts (const Song&);
/* Whether there is a loop to export. */
inline bool looped (const Song& s) { return s.loop.end - s.loop.start >= .1; }

/* Everything that it takes, so that it can go on in another thread while the song is edited. */
struct Export {
  Export (const Song&, const Pool&, ExportPlan, const juce::File& folder, const std::string& name);
  /* Makes the files, which takes time. `progress` gets a share from 0 to 1 and what is being done, and returning false ends it. Throws std::runtime_error
     with a sentence. No file is left behind then, and none that was there is written over: the new one gets another name. */
  using Progress = std::function<bool (double, const std::string&)>;
  struct Done { juce::File file; std::string saved, note; }; // a file, or a folder of them; "Saved X." and what there is to say about it
  Done run (const Progress&) const;

private:
  Done mix (const SoundMap&, const Progress&) const;
  Done buses (const SoundMap&, const Progress&) const;
  Song song;
  ExportPlan plan;
  juce::File folder;
  std::string name;
  std::map<std::string, Pool::Opener> openers;
  size_t missing = 0; // blocks
};

} // namespace daw::edit
