#pragma once

namespace phi {
struct HudState {
  bool visible = false;
  int x = 350;
  int y = -310;
  float scale = 1.0f;

  bool operator==(const HudState&) const = default;
};
} // namespace phi
