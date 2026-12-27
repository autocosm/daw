#pragma once
/* Writes MP3 files, with LAME. */
#include <juce_core/juce_core.h>

#include <memory>
#include <vector>

namespace daw {

class Mp3Writer {
public:
  /* `rate` is 32000, 44100 or 48000, and `kbps` one of 128, 192, 256 and 320. Throws std::runtime_error, also when the disk is full. */
  Mp3Writer (const juce::File&, double rate, int kbps);
  ~Mp3Writer();
  void write (const float* left, const float* right, int n);
  void close(); // and how much silence the format put before and after the sound, so that players can leave it out
private:
  void put (int bytes);
  struct Lame;
  std::unique_ptr<Lame> lame;
  juce::FileOutputStream out;
  std::vector<unsigned char> bytes;
  std::vector<float> l, r;
  bool open = true;
};

} // namespace daw
