#include "game/minimap/memory.hpp"
#include <array>
#include <cmath>
#include <cstring>

namespace phi::detail {
MinimapState sample_minimap(
  uintptr_t module,
  const MemoryReader& read,
  UiIdentityCache* cache,
  UiLayout layout
) {
  return sample_minimap_root(
    find_ui_root(module, read, kMinimapScript, cache, layout),
    read,
    layout
  );
}

// Follow the native canvas binding and its live ancestors on every sample.
MinimapState sample_minimap_root(uintptr_t root, const MemoryReader& read, UiLayout layout) {
  if (!root) {
    return MinimapState::unknown;
  }
  const auto expanded = layout == UiLayout::expanded;
  const auto definition_shift = expanded ? 8u : 0u;
  const auto canvas_offset = expanded ? 0x410u : 0x3F0u;
  auto named = [&](uintptr_t definition, uintptr_t name_offset, const char* expected) {
    uintptr_t name = 0;
    if (!read_field(read, definition, name_offset, name) || !name) {
      return false;
    }
    const auto length = std::strlen(expected);
    for (size_t i = 0; i <= length; ++i) {
      char value = 0;
      if (!read_field(read, name, i, value) || value != expected[i]) {
        return false;
      }
    }
    return true;
  };

  uintptr_t script = 0, view = 0, body = 0, canvas = 0, definition = 0, backlink = 0;
  if (!read_field(read, root, 0x118, script) || !read_field(read, root, 0x120, view)) {
    return MinimapState::unknown;
  }

  // EXE 1.0.0.3840 moves the name pointer independently of the other definition fields.
  const auto name_offset = 0xF8u + definition_shift;
  const auto standard_name = named(view, name_offset, "MinimapView");
  const auto moved_name = expanded && named(view, 0x108, "MinimapView");
  if (standard_name == moved_name) {
    return MinimapState::unknown;
  }
  const auto widget_name_offset = moved_name ? 0x108u : name_offset;

  if (
    !read_field(read, script, 8, body) ||
    !named(body, widget_name_offset, "MinimapHudBody") ||
    !read_field(read, script, canvas_offset, canvas) ||
    !read_field(read, canvas, 8, definition) ||
    !named(definition, widget_name_offset, "MinimapCanvas") ||
    !read_field(read, definition, 0xD8 + definition_shift, backlink) ||
    backlink != canvas
  ) {
    return MinimapState::unknown;
  }

  std::array<uintptr_t, 24> visited{};
  bool hidden = false, found_body = false;
  for (size_t i = 0; i < visited.size(); ++i) {
    if (!definition) {
      return MinimapState::unknown;
    }
    for (size_t j = 0; j < i; ++j) {
      if (visited[j] == definition) {
        return MinimapState::unknown;
      }
    }
    visited[i] = definition;
    found_body = found_body || definition == body;

    uint8_t flags = 0, clip = 0;
    uintptr_t properties = 0;
    float opacity = 0;
    if (
      !read_field(read, definition, 0xB0 + definition_shift, flags) ||
      !read_field(read, definition, 0x97, clip) ||
      !read_field(read, definition, 0xC0 + definition_shift, properties) ||
      !read_field(read, properties, 0x40, opacity) ||
      !std::isfinite(opacity) ||
      opacity < 0 ||
      opacity > 1
    ) {
      return MinimapState::unknown;
    }
    // Native draw admission requires these bits and positive computed opacity.
    hidden = hidden || (flags & 0x60) != 0x40 || !(flags & 0x80) || (clip & 0x20) || opacity == 0;
    if (definition == view) {
      return found_body
        ? (hidden ? MinimapState::hidden : MinimapState::visible)
        : MinimapState::unknown;
    }
    if (!read_field(read, definition, 0x38, definition)) {
      return MinimapState::unknown;
    }
  }
  return MinimapState::unknown;
}
} // namespace phi::detail
