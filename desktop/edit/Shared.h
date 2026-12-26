#pragma once
/* A value that copies share until one of them changes it. An undo step, and what is handed to the player, is a copy of the whole song; this
   way it only costs what differs. */
#include <atomic>
#include <memory>
#include <utility>

namespace daw::edit {

template <class T> class Shared {
public:
  Shared() : value (std::make_shared<T>()) {}
  Shared (T v) : value (std::make_shared<T> (std::move (v))) {}
  const T& operator*() const { return *value; }
  const T* operator->() const { return value.get(); }
  const T* get() const { return value.get(); }
  /* To change it. The others keep what they have. */
  T& edit() {
    if (value.use_count() > 1) value = std::make_shared<T> (*value); else std::atomic_thread_fence (std::memory_order_acquire); // another thread may just have let go of it
    return *value;
  }
  bool same (const Shared& x) const { return value == x.value; } // and not only equal
  bool operator== (const Shared& x) const { return value == x.value || *value == *x.value; }
private:
  std::shared_ptr<T> value;
};

} // namespace daw::edit
