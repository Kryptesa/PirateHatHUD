#include "render/editor_panel.hpp"
#include <cstdio>

#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c)) {                                                                                    \
      std::fprintf(stderr, "Line %d failed: %s\n", __LINE__, #c);                                  \
      return __LINE__;                                                                             \
    }                                                                                              \
  } while (false)

namespace {
using namespace phi::render;

struct Fixture {
  ImGuiContext* context = ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  EditorPanel panel;
  ImVec2 origin;

  Fixture() {
    io.IniFilename = nullptr;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.DeltaTime = 1.f / 60;
    panel.values.preview.visible = true;
    display({1920, 1080}, {1514, 120});
  }

  ~Fixture() {
    ImGui::DestroyContext(context);
  }

  EditorAction frame() {
    ImGui::NewFrame();
    const auto action = panel.draw();
    ImGui::Render();
    return action;
  }

  void advance(float seconds) {
    const float previous = io.DeltaTime;
    io.DeltaTime = seconds;
    frame();
    io.DeltaTime = previous;
  }

  bool frame_has_color(ImU32 color) const {
    for (const auto& vertex : ImGui::GetBackgroundDrawList()->VtxBuffer) {
      if (vertex.col == color) {
        return true;
      }
    }
    return false;
  }

  bool has_fill(ImU32 color, float x, float y, float width, float height) const {
    for (const auto* list : ImGui::GetDrawData()->CmdLists) {
      for (int i = 0; i + 3 < list->VtxBuffer.Size; ++i) {
        const auto* v = &list->VtxBuffer[i];
        if (
          v[0].col == color &&
          v[0].pos.x == origin.x + x &&
          v[0].pos.y == origin.y + y &&
          v[2].pos.x == v[0].pos.x + width &&
          v[2].pos.y == v[0].pos.y + height
        ) {
          return true;
        }
      }
    }
    return false;
  }

  void display(ImVec2 size, ImVec2 top_left) {
    origin = top_left;
    io.DisplaySize = size;
    frame();
    frame();
  }

  void move(float x, float y) {
    io.AddMousePosEvent(origin.x + x, origin.y + y);
    frame();
  }

  EditorAction button(bool pressed) {
    io.AddMouseButtonEvent(0, pressed);
    return frame();
  }

  EditorAction click(float x, float y) {
    move(x, y);
    button(true);
    return button(false);
  }

  void enter(float x, float y, const char* text) {
    click(x, y);
    io.AddInputCharactersUTF8(text);
    frame();
    io.AddKeyEvent(ImGuiKey_Enter, true);
    frame();
    io.AddKeyEvent(ImGuiKey_Enter, false);
    frame();
  }

  void wheel(float delta) {
    move(100, 243);
    io.AddMouseWheelEvent(0, delta);
    frame();
    frame();
  }
};
} // namespace

int main() {
  using namespace phi::render;
  Fixture ui;
  auto& values = ui.panel.values;
  auto& hud = values.preview;
  CHECK(ImGui::GetDrawData()->TotalVtxCount > 0);
  for (const auto* list : ImGui::GetDrawData()->CmdLists) {
    for (const auto& cmd : list->CmdBuffer) {
      CHECK(cmd.UserCallback == nullptr);
    }
  }

  // Icon dragging uses display pixels, including the original bottom anchor.
  constexpr auto gold = IM_COL32(231, 192, 124, 255);
  constexpr auto bright = IM_COL32(255, 218, 147, 255);
  CHECK(ui.frame_has_color(gold));
  ui.io.AddMousePosEvent(370, 734);
  ui.frame();
  CHECK(ui.frame_has_color(gold) && ImGui::GetMouseCursor() == ImGuiMouseCursor_ResizeAll);
  ui.button(true);
  ui.io.AddMousePosEvent(400, 724);
  ui.frame();
  CHECK(hud.x == 380 && hud.y == -320);
  CHECK(ui.frame_has_color(bright));
  ui.io.AddMousePosEvent(420, 1079);
  ui.frame();
  ui.button(false);
  CHECK(hud.x == 400 && hud.y == -1);
  CHECK(!ui.frame_has_color(bright));
  ui.io.AddMousePosEvent(420, 1040);
  ui.frame();
  ui.button(true);
  ui.io.AddMousePosEvent(437, 1026);
  ui.button(false);
  CHECK(hud.x == 417 && hud.y == -15);
  hud.x = 400;
  hud.y = 25;
  ui.io.AddMousePosEvent(420, 45);
  ui.frame();
  ui.button(true);
  ui.io.AddMousePosEvent(20, 10);
  ui.frame();
  ui.button(false);
  CHECK(hud.x == 0 && hud.y == 0);

  // A cancelled edit must not leak into a new draft even if no empty frame was rendered.
  ui.click(105, 133);
  ui.io.AddInputCharactersUTF8("777");
  ui.frame();
  ui.io.ClearInputKeys();
  ui.io.ClearInputMouse();
  ui.panel = EditorPanel{};
  hud.visible = true;
  ui.frame();
  ui.click(150, 34);
  CHECK(hud.x == 350);

  ui.enter(105, 133, "100");
  ui.enter(276, 133, "-405");
  CHECK(hud.x == 100 && hud.y == -405);
  ui.click(165, 133);
  ui.click(224, 133);
  CHECK(hud.x == 101 && hud.y == -406);
  ui.move(30, 213);
  ui.button(true);
  CHECK(hud.scale == .25f);
  constexpr auto track = IM_COL32(81, 80, 68, 255);
  CHECK(ui.has_fill(track, 29, 211, 324, 4));
  ui.move(367, 232);
  CHECK(hud.scale == 4);
  ui.button(false);
  ui.move(30, 213);
  CHECK(hud.scale == 4);
  CHECK(ui.has_fill(bright, 29, 211, 324, 4));
  ui.enter(288, 181, "125");
  CHECK(hud.scale == 1.25f);
  ui.enter(288, 242, "62000");
  CHECK(values.delay_ms == 60000);
  ui.click(300, 306);
  CHECK(!hud.visible);
  CHECK(ImGui::GetBackgroundDrawList()->VtxBuffer.empty());

  // Disabled features keep the startup values even on reset.
  values.radius = 19;
  values.volume = 45;
  ui.enter(280, 630, "12.5");
  ui.click(50, 429);
  CHECK(ui.click(165, 536) == EditorAction::none);
  ui.click(67, 804);
  CHECK(hud.x == 350 && hud.visible && hud.scale == 1);
  CHECK(values.radius == 19 && values.volume == 45);
  values.sound_available = true;
  values.radius_available = true;
  ui.enter(280, 630, "12,5");
  CHECK(values.radius == 12.5f);
  ui.enter(280, 396, "72");
  CHECK(values.volume == 72);
  ui.click(191, 495);
  CHECK(values.cooldown_ms == 30000);
  CHECK(ui.click(165, 536) == EditorAction::test_sound);
  CHECK(ui.frame() == EditorAction::none);

  // At 125% the collapsed body fits exactly. The entire disclosure row is a target.
  ui.display({2560, 1440}, {2058, 195});
  ui.wheel(-1);
  ui.move(100, 925);
  constexpr auto border = IM_COL32(132, 112, 80, 255);
  constexpr auto hover = IM_COL32(49, 45, 37, 255);
  CHECK(ui.has_fill(border, 309, 208, 132, 1));
  CHECK(ui.has_fill(track, 36, 264, 405, 5));
  CHECK(ui.has_fill(border, 440, 209, 1, 37));
  CHECK(ImGui::GetMouseCursor() == ImGuiMouseCursor_Hand);
  CHECK(ui.has_fill(border, 36, 896, 405, 1));
  CHECK(ui.has_fill(hover, 36, 897, 405, 64));
  CHECK(ui.has_fill(border, 36, 960, 405, 1));
  ui.move(420, 925);
  CHECK(ImGui::GetMouseCursor() == ImGuiMouseCursor_Hand);
  CHECK(ui.has_fill(hover, 36, 897, 405, 64));

  // Opening and closing both pass through the midpoint instead of snapping.
  ui.click(420, 925);
  CHECK(ui.has_fill(border, 36, 896, 405, 1));
  ui.advance(.075f);
  CHECK(ui.has_fill(border, 36, 830, 405, 1));
  CHECK(ui.has_fill(border, 36, 960, 405, 1));
  ui.advance(.075f);
  CHECK(ui.has_fill(border, 36, 765, 405, 1));
  ui.click(380, 845);
  CHECK(values.level == phi::LogLevel::debug);
  ui.click(45, 794);
  ui.advance(.075f);
  CHECK(ui.has_fill(border, 36, 830, 405, 1));
  ui.advance(.075f);
  CHECK(ui.has_fill(border, 36, 896, 405, 1));

  // Manual scrolling cancels the automatic motion without closing the section.
  ui.click(100, 925);
  ui.advance(.075f);
  ui.wheel(4);
  ui.advance(.2f);
  CHECK(ui.has_fill(border, 36, 896, 405, 1));
  ui.wheel(-4);
  CHECK(ui.has_fill(border, 36, 765, 405, 1));
  ui.click(100, 794);
  ui.advance(.2f);

  // Reverse a partial opening, then resize during a new transition.
  ui.click(100, 925);
  ui.advance(.075f);
  ui.click(100, 850);
  ui.advance(.2f);
  CHECK(ui.has_fill(border, 36, 896, 405, 1));
  ui.click(100, 925);
  ui.advance(.075f);
  ui.display({1920, 1080}, {1514, 120});
  ui.advance(.2f);
  CHECK(ui.has_fill(border, 29, 716, 324, 1));
  ui.click(100, 740);
  ui.advance(.2f);

  // At 720p the body scrolls while the header and footer stay fixed.
  ui.display({1280, 720}, {874, 72});
  values.level = phi::LogLevel::warn;
  ui.wheel(-12);
  ui.click(113, 480);
  CHECK(values.level == phi::LogLevel::warn);
  for (int i = 0; i < 10; ++i) {
    ui.frame();
  }
  ui.click(294, 417);
  CHECK(values.level == phi::LogLevel::debug);
  ui.click(80, 417);
  CHECK(values.level == phi::LogLevel::off);
  ui.click(172, 417);
  CHECK(values.level == phi::LogLevel::info);
  CHECK(ui.click(95, 463) == EditorAction::copy_log);
  ui.panel.feedback(EditorMessage::copied);
  CHECK(ui.click(265, 463) == EditorAction::open_folder);
  CHECK(ui.click(170, 540) == EditorAction::cancel);
  ui.wheel(12);
  CHECK(ui.click(300, 540) == EditorAction::apply);
  CHECK(ui.click(350, 32) == EditorAction::cancel);

  // Move the panel by its title, then resize and check the scaled button positions.
  ui.move(120, 32);
  ui.button(true);
  ui.move(-80, 32);
  ui.button(false);
  CHECK(ui.click(100, 540) == EditorAction::apply);
  ui.display({2560, 1440}, {2058, 195});
  CHECK(ui.click(375, 1005) == EditorAction::apply);
  ui.display({3840, 2160}, {3052, 240});
  CHECK(ui.click(600, 1608) == EditorAction::apply);

  ui.display({320, 240}, {9, 24});
  CHECK(ImGui::GetDrawData()->TotalVtxCount > 0);
  ui.display({1, 1}, {});
  CHECK(ui.frame() == EditorAction::cancel);
  return 0;
}
