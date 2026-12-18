#pragma once

#include "game/observer_state.hpp"
#include "game/shared/ui_memory.hpp"

namespace phi::detail {
struct UiBinding {
  uintptr_t module;
  UiIdentityCache& identities;
  UiLayoutSelection& selection;
};

struct UiSample {
  MinimapState minimap = MinimapState::unknown;
  uintptr_t menu_root{};
  unsigned minimap_only_walks{};
};

// Temporary references and roots belong to one owner turn.
UiSample sample_ui_pair(
  UiBinding minimap,
  UiBinding menu,
  UiLayoutSelection::Clock::time_point now,
  const MemoryReader& read,
  UiPollStats& stats
);
} // namespace phi::detail
