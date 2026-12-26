#pragma once
/* The sounds of the projects that are open: where the file of each is, the sound itself for the engine, and its peaks for drawing it. They are
   read in the background, and are there from the `tick` after that. */
#include "../engine/ProjectFile.h"
#include "Song.h"
#include "Worker.h"

namespace daw::edit {

/* The lowest and the highest sample of every STEP, for each side. */
struct Peaks {
  static constexpr int STEP = 256;
  int sides = 1;
  double rate = 44100;
  int64_t length = 0;
  struct Pair { float lo, hi; };
  std::vector<Pair> side[2];
  static std::shared_ptr<const Peaks> of (Source&, const std::function<bool()>& stop);
};

/* What a project says of a sound: that it is a file, or two others as left and right, or another one backward. */
struct Entry {
  std::string id, name;
  juce::File file;
  std::string pair[2], back;
  bool isPair() const { return ! pair[0].empty(); }
};

/* The ids of the sounds that a song names. */
std::vector<std::string> soundsOf (const Song&);

class Pool {
public:
  /* `unpacked` is a folder for sounds such as MP3, which are unpacked once. */
  explicit Pool (const juce::File& unpacked) : cache (unpacked) {}
  const juce::File& unpacked() const { return cache; }

  struct Item : Entry {
    std::shared_ptr<Sound> sound;
    std::shared_ptr<const Peaks> peaks;
    bool missing = false; // it cannot be read, or there is no file
    double seconds = 0;   // how long it is, where somebody has said so already
  };
  const Item* get (std::string_view id) const;
  /* Takes note of a sound, or of where it is now. */
  void put (Entry, double seconds = 0);
  /* How long a sound is, in seconds, or 0 if that is not known yet. */
  double length (std::string_view id) const;
  /* Two sounds as left and right, or a sound backward, which backward twice is the first one again. They give back the id. */
  std::string pair (const std::string& left, const std::string& right, const std::string& name);
  std::string reverse (const std::string& id, const std::string& name);
  /* How to open a sound, whatever it is made of, for another thread. Empty if there is no way. */
  using Opener = std::function<std::unique_ptr<Source>()>;
  Opener opener (const std::string& id) const { return opener (id, 0); }
  /* The sound card's rate, which the engine wants everything at. */
  void setRate (double);
  /* Has these read, those that are not there yet. */
  void want (const std::vector<std::string>& ids);
  /* The sounds of a song that are there already. */
  SoundMap sounds (const Song&) const;
  /* These sounds, with what they are made of. */
  std::vector<Entry> entries (const std::vector<std::string>& ids) const;
  /* The names of those that cannot be played. */
  std::vector<std::string> lost (const std::vector<std::string>& ids) const;
  /* Lets go of every file. They are read again when they are wanted. */
  void release();

  bool busy() const { return worker.busy(); }
  bool tick() { return worker.tick(); }

private:
  Opener opener (const std::string& id, int depth) const;
  juce::File cache;
  std::map<std::string, Item, std::less<>> items;
  std::set<std::string> asked;
  double rate = 48000; // until there is a sound card
  int64_t age = 0; // goes up when what is being read is not wanted any more
  Worker worker { "DAW sounds" };
};

} // namespace daw::edit
