#pragma once

#include <windows.h>

namespace phi {
struct Config;

void log_startup_diagnostics(HMODULE module, const Config& config);

void log_graphics_modules(const char* stage);
} // namespace phi
