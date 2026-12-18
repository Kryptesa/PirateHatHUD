#pragma once

#include "game/observer_state.hpp"
#include <chrono>
#include <optional>

namespace phi {
struct UiDemand {
  TreasureState treasure;
  bool enabled;
  bool preview;
  bool foreground;
  bool operator==(const UiDemand&) const = default;
};

// Owner-thread only. The hotkey and treasure loops never wait for this deadline.
class UiSchedule {
public:
  using Clock = std::chrono::steady_clock;
  enum class Request { skip, periodic, urgent };

  Request request(Clock::time_point now, UiDemand demand, bool capture_pending, bool revealing) {
    const bool periodic = !previous_ || now >= deadline_;
    if (!periodic && !follow_up_ && !capture_pending && !revealing && previous_ == demand) {
      return Request::skip;
    }

    previous_ = demand;
    deadline_ = now + std::chrono::milliseconds(50);
    follow_up_ = false;
    return periodic ? Request::periodic : Request::urgent;
  }

  // Menu hooks run before the write. A latched opening can also mask a quick close.
  void follow_up() {
    follow_up_ = true;
  }

private:
  std::optional<UiDemand> previous_;
  Clock::time_point deadline_{};
  bool follow_up_{};
};
} // namespace phi
