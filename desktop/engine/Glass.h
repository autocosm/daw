#pragma once
/* What one effect does right now, for whoever draws it: the sound before and after it, what it reacts to, and a few values of its own, such as how far
   it turns down. The sound's thread writes all of this into rings as it goes, and only for the effect that is looked at. Somebody else reads the last
   of it, and nobody waits for anybody. `written` is raised after each quantum, so what was written long before it can be read as it is. */
#include "Ears.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace daw {

class Glass {
public:
  static constexpr int LONG = 1 << 15, MANY = 16, STEP = 128; // samples of sound; values; samples for each of those
  enum Side { inL, inR, outL, outR, earL, earR, otherL, otherR, SIDES };
  using Name = uint64_t;
  /* A short name for an id. Nothing is 0. */
  static constexpr Name of (std::string_view id) { if (id.empty()) return 0; Name h = 14695981039346656037ull; for (const char c : id) h = (h ^ (unsigned char) c) * 1099511628211ull; return h ? h : 1; }

  // ----- for whoever looks
  /* Which effect, and which strip beside it, as its effects leave it. Empty for none. */
  void look (std::string_view effect, std::string_view strip = {}) { wanted = of (effect); beside = of (strip); }
  /* Stops, unless somebody looks at something else already. */
  void leave (std::string_view effect) { auto was = of (effect); if (wanted.compare_exchange_strong (was, 0)) beside = 0; }
  /* What a track plays goes by this name, before its effects. What comes in and what goes out is then the same. */
  static std::string instrument (std::string_view track) { return "instrument of " + std::string (track); }
  int64_t count() const { return written.load (std::memory_order_acquire); } // samples so far
  int64_t others() const { return also.load (std::memory_order_acquire); }   // and of the strip beside it
  /* One sample that was written a moment ago, and a value during its quantum. */
  float at (Side s, int64_t sample) const { return sound[(size_t) s][(size_t) (sample & (LONG - 1))].load (std::memory_order_relaxed); }
  float value (int k, int64_t sample) const { return values[(size_t) k][(size_t) ((sample / STEP) & (STEPS - 1))].load (std::memory_order_relaxed); }

  Ears ears; // all strips at once

  // ----- for the sound's thread
  /* What an effect tells about one quantum. */
  struct Now { const float* ear[2] { nullptr, nullptr }; std::array<float, MANY> values {}; };
  /* What is played by hand on the instrument that is looked at. Whoever plays it leaves that here before each block, for the strip that it goes into. */
  struct Hand { bool there = false; Now now; std::array<float, STEP> ear {}; } hand;
  bool sees (Name effect) const { return effect == wanted.load (std::memory_order_relaxed); }
  bool seesBeside (Name strip) const { return strip == beside.load (std::memory_order_relaxed); }
  /* A quantum of it. Sides that are missing are silent. */
  void add (const float* l, const float* r, const float* outL_, const float* outR_, const Now& now) {
    const auto from = written.load (std::memory_order_relaxed);
    const float* all[] { l, r, outL_, outR_, now.ear[0], now.ear[1] };
    for (size_t s = 0; s < 6; s++) put (s, all[s], from, STEP);
    for (size_t k = 0; k < MANY; k++) values[k][(size_t) ((from / STEP) & (STEPS - 1))].store (now.values[k], std::memory_order_relaxed);
    written.store (from + STEP, std::memory_order_release);
  }
  void addBeside (const float* l, const float* r, int n) {
    const auto from = also.load (std::memory_order_relaxed);
    put (otherL, l, from, n); put (otherR, r, from, n);
    also.store (from + n, std::memory_order_release);
  }

private:
  static constexpr int STEPS = LONG / STEP;
  void put (size_t side, const float* x, int64_t from, int n) { auto& ring = sound[side]; for (int i = 0; i < n; i++) ring[(size_t) ((from + i) & (LONG - 1))].store (x ? x[i] : 0, std::memory_order_relaxed); }
  using Ring = std::vector<std::atomic<float>>;
  std::array<Ring, SIDES> sound { Ring (LONG), Ring (LONG), Ring (LONG), Ring (LONG), Ring (LONG), Ring (LONG), Ring (LONG), Ring (LONG) };
  std::array<std::array<std::atomic<float>, STEPS>, MANY> values {};
  std::atomic<Name> wanted { 0 }, beside { 0 };
  std::atomic<int64_t> written { 0 }, also { 0 };
};

} // namespace daw
