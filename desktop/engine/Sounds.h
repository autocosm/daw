#pragma once
/* The sounds of a project. Whatever a file is, the engine sees it at its own sample rate and in pieces of SIZE samples: a short sound
   has all of them in memory, and of a long one only those that are played soon, read from the disk as the song goes on. */
#include <juce_audio_formats/juce_audio_formats.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace daw {

/* Something that sound can be read from, at any place, by one thread at a time. */
class Source {
public:
  virtual ~Source() = default;
  int sides = 0; // 1 or 2
  double rate = 0;
  int64_t length = 0; // samples
  /* Fills `n` samples of every side from `start` on, which may reach over both ends: there it is silent. */
  void read (float* const* out, int64_t start, int n);
protected:
  virtual void fill (float* const* out, int64_t start, int n) = 0; // inside of the sound
};

struct Reading {
  /* The browser turns the upper half of 8 and 16 bit samples up by a hair, since it takes 32767 for full scale there and 32768 below.
     We do not, but the comparison with Chrome can ask for it. */
  bool likeChrome = false;
  juce::File cache; // a folder for sounds that have to be unpacked first, such as MP3; without one they go to the folder for temporary files
};

/* A file on disk. Throws std::runtime_error if it cannot be read. */
std::unique_ptr<Source> openFile (const juce::File&, const Reading&);
/* A short file, all of it, as its sides. */
std::vector<std::vector<float>> readWhole (const juce::File&, double& rate);
/* The same sound at another sample rate. Gives back what it got if that is its rate already. */
std::unique_ptr<Source> atRate (std::unique_ptr<Source>, double rate);
/* Two sounds as left and right. Of a stereo file both sides are used, or the one with sound. */
std::unique_ptr<Source> pairOf (std::unique_ptr<Source> left, std::unique_ptr<Source> right);
std::unique_ptr<Source> backward (std::unique_ptr<Source>);

class Sound {
public:
  static constexpr int BITS = 16, SIZE = 1 << BITS;
  static constexpr double LONG = 30; // seconds: anything shorter stays in memory

  struct Piece { std::vector<float> data; const float* side (int c) const { return data.data() + (size_t) c * SIZE; } };

  explicit Sound (std::unique_ptr<Source>);
  ~Sound();

  const int sides;
  const double rate;
  const int64_t length;
  const bool streamed;
  float first = 0; // the first sample of the left side

  double duration() const { return (double) length / rate; }
  int count() const { return (int) pieces.size(); }
  /* A piece if it is in memory, or null. Never waits. */
  const Piece* at (int i) const { return pieces[(size_t) i].load (std::memory_order_acquire); }
  /* Reads a piece if it is not there. Several threads may ask at once. */
  const Piece* need (int i);
  /* Takes a piece out of memory. The caller must know that nobody is playing it before the result goes away. */
  std::unique_ptr<const Piece> drop (int i);

private:
  std::unique_ptr<Source> source;
  std::mutex reading;
  std::vector<std::atomic<const Piece*>> pieces;
};

} // namespace daw
