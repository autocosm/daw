#pragma once
/* Projects on disk, for the app: writing a song with its sounds into a folder, and keeping what has not been saved yet, for when the app or the
   computer stops. The form of a project folder is in engine/ProjectFile.h. */
#include "Pool.h"

namespace daw::edit {

struct Saved {
  std::map<std::string, juce::File> files; // where the sounds are now
  std::vector<std::string> lost;           // the names of those that are not there
};
/* Writes a song into a folder. A sound that is there already is left alone, so that saving again only writes what is new. Throws
   std::runtime_error with a sentence to show, and then what was there before can still be opened. */
Saved saveFolder (const Song&, const std::vector<Entry>&, const juce::File& folder, const std::function<void (const std::string&)>& told = {});

/* What a folder or a zip holds. */
struct Opened {
  Song song; // with an id of its own
  std::vector<Entry> entries;
  juce::File folder; // that it can be saved into again, which a zip has none of
};
/* Reads a folder, its project.json or a zip, which is unpacked into a folder in `room`. Throws as above. */
Opened openProject (const juce::File&, const juce::File& room);

/* The song that is being worked on, as it was a moment ago. */
class Rescue {
public:
  explicit Rescue (const juce::File& folder) : place (folder) {}

  /* Where the sounds go that a song has no folder for yet. */
  juce::File room (const std::string& songId) const { return place.getChildFile (juce::String (songId)); }
  void write (const Song&, const std::vector<Entry>&) const;

  /* What the app was doing. It is written before anything that may go wrong, so that the next start knows. */
  struct State {
    std::string id;         // of the song, or empty for none
    juce::File folder;      // that it was saved in
    bool unsaved = false;   // and changed since, or never saved. Then it is kept here
    bool opening = false;   // it was just being opened
  };
  void note (const State&) const;
  State state() const;
  /* The song that was kept. Throws if it cannot be read. */
  Opened read (const State&) const;
  /* Clears out what was kept of other songs. */
  void sweep (const std::string& keep) const;

private:
  juce::File place;
};

} // namespace daw::edit
