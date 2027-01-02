#pragma once
/* Plays a project through the sound card. Three threads take part besides the one that calls the functions here, which only leaves wishes:
   - the sound card's, which makes the sound. It takes no memory and never waits;
   - the planner, which makes a Show whenever the song, or the place to play from, is another one, and keeps its plan ahead of the sound.
     One is always ready, so that Play acts at once;
   - the reader, which gets long sounds from the disk before they are due, and lets go of what is no longer needed.

   After an edit, the new Show plays along for a moment before it is heard, so that echoes, held notes and compressors go on where they were,
   and then one fades into the other.

   What is played by hand (Hands.h) goes into the show that plays. While none does, it goes into one of a song that stands still (Still.h),
   which is only made once somebody plays, and only runs while there is something to hear. */
#include "Hands.h"
#include "Show.h"
#include "Still.h"

#include <optional>

namespace daw {

class Player {
public:
  Player();
  ~Player();

  /* Before the sound card starts, and with no block larger than `maxBlock` after that. What was open has to be opened again. */
  void prepare (double rate, int maxBlock, const juce::AudioWorkgroup& = {}, int usualBlock = 512);
  /* Changes to another project, or to the same one after an edit. If it is playing it goes on, or `at` a place in seconds. */
  void open (std::shared_ptr<const Project>, const SoundMap&, std::optional<double> at = {});
  /* The same for a project that is still to be made, which the planner does. It ends after `end` seconds. */
  using Maker = std::function<std::shared_ptr<const Project>()>;
  void open (Maker, double end, const SoundMap&, std::optional<double> at = {});
  /* Moves faders and the like, which is heard at once. False if the project has to be opened again for it to be heard. */
  bool steer (const Levels&);
  /* Turns settings of effects, which is heard at once where it can be. `whole` makes the song as it is now, for the next time that it is
     needed. Where it takes another show, as with a longer delay, that comes as soon as the one before is there. */
  void tweak (std::vector<Turned>, Maker whole);
  /* The same for what always takes another show, such as the settings of an instrument. */
  void refresh (Maker whole) { tweak ({}, std::move (whole)); }

  /* With `countIn`, a bar of the metronome comes first. */
  void play (bool countIn = false) { wish.count = countIn; wish.play = true; planner.notify(); }
  void stop() { wish.play = false; }
  bool playing() const { return wish.play; }
  /* Whether it plays, but the song has not begun yet. */
  bool counting() const { return wish.play && inCount; }
  void seek (double seconds);
  void setLoop (bool on);
  /* Goes round these seconds, and not the loop that the project has. */
  void setRange (double start, double end);
  /* Goes on after the end, as while something is recorded. Without this it only stops there by itself if it began before it. */
  void setEndless (bool on) { wish.endless = on; }
  void setMetronome (bool on) { wish.click = on; }
  void setVolume (double gain) { wish.volume = (float) gain; } // beside that of the project

  /* Where the song is that is heard now, as far as we know: the sound card takes some time as well. */
  double position() const { return std::max (0.0, (double) place / rate); }
  double length() const { return songEnd; }
  /* The same for a moment not long ago, in high resolution ticks, when the sound comes out of the speakers `late` seconds after it is made.
     It is below the place to play from while the metronome counts in, and nothing while the song stands still. */
  std::optional<double> heard (int64_t ticks, double late) const;
  Hands hands;
  Glass glass; // what one effect does, in what is heard now
  /* How often something from the disk, or of the plan, came too late. */
  int gaps() const { return missed; }
  /* How often it took longer to make a piece of the sound than it lasts. */
  int slow() const { return tooLong; }
  /* How many seconds the processor has worked on a strip of the song since the last call. `id` is empty for the master. */
  double worked (std::string_view id);
  /* The part of the time that there is which making the sound takes, from 0 to 1. */
  double load() const { return busy; }
  /* The same for the block that took the longest since the last call. Over 1 it came too late. */
  double longest() { return worst.exchange (0); }
  int helpers() const { return crew ? crew->helpers() : 0; }
  /* The loudest that a strip has played since the last call, on both sides. `id` is empty for the master. */
  std::pair<float, float> peak (std::string_view id);
  /* Why what was opened last cannot be played, as it says itself. Nothing if it can. */
  std::string refused() const;
  /* Whether Play would act at once. */
  bool ready() const;
  /* How many seconds beyond what has been played are planned and read from the disk, for a card that is faster than time. */
  double planned() const;

  /* For the sound card's thread. Fills both sides. */
  void process (float* left, float* right, int n) noexcept;

private:
  /* A stretch of the song with one time signature, for the metronome. */
  struct Beats { double start, beat; int many; };
  /* A show, and which wishes it fulfills. */
  struct Act {
    Act (const Project& p, const SoundMap& s, double r, int most, double at, const ShowOptions& o);
    Show show;
    const double end, from; // seconds
    const ShowOptions options;
    std::vector<Beats> beats;
    int64_t turn = 0, jump = 0;
    bool rests = false;            // the song stands still in it
    const Act* follows = nullptr;  // the one that it goes on from, without a stop,
    int64_t joins = 0;             // and after how many samples of that
    bool catching = false;         // it still plays unheard, to catch up with that one,
    int64_t base = 0;              // which was there when this began
    double worked = 0;             // seconds that this has taken
    std::atomic<int64_t> played { 0 };
    std::atomic<int64_t> fetched { 0 }; // up to where it has what it needs from the disk, in its own samples
    int over = 0, held = 0;        // samples of the last quanta that have not gone out yet, and how many those were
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
  void renew();
  void turnAll (const std::vector<std::shared_ptr<Act>>&);
  bool catchUp();
  void read();
  void render (Act&, float* left, float* right, int n, int64_t out, float gain = 1, bool seen = false) noexcept;
  void rest (float* left, float* right, int n, int64_t out) noexcept;
  void settle();
  void tell() noexcept;
  void beat (float* left, float* right, int n, int64_t played) noexcept;
  void strike (bool bar) noexcept { click = 0; clickHz = bar ? 1600 : 1000; }
  void ring (float* left, float* right, int n) noexcept;
  bool past (const std::pair<uint64_t, uint32_t>& since) const; // whether the sound card's thread has surely gone on

  double rate = 44100;
  int maxBlock = 512, fadeLength = 220;
  std::unique_ptr<Crew> crew;

  struct { std::atomic<bool> play { false }, loop { false }, count { false }, click { false }, endless { false }; std::atomic<float> volume { 1 }; } wish;
  std::atomic<int64_t> target { 0 };   // samples: where to play from
  std::atomic<int64_t> turn { 0 };     // goes up whenever another act is needed,
  std::atomic<int64_t> jump { 0 };     // and this as well when the one that plays has to end at once

  juce::CriticalSection lock;          // for what the planner and the reader share, and what is open. Never taken by the sound card's thread
  std::shared_ptr<const Project> project;
  Maker maker;                         // of the next one
  std::string wrong, stuck;            // why it could not be made, and why what was made cannot be played
  std::optional<Levels> levels;        // what was turned since it was opened
  std::vector<Turned> turned;          // effects that somebody turns, and nobody has heard of yet
  bool stale = false, anew = false;    // the project is not what is heard now: `maker` has that. `anew`: it takes another show
  std::optional<std::pair<double, double>> range;
  SoundMap sounds;
  std::vector<std::shared_ptr<Act>> acts;
  std::shared_ptr<Act> pending;        // not handed over yet, because the disk is still busy
  std::atomic<int64_t> built { -1 };  // the turn of the last one made
  int64_t bare = -1;                   // the turn that is not worth catching up for
  double took = .02;                   // seconds: how long it takes to make one
  double swift = 4;                    // how much faster than time one plays along unheard
  std::atomic<Act*> incoming { nullptr }, current { nullptr }, leaving { nullptr }; // `leaving` is still fading out
  int64_t version = 0;                 // of the project, the planner's
  struct { int64_t version = -1, place = 0; std::shared_ptr<const Project> project; } stood; // the song that stands still, as it was made last
  int64_t rested = -1;                 // the `stood` that has a show, counted by `stands`
  int64_t stands = 0;
  std::atomic<Act*> restNext { nullptr }, resting { nullptr }, restBefore { nullptr };

  // what the sound card's thread knows
  Act* act = nullptr;
  bool sounding = false;
  int fade = 0;          // samples left until it is silent, when something is about to change
  int blend = 0;         // samples left until the one before is gone
  std::vector<float> spareL, spareR;
  struct { int64_t at = -1, bar = 0, beat = 1, late = 0; } count; // in samples. `at` is -1 when there is none
  int64_t click = -1; double clickHz = 0; // samples since the last beat of the metronome
  float volume = 1;
  int64_t pressed = 0;   // where the song was when Play was pressed
  int64_t out = 0;       // all samples that ever went out
  float lent = 1;        // how much of what is played by hand goes into the act that plays,
  float calm = 0;        // and how much is heard of the one that stands still
  int turnover = 0;      // samples left until the one before that is gone
  int64_t quiet = 0;     // for how many samples it has been silent
  std::atomic<bool> inCount { false };
  std::atomic<int> lastBlock { 512 };

  std::atomic<int64_t> place { 0 };
  std::atomic<int64_t> ended { -1 };    // where it stopped by itself, at its end
  // when the last block began, and where the song was then, or NAN while it stands still. While `writing` is odd they are being written
  std::atomic<uint32_t> writing { 0 };
  std::atomic<int64_t> blockAt { 0 };
  std::atomic<double> blockSong { NAN };
  std::atomic<uint64_t> blocks { 0 };
  std::atomic<double> songEnd { 0 }, busy { 0 }, worst { 0 };
  std::atomic<int> missed { 0 }, tooLong { 0 };

  struct Old { std::unique_ptr<const Sound::Piece> piece; std::pair<uint64_t, uint32_t> since; };
  std::vector<Old> bin; // pieces that the sound card's thread may still be reading
  std::map<std::pair<const Sound*, int>, uint32_t> used; // when each piece was last wanted, in milliseconds

  Helper planner { "DAW plan", [this] { plan(); } }, reader { "DAW disk", [this] { read(); } };
};

} // namespace daw
