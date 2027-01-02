#pragma once
/* Threads that help to render one block of sound. The thread that calls `run` works along, and gets no further before all is done. */
#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>
#include <memory>
#include <vector>

namespace daw {

/* Work in parts, each of which may have to wait for others that come earlier in the list. */
class Job {
public:
  virtual ~Job() = default;
  /* Does parts until none is left that nobody has begun. Called by several threads at once. */
  virtual void work() noexcept = 0;
};

class Crew {
public:
  /* `live` threads run at the priority of the sound card's own, and have as long for a block: `seconds`. */
  Crew (int helpers, bool live, double seconds = 512 / 44100.);
  const double seconds;
  ~Crew();

  /* Has everybody work on a job, and returns once nobody does any more. Takes no locks. */
  void run (Job&) noexcept;
  int helpers() const { return (int) threads.size(); }
  /* On a Mac: joins the threads to those of the sound card, so that they are scheduled together. */
  void join (const juce::AudioWorkgroup&);

  /* How many helpers are worth having on this computer. */
  static int fitting() { return juce::jlimit (0, 15, juce::SystemStats::getNumPhysicalCpus() - 1); }
  /* A moment of waiting for another thread. `turns` counts them. */
  static void pause (int& turns) noexcept;

private:
  class Helper;
  std::vector<std::unique_ptr<Helper>> threads;
  std::atomic<Job*> job { nullptr };
  std::atomic<uint32_t> call { 0 };
  std::atomic<int> inside { 0 };
  std::atomic<bool> leaving { false };
  std::mutex groupLock;
  juce::AudioWorkgroup group;
  std::atomic<int> groupChange { 0 };
};

} // namespace daw
