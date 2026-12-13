#pragma once

#include "game/observer_state.hpp"
#include <chrono>
#include <optional>

namespace phi {
// Blocked gameplay delays the first sample. Muted gameplay consumes it silently.
enum class SoundEligibility { blocked, muted, audible };

// Only audible requests start the cooldown. Suppressed detections are never replayed.
class TreasureSound {
public:
  using Clock = std::chrono::steady_clock;

  explicit TreasureSound(bool enabled = true, int cooldown_ms = 1000);

  void set_cooldown(int cooldown_ms);

  bool update(
    TreasureState treasure,
    SoundEligibility eligibility,
    Clock::time_point now = Clock::now()
  );

private:
  bool enabled_;
  bool initialized_ = false;
  TreasureState previous_ = TreasureState::unknown;
  std::chrono::milliseconds cooldown_;
  std::optional<Clock::time_point> last_notification_;
};
} // namespace phi
