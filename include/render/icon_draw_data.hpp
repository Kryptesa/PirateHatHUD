#pragma once

#include "render/icon_rect.hpp"
#include <imgui.h>

namespace phi::render {
// ImGui submits the background and cursor together after RmlUi. Keep only the
// exposed parts of the icon and its handles, without clipping the cursor.
template <class Draw> void draw_outside_panel(IconRect bounds, IconRect panel, Draw draw) {
  if (
    panel.right <= panel.left ||
    panel.bottom <= panel.top ||
    bounds.right <= panel.left ||
    bounds.left >= panel.right ||
    bounds.bottom <= panel.top ||
    bounds.top >= panel.bottom
  ) {
    draw();
    return;
  }

  auto* list = ImGui::GetBackgroundDrawList();
  const auto display = ImGui::GetIO().DisplaySize;
  const auto region = [&](float left, float top, float right, float bottom) {
    if (
      left < right &&
      top < bottom &&
      bounds.left < right &&
      bounds.right > left &&
      bounds.top < bottom &&
      bounds.bottom > top
    ) {
      list->PushClipRect({left, top}, {right, bottom}, true);
      draw();
      list->PopClipRect();
    }
  };
  region(0, 0, display.x, panel.top);
  region(0, panel.bottom, display.x, display.y);
  region(0, panel.top, panel.left, panel.bottom);
  region(panel.right, panel.top, display.x, panel.bottom);
}

inline bool supported_draw(
  const ImDrawData& data,
  ImTextureID icon,
  const ImTextureData* atlas = nullptr,
  ImTextureID font = ImTextureID_Invalid
) {
  for (const auto* commands : data.CmdLists) {
    for (const auto& command : commands->CmdBuffer) {
      if (command.UserCallback) {
        return false;
      }
      if (!command.ElemCount) {
        continue;
      }
      if (const auto* texture = command.TexRef._TexData) {
        if (texture != atlas || font == ImTextureID_Invalid || texture->TexID != font) {
          return false;
        }
      } else if (command.TexRef._TexID != icon) {
        return false;
      }
    }
  }

  return true;
}

// ImGui's DX12 backend explicitly supports disabling texture updates by clearing
// this list. Only use after supported_draw(): backend uploads include infinite waits.
struct ExternalTextureDraw {
  ImDrawData& data;
  decltype(ImDrawData::Textures) textures;

  explicit ExternalTextureDraw(ImDrawData& target)
    : data(target),
      textures(target.Textures) {
    data.Textures = nullptr;
  }

  ~ExternalTextureDraw() {
    data.Textures = textures;
  }
};
} // namespace phi::render
