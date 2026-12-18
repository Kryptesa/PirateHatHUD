#pragma once

#include "core/log.hpp"
#include "render/hud_state.hpp"

namespace phi::render {
struct EditorValues {
  HudState preview;
  int delay_ms = 1000;
  int volume = 100;
  int cooldown_ms = 1000;
  float radius = 15;
  LogLevel level = LogLevel::info;
  bool sound_available = false;
  bool radius_available = false;
};

enum class EditorAction { none, apply, cancel, test_sound, copy_log, open_folder };
enum class EditorResult { discarded, applied };
enum class EditorMessage { save_failed, logging_failed, copied, copy_failed, folder_failed, muted };

// Owned and pumped exclusively by the application thread.
class Editor {
public:
  Editor();
  ~Editor();
  Editor(const Editor&) = delete;
  Editor& operator=(const Editor&) = delete;
  bool available() const noexcept;
  bool show(const EditorValues& initial);
  void close(EditorResult result = EditorResult::discarded) noexcept;
  bool active() const noexcept;
  EditorAction poll();
  const EditorValues& values() const;
  void feedback(EditorMessage message);

private:
  EditorValues snapshot_;
  bool active_ = false;
};
} // namespace phi::render
