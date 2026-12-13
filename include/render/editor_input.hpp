#pragma once

#include <windows.h>

namespace phi::render::editor_input {
// Application thread. Attach only to this process's foreground game window.
bool start(HWND window);
void stop() noexcept;
bool focused() noexcept;

// Render thread, between the backend NewFrame calls and ImGui::NewFrame.
void feed(HWND window);

namespace detail {
// The same window-thread bridge can exercise a hidden test host without taking focus.
bool attach(HWND window);
} // namespace detail
} // namespace phi::render::editor_input
