#include "features/treasure_sound.hpp"

#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c)) {                                                                                    \
      return __LINE__;                                                                             \
    }                                                                                              \
  } while (false)

int main() {
  using enum phi::SoundEligibility;
  using phi::TreasureSound;
  using phi::TreasureState;
  using namespace std::chrono_literals;
  const auto t = TreasureSound::Clock::time_point{};

  TreasureSound sound;
  CHECK(!sound.update(TreasureState::unknown, audible, t));
  CHECK(sound.update(TreasureState::active, audible, t)); // First detection after loading notifies.
  CHECK(!sound.update(TreasureState::active, audible, t));
  CHECK(!sound.update(TreasureState::inactive, audible, t + 1s));
  CHECK(sound.update(TreasureState::active, audible, t + 1s));
  CHECK(!sound.update(TreasureState::active, audible, t + 2s)); // No repeats while active.
  CHECK(!sound.update(TreasureState::unknown, audible, t + 3s));
  CHECK(!sound.update(TreasureState::active, audible, t + 3s)); // Recovery is silent too.
  CHECK(!sound.update(TreasureState::inactive, audible, t + 3s));
  CHECK(sound.update(TreasureState::active, audible, t + 3s));

  TreasureSound loading;
  CHECK(!loading.update(TreasureState::unknown, blocked, t));
  CHECK(!loading.update(TreasureState::active, blocked, t)); // Loading/menu still suppress audio.
  CHECK(!loading.update(TreasureState::active, blocked, t + 1s));
  CHECK(loading.update(TreasureState::active, audible, t + 2s)); // First eligible gameplay sample.
  CHECK(!loading.update(TreasureState::active, blocked, t + 3s));
  CHECK(!loading.update(TreasureState::active, audible, t + 4s)); // No replay on later menu exits.

  TreasureSound empty_loading;
  CHECK(!empty_loading.update(TreasureState::active, blocked, t));
  CHECK(!empty_loading.update(TreasureState::inactive, audible, t + 1s));
  CHECK(!empty_loading.update(TreasureState::inactive, audible, t + 2s));
  CHECK(empty_loading.update(TreasureState::active, audible, t + 3s));

  TreasureSound gated;
  CHECK(!gated.update(TreasureState::inactive, audible, t));
  CHECK(!gated.update(TreasureState::active, blocked, t));      // Menu, focus or mod gating.
  CHECK(!gated.update(TreasureState::active, audible, t + 2s)); // Do not replay on return.
  CHECK(!gated.update(TreasureState::inactive, blocked, t + 2s));
  CHECK(gated.update(TreasureState::active, audible, t + 2s)); // Suppression uses no cooldown.

  // The first muted gameplay sample consumes the detection without starting a cooldown.
  TreasureSound muted_start;
  CHECK(!muted_start.update(TreasureState::active, blocked, t));
  CHECK(!muted_start.update(TreasureState::active, muted, t + 10ms));
  CHECK(!muted_start.update(TreasureState::active, audible, t + 20ms));
  CHECK(!muted_start.update(TreasureState::inactive, audible, t + 30ms));
  CHECK(muted_start.update(TreasureState::active, audible, t + 40ms));

  TreasureSound muted_later;
  CHECK(!muted_later.update(TreasureState::inactive, audible, t));
  CHECK(!muted_later.update(TreasureState::active, muted, t + 10ms));
  CHECK(!muted_later.update(TreasureState::active, audible, t + 20ms));
  CHECK(!muted_later.update(TreasureState::inactive, audible, t + 30ms));
  CHECK(muted_later.update(TreasureState::active, audible, t + 40ms));

  // Muting must neither clear nor restart the cooldown of a previous audible request.
  TreasureSound prior;
  CHECK(prior.update(TreasureState::active, audible, t));
  CHECK(!prior.update(TreasureState::inactive, muted, t + 250ms));
  CHECK(!prior.update(TreasureState::active, muted, t + 500ms));
  CHECK(!prior.update(TreasureState::inactive, audible, t + 750ms));
  CHECK(!prior.update(TreasureState::active, audible, t + 999ms));
  CHECK(!prior.update(TreasureState::inactive, audible, t + 1s));
  CHECK(prior.update(TreasureState::active, audible, t + 1s));

  TreasureSound timed;
  CHECK(!timed.update(TreasureState::inactive, audible, t));
  CHECK(timed.update(TreasureState::active, audible, t));
  CHECK(!timed.update(TreasureState::inactive, audible, t + 999ms));
  CHECK(!timed.update(TreasureState::active, audible, t + 999ms));
  CHECK(!timed.update(TreasureState::active, audible, t + 1s)); // Cooldown expiry is no event.
  CHECK(!timed.update(TreasureState::inactive, audible, t + 1s));
  CHECK(timed.update(TreasureState::active, audible, t + 1s)); // Exact boundary is allowed.

  TreasureSound live;
  CHECK(live.update(TreasureState::active, audible, t));
  live.set_cooldown(2000);
  CHECK(!live.update(TreasureState::inactive, audible, t + 1s));
  CHECK(!live.update(TreasureState::active, audible, t + 1s));
  live.set_cooldown(500);
  CHECK(!live.update(TreasureState::active, audible, t + 1100ms));
  CHECK(!live.update(TreasureState::inactive, audible, t + 1200ms));
  CHECK(live.update(TreasureState::active, audible, t + 1300ms));

  TreasureSound disabled(false, 0);
  CHECK(!disabled.update(TreasureState::inactive, audible, t));
  CHECK(!disabled.update(TreasureState::active, audible, t));

  TreasureSound immediate(true, 0);
  CHECK(!immediate.update(TreasureState::inactive, audible, t));
  CHECK(immediate.update(TreasureState::active, audible, t));
  CHECK(!immediate.update(TreasureState::inactive, audible, t));
  CHECK(immediate.update(TreasureState::active, audible, t));

  TreasureSound fallback(true, -1);
  CHECK(!fallback.update(TreasureState::inactive, audible, t));
  CHECK(fallback.update(TreasureState::active, audible, t));
  CHECK(!fallback.update(TreasureState::inactive, audible, t + 999ms));
  CHECK(!fallback.update(TreasureState::active, audible, t + 999ms));
}
