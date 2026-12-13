#include "render/icon_draw_data.hpp"
#include "render/icon_rect.hpp"

#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c))                                                                                      \
      return __LINE__;                                                                             \
  } while (false)

int main() {
  using namespace phi::render;
  const auto original = icon_rect({true, 350, -310, 1.0f}, 1440);
  CHECK(original.left == 350 && original.right == 406);
  CHECK(original.top == 1074 && original.bottom == 1130);

  const phi::HudState edited{true, 32, -20, 1.5f};
  const auto scaled = icon_rect(edited, 1440);
  CHECK(scaled.left == 32 && scaled.right == 116);
  CHECK(scaled.top == 1336 && scaled.bottom == 1420);
  const auto resized = icon_rect(edited, 1080);
  CHECK(resized.top == 976 && resized.bottom == 1060);

  const auto top_edge = icon_rect({true, -4, 0, 0.25f}, 1080);
  CHECK(top_edge.left == -4 && top_edge.right == 10);
  CHECK(top_edge.top == 0 && top_edge.bottom == 14);
  const auto from_top = icon_rect({true, 10, 12, 4.0f}, 1080);
  CHECK(from_top.top == 12 && from_top.bottom == 236);

  ImGui::CreateContext();
  auto& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.DisplaySize = {640, 480};
  io.DeltaTime = 1.0f / 60.0f;
  io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
  constexpr ImTextureID icon = 123;
  ImGui::NewFrame();
  ImGui::GetForegroundDrawList()->AddImage(ImTextureRef(icon), {10, 10}, {54, 54});
  ImGui::Render();
  auto& data = *ImGui::GetDrawData();
  CHECK(data.TotalVtxCount > 0 && icon_only(data, icon));

  auto* textures = data.Textures;
  CHECK(textures != nullptr);

  {
    ExternalTextureDraw external(data);
    CHECK(data.Textures == nullptr);
  }

  CHECK(data.Textures == textures);
  CHECK(!icon_only(data, icon + 1));

  data.CmdLists[0]->CmdBuffer[0].UserCallback = ImDrawCallback_ResetRenderState;
  CHECK(!icon_only(data, icon));

  ImGui::NewFrame();
  ImGui::GetForegroundDrawList()->AddText({10, 10}, IM_COL32_WHITE, "Unexpected text");
  ImGui::Render();
  CHECK(!icon_only(*ImGui::GetDrawData(), icon));

  ImGui::DestroyContext();

  return 0;
}
