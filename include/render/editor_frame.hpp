#pragma once

#include <windows.h>

namespace phi::render {
// Only called under the graphics mutex. The application owns the other side of the session.
void editor_presented(HWND window);
void detach_editor(HWND window) noexcept;
bool draw_editor(HWND window);
} // namespace phi::render
