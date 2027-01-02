#pragma once
/* Gets the recordings of the Sampler from where they are published, and makes them ready, in the background. Only when somebody asks for it: nothing else in the
   app goes to the network. What has arrived stays, so the next time goes on from there. */
#include "../engine/instruments/Originals.h"

#include <atomic>
#include <functional>

namespace daw::edit {

using inst::Originals, inst::Recordings;

class Fetch {
public:
  /* Gives back what is at an address. Tells how much more has come, and gives up if the answer to that is no. Throws if it can't be had. */
  using Load = std::function<juce::MemoryBlock (const juce::String& address, const std::function<bool (int64_t more)>&)>;
  explicit Fetch (Load = net, const Originals& = Originals::all());
  ~Fetch();
  /* Gets what a folder has not got, of all instruments, and this one first. */
  void begin (const juce::File& folder, std::string_view first = {});
  void stop();
  /* Call this many times a second. */
  void tick();
  bool busy() const { return run != nullptr; }
  /* How far it is, from 0 to 1, with an instrument that is not complete yet. */
  std::optional<double> making (std::string_view kit) const;
  /* How much there is to get for a folder, in bytes. */
  int64_t left (const Recordings&) const;

  std::function<void (const Recordings::Kit&)> arrived;  // one is complete, and its folder can be read again
  std::function<void (const std::string& wrong)> over;   // nothing more comes: all is there, or something went wrong. Not after `stop`
  Load load;
  static juce::String addressOf (const Originals& o, const Originals::One& x) { return o.from + juce::URL::addEscapeChars (x.path, false).replace ("%2F", "/"); }
  static juce::MemoryBlock net (const juce::String& address, const std::function<bool (int64_t)>&);

private:
  struct Run;
  struct Hand;
  const Originals& what;
  std::shared_ptr<Run> run;
  std::vector<std::unique_ptr<Hand>> hands, olds;
};

} // namespace daw::edit
