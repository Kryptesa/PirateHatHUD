#include "render/editor.hpp"
#include "render/editor_frame.hpp"
#include "render/editor_input.hpp"
#include "render/editor_panel.hpp"
#include "render/rml_editor.hpp"
#include <mutex>
#include <optional>
#include <utility>

namespace phi::render {
namespace {
// Keep window calls, ImGui and application work outside this lock. The window
// thread can itself be in Present when the application requests input capture.
struct Channel {
  std::mutex mutex;
  HWND window{};
  ULONGLONG presented{};
  unsigned generation{};
  bool open{};
  EditorValues draft;
  EditorAction action{};
  std::optional<EditorMessage> message;

  bool ready() const {
    // Release input even if a swapchain stops presenting without a clean teardown.
    return window && GetTickCount64() - presented < 2000;
  }
};

Channel& channel() {
  static Channel state;
  return state;
}
} // namespace

Editor::Editor() = default;
Editor::~Editor() {
  close();
}

bool Editor::available() const noexcept {
  auto& state = channel();
  const std::lock_guard lock(state.mutex);
  return state.ready();
}

bool Editor::show(const EditorValues& initial) {
  auto& state = channel();
  HWND window;
  unsigned generation;
  {
    const std::lock_guard lock(state.mutex);
    if (active_ || state.open || !state.ready()) {
      return false;
    }
    window = state.window;
    generation = state.generation;
  }

  if (!editor_input::start(window)) {
    return false;
  }

  {
    const std::lock_guard lock(state.mutex);
    if (state.ready() && state.window == window && generation == state.generation) {
      ++state.generation;
      state.draft = snapshot_ = initial;
      state.action = EditorAction::none;
      state.message.reset();
      state.open = active_ = true;
      return true;
    }
  }
  editor_input::stop();
  return false;
}

void Editor::close() noexcept {
  if (!active_) {
    return;
  }
  auto& state = channel();
  {
    const std::lock_guard lock(state.mutex);
    state.open = active_ = false;
  }
  editor_input::stop();
}

bool Editor::active() const noexcept {
  return active_;
}

EditorAction Editor::poll() {
  if (!active_) {
    return EditorAction::none;
  }
  if (!editor_input::focused()) {
    return EditorAction::cancel;
  }
  auto& state = channel();
  const std::lock_guard lock(state.mutex);
  if (!state.open || !state.ready()) {
    return EditorAction::cancel;
  }
  snapshot_ = state.draft;
  return std::exchange(state.action, EditorAction::none);
}

const EditorValues& Editor::values() const {
  return snapshot_;
}

void Editor::feedback(EditorMessage message) {
  auto& state = channel();
  const std::lock_guard lock(state.mutex);
  if (active_ && state.open) {
    state.message = message;
  }
}

void editor_presented(HWND window) {
  auto& state = channel();
  const std::lock_guard lock(state.mutex);
  state.window = window;
  state.presented = GetTickCount64();
}

void detach_editor(HWND window) noexcept {
  auto& state = channel();
  const std::lock_guard lock(state.mutex);
  if (window && state.window == window) {
    state.window = nullptr;
    state.open = false;
    ++state.generation;
  }
}

bool draw_editor(
  HWND window,
  HudState& hud,
  RmlEditor& editor,
  const EditorTarget& target,
  bool& use_rml
) {
  // Only the renderer touches panel state. A quick close/reopen between frames
  // must still replace the previous draft and any in-progress drag.
  static EditorPanel panel;
  static unsigned generation{};
  auto& state = channel();
  std::optional<EditorMessage> message;
  {
    const std::lock_guard lock(state.mutex);
    if (!state.open || state.window != window) {
      return false;
    }
    if (generation != state.generation) {
      panel = EditorPanel{};
      panel.values = state.draft;
      generation = state.generation;
    }
    message = std::exchange(state.message, std::nullopt);
  }

  if (message) {
    panel.feedback(*message);
  }
  EditorAction action{};
  use_rml = editor.draw(panel, generation, target, action);
  if (!use_rml) {
    action = panel.draw();
  }
  const auto& preview = panel.values.preview;
  hud = {preview.visible || hud.visible, preview.x, preview.y, preview.scale};
  const std::lock_guard lock(state.mutex);
  if (state.open && state.generation == generation && state.action == EditorAction::none) {
    // Preserve the exact draft that produced an action until the owner consumes it.
    state.draft = panel.values;
    state.action = action;
  }
  return true;
}
} // namespace phi::render
