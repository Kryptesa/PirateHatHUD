#pragma once

#include <windows.h>
#include <vector>

namespace phi::render::editor_input {
// Application thread. Attach only to this process's foreground game window.
bool start(HWND window);
void stop() noexcept;
bool focused() noexcept;

struct InputEvent {
  enum class Kind { press, release, wheel, key_down, key_up, character };
  Kind kind;
  float x = 0, y = 0;
  float wheel = 0;
  int value = 0; // ImGui key identifier or numeric text character.
  bool ctrl = false;
  bool shift = false;
};
using InputEvents = std::vector<InputEvent>;

// RmlUi consumes keyboard and pointer events in window order within one frame.
// ImGui draws the latest cursor and handles all events for the fallback panel.
void feed(HWND window, InputEvents* events = nullptr);

namespace detail {
enum class RawKeyOwner { none, game, editor };
enum class RawKeyRoute { forward, suppress_repeat, capture };
RawKeyRoute route_raw_key(RawKeyOwner& owner, bool down);

// The same window-thread bridge can exercise a hidden test host without taking focus.
bool attach(HWND window);
} // namespace detail
} // namespace phi::render::editor_input
