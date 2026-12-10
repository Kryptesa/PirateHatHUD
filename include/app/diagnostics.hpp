#pragma once

#include <windows.h>

namespace phi {
struct Config;

namespace app_diagnostics {
void log_startup(HMODULE module, const Config& config);
void log_graphics_modules(const char* stage);
} // namespace app_diagnostics
} // namespace phi
