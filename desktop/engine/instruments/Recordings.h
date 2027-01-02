#pragma once
/* What the Sampler plays: recordings of real instruments, and what src/sampler-library.js says about them, which is in the catalog.

   The recordings are no part of the app, since their license does not allow to pass them on. They are in a folder of the computer, as
   <folder>/<instrument>/<key>-<layer>.flac or .mp3. The app can get them there, see Originals.h. Each is read when a note first needs it, or all of them in the background, and then stays in memory. */
#include "../audio/Blocks.h"
#include "../Catalog.h"

#include <juce_core/juce_core.h>

#include <mutex>
#include <optional>
#include <set>

namespace daw::inst {

using audio::Sample, audio::SamplePtr;

class Recordings {
public:
  /* `loop`: a part at its end that goes round, brought to an even level, in seconds. `fall`: how fast it was dying away there, in decibels a second. */
  struct Zone { int key, layer; double gain, cents; std::optional<std::pair<double, double>> loop; double fall; };
  /* `tops`: the highest velocity of each layer. `free`: the lowest key without a damper. */
  struct Kit {
    std::string id, name;
    std::vector<int> tops;
    int free = 128, sides = 1;
    int64_t bytes = 0;
    std::vector<Zone> zones;
    int layerOf (double velocity) const;
    bool rings() const;
  };
  static const std::vector<Kit>& kits();
  static const Kit& kit (std::string_view id); // the first one if there is none by that name

  /* The recordings in a folder. It may also be the folder of a single instrument, or one that has them in "samples". */
  explicit Recordings (const juce::File&);
  ~Recordings();
  const juce::File folder;
  /* Whether there are some of an instrument, and which share of them is there, and in memory. */
  bool has (const Kit& k) const { return there (k) > 0; }
  double there (const Kit&) const;
  bool there (const Zone& z) const { const auto* s = slot (z); return s && s->there; }
  /* How much they take on the disk. */
  int64_t bytes (const Kit&) const;
  double loaded (const Kit&) const;
  /* The one for a key and a layer: the nearest key, and rather another layer than one that is far away. nullptr if there is none. */
  const Zone* zone (const Kit&, double note, int layer) const;
  /* Its sound. Waits while it is read. nullptr if it can't be. */
  SamplePtr sample (const Zone&) const;
  /* The same, if it has been read already. */
  SamplePtr held (const Zone&) const;
  /* Reads all of them in the background, the middle layer first. */
  void load (const Kit&) const;
  /* What is wrong with the files, or nothing. */
  std::string trouble (const Kit&) const;

  /* The ones that all Samplers play. A change counts from the next time playing begins. */
  static std::shared_ptr<const Recordings> current();
  static void use (std::shared_ptr<const Recordings>);

private:
  struct Slot { juce::File file; bool there = false; std::atomic<bool> ready { false }; bool tried = false; SamplePtr sound; std::mutex lock; };
  struct Reader;
  Slot* slot (const Zone&) const;
  std::map<const Zone*, std::unique_ptr<Slot>> slots;
  mutable std::mutex lock;
  mutable std::vector<std::unique_ptr<Reader>> readers;
  mutable std::set<const Kit*> asked;
};

/* Which layer a velocity plays, after the settings for touch. */
int layerAt (const Recordings::Kit&, const Settings&, double velocity);

} // namespace daw::inst
