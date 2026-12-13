#include "platform/config.hpp"
#include <windows.h>
#include <cwchar>
#include <cerrno>
#include <climits>
#include <utility>
#include <cmath>
#include <optional>

namespace phi {

namespace {
std::optional<int> read_integer(
  const std::wstring& path,
  const wchar_t* section,
  const wchar_t* key,
  int minimum = INT_MIN,
  int maximum = INT_MAX
) {
  wchar_t value[32]{};
  const auto length = GetPrivateProfileStringW(section, key, L"", value, 32, path.c_str());
  wchar_t* end = nullptr;
  errno = 0;
  const auto parsed = std::wcstol(value, &end, 10);
  if (
    length == 0 ||
    length >= 31 ||
    end == value ||
    *end ||
    errno == ERANGE ||
    parsed < minimum ||
    parsed > maximum
  ) {
    return {};
  }
  return static_cast<int>(parsed);
}

std::optional<bool>
read_flag(const std::wstring& path, const wchar_t* section, const wchar_t* key) {
  wchar_t value[8]{};
  const auto length = GetPrivateProfileStringW(section, key, L"", value, 8, path.c_str());
  if (length != 1 || (value[0] != L'0' && value[0] != L'1')) {
    return {};
  }
  return value[0] == L'1';
}

// Missing or invalid fields keep the startup default or the last valid live value.
template <typename Settings> void read_hud_settings(const std::wstring& path, Settings& settings) {
  settings.force_show = read_flag(path, L"indicator", L"force_show").value_or(settings.force_show);
  settings.x = read_integer(path, L"indicator", L"x").value_or(settings.x);
  settings.y = read_integer(path, L"indicator", L"y").value_or(settings.y);
  if (const auto scale = read_integer(path, L"indicator", L"scale_percent", 25, 400)) {
    settings.scale = *scale / 100.0f;
  }
  settings.show_delay_ms =
    read_integer(path, L"indicator", L"show_delay_ms", 0, 60000).value_or(settings.show_delay_ms);
}

template <typename Settings>
void read_sound_settings(const std::wstring& path, Settings& settings) {
  settings.sound_cooldown_ms =
    read_integer(path, L"sound", L"cooldown_ms", 0, 60000).value_or(settings.sound_cooldown_ms);
  settings.sound_volume_percent =
    read_integer(path, L"sound", L"volume_percent", 0, 100).value_or(settings.sound_volume_percent);
}

std::optional<float> read_treasure_radius(const std::wstring& path) {
  wchar_t value[64]{};
  const auto length =
    GetPrivateProfileStringW(L"treasure", L"radius", L"", value, 64, path.c_str());
  wchar_t* end = nullptr;
  errno = 0;
  const auto parsed = std::wcstof(value, &end);
  if (
    length == 0 ||
    length >= 63 ||
    end == value ||
    *end ||
    errno == ERANGE ||
    !std::isfinite(parsed) ||
    parsed < 1 ||
    parsed > 1000
  ) {
    return {};
  }
  return parsed;
}

std::optional<TreasureRangeSettings>
read_treasure_range(const std::wstring& path, TreasureRangeSettings previous) {
  const auto enabled = read_flag(path, L"treasure", L"enabled");
  if (!enabled) {
    return {};
  }
  const auto radius = read_treasure_radius(path);
  if (*enabled && !radius) {
    return {};
  }
  // Startup-disabled sessions do not need a valid override radius.
  return TreasureRangeSettings{*enabled, radius.value_or(previous.radius)};
}

HotkeyBinding read_hotkey(const std::wstring& path, const wchar_t* name, HotkeyBinding fallback) {
  wchar_t value[128]{};
  const auto length = GetPrivateProfileStringW(L"hotkeys", name, L"\x01", value, 128, path.c_str());
  if (length == 1 && value[0] == L'\x01') {
    return fallback; // Missing entries preserve defaults; explicitly empty entries disable.
  }
  if (length >= 127) {
    return {};
  }
  return parse_hotkey({value, length}).value_or(HotkeyBinding{});
}
} // namespace

Config read_config(const std::wstring& path) {
  const Config defaults;
  Config config = defaults;
  config.treasure_range =
    read_treasure_range(path, defaults.treasure_range).value_or(defaults.treasure_range);
  config.enabled =
    GetPrivateProfileIntW(L"indicator", L"enabled", defaults.enabled, path.c_str()) != 0;
  config.show_icon = read_flag(path, L"indicator", L"show_icon").value_or(defaults.show_icon);
  read_hud_settings(path, config);

  config.sound_enabled =
    GetPrivateProfileIntW(L"sound", L"enabled", defaults.sound_enabled, path.c_str()) != 0;
  read_sound_settings(path, config);

  config.toggle_hotkey = read_hotkey(path, L"toggle", defaults.toggle_hotkey);
  config.unload_hotkey = read_hotkey(path, L"unload", defaults.unload_hotkey);
  if (config.toggle_hotkey.key != 0 && config.toggle_hotkey == config.unload_hotkey) {
    config.unload_hotkey = {}; // A toggle must never also stop the mod.
  }
  wchar_t level[32]{};
  GetPrivateProfileStringW(L"logging", L"level", L"info", level, 32, path.c_str());
  constexpr const wchar_t* levels[] = {L"trace", L"debug", L"info", L"warn", L"error", L"off"};

  for (int i = 0; i < 6; ++i) {
    if (_wcsicmp(level, levels[i]) == 0) {
      config.logging.level = static_cast<LogLevel>(i);
    }
  }

  const auto size = GetPrivateProfileIntW(L"logging", L"max_file_size_mb", 5, path.c_str());

  if (size >= 1 && size <= 100) {
    config.logging.max_file_size = static_cast<std::size_t>(size) * 1024 * 1024;
  }

  const auto count = GetPrivateProfileIntW(L"logging", L"max_files", 3, path.c_str());

  if (count >= 1 && count <= 20) {
    config.logging.max_files = count;
  }

  return config;
}

LiveConfig::LiveConfig(std::wstring path, const Config& initial)
  : path_(std::move(path)),
    show_icon_(initial.show_icon),
    sound_enabled_(initial.sound_enabled),
    range_enabled_(initial.treasure_range.enabled),
    settings_(live_settings(initial)) {}

LiveSettings LiveConfig::poll(std::chrono::steady_clock::time_point now) {
  if (now < next_check_) {
    return settings_;
  }
  next_check_ = now + std::chrono::seconds(1);

  // Editors can preserve both size and write time, or briefly leave a partial INI.
  if (show_icon_) {
    read_hud_settings(path_, settings_);
  }
  if (sound_enabled_) {
    read_sound_settings(path_, settings_);
  }
  if (range_enabled_) {
    settings_.treasure_radius = read_treasure_radius(path_).value_or(settings_.treasure_radius);
  }
  return settings_;
}
} // namespace phi
