#pragma once

#include <algorithm>

namespace phi::render {
// A direction change retraces the current curve instead of restarting at an endpoint.
class VisibilityFade {
public:
  VisibilityFade(float enter_seconds, float exit_seconds)
    : enter_(enter_seconds),
      exit_(exit_seconds) {}

  float advance(bool visible, float seconds) {
    const float step = visible ? seconds / enter_ : -seconds / exit_;
    phase_ = std::clamp(phase_ + step, 0.f, 1.f);
    return phase_ * phase_ * (3.f - 2.f * phase_);
  }

  void reset() {
    phase_ = 0.f;
  }

private:
  float enter_, exit_;
  float phase_{};
};
} // namespace phi::render
