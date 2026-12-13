#include "render/editor_panel.hpp"
#include <cmath>
#include <string_view>

#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c)) {                                                                                    \
      return __LINE__;                                                                             \
    }                                                                                              \
  } while (false)

int main() {
  using namespace phi::render;
  EditorPanel panel;
  panel.values.preview.visible = true;
  const auto size = panel.layout(1920, 1080);
  CHECK(size.cy <= 864);
  CHECK(panel.title_bar(90, 20) && !panel.title_bar(350, 20));
  const auto click = [&](int x, int y) {
    panel.press(x, y);
    panel.release();
  };
  const auto enter = [&](int x, int y, std::wstring_view value) {
    click(x, y);
    for (auto ch : value) {
      panel.character(ch);
    }
    panel.character(L'\r');
  };
  enter(105, 133, L"100");
  enter(276, 133, L"-405");
  CHECK(panel.values.preview.x == 100 && panel.values.preview.y == -405);
  click(165, 133);
  click(224, 133);
  CHECK(panel.values.preview.x == 101 && panel.values.preview.y == -406);
  panel.press(26, 213);
  CHECK(panel.values.preview.scale == .25f);
  panel.drag(367, 232);
  CHECK(panel.values.preview.scale == 4);
  panel.release();
  panel.drag(26, 213);
  CHECK(panel.values.preview.scale == 4);
  enter(288, 181, L"125");
  CHECK(panel.values.preview.scale == 1.25f);
  enter(288, 242, L"62000");
  CHECK(panel.values.delay_ms == 60000);
  click(300, 306);
  CHECK(!panel.values.preview.visible);

  // Disabled features keep the startup values even on reset.
  panel.values.radius = 19;
  panel.values.volume = 45;
  enter(280, 630, L"12.5");
  click(50, 429);
  click(165, 536);
  CHECK(panel.action == EditorAction::none);
  click(67, size.cy - 36);
  CHECK(panel.values.preview.x == 350 && panel.values.preview.visible);
  CHECK(panel.values.radius == 19 && panel.values.volume == 45);
  panel.values.sound_available = true;
  panel.values.radius_available = true;
  enter(280, 630, L"12.5");
  CHECK(panel.values.radius == 12.5f);
  click(165, 536);
  CHECK(panel.action == EditorAction::test_sound);
  panel.action = EditorAction::none;

  // Scroll to the bottom on a small display. Expanding diagnostics keeps the footer fixed.
  const auto small = panel.layout(1280, 720);
  CHECK(small.cy == 576);
  panel.values.level = phi::LogLevel::warn;
  panel.wheel(-1200);
  click(113, small.cy - 96);
  CHECK(panel.values.level == phi::LogLevel::warn);
  click(294, small.cy - 159);
  CHECK(panel.values.level == phi::LogLevel::debug);
  click(95, small.cy - 113);
  CHECK(panel.action == EditorAction::copy_log);
  click(265, small.cy - 113);
  CHECK(panel.action == EditorAction::open_folder);
  panel.feedback(EditorMessage::copied);
  click(170, small.cy - 36);
  CHECK(panel.action == EditorAction::cancel);
  panel.wheel(1200);
  click(300, small.cy - 36);
  CHECK(panel.action == EditorAction::apply);
  click(350, 32);
  CHECK(panel.action == EditorAction::cancel);

  const auto large = panel.layout(3840, 2160);
  CHECK(large.cx > size.cx);
  click(450, large.cy - 54);
  CHECK(panel.action == EditorAction::apply);
  return 0;
}
