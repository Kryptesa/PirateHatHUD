#pragma once

#include <imgui.h>

namespace phi::render {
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
