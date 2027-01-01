#pragma once
/* Projects on disk, the same as in the Chrome version (src/project-file.js): a folder with project.json and the sounds under Audio/, or
   a zip of that folder. Either version opens what the other has saved. */
#include "Graph.h"

namespace daw {

/* Makes a folder and those around it, and says whether it is there. Several threads may want the same one at the same moment: JUCE then tells all but the
   first that it failed. */
bool haveFolder (const juce::File&);

class ProjectFile {
public:
  /* Opens a folder, the project.json in it, or a zip. Throws std::runtime_error with a sentence to show. A zip is unpacked into `unpackInto`,
     where it stays, or into a folder that goes when this does. */
  explicit ProjectFile (const juce::File&, const juce::File& unpackInto = {});
  ~ProjectFile();

  const juce::File place; // the folder or the zip
  Project project;
  Json index; // all of project.json

  /* The sounds that the blocks use, at a sample rate. Those that cannot be read are left out and named in `lost`. `told` hears how far it is. */
  SoundMap sounds (double rate, bool likeChrome = false, const std::function<void (const std::string&)>& told = {});
  std::vector<std::string> lost;

  /* Saves the project into another folder, with its sounds. What is there already and of the same size is left alone. */
  void saveTo (const juce::File& folder) const;

  /* Where a sound is that the index gives this file name, or no file. */
  juce::File audio (const std::string& name) const;

private:
  juce::File base, temporary; // the folder with project.json, and one that goes when this does
};

} // namespace daw
