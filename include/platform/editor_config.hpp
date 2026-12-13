#pragma once

#include "platform/config.hpp"

namespace phi {
struct EditorConfig {
  LiveSettings settings;
  LogLevel level;
};

// Merge only edited fields into the latest INI. A conflict or I/O error leaves the draft intact.
bool save_editor_config(
  const std::wstring& path,
  const EditorConfig& baseline,
  const EditorConfig& draft
);
} // namespace phi
