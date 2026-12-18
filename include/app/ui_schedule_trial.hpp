#pragma once

#include "features/treasure_indicator.hpp"
#include "features/treasure_sound.hpp"
#include "game/menu_observer.hpp"
#include <chrono>
#include <optional>

namespace phi {
// Pre-walk inputs are separate from observations that only exist after sampling.
struct UiTrialInput {
  using Clock = std::chrono::steady_clock;
  Clock::time_point start{};
  TreasureState treasure{};
  bool foreground{};
  bool pending{};
};

struct UiTrialResult {
  MenuState menu{};
  MinimapState minimap{};
  MenuPoll menu_poll{};
  unsigned minimap_walks{};
  UiTrialInput::Clock::time_point input_time{};
  bool enabled{};
  bool preview{};
  SoundEligibility eligibility{};
  UiTrialInput::Clock::time_point sound_time{};
  bool notify{};
};

struct UiTrialStats {
  unsigned polls{}, skipped{}, walks_saved{}, deadline{}, forced{}, captures{}, openings{}, races{};
  unsigned stale{}, replacements_missed{}, hud_differences{}, sound_differences{};
  UiTrialInput::Clock::duration max_stale{}, max_input_gap{};
};

enum class UiSkip { both, minimap };

// Replays policy decisions only. Never polls observers or publishes output.
class UiScheduleTrial {
public:
  explicit UiScheduleTrial(std::chrono::milliseconds interval, UiSkip skip = UiSkip::both)
    : interval_(interval),
      skip_(skip) {}

  std::chrono::milliseconds interval() const {
    return interval_;
  }

  UiSkip scope() const {
    return skip_;
  }

  void observe(
    const UiTrialInput& input,
    const UiTrialResult& result,
    const TreasureIndicator& indicator,
    const TreasureSound& sound
  );

  UiTrialStats take_stats();

private:
  using Clock = UiTrialInput::Clock;
  std::chrono::milliseconds interval_;
  UiSkip skip_;
  std::optional<TreasureIndicator> indicator_;
  TreasureSound sound_;
  Clock::time_point deadline_{}, previous_input_{};
  std::optional<Clock::time_point> stale_since_;
  UiTrialStats stats_;
  bool blocked_{}, follow_up_{}, foreground_{}, enabled_{true}, preview_{};
  TreasureState treasure_ = TreasureState::unknown;
};

class UiScheduleComparison {
public:
  void observe(
    const UiTrialInput& input,
    const UiTrialResult& result,
    const TreasureIndicator& indicator,
    const TreasureSound& sound
  );

private:
  UiScheduleTrial trials_[3]{
    UiScheduleTrial(std::chrono::milliseconds(100)),
    UiScheduleTrial(std::chrono::milliseconds(250)),
    UiScheduleTrial(std::chrono::milliseconds(100), UiSkip::minimap),
  };
  std::optional<UiTrialInput::Clock::time_point> start_;
};
} // namespace phi
