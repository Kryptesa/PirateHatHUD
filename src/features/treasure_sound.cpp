#include "features/treasure_sound.hpp"

namespace phi {
TreasureSound::TreasureSound(bool enabled, int cooldown_ms)
  : enabled_(enabled) {
  set_cooldown(cooldown_ms);
}

void TreasureSound::set_cooldown(int cooldown_ms) {
  cooldown_ = std::chrono::milliseconds(cooldown_ms < 0 ? 1000 : cooldown_ms);
}

bool TreasureSound::update(
  TreasureState treasure,
  SoundEligibility eligibility,
  Clock::time_point now
) {
  const bool first_sample =
    !initialized_ && eligibility != SoundEligibility::blocked && treasure != TreasureState::unknown;
  const bool activated =
    treasure == TreasureState::active && (first_sample || previous_ == TreasureState::inactive);
  previous_ = treasure;
  initialized_ |= first_sample;

  if (
    !activated ||
    !enabled_ ||
    eligibility != SoundEligibility::audible ||
    (last_notification_ && now - *last_notification_ < cooldown_)
  ) {
    return false;
  }

  last_notification_ = now;

  return true;
}
} // namespace phi
