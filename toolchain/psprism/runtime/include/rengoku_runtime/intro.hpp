#pragma once

namespace rengoku::intro {
inline bool skipLogos = false;

// The startup controller still needs its setup and readiness checks (7-8).
// Omit the first fade and advance past both logos once loading completes.
template<class State> void advance(State &s) {
  if (!skipLogos) return;
  const auto field = s.gpr[4] + 0x48;
  const auto phase = load16(s, field);
  if (phase == 6) store16(s, field, 7);
  if (phase == 9) store16(s, field, 15);
}

template<class State> void hideLogos(State &s) {
  if (!skipLogos) return;
  const auto phase = load16(s, s.gpr[4] + 0x48);
  if (phase >= 7 && phase <= 14) s.gpr[5] = 1;
}
} // namespace rengoku::intro
