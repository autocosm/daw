#pragma once
/* Does things that take time on a thread of its own, one after the other. What a job gives back is done by the owner's thread, in `tick`. */
#include <juce_core/juce_core.h>

#include <deque>
#include <functional>

namespace daw::edit {

class Worker : private juce::Thread {
public:
  using After = std::function<void()>;
  using Job = std::function<After()>;
  explicit Worker (const juce::String& name) : juce::Thread (name) {}
  ~Worker() override { finish(); }

  void add (Job j) {
    { const juce::ScopedLock sl (lock); jobs.push_back (std::move (j)); ++open; }
    if (! isThreadRunning()) startThread (juce::Thread::Priority::low);
    notify();
  }
  /* Whether anything is not done yet, or `tick` has not heard of it. */
  bool busy() const { const juce::ScopedLock sl (lock); return open > 0; }
  /* What the owner calls now and then. True if a job was done. */
  bool tick() {
    std::deque<After> now;
    { const juce::ScopedLock sl (lock); std::swap (now, after); }
    for (auto& f : now) { { const juce::ScopedLock sl (lock); --open; } if (f) f(); }
    return ! now.empty();
  }
  /* Ends after the job at hand, and leaves out the others. */
  void finish() { signalThreadShouldExit(); notify(); stopThread (-1); }
  /* For a job that takes long. */
  bool ending() const { return threadShouldExit(); }

private:
  void run() override {
    while (! threadShouldExit()) {
      Job j;
      { const juce::ScopedLock sl (lock); if (! jobs.empty()) { j = std::move (jobs.front()); jobs.pop_front(); } }
      if (! j) { wait (-1); continue; }
      auto f = j();
      j = nullptr;
      const juce::ScopedLock sl (lock);
      after.push_back (std::move (f));
    }
  }
  juce::CriticalSection lock;
  std::deque<Job> jobs;
  std::deque<After> after;
  int open = 0;
};

} // namespace daw::edit
