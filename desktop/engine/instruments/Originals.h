#pragma once
/* Where the recordings of the Sampler come from: files of Open Samples (https://github.com/pumodi/open-samples), which the app downloads when somebody asks for
   them, and makes ready on the computer. So nobody passes anything on, which their license leaves open for changed files.

   What is made of a file is the same as in docs/tools/samples.py, which makes those of the Chrome version and has found the loops: silence before the sound is cut,
   single keys are brought to the middle, and a loop is evened out. It is kept as FLAC and not as MP3, so a bit better. */
#include "Recordings.h"

namespace daw::inst {

struct Originals {
  struct One { const Recordings::Zone* zone; int64_t size; juce::String sum, path; }; // `sum`: its SHA-256
  juce::String from; // what comes before every path. It names one state of Open Samples, which never changes
  std::map<std::string, std::vector<One>, std::less<>> kits;
  const std::vector<One>& of (const Recordings::Kit& k) const { return kits.at (k.id); }
  /* The ones that the app is made for. */
  static const Originals& all();
};

/* The sides of a file as WAV or NCW, the compressed format of Kontakt. Throws std::runtime_error if it is neither. */
std::vector<std::vector<float>> unpacked (const juce::MemoryBlock&);
/* The same, ready to be played. */
std::vector<std::vector<float>> prepared (const Recordings::Zone&, const std::vector<std::vector<float>>&);
/* Writes it as the recording of a zone into a folder, all at once. Throws std::runtime_error if that can't be done. */
void keep (const Recordings::Zone&, const std::vector<std::vector<float>>&, const juce::File& folder);

} // namespace daw::inst
