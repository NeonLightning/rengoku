#pragma once
#include <atomic>
#include <cstdint>

namespace rengoku::cheats {
enum Option { Health, Elixir, Weapons, Cooldown, Kill, Overkill, Count };
struct Choice { const char *key; const char *label; };
inline constexpr Choice choices[] = {
    {"health", "Unlimited health"}, {"elixir", "Unlimited elixir"},
    {"weapons", "Unlimited weapon usage"}, {"cooldown", "Instant weapon cooldown"},
    {"kill", "One-hit kills"}, {"overkill", "One-hit full overkill"}};
static_assert(sizeof(choices) / sizeof(Choice) == Count);
inline std::atomic<unsigned> flags{0};
inline bool enabled(unsigned index) {
  return (flags.load(std::memory_order_relaxed) & (1u << index)) != 0;
}
inline void toggle(unsigned index) {
  flags.fetch_xor(1u << index, std::memory_order_relaxed);
}

// ULUS-10013. Resolve the local combatant just as the game does, including
// the active slot index. These hooks run on the guest thread only.
constexpr unsigned records = 0x2b6d7c, stride = 0x344, hp = 0x2f4;
template<class State> unsigned player(State &s) {
  if (s.memory_size <= 0x2b879e) return 0;
  unsigned slot = s.memory[0x2b879e];
  return slot < 8 ? s.memory_base + records + slot * stride : 0;
}

template<class State> void clearHeat(State &s, unsigned slot) {
  store32(s, slot + 0x64, 0); // accumulated heat
  store32(s, slot + 0x74, 0); // overheat lockout
}

// Clear after heat accumulation, before the game tests the lockout.
template<class State> void cooldown(State &s) {
  if (!enabled(Cooldown)) return;
  auto p = player(s), slot = s.gpr[16];
  auto offset = slot - p - 0x4c;
  if (p && offset < 5 * 0x88 && offset % 0x88 == 0)
    clearHeat(s, slot);
}

template<class State> void refill(State &s) {
  if (!flags.load(std::memory_order_relaxed)) return;
  auto p = player(s);
  if (!p || load32(s, s.gpr[4] + 0x54) != p) return;
  auto current = load32(s, p + hp), maximum = load32(s, p + hp + 4);
  if (!current || current > maximum) return;
  if (enabled(Health)) store32(s, p + hp, maximum);
  if (enabled(Elixir)) store32(s, p + 0x30c, 99999);
  if (enabled(Cooldown))
    for (unsigned i = 0; i < 5; ++i)
      clearHeat(s, p + 0x4c + i * 0x88);
  if (enabled(Weapons)) {
    for (unsigned i = 0; i < 5; ++i)
      for (unsigned j = 0; j < 5; ++j) {
        auto part = p + 0x4c + i * 0x88 + j * 0x14;
        if (load32(s, part + 4) != 0xffffffffu)
          store32(s, part + 8, load32(s, part + 12));
      }
  }
}

// Replace the pending usage value before the game mirrors it to inventory.
template<class State> void consume(State &s) {
  if (!enabled(Weapons)) return;
  auto p = player(s), part = s.gpr[16];
  auto offset = part - p - 0x4c;
  if (p && offset < 5 * 0x88 && offset % 0x88 < 100 && offset % 0x88 % 20 == 0)
    s.fpr[12] = load32(s, part + 12);
}

// Damage is finalized in s8 before kill rewards and HP subtraction.
// The overkill gauge saturates at negative maximum HP.
template<class State> void damage(State &s) {
  if (!flags.load(std::memory_order_relaxed)) return;
  auto p = player(s), target = s.gpr[22];
  auto offset = target - s.memory_base - records;
  auto &hit = s.gpr[30];
  if (!p || offset >= 8 * stride || offset % stride || int32_t(hit) <= 0) return;
  if (target == p) {
    if (enabled(Health)) hit = 0;
    return;
  }
  if (load32(s, s.gpr[29] + 0x98) != p) return;
  auto remaining = int32_t(load32(s, target + hp));
  auto maximum = int32_t(load32(s, target + hp + 4));
  if (maximum <= 0 || maximum > 0x3fffffff || remaining > maximum) return;
  if (enabled(Kill) && remaining > int32_t(hit)) hit = remaining;
  if (enabled(Overkill) && remaining <= int32_t(hit) && remaining > -maximum)
    hit = remaining + maximum;
}
} // namespace rengoku::cheats
