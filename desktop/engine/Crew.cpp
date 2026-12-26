#include "Crew.h"

#include <thread>

#if JUCE_INTEL
 #include <immintrin.h>
#endif

namespace daw {

void Crew::pause (int& turns) noexcept {
  if (++turns > 4000) { std::this_thread::yield(); return; } // the other one may be waiting for this very core
 #if JUCE_INTEL
  _mm_pause();
 #elif JUCE_ARM && ! JUCE_MSVC
  __asm__ __volatile__ ("yield");
 #endif
}

class Crew::Helper : public juce::Thread {
public:
  Helper (Crew& c, bool live) : juce::Thread ("DAW helper"), crew (c) {
    if (! live || ! startRealtimeThread (RealtimeOptions().withApproximateAudioProcessingTime (512, 44100))) startThread (Priority::highest);
  }
  void run() override {
    const juce::ScopedNoDenormals fast;
    juce::WorkgroupToken token;
    int joined = 0;
    for (uint32_t heard = 0; ; ) {
      crew.call.wait (heard);
      heard = crew.call.load();
      if (crew.leaving) return;
      if (const int now = crew.groupChange; now != joined) { joined = now; const std::lock_guard lock (crew.groupLock); crew.group.join (token); }
      ++crew.inside; // first this, then a look at the job: see `run`
      if (Job* work = crew.job) work->work();
      --crew.inside;
    }
  }
private:
  Crew& crew;
};

Crew::Crew (int helpers, bool live) { for (int i = 0; i < helpers; i++) threads.push_back (std::make_unique<Helper> (*this, live)); }
Crew::~Crew() {
  leaving = true;
  ++call; call.notify_all();
  for (auto& t : threads) t->waitForThreadToExit (-1);
}
void Crew::join (const juce::AudioWorkgroup& g) { const std::lock_guard lock (groupLock); group = g; ++groupChange; }

void Crew::run (Job& j) noexcept {
  if (threads.empty()) { j.work(); return; }
  job = &j;
  ++call; call.notify_all();
  j.work();
  job = nullptr; // whoever wakes up only now finds nothing to do
  for (int turns = 0; inside > 0; ) pause (turns);
}

} // namespace daw
