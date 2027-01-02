#pragma once
/* A project as finished sound, faster than it plays: DAW.renderMix and DAW.renderBuses in src/export.js. */
#include "Show.h"

#include <optional>

namespace daw {

inline constexpr double TAIL = 12; // seconds: the longest time to wait for echoes to die away
inline const std::string REST = "rest"; // stands for every track that plays straight into the master

struct RenderOptions {
  double rate = 44100, from = 0;
  std::optional<double> to; // without it the whole song, with its last echoes
  std::vector<std::string> parts; // ids of buses or tracks, or REST, instead of the mix. All get the same length
  bool effects = true; // or all of them off, which leaves the time that they take
  int threads = 0; // 0: as many as fit this computer
  std::string probe; // the id of an effect: then there are two parts, what comes into it and what it hears of the track that it reacts to, as they arrive there
  bool likeChrome = false; // leaves out whatever a lane does at the very end and after it, as the Chrome version does
  int block = 512; // samples at a time, which becomes a multiple of 128. The result is the same with any
  std::function<bool (double)> progress; // from 0 to 1. Returning false ends it
};
struct Rendered { int64_t length = 0; float peak = 0; };

/* `sink` gets the sound of each part in order, a bit at a time. */
std::vector<Rendered> render (const Project&, const SoundMap&, const RenderOptions&, const std::function<void (int part, const float* left, const float* right, int n)>& sink);

/* Writes the same WAV files as the Chrome version, with 16, 24 or 32 bits; 32 is floating point. Throws when the disk is full. */
class WavWriter {
public:
  WavWriter (const juce::File&, double rate, int bits, int sides = 2);
  ~WavWriter();
  void write (const float* left, const float* right, int n); // with one side, `right` is not looked at
  void close();
private:
  void head();
  juce::FileOutputStream out;
  const uint32_t rate;
  const int bits, sides;
  uint64_t frames = 0;
  juce::Random random { 1 };
  std::vector<uint8_t> bytes;
};

} // namespace daw
