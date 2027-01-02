#pragma once
/* The second half of De-Bleed: turns down, frequency by frequency, what is left of the other microphone's sound: src/debleed-core.js. Debleed.cpp has taken out
   before it what always arrives the same way.

   The sound is cut into short pieces that overlap, and each is taken apart into its frequencies. How loud the bleed must be at each is known: as loud as the other
   microphone is there, times what was learned. A frequency that is not much louder than that is bleed, and goes down by up to `duck`; one that is much louder
   stays as it is. Pieces that nothing is taken from are put back together as they were. Everything comes out `late` samples late, whatever is set. */
#include "../audio/Node.h"

#include <array>

namespace daw::fx {

/* How loud the bleed is beside the other microphone in bands of a sixth of an octave, from 25 Hz to about 23 kHz. */
inline constexpr double BLEED_FIRST = 25;
inline constexpr int BLEED_STEPS = 6, BLEED_BANDS = 60;
using BleedLevels = std::array<double, BLEED_BANDS>; // decibels

class Ducker final : public audio::Node {
public:
  static constexpr int SETTINGS = 17; // duck, sense, smooth, release, tail, cancel, low, high, and three times freq, amount, width
  static int late (double rate) { return rate > 64000 ? 4096 : 2048; }

  /* Inputs: the sound, and the other microphone's. `fast` works in pieces a quarter as long: closer in time, for drums, but rougher by frequency. */
  Ducker (audio::Context&, bool fast);
  /* What was learned, before and after the bleed was canceled in full, and how much of that Length lets through. */
  struct Profile { BleedLevels first, left; double reach = 1; bool operator== (const Profile&) const = default; };
  void tell (const std::optional<Profile>&);
  audio::Param& setting (size_t i) { return *set[i]; }
  void clear() override;

protected:
  void process() override;
  void rest() override;
  void reshape (int) override {}
  double tail() const override { return 3; }
  double latency() const override { return most / ctx.rate; }

private:
  using Row = std::vector<double>;
  void fft (Row& re, Row& im) const;
  void piece();
  void settle (); // brings `share` up to date
  const int most, n, hop, mask;
  const bool fast;
  int64_t at = 0;
  std::array<std::unique_ptr<audio::Param>, SETTINGS> set;
  std::array<double, SETTINGS> now {};
  bool stale = true, taken = false;
  std::array<std::vector<float>, 4> past;
  std::array<std::vector<float>, 2> made;
  std::vector<uint32_t> swap;
  Row cosine, sine, window, xr, xi, rr, ri, ref, even, bleed, clean, raw, share, gain;
  struct Known { Row first, left; double reach = 1; };
  std::shared_ptr<const Known> known;
};

} // namespace daw::fx
