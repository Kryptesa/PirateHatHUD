#include "app/diagnostics.hpp"
#include "platform/config.hpp"
#include "platform/logger.hpp"
#include <tlhelp32.h>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <string>
#include <vector>

namespace phi::app_diagnostics {
namespace {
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

void log_startup(HMODULE module, const Config& config) {
  log(LogLevel::info, PHI_VERSION);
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
} // namespace phi::app_diagnostics
