#include "platform/config.hpp"
#include <windows.h>
#include <cwchar>
#include <cerrno>
#include <climits>
#include <utility>
#include <cmath>
#include <optional>
#include <cstdio>
#include <fstream>
#include <functional>
#include <span>
#include <string_view>
#include <vector>

namespace phi {

namespace {
std::optional<int> parse_integer(const wchar_t* value, int minimum, int maximum) {
  wchar_t* end = nullptr;
  errno = 0;
  const auto parsed = std::wcstol(value, &end, 10);
  if (
    end - value >= 31 ||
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

std::optional<bool> parse_flag(const wchar_t* value) {
  if ((value[0] != L'0' && value[0] != L'1') || value[1]) {
    return {};
  }
  return value[0] == L'1';
}

std::optional<float> parse_radius(const wchar_t* value) {
  wchar_t* end = nullptr;
  errno = 0;
  const auto parsed = std::wcstof(value, &end);
  if (
    end == value || *end || errno == ERANGE || !std::isfinite(parsed) || parsed < 1 || parsed > 1000
  ) {
    return {};
  }
  return parsed;
}

std::wstring_view trim(std::wstring_view text) {
  const auto start = text.find_first_not_of(L" \t");
  return start == text.npos
    ? std::wstring_view{}
    : text.substr(start, text.find_last_not_of(L" \t") - start + 1);
}

std::wstring_view unquote(std::wstring_view text) {
  if (
    text.size() >= 2 &&
    (text.front() == L'"' || text.front() == L'\'') &&
    text.front() == text.back()
  ) {
    text = text.substr(1, text.size() - 2);
  }
  return text;
}

// Win32 ignores the first section when a UTF-8 BOM precedes its header.
// Only supplement that section. All supported keys and values are ASCII.
struct InitialSection {
  std::wstring name;
  std::vector<std::pair<std::wstring, std::wstring>> fields;

  explicit InitialSection(const std::wstring& path) {
    std::ifstream file(path, std::ios::binary);
    char prefix[3]{};
    if (!file.read(prefix, 3) || std::string_view(prefix, 3) != "\xef\xbb\xbf") {
      return;
    }
    if (file.seekg(0, std::ios::end).tellg() > 4 * 1024 * 1024 || !file.seekg(3)) {
      return;
    }
    std::string line;
    while (std::getline(file, line)) {
      const auto first = line.find_first_not_of(" \t");
      if (first != line.npos && line[first] == '[') {
        const auto end = line.find(']', first);
        if (!name.empty() || end == line.npos) {
          break;
        }
        name.assign(line.begin() + first + 1, line.begin() + end);
      } else if (name.empty()) {
        break;
      } else if (first != line.npos && line[first] != ';' && line[first] != '#') {
        const auto separator = line.find('=', first);
        if (separator != line.npos) {
          std::wstring key(line.begin() + first, line.begin() + separator);
          std::wstring value(line.begin() + separator + 1, line.end());
          fields.emplace_back(
            trim(key),
            unquote(trim(std::wstring_view(value).substr(0, value.find(L'\r'))))
          );
        }
      }
    }
  }

  std::wstring_view find(const wchar_t* key) const {
    for (const auto& [field, value] : fields) {
      if (!_wcsicmp(field.c_str(), key)) {
        return value;
      }
    }
    return L"\x01";
  }
};

struct SettingsReader {
  const std::wstring& path;
  LogCallback logger = nullptr;
  std::span<std::size_t> invalid_values{};
  std::optional<InitialSection> first;

  bool has_first(const wchar_t* section) {
    if (!first) {
      first.emplace(path);
    }
    return !_wcsicmp(first->name.c_str(), section);
  }

  template <size_t N> size_t get(const wchar_t* section, const wchar_t* key, wchar_t (&text)[N]) {
    size_t length = GetPrivateProfileStringW(section, key, L"\x01", text, N, path.c_str());
    if (length == 1 && text[0] == L'\x01' && has_first(section)) {
      length = first->find(key).copy(text, N - 1);
      text[length] = 0;
    }
    // Keep hotkey parsing strict. The editor accepts inline comments on editable values.
    if (std::wcscmp(section, L"hotkeys") && std::wcscmp(key, L"enabled")) {
      const std::wstring_view raw(text, length);
      const auto suffix = raw.find_first_of(L";#");
      if (suffix != raw.npos) {
        const auto token = unquote(trim(raw.substr(0, suffix)));
        length = token.size();
        if (length) {
          std::wmemmove(text, token.data(), length);
        }
        text[length] = 0;
      }
    }
    return length;
  }

  UINT startup_integer(const wchar_t* section, const wchar_t* key, int fallback) {
    if (!has_first(section)) {
      return GetPrivateProfileIntW(section, key, fallback, path.c_str());
    }
    const auto value = first->find(key);
    return value.empty() || value == L"\x01"
      ? fallback
      : std::wcstoul(std::wstring(value).c_str(), nullptr, 0);
  }

  // Live fields always run in the same order for a session, including absent keys.
  template <typename T, typename Parse>
  std::optional<T> read(const wchar_t* section, const wchar_t* key, T previous, Parse parse) {
    std::size_t* warning = nullptr;
    if (!invalid_values.empty()) {
      warning = &invalid_values.front();
      invalid_values = invalid_values.subspan(1);
    }
    wchar_t text[64]{};
    const auto length = get(section, key, text);
    if (length == 1 && text[0] == L'\x01') {
      return {}; // Legacy INIs can omit keys. Preserve warning history during partial saves.
    }

    const auto value = length < 63 ? parse(text) : std::optional<T>{};
    if (!logger || !warning) {
      return value;
    }

    char message[128]{};
    if (!value) {
      const auto hash = std::hash<std::wstring_view>{}(std::wstring_view(text, length)) | 1;
      if (*warning != hash) {
        *warning = hash;
        std::snprintf(
          message,
          sizeof(message),
          "Invalid live setting %ls.%ls, keeping previous value",
          section,
          key
        );
        logger(LogLevel::warn, message);
      }
    } else {
      *warning = 0;
      if (*value != previous) {
        std::snprintf(
          message,
          sizeof(message),
          "Applied live setting %ls.%ls=%.10g",
          section,
          key,
          static_cast<double>(*value)
        );
        logger(LogLevel::debug, message);
      }
    }
    return value;
  }

  int integer(
    const wchar_t* section,
    const wchar_t* key,
    int previous,
    int minimum = INT_MIN,
    int maximum = INT_MAX
  ) {
    const auto parse = [&](const wchar_t* text) { return parse_integer(text, minimum, maximum); };
    return read(section, key, previous, parse).value_or(previous);
  }
};

// Missing or invalid fields keep the startup default or the last valid live value.
template <typename Settings> void read_hud_settings(SettingsReader& reader, Settings& settings) {
  settings.force_show = reader.read(L"indicator", L"force_show", settings.force_show, parse_flag)
                          .value_or(settings.force_show);
  settings.x = reader.integer(L"indicator", L"x", settings.x);
  settings.y = reader.integer(L"indicator", L"y", settings.y);
  const auto previous = static_cast<int>(std::lround(settings.scale * 100.0f));
  const auto parse_scale = [](const wchar_t* text) { return parse_integer(text, 25, 400); };
  if (const auto scale = reader.read(L"indicator", L"scale_percent", previous, parse_scale)) {
    settings.scale = *scale / 100.0f;
  }
  settings.show_delay_ms =
    reader.integer(L"indicator", L"show_delay_ms", settings.show_delay_ms, 0, 60000);
}

template <typename Settings> void read_sound_settings(SettingsReader& reader, Settings& settings) {
  settings.sound_cooldown_ms =
    reader.integer(L"sound", L"cooldown_ms", settings.sound_cooldown_ms, 0, 60000);
  settings.sound_volume_percent =
    reader.integer(L"sound", L"volume_percent", settings.sound_volume_percent, 0, 100);
}

std::optional<TreasureRangeSettings>
read_treasure_range(SettingsReader& reader, TreasureRangeSettings previous) {
  const auto enabled = reader.read(L"treasure", L"enabled", previous.enabled, parse_flag);
  if (!enabled) {
    return {};
  }
  const auto radius = reader.read(L"treasure", L"radius", previous.radius, parse_radius);
  if (*enabled && !radius) {
    return {};
  }
  // Startup-disabled sessions do not need a valid override radius.
  return TreasureRangeSettings{*enabled, radius.value_or(previous.radius)};
}

HotkeyBinding read_hotkey(SettingsReader& reader, const wchar_t* name, HotkeyBinding fallback) {
  wchar_t value[128]{};
  const auto length = reader.get(L"hotkeys", name, value);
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
  SettingsReader reader{path};
  config.treasure_range =
    read_treasure_range(reader, defaults.treasure_range).value_or(defaults.treasure_range);
  config.enabled = reader.startup_integer(L"indicator", L"enabled", defaults.enabled) != 0;
  config.show_icon = reader.read(L"indicator", L"show_icon", defaults.show_icon, parse_flag)
                       .value_or(defaults.show_icon);
  read_hud_settings(reader, config);

  config.sound_enabled = reader.startup_integer(L"sound", L"enabled", defaults.sound_enabled) != 0;
  read_sound_settings(reader, config);

  config.toggle_hotkey = read_hotkey(reader, L"toggle", defaults.toggle_hotkey);
  config.unload_hotkey = read_hotkey(reader, L"unload", defaults.unload_hotkey);
  if (config.toggle_hotkey.key != 0 && config.toggle_hotkey == config.unload_hotkey) {
    config.unload_hotkey = {}; // A toggle must never also stop the mod.
  }
  wchar_t level[32]{};
  reader.get(L"logging", L"level", level);
  constexpr const wchar_t* levels[] = {L"trace", L"debug", L"info", L"warn", L"error", L"off"};

  for (int i = 0; i < 6; ++i) {
    if (_wcsicmp(level, levels[i]) == 0) {
      config.logging.level = static_cast<LogLevel>(i);
    }
  }

  const auto size = reader.startup_integer(L"logging", L"max_file_size_mb", 5);

  if (size >= 1 && size <= 100) {
    config.logging.max_file_size = static_cast<std::size_t>(size) * 1024 * 1024;
  }

  const auto count = reader.startup_integer(L"logging", L"max_files", 3);

  if (count >= 1 && count <= 20) {
    config.logging.max_files = count;
  }

  return config;
}

LiveConfig::LiveConfig(std::wstring path, const Config& initial, LogCallback logger)
  : path_(std::move(path)),
    show_icon_(initial.show_icon),
    sound_enabled_(initial.sound_enabled),
    range_enabled_(initial.treasure_range.enabled),
    settings_(live_settings(initial)),
    logger_(logger) {}

LiveSettings LiveConfig::poll(std::chrono::steady_clock::time_point now) {
  if (now < next_check_ || (!show_icon_ && !sound_enabled_ && !range_enabled_)) {
    return settings_;
  }
  next_check_ = now + std::chrono::seconds(1);

  // Editors can preserve both size and write time, or briefly leave a partial INI.
  SettingsReader reader{path_, logger_, invalid_values_};
  if (show_icon_) {
    read_hud_settings(reader, settings_);
  }
  if (sound_enabled_) {
    read_sound_settings(reader, settings_);
  }
  if (range_enabled_) {
    settings_.treasure_radius =
      reader.read(L"treasure", L"radius", settings_.treasure_radius, parse_radius)
        .value_or(settings_.treasure_radius);
  }
  return settings_;
}
} // namespace phi
