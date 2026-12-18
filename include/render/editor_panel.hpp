#pragma once

#include "render/editor.hpp"
#include "render/editor_input.hpp"
#include <imgui.h>
#include <optional>

namespace phi::render {
class EditorPanel {
public:
  EditorValues values;
  EditorAction draw();
  void feedback(EditorMessage message);
  void preview_at(ImVec2 origin, ImVec2 size, const editor_input::PointerEvents& events);
  void reset_values();
  const char* level_label() const;
  const char* take_message_text();

private:
  ImVec2 display_;
  ImVec2 position_;
  ImVec2 icon_offset_;
  int opened_frame_ = 0;
  bool dragging_icon_ = false;
  bool diagnostics_ = false;
  float transition_ = 1.f;
  float reveal_from_ = 0.f;
  std::optional<float> scroll_from_;
  std::optional<EditorMessage> message_;

  bool drag_icon(ImVec2 panel_size, ImVec2 mouse, bool pressed, bool down);
  float animate_diagnostics(float collapsed, float expanded, float viewport, bool resized);
};
} // namespace phi::render
