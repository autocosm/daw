#pragma once
/* Plays a project through the sound card. Three threads take part besides the one that calls the functions here, which only leaves wishes:
   - the sound card's, which makes the sound. It takes no memory and never waits;
   - the planner, which makes a Show whenever the song, or the place to play from, is another one, and keeps its plan ahead of the sound.
     One is always ready, so that Play acts at once;
   - the reader, which gets long sounds from the disk before they are due, and lets go of what is no longer needed. */
#include "Show.h"

namespace daw {

class Player {
public:
  Player();
  ~Player();

  /* Before the sound card starts, and with no block larger than `maxBlock` after that. What was open has to be opened again. */
  void prepare (double rate, int maxBlock, const juce::AudioWorkgroup& = {});
  /* Changes to another project, or to the same one after an edit. If it is playing it goes on. */
  void open (std::shared_ptr<const Project>, const SoundMap&);

  void play() { wish.play = true; planner.notify(); }
  void stop() { wish.play = false; }
  bool playing() const { return wish.play; }
  void seek (double seconds);
  void setLoop (bool on);
  void setVolume (double gain) { wish.volume = (float) gain; } // beside that of the project

  /* Where the song is that is heard now, as far as we know: the sound card takes some time as well. */
  double position() const { return std::max (0.0, (double) place / rate); }
  double length() const { return songEnd; }
  /* How often something from the disk, or of the plan, came too late. */
  int gaps() const { return missed; }
  /* The part of the time that there is which making the sound takes, from 0 to 1. */
  double load() const { return busy; }
  int helpers() const { return crew ? crew->helpers() : 0; }
  /* Whether Play would act at once. */
  bool ready() const;
  /* How many seconds beyond what has been played are planned and read from the disk, for a card that is faster than time. */
  double planned() const;

  /* For the sound card's thread. Fills both sides. */
  void process (float* left, float* right, int n) noexcept;

private:
  /* A show, and which wishes it fulfills. */
  struct Act {
    Act (const Project& p, const SoundMap& s, double r, int most, double at, const ShowOptions& o) : show (p, s, r, most, at, o), end (p.end()), from (at), loop (o.loop) {}
    Show show;
    const double end, from; // seconds
    const bool loop;
    int64_t turn = 0, jump = 0;
    const Act* follows = nullptr;  // the one that it goes on from, without a stop,
    int64_t joins = 0;             // and after how many samples of that
    std::atomic<int64_t> played { 0 };
    std::atomic<int64_t> fetched { 0 }; // up to where it has what it needs from the disk, in its own samples
    uint32_t made = 0;             // when, in milliseconds
    std::optional<std::pair<uint64_t, uint32_t>> left; // since when nobody has needed it, in blocks and milliseconds
  };
  struct Helper : juce::Thread {
    Helper (const juce::String& name, std::function<void()> f) : juce::Thread (name), task (std::move (f)) {}
    void run() override { while (! threadShouldExit()) { task(); wait (8); } }
    void end() { signalThreadShouldExit(); notify(); stopThread (10000); }
    std::function<void()> task;
  };
  void plan();
  std::shared_ptr<Act> build();
  void read();
  void renderSong (float* left, float* right, int n) noexcept;
  bool past (const std::pair<uint64_t, uint32_t>& since) const; // whether the sound card's thread has surely gone on

  double rate = 44100;
  int maxBlock = 512, fadeLength = 220;
  std::unique_ptr<Crew> crew;

  struct { std::atomic<bool> play { false }, loop { false }; std::atomic<float> volume { 1 }; } wish;
  std::atomic<int64_t> target { 0 };   // samples: where to play from
  std::atomic<int64_t> turn { 0 };     // goes up whenever another act is needed,
  std::atomic<int64_t> jump { 0 };     // and this as well when the one that plays has to end at once

  juce::CriticalSection lock;          // for what the planner and the reader share, and what is open. Never taken by the sound card's thread
  std::shared_ptr<const Project> project;
  SoundMap sounds;
  std::vector<std::shared_ptr<Act>> acts;
  std::shared_ptr<Act> pending;        // not handed over yet, because the disk is still busy
  int64_t built = -1;                  // the turn of the last one made
  double took = .02;                   // seconds: how long that takes
  std::atomic<Act*> incoming { nullptr }, current { nullptr };

  // what the sound card's thread knows
  Act* act = nullptr;
  bool sounding = false;
  int fade = 0;          // samples left until it is silent, when something is about to change
  int over = 0;          // samples of the last quanta that have not gone out yet
  int held = 0;          // how many those were
  float volume = 1;

  std::atomic<int64_t> place { 0 };
  std::atomic<uint64_t> blocks { 0 };
  std::atomic<double> songEnd { 0 }, busy { 0 };
  std::atomic<int> missed { 0 };

  struct Old { std::unique_ptr<const Sound::Piece> piece; std::pair<uint64_t, uint32_t> since; };
  std::vector<Old> bin; // pieces that the sound card's thread may still be reading
  std::map<std::pair<const Sound*, int>, uint32_t> used; // when each piece was last wanted, in milliseconds

  Helper planner { "DAW plan", [this] { plan(); } }, reader { "DAW disk", [this] { read(); } };
};

} // namespace daw
