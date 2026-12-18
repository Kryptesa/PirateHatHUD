#include "app/diagnostics.hpp"
#include "platform/config.hpp"
#include "platform/logger.hpp"
#include <tlhelp32.h>
#include <algorithm>
#include <initializer_list>
#include <cstdio>
#include <cstdint>
#include <cwchar>
#include <string>
#include <vector>

namespace phi {
namespace {
double worker_cpu_ms() {
  FILETIME created{}, exited{}, kernel{}, user{};
  if (!GetThreadTimes(GetCurrentThread(), &created, &exited, &kernel, &user)) {
    return -1;
  }
  const auto ticks = [](FILETIME t) {
    return (uint64_t{t.dwHighDateTime} << 32) | t.dwLowDateTime;
  };
  return static_cast<double>(ticks(kernel) + ticks(user)) / 10000.;
}

std::wstring module_path(HMODULE module) {
  std::wstring path(32768, L'\0');
  const auto length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
  if (!length || length >= path.size()) {
    return {};
  }

  path.resize(length);
  return path;
}

std::string module_name_utf8(HMODULE module) {
  auto path = module_path(module);
  if (path.empty()) {
    return "<unavailable>";
  }
  const auto separator = path.find_last_of(L"\\/");
  if (separator != std::wstring::npos) {
    path.erase(0, separator + 1);
  }

  const auto size = WideCharToMultiByte(
    CP_UTF8,
    0,
    path.data(),
    static_cast<int>(path.size()),
    nullptr,
    0,
    nullptr,
    nullptr
  );
  if (!size) {
    return "<unavailable>";
  }

  std::string result(size, '\0');
  WideCharToMultiByte(
    CP_UTF8,
    0,
    path.data(),
    static_cast<int>(path.size()),
    result.data(),
    size,
    nullptr,
    nullptr
  );
  return result;
}

std::string file_version(HMODULE module = nullptr) {
  const auto path = module_path(module);
  const auto size = GetFileVersionInfoSizeW(path.c_str(), nullptr);
  if (!size) {
    return "<unavailable>";
  }
  std::vector<std::uint8_t> bytes(size);
  if (!GetFileVersionInfoW(path.c_str(), 0, size, bytes.data())) {
    return "<unavailable>";
  }
  VS_FIXEDFILEINFO* info = nullptr;
  UINT info_size = 0;
  if (
    !VerQueryValueW(bytes.data(), L"\\", reinterpret_cast<void**>(&info), &info_size) ||
    !info ||
    info_size < sizeof(*info) ||
    info->dwSignature != 0xFEEF04BD
  ) {
    return "<unavailable>";
  }
  return std::to_string(HIWORD(info->dwFileVersionMS)) +
    "." +
    std::to_string(LOWORD(info->dwFileVersionMS)) +
    "." +
    std::to_string(HIWORD(info->dwFileVersionLS)) +
    "." +
    std::to_string(LOWORD(info->dwFileVersionLS));
}

void log_environment() {
  char message[192]{};
  std::snprintf(
    message,
    sizeof(message),
    "Build: source=%s; configuration=%s; MSVC=%d; x64",
    PHI_BUILD_ID,
    PHI_BUILD_CONFIG,
    _MSC_FULL_VER
  );
  log(LogLevel::info, message);

  using GetVersion = LONG(WINAPI*)(OSVERSIONINFOW*);
  const auto get_version =
    reinterpret_cast<GetVersion>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
  OSVERSIONINFOW version{};
  version.dwOSVersionInfoSize = sizeof(version);
  if (get_version && get_version(&version) >= 0) {
    std::snprintf(
      message,
      sizeof(message),
      "Windows version: %lu.%lu; build=%lu",
      version.dwMajorVersion,
      version.dwMinorVersion,
      version.dwBuildNumber
    );
    log(LogLevel::info, message);
  } else {
    log(LogLevel::debug, "Windows version unavailable");
  }
}

void log_settings(const Config& config) {
  char message[320]{};
  std::snprintf(
    message,
    sizeof(message),
    "Mod settings: enabled=%s; show icon=%s; force show=%s; position=%d,%d; scale=%.3f; show "
    "delay=%d ms; "
    "sound=%s; sound cooldown=%d ms; sound volume=%d%%; toggle key=0x%X modifiers=0x%X; "
    "unload key=0x%X modifiers=0x%X",
    config.enabled ? "yes" : "no",
    config.show_icon ? "yes" : "no",
    config.force_show ? "yes" : "no",
    config.x,
    config.y,
    static_cast<double>(config.scale),
    config.show_delay_ms,
    config.sound_enabled ? "yes" : "no",
    config.sound_cooldown_ms,
    config.sound_volume_percent,
    static_cast<unsigned>(config.toggle_hotkey.key),
    config.toggle_hotkey.modifiers,
    static_cast<unsigned>(config.unload_hotkey.key),
    config.unload_hotkey.modifiers
  );
  log(LogLevel::debug, message);
}
} // namespace

void PollDiagnostics::begin(bool enabled) {
  if (!enabled) {
    if (polls_ || previous_ != Clock::time_point{}) {
      *this = {};
    }
    return;
  }
  mark_ = Clock::now();
  if (!polls_) {
    start_ = mark_;
    start_cpu_ms_ = worker_cpu_ms();
  }
  if (previous_ != Clock::time_point{}) {
    max_gap_ = std::max(max_gap_, mark_ - previous_);
  }
  previous_ = mark_;
  ++polls_;
}

void PollDiagnostics::record(Clock::duration& total) {
  if (!polls_) {
    return;
  }
  const auto now = Clock::now();
  total += now - mark_;
  mark_ = now;
}

void PollDiagnostics::record_ui(const UiPollStats& stats, bool urgent) {
  if (!polls_) {
    return;
  }
  record(ui_time_);
  ++samples_;
  urgent_ += urgent;
  ui_ += stats;
}

void PollDiagnostics::end() {
  if (!polls_) {
    return;
  }
  const auto elapsed = mark_ - start_;
  if (elapsed < std::chrono::seconds(5)) {
    return;
  }
  const auto ms = [](Clock::duration dt) {
    return std::chrono::duration<double, std::milli>(dt).count();
  };
  const auto cpu = worker_cpu_ms();
  const double used = start_cpu_ms_ >= 0 && cpu >= start_cpu_ms_ ? cpu - start_cpu_ms_ : -1;
  char summary[512]{};
  std::snprintf(
    summary,
    sizeof(summary),
    "Observer P3b: elapsed_ms=%.1f worker_cpu_ms=%.1f polls=%u max_input_gap_ms=%.2f "
    "treasure_ms=%.2f ui_ms=%.2f audio_ms=%.2f other_ms=%.2f ui_samples=%u urgent=%u "
    "ui_walks=%u shared_walks=%u entries=%u reads=%u cold_queries=%u "
    "boundary_queries=%u rejected=%u copy_failures=%u",
    ms(elapsed),
    used,
    polls_,
    ms(max_gap_),
    ms(treasure),
    ms(ui_time_),
    ms(audio),
    ms(other),
    samples_,
    urgent_,
    ui_.walks,
    ui_.shared_walks,
    ui_.entries,
    ui_.reads,
    ui_.cold_queries,
    ui_.boundary_queries,
    ui_.rejected,
    ui_.copy_failures
  );
  log(LogLevel::debug, summary);
  const auto last = previous_;
  *this = {};
  previous_ = last;
}

void log_startup_diagnostics(HMODULE module, const Config& config) {
  log_environment();
  log_settings(config);
  log(LogLevel::info, ("Game EXE version: " + file_version()).c_str());
  log(LogLevel::info, ("Process EXE: " + module_name_utf8(nullptr)).c_str());
  log(LogLevel::info, ("Mod ASI: " + module_name_utf8(module)).c_str());
}

void log_graphics_modules(const char* stage) {
  // Inspect already loaded modules; never load a DLL to obtain diagnostics.
  log(LogLevel::debug, stage);
  const auto snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
  if (snapshot == INVALID_HANDLE_VALUE) {
    log(LogLevel::debug, "Graphics module snapshot unavailable");
    return;
  }
  struct CloseSnapshot {
    HANDLE handle;
    ~CloseSnapshot() {
      CloseHandle(handle);
    }
  } close{snapshot};
  MODULEENTRY32W entry{};
  entry.dwSize = sizeof(entry);
  bool found = false;
  for (BOOL next = Module32FirstW(snapshot, &entry); next; next = Module32NextW(snapshot, &entry)) {
    bool selected = false;
    for (const auto* name : {
           L"dxgi.dll",
           L"d3d12.dll",
           L"winmm.dll",
           L"dinput8.dll",
           L"version.dll",
           L"ReShade64.dll",
           L"renodx-crimsondesert.addon64",
           L"sl.interposer.dll",
           L"nvngx_dlss.dll",
           L"nvngx_dlssd.dll",
           L"nvngx_dlssg.dll",
         }) {
      selected |= _wcsicmp(entry.szModule, name) == 0;
    }
    if (selected) {
      found = true;
      const auto message = "Loaded graphics/loader module: " +
        module_name_utf8(entry.hModule) +
        "; file version=" +
        file_version(entry.hModule);
      log(LogLevel::debug, message.c_str());
    }
  }
  if (!found) {
    log(LogLevel::debug, "No listed graphics/loader modules observed");
  }
  log(LogLevel::debug, "Graphics module snapshot complete");
}
} // namespace phi
