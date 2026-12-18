#pragma once

#include "game/ui_root.hpp"
#include <windows.h>
#include <chrono>

namespace phi {
struct Config;

void log_startup_diagnostics(HMODULE module, const Config& config);

void log_graphics_modules(const char* stage);

// Owner-thread only. Report elapsed work separately from thread CPU consumption.
class PollDiagnostics {
public:
  using Clock = std::chrono::steady_clock;
  void begin(bool enabled);
  void record(Clock::duration& total);
  void record_ui(const UiPollStats& stats, bool urgent);
  void end();

  Clock::duration treasure{}, audio{}, other{};

private:
  Clock::time_point start_{}, mark_{}, previous_{};
  Clock::duration max_gap_{}, ui_time_{};
  UiPollStats ui_{};
  unsigned polls_{}, samples_{}, urgent_{};
  double start_cpu_ms_{};
};
} // namespace phi
