#include "app/ui_schedule_trial.hpp"
#include "platform/logger.hpp"
#include <algorithm>
#include <cstdio>
#include <utility>

namespace phi {
void UiScheduleTrial::observe(
  const UiTrialInput& input,
  const UiTrialResult& result,
  const TreasureIndicator& indicator,
  const TreasureSound& sound
) {
  ++stats_.polls;
  const auto& menu = result.menu_poll;
  stats_.captures += menu.captured;
  stats_.openings += menu.opening_latched;
  stats_.races += menu.during_sample || (menu.captured && !input.pending);

  // Only the menu-first trial pays for the current menu sample. No trial
  // may use the result of a walk it proposes to skip.
  const bool menu_first = skip_ == UiSkip::minimap;
  const bool recheck =
    menu_first && (result.menu != MenuState::open || menu.captured || menu.root_changed);
  const bool force = recheck ||
    input.pending ||
    follow_up_ ||
    input.treasure != treasure_ ||
    input.foreground != foreground_;
  const bool skip = blocked_ && !force && input.start < deadline_;
  if (skip) {
    ++stats_.skipped;
    stats_.walks_saved += result.minimap_walks + (menu_first ? 0u : menu.stats.walks);
    stats_.replacements_missed += menu.root_changed;
  } else {
    if (blocked_) {
      if (force) {
        ++stats_.forced;
      } else {
        ++stats_.deadline;
      }
    }
    blocked_ = result.menu == MenuState::open && result.minimap == MinimapState::hidden;
    deadline_ = input.start + interval_;
  }
  // An opening latch or pre-write close can require another turn without a new hook.
  follow_up_ = menu.captured || result.enabled != enabled_ || result.preview != preview_;
  foreground_ = input.foreground;
  treasure_ = input.treasure;
  enabled_ = result.enabled;
  preview_ = result.preview;

  const bool stale =
    skip && (result.menu != MenuState::open || result.minimap != MinimapState::hidden);
  if (stale_since_) {
    stats_.max_stale = std::max(stats_.max_stale, result.input_time - *stale_since_);
  }
  if (stale) {
    ++stats_.stale;
    if (!stale_since_) {
      stale_since_ = result.input_time;
    }
  } else {
    stale_since_.reset();
  }

  if (!indicator_) {
    // Debug logging can be enabled in the middle of a cooldown or a HUD return.
    indicator_ = indicator;
    sound_ = sound;
    previous_input_ = result.input_time;
    return;
  }
  stats_.max_input_gap = std::max(stats_.max_input_gap, result.input_time - previous_input_);
  previous_input_ = result.input_time;
  indicator_->set_treasure_state(input.treasure);
  indicator_->set_menu_state(skip ? MenuState::open : result.menu);
  indicator_->set_minimap_state(skip ? MinimapState::hidden : result.minimap);
  indicator_->update(result.input_time);
  stats_.hud_differences +=
    indicator_->hud_state(result.enabled) != indicator.hud_state(result.enabled);

  // Skipping can only retain a blocked UI. Preview still consumes detections as muted.
  const auto eligibility = skip && !result.preview ? SoundEligibility::blocked : result.eligibility;
  const bool notify = sound_.update(input.treasure, eligibility, result.sound_time);
  stats_.sound_differences += notify != result.notify;
}

UiTrialStats UiScheduleTrial::take_stats() {
  return std::exchange(stats_, UiTrialStats{});
}

void UiScheduleComparison::observe(
  const UiTrialInput& input,
  const UiTrialResult& result,
  const TreasureIndicator& indicator,
  const TreasureSound& sound
) {
  for (auto& trial : trials_) {
    trial.observe(input, result, indicator, sound);
  }
  if (!start_) {
    start_ = input.start;
  }
  if (result.input_time - *start_ < std::chrono::seconds(5)) {
    return;
  }
  for (auto& trial : trials_) {
    const auto stats = trial.take_stats();
    const auto ms = [](auto dt) { return std::chrono::duration<double, std::milli>(dt).count(); };
    char line[512]{};
    std::snprintf(
      line,
      sizeof(line),
      "Observer P1b: scope=%s interval_ms=%u polls=%u skipped=%u walks_saved=%u deadline=%u "
      "forced=%u "
      "capture_polls=%u openings=%u races=%u stale=%u max_stale_ms=%.2f replacements_missed=%u "
      "hud_diff=%u sound_diff=%u max_input_gap_ms=%.2f",
      trial.scope() == UiSkip::both ? "both" : "minimap",
      static_cast<unsigned>(trial.interval().count()),
      stats.polls,
      stats.skipped,
      stats.walks_saved,
      stats.deadline,
      stats.forced,
      stats.captures,
      stats.openings,
      stats.races,
      stats.stale,
      ms(stats.max_stale),
      stats.replacements_missed,
      stats.hud_differences,
      stats.sound_differences,
      ms(stats.max_input_gap)
    );
    log(LogLevel::debug, line);
  }
  start_ = result.input_time;
}
} // namespace phi
