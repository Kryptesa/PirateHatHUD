#pragma once

#include "game/shared/memory_reader.hpp"
#include <optional>

namespace phi::detail {
inline constexpr size_t kRadiusOffset = 0x70;

struct RangeChartLocation {
  uintptr_t game_data_slot = 0;
  uintptr_t gimmick_info_slot = 0;
  bool allow_resource_loader_owner = false;
};

struct RangeLocation {
  uintptr_t pool_slot = 0;
  uintptr_t image_base = 0;
  size_t image_size = 0;
  uintptr_t data_vtable = 0;
  RangeChartLocation chart{};

  bool available() const {
    return pool_slot || (chart.game_data_slot && chart.gimmick_info_slot);
  }
};

struct RangeTarget {
  uintptr_t owner = 0;
  uintptr_t object = 0;
  uintptr_t keys = 0;
  float radius = 0;
  bool same_object(const RangeTarget& other) const;
};

std::optional<RangeTarget>
find_range_target(const RangeLocation& location, const MemoryReader& read);
} // namespace phi::detail
