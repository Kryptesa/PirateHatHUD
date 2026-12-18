#include "platform/editor_config.hpp"
#include <windows.h>
#include <array>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <string_view>
#include <variant>

namespace phi {
namespace {
using Value = std::variant<int, float, LogLevel>;
constexpr const wchar_t* kLevels[] = {L"trace", L"debug", L"info", L"warn", L"error", L"off"};

struct Edit {
  std::wstring_view section;
  std::wstring_view key;
  Value baseline;
  Value draft;
  Value fallback;
};

std::wstring render(const Value& value) {
  if (const auto* integer = std::get_if<int>(&value)) {
    return std::to_wstring(*integer);
  }
  if (const auto* radius = std::get_if<float>(&value)) {
    char buffer[64]{};
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), *radius);
    return std::wstring(buffer, result.ptr);
  }
  return kLevels[static_cast<unsigned>(std::get<LogLevel>(value))];
}

bool matches(const std::wstring& text, const Value& expected) {
  wchar_t* end = nullptr;
  errno = 0;
  if (const auto* integer = std::get_if<int>(&expected)) {
    const auto parsed = std::wcstol(text.c_str(), &end, 10);
    return end != text.c_str() && !*end && errno != ERANGE && parsed == *integer;
  }
  if (const auto* radius = std::get_if<float>(&expected)) {
    const auto parsed = std::wcstof(text.c_str(), &end);
    return end != text.c_str() && !*end && errno != ERANGE && parsed == *radius;
  }
  return _wcsicmp(text.c_str(), render(expected).c_str()) == 0;
}

std::wstring_view trim(std::wstring_view text) {
  const auto begin = text.find_first_not_of(L" \t");
  if (begin == text.npos) {
    return {};
  }
  return text.substr(begin, text.find_last_not_of(L" \t") - begin + 1);
}

bool equal_name(std::wstring_view a, std::wstring_view b) {
  return a.size() == b.size() && _wcsnicmp(a.data(), b.data(), a.size()) == 0;
}

// Keep the original text and replace only the requested token. Duplicate targets are ambiguous.
bool patch(std::wstring& text, const Edit& edit, const std::wstring& newline) {
  if (edit.draft == edit.baseline) {
    return true;
  }
  const std::wstring_view source(text);
  bool section_found = false;
  bool in_section = false;
  auto insert_at = source.size();
  auto line_start = source.npos;
  std::wstring_view value;
  std::wstring_view comment;
  for (size_t pos = 0; pos < source.size();) {
    const auto start = pos;
    const auto end = source.find_first_of(L"\r\n", start);
    const auto line = trim(source.substr(start, end - start));
    pos = end == source.npos ? source.size() : end + 1;
    if (pos < source.size() && source[end] == L'\r' && source[pos] == L'\n') {
      ++pos;
    }
    if (line.empty() || line.front() == L';' || line.front() == L'#') {
      continue;
    }
    if (line.front() == L'[') {
      if (in_section) {
        insert_at = start;
      }
      const auto close = line.find(L']');
      in_section = close != line.npos && equal_name(trim(line.substr(1, close - 1)), edit.section);
      if (in_section && section_found) {
        return false;
      }
      section_found |= in_section;
      continue;
    }
    const auto separator = line.find(L'=');
    if (!in_section || !equal_name(trim(line.substr(0, separator)), edit.key)) {
      continue;
    }
    if (separator == line.npos || line_start != source.npos) {
      return false;
    }
    line_start = start;
    value = trim(line.substr(separator + 1));
    const auto suffix = value.find_first_of(L";#");
    if (suffix != value.npos) {
      comment = value.substr(suffix);
      value = trim(value.substr(0, suffix));
    }
    if (
      value.size() >= 2 &&
      (value.front() == L'"' || value.front() == L'\'') &&
      value.front() == value.back()
    ) {
      value = value.substr(1, value.size() - 2);
    }
  }

  const auto replacement = render(edit.draft);
  if (line_start != source.npos) {
    const std::wstring current(value);
    if (matches(current, edit.draft)) {
      return true;
    }
    if (!matches(current, edit.baseline)) {
      return false;
    }
    const auto offset = static_cast<size_t>(value.data() - source.data());
    if (!comment.empty()) {
      // Win32 profile reads include inline comments. Keep the comment on its own line.
      const auto suffix = static_cast<size_t>(comment.data() - source.data());
      const auto prefix = std::wstring(comment) + newline;
      text.erase(suffix, comment.size());
      text.replace(offset, value.size(), replacement);
      text.insert(line_start, prefix);
    } else {
      text.replace(offset, value.size(), replacement);
    }
    return true;
  }

  // A non-default baseline that disappeared after the editor opened is an external edit.
  if (edit.baseline != edit.fallback) {
    return false;
  }
  std::wstring addition;
  if (insert_at && source[insert_at - 1] != L'\n' && source[insert_at - 1] != L'\r') {
    addition += newline;
  }
  if (!section_found) {
    addition += L"[";
    addition += edit.section;
    addition += L"]" + newline;
  }
  addition += edit.key;
  addition += L"=" + replacement + newline;
  text.insert(insert_at, addition);
  return true;
}

bool valid(const EditorConfig& baseline, const EditorConfig& draft) {
  const auto& to = draft.settings;
  if (
    !std::isfinite(to.scale) ||
    to.scale < 0.25f ||
    to.scale > 4.0f ||
    !std::isfinite(to.treasure_radius) ||
    to.treasure_radius < 1 ||
    to.treasure_radius > 1000 ||
    to.show_delay_ms < 0 ||
    to.show_delay_ms > 60000 ||
    to.sound_cooldown_ms < 0 ||
    to.sound_cooldown_ms > 60000 ||
    to.sound_volume_percent < 0 ||
    to.sound_volume_percent > 100 ||
    (baseline.level != draft.level &&
      draft.level != LogLevel::off &&
      draft.level != LogLevel::info &&
      draft.level != LogLevel::debug)
  ) {
    return false;
  }
  return true;
}

std::array<Edit, 8> fields(const EditorConfig& baseline, const EditorConfig& draft) {
  const auto& from = baseline.settings;
  const auto& to = draft.settings;
  const Config defaults;
  const auto percent = [](float scale) { return static_cast<int>(std::lround(scale * 100)); };
  return {{
    {L"indicator", L"x", from.x, to.x, defaults.x},
    {L"indicator", L"y", from.y, to.y, defaults.y},
    {L"indicator",
      L"scale_percent",
      percent(from.scale),
      percent(to.scale),
      percent(defaults.scale)},
    {L"indicator", L"show_delay_ms", from.show_delay_ms, to.show_delay_ms, defaults.show_delay_ms},
    {L"sound",
      L"cooldown_ms",
      from.sound_cooldown_ms,
      to.sound_cooldown_ms,
      defaults.sound_cooldown_ms},
    {L"sound",
      L"volume_percent",
      from.sound_volume_percent,
      to.sound_volume_percent,
      defaults.sound_volume_percent},
    {L"treasure",
      L"radius",
      from.treasure_radius,
      to.treasure_radius,
      defaults.treasure_range.radius},
    {L"logging", L"level", baseline.level, draft.level, defaults.logging.level},
  }};
}

bool merge(std::wstring& text, const EditorConfig& baseline, const EditorConfig& draft) {
  if (!valid(baseline, draft)) {
    return false;
  }
  const std::wstring newline = text.contains(L'\n') && !text.contains(L"\r\n") ? L"\n" : L"\r\n";
  for (const auto& edit : fields(baseline, draft)) {
    if (!patch(text, edit, newline)) {
      return false;
    }
  }
  return true;
}

bool verify(const std::wstring& path, const EditorConfig& baseline, const EditorConfig& draft) {
  const auto loaded = read_config(path);
  const auto expected = fields(baseline, draft);
  const auto actual = fields(baseline, {live_settings(loaded), loaded.logging.level});
  for (size_t i = 0; i < expected.size(); ++i) {
    if (expected[i].baseline != expected[i].draft && expected[i].draft != actual[i].draft) {
      return false;
    }
  }
  return true;
}

struct File {
  HANDLE handle;
  ~File() {
    if (handle != INVALID_HANDLE_VALUE) {
      CloseHandle(handle);
    }
  }
};

// Hold the source against in-place writes. A concurrent rename can replace the path, so check
// its identity again after flushing the temporary file.
File open_source(const std::wstring& path) {
  return {CreateFileW(
    path.c_str(),
    GENERIC_READ,
    FILE_SHARE_READ | FILE_SHARE_DELETE,
    nullptr,
    OPEN_EXISTING,
    FILE_FLAG_OPEN_REPARSE_POINT,
    nullptr
  )};
}

bool same_file(HANDLE first, HANDLE second) {
  BY_HANDLE_FILE_INFORMATION a{}, b{};
  return GetFileInformationByHandle(first, &a) &&
    GetFileInformationByHandle(second, &b) &&
    a.dwVolumeSerialNumber == b.dwVolumeSerialNumber &&
    a.nFileIndexHigh == b.nFileIndexHigh &&
    a.nFileIndexLow == b.nFileIndexLow;
}

bool replace(
  const std::wstring& path,
  HANDLE original,
  const std::string& bytes,
  const EditorConfig& baseline,
  const EditorConfig& draft
) {
  const auto temp = path +
    L"." +
    std::to_wstring(GetCurrentProcessId()) +
    L"." +
    std::to_wstring(GetTickCount64()) +
    L".tmp";
  bool ready = false;
  {
    File output{CreateFileW(
      temp.c_str(),
      GENERIC_WRITE,
      0,
      nullptr,
      CREATE_NEW,
      FILE_ATTRIBUTE_NORMAL,
      nullptr
    )};
    if (output.handle == INVALID_HANDLE_VALUE) {
      return false;
    }
    DWORD written = 0;
    ready =
      WriteFile(output.handle, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) &&
      written == bytes.size() &&
      FlushFileBuffers(output.handle);
  }
  // Validate through the same reader as startup before displacing the user's INI.
  if (ready && verify(temp, baseline, draft)) {
    if (original == INVALID_HANDLE_VALUE) {
      if (MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH)) {
        return true;
      }
    } else {
      const auto current = open_source(path);
      // Another editor can still rename its own file into place between the identity
      // check and ReplaceFileW. Retain the displaced copy in that case.
      const auto backup = temp + L".bak";
      if (
        same_file(original, current.handle) &&
        GetFileAttributesW(backup.c_str()) == INVALID_FILE_ATTRIBUTES &&
        GetLastError() == ERROR_FILE_NOT_FOUND &&
        ReplaceFileW(path.c_str(), temp.c_str(), backup.c_str(), 0, nullptr, nullptr)
      ) {
        const auto previous = open_source(backup);
        if (!same_file(original, previous.handle)) {
          return false;
        }
        DeleteFileW(backup.c_str());
        return true;
      }
    }
  }
  DeleteFileW(temp.c_str());
  return false;
}
} // namespace

bool save_editor_config(
  const std::wstring& path,
  const EditorConfig& baseline,
  const EditorConfig& draft
) {
  try {
    const auto source = open_source(path);
    std::string bytes;
    if (source.handle == INVALID_HANDLE_VALUE) {
      if (GetLastError() != ERROR_FILE_NOT_FOUND) {
        return false;
      }
    } else {
      BY_HANDLE_FILE_INFORMATION info{};
      if (
        !GetFileInformationByHandle(source.handle, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
        info.nFileSizeHigh ||
        info.nFileSizeLow > 4 * 1024 * 1024
      ) {
        return false;
      }
      bytes.resize(info.nFileSizeLow);
      DWORD received = 0;
      if (
        !ReadFile(source.handle, bytes.data(), info.nFileSizeLow, &received, nullptr) ||
        received != info.nFileSizeLow
      ) {
        return false;
      }
    }
    // UTF-16LE is native to Windows. Keep UTF-8 and legacy code-page bytes opaque so that
    // comments and unrelated settings round-trip without conversion or loss.
    const bool wide = bytes.starts_with("\xff\xfe");
    const size_t prefix = wide ? 2 : bytes.starts_with("\xef\xbb\xbf") ? 3 : 0;
    const auto size = bytes.size() - prefix;
    std::wstring text;
    if (wide) {
      if (size % sizeof(wchar_t)) {
        return false;
      }
      text.resize(size / sizeof(wchar_t));
      std::memcpy(text.data(), bytes.data() + prefix, size);
    } else {
      text.assign(bytes.begin() + prefix, bytes.end());
    }
    if (text.contains(L'\0') || !merge(text, baseline, draft)) {
      return false;
    }
    auto encoded = bytes.substr(0, prefix);
    if (wide) {
      encoded.append(reinterpret_cast<const char*>(text.data()), text.size() * sizeof(wchar_t));
    } else {
      for (wchar_t ch : text) {
        encoded.push_back(static_cast<char>(ch));
      }
    }
    return encoded == bytes
      ? verify(path, baseline, draft)
      : replace(path, source.handle, encoded, baseline, draft);
  } catch (...) {
    return false;
  }
}
} // namespace phi
