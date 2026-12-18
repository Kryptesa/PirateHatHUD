#include "game/shared/ui_poll.hpp"
#include "game/menu/memory.hpp"
#include "game/menu_observer.hpp"
#include "game/minimap/memory.hpp"
#include "game/minimap_observer.hpp"
#include <array>
#include <functional>

namespace phi::detail {
namespace {
struct LayoutPass {
  bool attempted{};
  bool walked{};
  bool minimap_requested{};
  bool menu_requested{};
  uintptr_t minimap_root{};
  uintptr_t menu_root{};
};
} // namespace

UiSample sample_ui_pair(
  UiBinding minimap,
  UiBinding menu,
  UiLayoutSelection::Clock::time_point now,
  const MemoryReader& read,
  UiPollStats& stats
) {
  const auto slot = minimap.identities.root_slot;
  if (
    !minimap.module || minimap.module != menu.module || !slot || slot != menu.identities.root_slot
  ) {
    minimap.selection.invalidate(now);
    menu.selection.invalidate(now);
    return {};
  }

  // Resolve lazily: during a loading screen both selectors may be waiting to retry.
  std::optional<UiTable> table;
  bool attempted = false;
  std::array<LayoutPass, 2> passes{};
  const auto lookup = [&](UiLayout layout) -> LayoutPass& {
    auto& pass = passes[layout == UiLayout::expanded ? 1 : 0];
    if (pass.attempted) {
      return pass;
    }
    pass.attempted = true;
    if (!attempted) {
      attempted = true;
      table = read_ui_table(slot, read);
    }
    if (!table) {
      return pass;
    }

    pass.walked = true;
    UiTarget targets[]{{kMinimapScript, minimap.identities}, {kMenuScript, menu.identities}};
    if (walk_ui_table(*table, minimap.module, layout, read, targets, stats)) {
      pass.minimap_root = targets[0].root;
      pass.menu_root = targets[1].root;
    }
    return pass;
  };

  UiSample sample;
  sample.minimap = minimap.selection.sample(now, MinimapState::unknown, [&](UiLayout layout) {
    auto& pass = lookup(layout);
    pass.minimap_requested = true;
    return sample_minimap_root(pass.minimap_root, read, layout);
  });
  sample.menu_root = menu.selection.sample(now, uintptr_t{0}, [&](UiLayout layout) {
    auto& pass = lookup(layout);
    pass.menu_requested = true;
    return pass.menu_root;
  });

  for (const auto& pass : passes) {
    if (pass.walked && pass.minimap_requested) {
      if (pass.menu_requested) {
        ++stats.shared_walks;
      } else {
        ++sample.minimap_only_walks;
      }
    }
  }

  // Reject a rebuild even when both previously found roots remain readable.
  if (table && read_ui_table(slot, read) != table) {
    minimap.selection.invalidate(now);
    menu.selection.invalidate(now);
    return {};
  }
  return sample;
}
} // namespace phi::detail

namespace phi {
UiPollResult poll_ui(MinimapObserver& minimap, MenuObserver& menu) {
  const auto map_binding = minimap.binding();
  const auto menu_binding = menu.binding();
  UiPollResult result;
  if (!map_binding.module || !menu_binding.module) {
    // One observer can remain available when the other failed to start.
    const auto map = minimap.poll();
    result.menu = menu.poll();
    result.stats = result.menu.stats;
    result.stats += map;
    result.minimap_only_walks = map.walks;
    return result;
  }

  const auto previous_map = map_binding.selection.layout();
  const auto previous_menu = menu_binding.selection.layout();
  detail::UiMemoryReader reader(result.stats);
  const auto sample = detail::sample_ui_pair(
    map_binding,
    menu_binding,
    detail::UiLayoutSelection::Clock::now(),
    std::ref(reader),
    result.stats
  );
  const auto value = menu.sample(sample.menu_root, result.menu);
  result.minimap_only_walks = sample.minimap_only_walks;
  // A minimap-only skip cannot save a traversal still needed by the menu.
  result.menu.stats.walks = result.stats.walks - result.minimap_only_walks;
  minimap.publish(sample.minimap, previous_map != map_binding.selection.layout());
  menu.publish(value, previous_menu != menu_binding.selection.layout());
  return result;
}
} // namespace phi
