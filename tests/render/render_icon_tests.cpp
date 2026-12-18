#include "render/icon_draw_data.hpp"
#include "render/icon_rect.hpp"
#include "render/editor_color.hpp"
#include "render/visibility_fade.hpp"

#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c))                                                                                      \
      return __LINE__;                                                                             \
  } while (false)

int main() {
  using namespace phi::render;
  VisibilityFade fade{0.18f, 0.14f};
  CHECK(fade.advance(false, 1.f) == 0.f);
  CHECK(fade.advance(true, 0.09f) == 0.5f);
  CHECK(fade.advance(false, 0.f) == 0.5f);
  CHECK(fade.advance(false, 0.035f) == 0.15625f);
  CHECK(fade.advance(true, 0.045f) == 0.5f);
  CHECK(fade.advance(true, 1.f) == 1.f);
  CHECK(fade.advance(false, 0.14f) == 0.f);
  fade.advance(true, 0.18f);
  fade.reset();
  CHECK(fade.advance(false, 0.f) == 0.f);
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
  CHECK(data.TotalVtxCount > 0 && supported_draw(data, icon));

  auto* textures = data.Textures;
  CHECK(textures != nullptr);

  {
    ExternalTextureDraw external(data);
    CHECK(data.Textures == nullptr);
  }

  CHECK(data.Textures == textures);
  CHECK(!supported_draw(data, icon + 1));

  data.CmdLists[0]->CmdBuffer[0].UserCallback = [](const ImDrawList*, const ImDrawCmd*) {};
  CHECK(!supported_draw(data, icon));

  ImGui::NewFrame();
  const IconRect panel{32, 32, 200, 200};
  const auto image = [&] {
    ImGui::GetBackgroundDrawList()->AddImage(ImTextureRef(icon), {10, 10}, {54, 54});
  };
  draw_outside_panel({40, 40, 54, 54}, panel, image);
  CHECK(ImGui::GetBackgroundDrawList()->VtxBuffer.empty());
  draw_outside_panel({10, 10, 54, 54}, panel, image);
  ImGui::Render();
  const auto& clipped = *ImGui::GetDrawData();
  CHECK(supported_draw(clipped, icon) && clipped.CmdLists.Size == 1);
  // Two disjoint scissors leave the top and left of the same quad visible.
  const auto& commands = clipped.CmdLists[0]->CmdBuffer;
  CHECK(commands.Size == 2);
  CHECK(commands[0].ClipRect.w == 32);
  CHECK(commands[1].ClipRect.y == 32 && commands[1].ClipRect.z == 32);

  ImGui::NewFrame();
  ImGui::GetForegroundDrawList()->AddText({10, 10}, IM_COL32_WHITE, "Unexpected text");
  ImGui::Render();
  auto& text = *ImGui::GetDrawData();
  CHECK(!supported_draw(text, icon));
  auto* atlas = io.Fonts->TexData;
  constexpr ImTextureID font = 456;
  atlas->SetTexID(font);
  CHECK(!supported_draw(text, font));
  CHECK(!supported_draw(text, icon, atlas, font + 1));
  CHECK(supported_draw(text, icon, atlas, font));
  auto& command = text.CmdLists[0]->CmdBuffer[0];
  command.TexRef = ImTextureRef(font);
  CHECK(!supported_draw(text, icon, atlas, font));
  atlas->SetTexID(ImTextureID_Invalid);
  CHECK(editor_color(IM_COL32(128, 128, 128, 102), false) == IM_COL32(55, 55, 55, 102));
  CHECK(editor_color(IM_COL32_WHITE, true) == IM_COL32(148, 148, 148, 255));

  ImGui::DestroyContext();

  return 0;
}
