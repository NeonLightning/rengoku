#pragma once
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

namespace checkpoint {
struct Park {};
struct InterruptedWait {};
inline std::atomic_bool requested{};
inline std::mutex mutex;
inline std::condition_variable changed;
inline std::unordered_map<int, psprecomp::State*> active;
inline std::unordered_set<int> parked;
inline thread_local unsigned callback_depth{};
inline thread_local bool interrupts_enabled_at_park = true;
struct CallbackScope {
  CallbackScope() { ++callback_depth; }
  ~CallbackScope() { --callback_depth; }
};
inline bool pending() { return requested.load(std::memory_order_acquire); }
inline void boundary() {
  if (pending() && callback_depth == 0) throw Park{};
}
inline void interrupt_wait() {
  if (pending() && callback_depth == 0) throw InterruptedWait{};
}
struct Registration {
  int uid;
  Registration(int id, psprecomp::State& state) : uid(id) {
    std::lock_guard lock(mutex);
    active[uid] = &state;
    changed.notify_all();
  }
  ~Registration() {
    std::lock_guard lock(mutex);
    active.erase(uid);
    parked.erase(uid);
    changed.notify_all();
  }
};
inline void park(int uid) {
  std::unique_lock lock(mutex);
  parked.insert(uid);
  changed.notify_all();
  changed.wait(lock, [] { return !pending(); });
  parked.erase(uid);
}
inline void resume() {
  requested.store(false, std::memory_order_release);
  changed.notify_all();
}
} // namespace checkpoint
