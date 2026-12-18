#pragma once

#include "game/observer_state.hpp"
#include "game/shared/ui_memory.hpp"

namespace phi::detail {
inline constexpr char kMenuScript[] = ".?AVUIGamePlayControl_Root_MainMenu@uiCommonScript@pa@@";

uintptr_t find_menu_root(
  uintptr_t module,
  const MemoryReader& read,
  UiIdentityCache* cache,
  UiLayout layout = UiLayout::original
);
MenuState sample_menu(uintptr_t root, uintptr_t state_offset, const MemoryReader& read);
} // namespace phi::detail
