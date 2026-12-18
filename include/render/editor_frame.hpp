#pragma once

#include "render/hud_state.hpp"
#include <windows.h>

namespace phi::render {
class RmlEditor;
struct EditorTarget;
// Only called under the graphics mutex. The application owns the other side of the session.
void editor_presented(HWND window);
void detach_editor(HWND window) noexcept;
// Apply this frame's edit to a local copy of the live HUD snapshot.
bool draw_editor(
  HWND window,
  HudState& hud,
  RmlEditor& editor,
  const EditorTarget& target,
  bool& use_rml
);
} // namespace phi::render
