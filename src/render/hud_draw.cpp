#include "render/dx12_renderer.hpp"
#include "render/icon_rect.hpp"
#include <imgui.h>

namespace phi::render {
void draw_hud(const HudState& hud, D3D12_GPU_DESCRIPTOR_HANDLE texture, float opacity) {
  const auto rect = icon_rect(hud, ImGui::GetIO().DisplaySize.y);
  ImGui::GetBackgroundDrawList()->AddImage(
    ImTextureRef(static_cast<ImTextureID>(texture.ptr)),
    {rect.left, rect.top},
    {rect.right, rect.bottom},
    {0, 0},
    {1, 1},
    IM_COL32(255, 255, 255, static_cast<int>(opacity * 255.f + 0.5f))
  );
}

} // namespace phi::render
