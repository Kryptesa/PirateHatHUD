#pragma once

#include <cstdint>

namespace phi {
// A session shares the validated image slot. Each observer follows its live links independently.
class UiRootLocation {
public:
  bool available() const noexcept {
    return module_ != 0 && slot_ != 0;
  }

private:
  friend UiRootLocation resolve_ui_root();
  friend class MinimapObserver;
  friend class MenuObserver;

  std::uintptr_t module_ = 0;
  std::uintptr_t slot_ = 0;
};

UiRootLocation resolve_ui_root();
} // namespace phi
