#pragma once

#include "core/log.hpp"
#include <cstddef>
#include <string>

namespace phi {
struct LogConfig {
  LogLevel level = LogLevel::info;
  std::size_t max_file_size = 5 * 1024 * 1024;
  unsigned max_files = 3;
};

// Folder must exist. Failures disable file logging without interrupting the mod.
bool open_log(const std::wstring& folder, const LogConfig& config = {});

// Owner-thread controls. Turning logging back on starts a fresh file.
bool set_log_level(LogLevel level);
bool copy_current_log();
bool open_log_folder();

void log(LogLevel level, const char* message);

void close_log();

namespace detail {
// Invoke external actions only after releasing the logger mutex.
using LogAction = bool (*)(const std::wstring&);
bool copy_current_log_to(LogAction copy);
bool open_log_folder_with(LogAction open);
} // namespace detail
} // namespace phi
