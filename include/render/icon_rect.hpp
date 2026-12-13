#pragma once

#include "render/hud_state.hpp"

namespace phi::render {
struct IconRect {
  float left;
  float top;
  float right;
  float bottom;
};

// Negative Y anchors the bottom edge of the scaled icon to the display bottom.
constexpr IconRect icon_rect(const HudState& hud, float display_height) {
  constexpr float kIconSize = 56.0f;
  const float size = kIconSize * hud.scale;
  const float left = static_cast<float>(hud.x);
  const float y = static_cast<float>(hud.y);
  const float top = hud.y < 0 ? display_height + y - size : y;
  return {left, top, left + size, top + size};
}
} // namespace phi::render
