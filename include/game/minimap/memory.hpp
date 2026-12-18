#pragma once

#include "game/observer_state.hpp"
#include "game/shared/ui_memory.hpp"

namespace phi::detail {
inline constexpr char kMinimapScript[] = ".?AVUIGamePlayControlRootMiniMap@uiCommonScript@pa@@";

MinimapState sample_minimap_root(uintptr_t root, const MemoryReader& read, UiLayout layout);

MinimapState
sample_minimap(uintptr_t module, const MemoryReader& read, UiIdentityCache* cache, UiLayout layout);
} // namespace phi::detail
