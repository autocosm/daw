#pragma once
/* Plays a project through the sound card. One thread, the sound card's, makes the sound and never waits; another one reads long sounds
   from the disk ahead of it and clears up what is no longer needed; everybody else only leaves wishes, such as where to play from. */
#include "Graph.h"

namespace daw {

class Player : private juce::Thread {
public:
  Player();
  ~Player() override;

  /* Before the sound card starts, and with no block larger than `maxBlock` after that. What was open has to be opened again. */
  void prepare (double rate, int maxBlock, const juce::AudioWorkgroup& = {});
  /* Changes to another project, or to the same one after an edit. If it is playing it goes on. */
  void open (std::shared_ptr<const Project>, const SoundMap&);

  void play() { wish.play = true; notify(); }
  void stop() { wish.play = false; }
  bool playing() const { return wish.play; }
  void seek (double seconds);
  void setLoop (bool on) { wish.loop = on; }
  void setVolume (double gain) { wish.volume = (float) gain; } // beside that of the project

  /* Where the song is that is heard now, as far as we know: the sound card takes some time as well. */
  double position() const;
  double length() const { return songEnd; }
  /* How often something from the disk came too late. */
  int gaps() const;
  /* The part of the time that there is which making the sound takes, from 0 to 1. */
  double load() const { return busy; }
  int helpers() const { return crew ? crew->helpers() : 0; }

  /* For the sound card's thread. Fills both sides. */
  void process (float* left, float* right, int n) noexcept;

private:
  struct Song { std::unique_ptr<Graph> graph; double end = 0; int64_t loopStart = 0, loopEnd = 0; };
  void run() override;
  void stream();
  void begin (int64_t frame) noexcept;
  void renderSong (float* left, float* right, int n) noexcept;

  double rate = 44100;
  int maxBlock = 512, fadeLength = 220;
  std::unique_ptr<Crew> crew;

  struct { std::atomic<bool> play { false }, loop { false }; std::atomic<float> volume { 1 }; std::atomic<int64_t> seek { -1 }; } wish;

  // songs on their way to the sound card's thread and back
  std::atomic<Song*> incoming { nullptr }, outgoing { nullptr };
  Song* song = nullptr; // what is playing. Belongs to the sound card's thread
  juce::CriticalSection lock; // for the two below, never taken by that thread
  Song* newest = nullptr;
  std::vector<std::unique_ptr<Song>> unused;

  // what the sound card's thread knows
  bool sounding = false;
  int fade = 0;          // samples left until it is silent, when something is about to change
  int64_t now = 0, begun = 0, round = 0;
  float volume = 1;
  bool again = false;    // the song has come back to the start of its loop
  int waited = 0;        // samples, for the disk

  std::atomic<int64_t> place { 0 }, asked { 0 }, ready { -1 };
  std::atomic<int> request { 0 }, answered { 0 };
  std::atomic<uint64_t> blocks { 0 };
  std::atomic<double> songEnd { 0 }, busy { 0 };
  std::atomic<int> missed { 0 };

  struct Old { std::unique_ptr<const Sound::Piece> piece; uint64_t block; uint32_t clock; };
  std::vector<Old> bin; // pieces that the sound card's thread may still be reading
  std::map<std::pair<const Sound*, int>, uint32_t> used; // when each piece was last wanted, in milliseconds
};

} // namespace daw
