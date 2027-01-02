#pragma once
/* Notes that somebody plays by hand: from the keys on screen, the computer's keyboard, or a MIDI keyboard. What is on the timeline is planned
   well ahead of time (see Show.h), and these cannot be. So each track that is played has a second instrument here, with the same settings, and
   its sound goes into the track before its effects, whichever graph is playing (Graph::lend).

   A thread of its own makes the notes, as that takes memory. It places each at the same short time after the key went down, so that the rhythm
   is kept: one block of the sound card, and what it takes to make a note.

   Short stretches of the recordings, for somebody who drags the playhead, come in the same way. */
#include "Graph.h"

#include <array>
#include <deque>
#include <mutex>

namespace daw {

class Hands {
public:
  Hands() = default;
  ~Hands() { end(); }

  /* While the sound card's thread is not running. */
  void prepare (double rate, int maxBlock);
  void end();
  /* The project whose instruments are played, as it is where the song stands (Still.h), and the whole of it, for its recordings. */
  void open (std::shared_ptr<const Project> still, std::shared_ptr<const Project> whole, const SoundMap&);
  std::function<std::optional<double>()> where; // in the song it is now, while it plays, for sequences that go along with it

  // ----- from any thread but the sound card's. A track is given by its id, and when it was, in high resolution ticks, may be a moment ago
  enum class Wheel { bend, mod, sustain }; // semitones, 0 to 1, and down from .5 on
  void on (const std::string& track, int note, double velocity, const std::string& part = {}, std::optional<int64_t> at = {}) { post ({ Word::on, track, note, velocity, part }, at); }
  void off (const std::string& track, int note, const std::string& part = {}, std::optional<int64_t> at = {}) { post ({ Word::off, track, note, 0, part }, at); }
  void turn (const std::string& track, Wheel w, double to, std::optional<int64_t> at = {}) { post ({ Word::turn, track, (int) w, to, {} }, at); }
  /* Makes the instrument of a track, so that its first note is not late. */
  void ready (const std::string& track) { post ({ Word::ready, track, 0, 0, {} }); }
  void silence() { post ({ Word::silence, {}, 0, 0, {} }); } // at once
  /* Sounds the recordings that are at a time in the song. */
  void scrub (double seconds) { post ({ Word::scrub, {}, 0, seconds, {} }); }
  /* When something was asked for last, in milliseconds, or never. */
  std::optional<uint32_t> asked() const { const auto x = wanted.load(); return x ? std::optional (x) : std::nullopt; }
  Glass* glass = nullptr; // for whoever looks at an instrument that is played
  std::mutex reading; // held while pieces of long sounds are read. Whoever throws them away needs it

  /* Whether something may be heard, for whoever decides if a graph has to run. */
  bool sounding() const { return loud; }

  // ----- for the sound card's thread
  /* A callback begins. `out` counts all samples that ever went out. */
  void begin (int64_t out, int n) noexcept;
  /* Gives a graph what is played, for `n` samples from `from` on, as loud as `gain` at the first, and by `rise` louder with each until it is 1. Graph::take ends that. */
  void lend (Graph&, int64_t from, int n, float gain, float rise) noexcept;

private:
  struct Word { enum Kind { on, off, turn, ready, silence, scrub } kind; std::string track; int note; double value; std::string part; int64_t at = 0; };
  /* A track that is played. */
  struct Player {
    Player (const Project&, const Channel&, double rate, int maxBlock, const inst::Files&);
    const std::string track, type;
    const Json source;
    const Glass::Name name;
    audio::Context ctx;
    fx::Hand hand;
    std::unique_ptr<inst::Instrument> instrument;
    Links links;                    // the effects of single drums
    std::unique_ptr<Kit> kit;
    bool pedal = false, old = false;
    double wheels[2] { 0, 0 };
    struct Hung { std::string slot; int note; inst::How how; };
    std::vector<Hung> hung;         // notes that only the pedal holds
    int64_t used = 0;               // when it was played last, in ticks
    std::atomic<int64_t> born { -1 }; // where its clock began, of all samples that ever went out
    // the sound card's
    int64_t last = 0;               // up to where there was sound
    std::vector<float> ring[2];
    Glass::Hand told;               // what it does now
    void produce (int64_t until, bool tell) noexcept;
  };
  /* A short stretch of the recordings. */
  struct Grain {
    std::vector<std::pair<std::string, Stereo>> parts; // by track
    int length = 0;
    int64_t born = -1; // the sound card's
    std::atomic<bool> over { false };
  };
  void post (Word, std::optional<int64_t> at = {});
  void grain (double seconds);
  void run();
  void work (const Word&);
  void renew();
  Player* player (const std::string& track);
  void advance (Player&, int64_t at);
  int64_t due (const Player&, int64_t at) const;
  struct Beat { int64_t began = 0, out = 0; int n = 512; };
  Beat beat() const;
  void dismiss (std::unique_ptr<Player>&);

  static constexpr size_t MOST = 8, GRAINS = 6, TRACKS = 64; // at once
  double rate = 44100;
  int maxBlock = 512;
  std::mutex door;                  // for what comes in. Never taken by the sound card's thread
  std::deque<Word> words;
  struct Set { std::shared_ptr<const Project> still, whole; SoundMap sounds; };
  Set opened, set;                  // the newest, and the one that the worker uses
  std::atomic<uint32_t> wanted { 0 };
  struct Worker : juce::Thread {
    explicit Worker (Hands& h) : juce::Thread ("DAW hands"), hands (h) {}
    void run() override { while (! threadShouldExit()) { hands.run(); wait (hands.players.empty() && hands.grains.empty() && hands.gone.empty() ? -1 : 40); } }
    Hands& hands;
  } worker { *this };

  std::vector<std::unique_ptr<Player>> players; // the worker's
  std::vector<std::unique_ptr<Grain>> grains;
  struct Gone { std::unique_ptr<Player> player; std::unique_ptr<Grain> grain; uint64_t since; int64_t time; };
  std::vector<Gone> gone;
  double took = .001;               // seconds: how long it took to make a note lately
  std::array<std::atomic<Player*>, MOST> seats {};
  std::array<std::atomic<Grain*>, GRAINS> scraps {};
  std::atomic<uint64_t> calls { 0 };
  std::atomic<bool> loud { false };
  // when the last callback began, in high resolution ticks, and where. While `writing` is odd they are being written
  std::atomic<uint32_t> writing { 0 };
  std::atomic<int64_t> began { 0 }, place { 0 };
  std::atomic<int> block { 512 };
  // the sound card's
  struct Lent { std::string_view id; Stereo sound; };
  std::vector<Lent> lent;
};

} // namespace daw
