#pragma once

#include "platform/logger.hpp"
#include "platform/hotkeys.hpp"
#include <array>
#include <string>
#include <chrono>

namespace phi {
struct TreasureRangeSettings {
  bool enabled = false;
  float radius = 15;
  bool operator==(const TreasureRangeSettings&) const = default;
};

struct Config {
  LogConfig logging;
  bool enabled = true;
  bool show_icon = true;
  bool force_show = false;
  int show_delay_ms = 1000;
  bool sound_enabled = true;
  int sound_cooldown_ms = 1000;
  int sound_volume_percent = 100;
  TreasureRangeSettings treasure_range;
  int x = 350;
  int y = -310;
  float scale = 1.0f;
  HotkeyBinding toggle_hotkey{0x78}; // F9
  HotkeyBinding unload_hotkey{0x79}; // F10
};

Config read_config(const std::wstring& path);

struct LiveSettings {
  int sound_volume_percent;
  float treasure_radius;
  bool force_show;
  int x;
  int y;
  float scale;
  int show_delay_ms;
  int sound_cooldown_ms;
  bool operator==(const LiveSettings&) const = default;
};

inline LiveSettings live_settings(const Config& config) {
  return {
    config.sound_volume_percent,
    config.treasure_range.radius,
    config.force_show,
    config.x,
    config.y,
    config.scale,
    config.show_delay_ms,
    config.sound_cooldown_ms
  };
}

// Poll on the owner thread. Only features enabled at startup reload their settings.
class LiveConfig {
public:
  LiveConfig(std::wstring path, const Config& initial, LogCallback logger = nullptr);
  LiveSettings poll(std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());
  void request_reload() noexcept {
    next_check_ = {};
  }

private:
  std::wstring path_;
  bool show_icon_ = false;
  bool sound_enabled_ = false;
  bool range_enabled_ = false;
  LiveSettings settings_;
  LogCallback logger_ = nullptr;
  std::array<std::size_t, 8> invalid_values_{};
  std::chrono::steady_clock::time_point next_check_{};
};
} // namespace phi
