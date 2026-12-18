#include "app/ui_schedule_trial.hpp"
#include "platform/logger.hpp"
#include <iostream>
#include <string>
#include <vector>

#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c)) {                                                                                    \
      std::cerr << "Failed at " << __LINE__ << ": " #c << '\n';                                    \
      return 1;                                                                                    \
    }                                                                                              \
  } while (false)

namespace {
using namespace phi;
using namespace std::chrono_literals;

std::vector<std::string> messages;

struct Replay {
  explicit Replay(std::chrono::milliseconds interval, int delay = 0, UiSkip scope = UiSkip::both)
    : trial(interval, scope),
      indicator({false, 0, 0, 1, delay}) {}

  UiScheduleTrial trial;
  TreasureIndicator indicator;
  TreasureSound sound;
  UiTrialInput input{{}, TreasureState::active, true, false};
  UiTrialResult result{MenuState::open, MinimapState::hidden, {}, 1, {}, true};

  void sample(std::chrono::milliseconds elapsed, UiScheduleComparison* comparison = nullptr) {
    input.start = UiTrialInput::Clock::time_point{} + elapsed;
    result.menu_poll.stats.walks = 1;
    result.input_time = input.start + 1ms;
    result.sound_time = input.start + 2ms;
    indicator.set_menu_state(result.menu);
    indicator.set_minimap_state(result.minimap);
    indicator.set_treasure_state(input.treasure);
    indicator.update(result.input_time);
    const bool ready = result.menu == MenuState::closed &&
      result.minimap == MinimapState::visible &&
      input.foreground;
    result.eligibility = result.preview
      ? SoundEligibility::muted
      : ready
        ? SoundEligibility::audible
        : SoundEligibility::blocked;
    result.notify = sound.update(input.treasure, result.eligibility, result.sound_time);
    trial.observe(input, result, indicator, sound);
    if (comparison) {
      comparison->observe(input, result, indicator, sound);
    }
    input.pending = false;
    result.menu_poll = {};
  }

  void resume() {
    result.menu = MenuState::closed;
    result.minimap = MinimapState::visible;
  }
};
} // namespace

void phi::log(LogLevel level, const char* message) {
  if (level == LogLevel::debug) {
    messages.emplace_back(message);
  }
}

int main() {
  for (const auto interval : {100ms, 250ms}) {
    Replay idle(interval);
    for (auto now = 0ms; now < 1s; now += 10ms) {
      idle.sample(now);
    }
    const auto stats = idle.trial.take_stats();
    CHECK(stats.polls == 100 && stats.skipped == (interval == 100ms ? 90u : 96u));
    CHECK(stats.walks_saved == stats.skipped * 2 && stats.max_input_gap == 10ms);
    CHECK(stats.hud_differences == 0 && stats.sound_differences == 0 && stats.stale == 0);
    std::cout << interval.count() << " ms stable menu: " << stats.walks_saved
              << "/200 walks skipped\n";

    // A rapid open/close latches open. Even without another capture the next turn must run.
    Replay captured(interval);
    captured.sample(0ms);
    captured.input.pending = true;
    captured.result.menu_poll.captured = true;
    captured.result.menu_poll.opening_latched = true;
    captured.sample(10ms);
    captured.resume();
    captured.sample(20ms);
    CHECK(captured.result.notify);
    captured.result.minimap = MinimapState::hidden;
    captured.sample(30ms);
    captured.result.minimap = MinimapState::visible;
    captured.sample(40ms);
    const auto live = captured.trial.take_stats();
    CHECK(live.forced == 2 && live.captures == 1 && live.openings == 1 && live.skipped == 0);
    CHECK(live.hud_differences == 0 && live.sound_differences == 0 && live.stale == 0);

    // A replacement bypasses the old root filter. The proposed skip must not
    // use the reference's newly discovered root to hide this disagreement.
    Replay replaced(interval, 40);
    replaced.sample(0ms);
    replaced.resume();
    replaced.result.menu_poll.root_changed = true;
    replaced.sample(10ms);
    CHECK(replaced.result.notify);
    const auto first = replaced.trial.take_stats();
    CHECK(first.replacements_missed == 1 && first.stale == 1 && first.sound_differences == 1);
    replaced.sample(50ms);
    replaced.sample(interval);
    replaced.sample(interval + 40ms);
    const auto late = replaced.trial.take_stats();
    CHECK(late.deadline == 1 && late.max_stale == interval - 10ms);
    CHECK(late.hud_differences == 2 && late.sound_differences == 1);
    std::cout << interval.count() << " ms missed close: " << late.hud_differences
              << " HUD differences, " << first.sound_differences + late.sound_differences
              << " sound differences\n";

    // Capture after deciding to skip, followed by a validation without another edge.
    Replay race(interval);
    race.sample(0ms);
    race.result.menu_poll.captured = true;
    race.result.menu_poll.during_sample = true;
    race.sample(10ms);
    race.sample(20ms);
    race.input.treasure = TreasureState::inactive;
    race.sample(30ms);
    race.input.treasure = TreasureState::active;
    race.sample(40ms);
    race.input.foreground = false;
    race.sample(50ms);
    race.input.foreground = true;
    race.sample(60ms);
    const auto triggers = race.trial.take_stats();
    CHECK(triggers.races == 1 && triggers.skipped == 1 && triggers.forced == 5);
    CHECK(triggers.sound_differences == 0);

    Replay unavailable(interval);
    unavailable.result.menu = MenuState::unknown;
    unavailable.sample(0ms);
    unavailable.sample(10ms);
    unavailable.result.menu = MenuState::open;
    unavailable.result.minimap = MinimapState::unknown;
    unavailable.sample(20ms);
    unavailable.sample(30ms);
    CHECK(unavailable.trial.take_stats().skipped == 0);
  }

  Replay guarded(100ms, 40, UiSkip::minimap);
  guarded.sample(0ms);
  guarded.resume();
  guarded.result.menu_poll.root_changed = true;
  guarded.sample(10ms);
  guarded.sample(50ms);
  guarded.sample(100ms);
  guarded.sample(140ms);
  const auto recovered = guarded.trial.take_stats();
  CHECK(recovered.forced == 1 && recovered.replacements_missed == 0);
  CHECK(recovered.hud_differences == 0 && recovered.sound_differences == 0);

  // The minimap can become visible before a menu closes. Record this stale
  // observation separately from user-facing differences and recheck on close.
  Replay early(100ms, 0, UiSkip::minimap);
  early.sample(0ms);
  early.result.minimap = MinimapState::visible;
  early.sample(10ms);
  early.resume();
  early.sample(20ms);
  const auto changed = early.trial.take_stats();
  CHECK(changed.skipped == 1 && changed.walks_saved == 1 && changed.stale == 1);
  CHECK(
    changed.max_stale == 10ms && changed.hud_differences == 0 && changed.sound_differences == 0
  );

  // Debug summaries use independent counters and do not reset policy state.
  UiScheduleComparison comparison;
  Replay trace(100ms);
  for (auto now = 0ms; now <= 5s; now += 50ms) {
    trace.sample(now, &comparison);
  }
  CHECK(messages.size() == 3);
  for (const auto& line : messages) {
    std::cout << line << '\n';
  }
  CHECK(messages[0].contains("interval_ms=100 polls=101 skipped=50 walks_saved=100"));
  CHECK(messages[1].contains("interval_ms=250 polls=101 skipped=80 walks_saved=160"));
  CHECK(messages[2].contains("scope=minimap interval_ms=100 polls=101 skipped=50 walks_saved=50"));
  return 0;
}
