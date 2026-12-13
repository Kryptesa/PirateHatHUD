#pragma once

#include "render/editor.hpp"
#include <imgui.h>
#include <optional>

namespace phi::render {
class EditorPanel {
public:
  EditorValues values;
  EditorAction draw();
  void feedback(EditorMessage message);

private:
  ImVec2 display_;
  ImVec2 position_;
  ImVec2 icon_offset_;
  int opened_frame_ = 0;
  bool dragging_icon_ = false;
  bool diagnostics_ = false;
  std::optional<EditorMessage> message_;

  void drag_icon(ImVec2 panel_size);
};
} // namespace phi::render
