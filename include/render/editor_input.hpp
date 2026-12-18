#pragma once

#include <windows.h>
#include <vector>

namespace phi::render::editor_input {
// Application thread. Attach only to this process's foreground game window.
bool start(HWND window);
void stop() noexcept;
bool focused() noexcept;

struct PointerEvent {
  enum class Kind { press, release, wheel };
  Kind kind;
  float x, y;
  float wheel = 0;
};
using PointerEvents = std::vector<PointerEvent>;

// RmlUi can consume all edges in one frame. ImGui still draws the latest cursor
// and handles the whole input stream when the fallback panel is active.
void feed(HWND window, PointerEvents* pointer = nullptr);

namespace detail {
// The same window-thread bridge can exercise a hidden test host without taking focus.
bool attach(HWND window);
} // namespace detail
} // namespace phi::render::editor_input
