#pragma once
/* The sound of many strips at once, each as its effects leave it and before its pan and fader, for whoever draws the whole mix. And what some effects tell
   about themselves, such as how far a compressor turns down now. The sound's thread writes, somebody else reads the last of it, and nobody waits for
   anybody, as in Glass.h. */
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace daw {

class Ears {
public:
  static constexpr int LONG = 1 << 14, VALUES = 16; // samples of sound
  using Name = uint64_t; // see Glass::of

  struct Ear {
    std::atomic<Name> who { 0 };
    std::atomic<int64_t> written { 0 }; // samples so far
    std::vector<std::atomic<float>> l = std::vector<std::atomic<float>> (LONG), r = std::vector<std::atomic<float>> (LONG);
  };
  struct Tale {
    std::atomic<Name> who { 0 };
    std::array<std::atomic<float>, VALUES> values {};
  };

  // ----- for whoever listens, and always from the same thread
  /* Listens to these strips and effects from now on, and to no others. */
  void listen (const std::vector<Name>& strips, const std::vector<Name>& effects) { ears.keep (strips); tales.keep (effects); }
  const Ear* ear (Name strip) const { return ears.find (strip); }
  const Tale* tale (Name effect) const { return tales.find (effect); }

  // ----- for the sound's threads, each of which has a strip of its own. Sides that are missing are silent
  void add (Name strip, const float* l, const float* r, int n) noexcept {
    auto* e = ears.find (strip);
    if (! e) return;
    const auto from = e->written.load (std::memory_order_relaxed);
    for (auto [ring, x] : { std::pair { &e->l, l }, { &e->r, r } }) for (int i = 0; i < n; i++) (*ring)[(size_t) ((from + i) & (LONG - 1))].store (x ? x[i] : 0, std::memory_order_relaxed);
    e->written.store (from + n, std::memory_order_release);
  }
  bool curious() const noexcept { return tales.many.load (std::memory_order_acquire) > 0; }
  Tale* asks (Name effect) const noexcept { return tales.find (effect); }

private:
  /* Places that stay where they are once they are there, so that they can be looked through while another one is added. */
  template <class T> struct Shelf {
    static constexpr size_t MOST = 512;
    std::array<std::atomic<T*>, MOST> all {};
    std::atomic<int> many { 0 };
    std::vector<std::unique_ptr<T>> own;
    T* find (Name who) const noexcept {
      if (! who) return nullptr;
      const int n = many.load (std::memory_order_acquire);
      for (int i = 0; i < n; i++) if (auto* x = all[(size_t) i].load (std::memory_order_relaxed); x->who.load (std::memory_order_relaxed) == who) return x;
      return nullptr;
    }
    void keep (const std::vector<Name>& names) {
      for (auto& x : own) { bool stays = false; for (const auto n : names) stays = stays || n == x->who.load(); if (! stays) x->who = 0; }
      for (const auto n : names) {
        if (! n || find (n)) continue;
        T* to = nullptr;
        for (auto& x : own) if (! to && x->who.load() == 0) to = x.get();
        if (to) { to->who = n; continue; }
        if (own.size() == MOST) return;
        own.push_back (std::make_unique<T>());
        own.back()->who = n;
        all[own.size() - 1].store (own.back().get(), std::memory_order_relaxed);
        many.store ((int) own.size(), std::memory_order_release);
      }
    }
  };
  Shelf<Ear> ears;
  Shelf<Tale> tales;
};

} // namespace daw
