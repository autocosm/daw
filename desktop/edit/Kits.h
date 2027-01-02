#pragma once
/* The drum kits that somebody has saved, for all projects: a folder with a list of them, and copies of the sound files that they play, since the project
   that those came from may go away. A kit is what its drums sound like, and nothing of the project, such as where they play. */
#include "Pool.h"

namespace daw::edit {

class Kits {
public:
  explicit Kits (juce::File f) : folder (std::move (f)) { read(); }
  std::vector<std::string> names() const;
  /* Whether there is one of this name, however it is written, and what it is called. */
  std::optional<std::string> find (const std::string& name) const;
  /* Keeps these drums, in place of a kit with that name. False if something could not be written. */
  bool save (const std::string& name, const Json& pads, const Pool&);
  bool remove (const std::string& name);
  /* The drums of a kit, or nothing. Their sounds that the pool does not have yet are copied into `room` and put there. */
  Json open (const std::string& name, Pool&, const juce::File& room) const;
private:
  void read();
  bool write();
  juce::File folder;
  Json all = Json::array(); // { name, pads, sounds: [{ id, name, file, pair, back }] }
};

} // namespace daw::edit
