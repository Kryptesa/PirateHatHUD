#include "render/dx12_renderer.hpp"
#include "render/icon_rect.hpp"
#include <imgui.h>

namespace phi::render {
void draw_hud(const HudState& hud, D3D12_GPU_DESCRIPTOR_HANDLE texture) {
  if (!hud.visible) {
    return;
  }

  const auto rect = icon_rect(hud, ImGui::GetIO().DisplaySize.y);
  ImGui::GetBackgroundDrawList()->AddImage(
    ImTextureRef(static_cast<ImTextureID>(texture.ptr)),
    {rect.left, rect.top},
    {rect.right, rect.bottom}
  );
}

} // namespace phi::render
