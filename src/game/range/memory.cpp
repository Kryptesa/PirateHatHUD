#include "game/range/memory.hpp"
#include <Windows.h>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <string_view>

namespace phi::detail {
namespace {
constexpr size_t kRadiusOffset = 0x70;
constexpr size_t kObjectSize = 0x80;
constexpr uint32_t kEquipCondition = 0x52029BCF;
constexpr uint32_t kHatGimmickKey = 1001887;
constexpr char kHatGimmickName[] = "TreasureBox_Finder_Emmisive";
constexpr std::string_view kGimmickInfoManagerType = ".?AVGimmickInfoManager@pa@@";
constexpr std::string_view kAnimationMetadataType = ".?AVAnimationMetaData@pa@@";
constexpr std::string_view kResourceLoaderType = ".?AVResourceLoader@pa@@";
constexpr std::string_view kGimmickChartType = ".?AVGimmickChart@pa@@";
constexpr std::string_view kDataType = ".?AVGimmickEventHandlerData_SearchNearLevelGimmick@pa@@";
constexpr std::string_view kPoolType =
  ".?AV?$CompressedObjectMemoryPool@VGimmickEventHandlerData_SearchNearLevelGimmick@pa@@"
  "W4GimmickChartObjectType@2@@pa@@";

bool in_image(const RangeLocation& location, uintptr_t value, size_t size) {
  return value >= location.image_base &&
    value - location.image_base <= location.image_size &&
    size <= location.image_size - (value - location.image_base);
}

bool type_matches(
  const RangeLocation& location,
  const MemoryReader& read,
  uintptr_t vtable,
  std::string_view expected
) {
  uintptr_t locator_address = 0;
  std::array<uint32_t, 6> locator{};
  if (
    vtable < sizeof(uintptr_t) ||
    !in_image(location, vtable - sizeof(uintptr_t), 16) ||
    !read(vtable - sizeof(uintptr_t), &locator_address, sizeof(locator_address)) ||
    !in_image(location, locator_address, sizeof(locator)) ||
    !read(locator_address, locator.data(), sizeof(locator)) ||
    locator[0] != 1 ||
    locator_address < locator[5] ||
    locator_address - locator[5] != location.image_base
  ) {
    return false;
  }
  uintptr_t name = 0;
  std::array<char, 256> text{};
  return expected.size() < text.size() &&
    add_address(location.image_base, locator[3], name) &&
    add_address(name, 16, name) &&
    in_image(location, name, expected.size() + 1) &&
    read(name, text.data(), expected.size() + 1) &&
    std::memcmp(text.data(), expected.data(), expected.size()) == 0 &&
    text[expected.size()] == 0;
}

struct PoolHeader {
  uintptr_t pool = 0;
  uintptr_t blocks = 0;
  uint32_t first_capacity = 0;
  uint32_t next_capacity = 0;
  uint32_t block_count = 0;
  uint32_t count = 0;
  bool operator==(const PoolHeader&) const = default;
};

bool header(const RangeLocation& location, const MemoryReader& read, PoolHeader& value) {
  uintptr_t vtable = 0;
  if (
    !location.pool_slot ||
    !read(location.pool_slot, &value.pool, sizeof(value.pool)) ||
    !value.pool ||
    value.pool % alignof(uintptr_t) ||
    !read_field(read, value.pool, 0, vtable) ||
    !type_matches(location, read, vtable, kPoolType) ||
    !read_field(read, value.pool, 8, value.first_capacity) ||
    !read_field(read, value.pool, 0xC, value.next_capacity) ||
    !read_field(read, value.pool, 0x10, value.blocks) ||
    !read_field(read, value.pool, 0x18, value.block_count) ||
    !read_field(read, value.pool, 0x54, value.count)
  ) {
    return false;
  }
  return value.blocks &&
    value.blocks % alignof(uintptr_t) == 0 &&
    value.first_capacity > 0 &&
    value.first_capacity <= 4096 &&
    value.next_capacity > 0 &&
    value.next_capacity <= 4096 &&
    value.block_count > 0 &&
    value.block_count <= 64 &&
    value.count <= 4096 &&
    value.count <= value.first_capacity + (value.block_count - 1) * value.next_capacity;
}

bool read_finder(
  const MemoryReader& read,
  uintptr_t owner,
  uintptr_t object,
  uint8_t expected_command,
  const std::array<uint32_t, 2>& expected_kinds,
  std::optional<RangeTarget>& found
) {
  uint32_t condition = 0, count = 0, capacity = 0, detect = 0, exit = 0;
  uint8_t command = 0, category = 0, equipped = 0, drop_condition = 0;
  uintptr_t keys = 0;
  float radius = 0;
  if (
    !read_field(read, object, 0x40, condition) ||
    !read_field(read, object, 0x4C, command) ||
    !read_field(read, object, 0x4E, category) ||
    !read_field(read, object, 0x58, equipped) ||
    !read_field(read, object, 0x60, keys) ||
    !read_field(read, object, 0x68, count) ||
    !read_field(read, object, 0x6C, capacity) ||
    !read_field(read, object, kRadiusOffset, radius) ||
    !read_field(read, object, 0x74, detect) ||
    !read_field(read, object, 0x78, exit) ||
    !read_field(read, object, 0x7C, drop_condition)
  ) {
    return false;
  }
  if (
    command != expected_command ||
    category != 2 ||
    equipped != 1 ||
    condition != kEquipCondition ||
    count != 2 ||
    capacity < count ||
    capacity > 4096 ||
    drop_condition != 1 ||
    detect != 0x9B28835C ||
    exit != 0xCC908146
  ) {
    return true;
  }
  std::array<uint32_t, 2> kinds{};
  if (
    !keys ||
    keys % alignof(uint32_t) ||
    !read_field(read, keys, 0, kinds) ||
    !std::isfinite(radius) ||
    radius <= 0 ||
    radius > 100000
  ) {
    return false;
  }
  if (kinds == expected_kinds) {
    if (found) {
      return false;
    }
    found = RangeTarget{owner, object, keys, radius};
  }
  return true;
}

std::optional<RangeTarget> find_in_pool(const RangeLocation& location, const MemoryReader& read) {
  PoolHeader before{};
  if (!header(location, read, before)) {
    return {};
  }
  std::optional<RangeTarget> found;
  for (uint32_t i = 0; i < before.count; ++i) {
    const auto block_index =
      i < before.first_capacity ? 0u : 1u + (i - before.first_capacity) / before.next_capacity;
    const auto element_index =
      i < before.first_capacity ? i : (i - before.first_capacity) % before.next_capacity;
    uintptr_t block = 0, object = 0, vtable = 0;
    if (
      !read_field(read, before.blocks, block_index * sizeof(uintptr_t), block) ||
      !block ||
      !add_address(block, element_index * kObjectSize, object) ||
      object % alignof(uintptr_t) ||
      !read_field(read, object, 0, vtable) ||
      vtable != location.data_vtable ||
      !read_finder(read, before.pool, object, 0xC0, {18, 19}, found)
    ) {
      return {};
    }
  }
  PoolHeader after{};
  return header(location, read, after) && before == after ? found : std::nullopt;
}

bool read_pointer(const MemoryReader& read, uintptr_t base, size_t offset, uintptr_t& value) {
  return read_field(read, base, offset, value) && value && value % alignof(uintptr_t) == 0;
}

bool has_type(
  const RangeLocation& location,
  const MemoryReader& read,
  uintptr_t object,
  std::string_view expected,
  uintptr_t expected_vtable = 0
) {
  uintptr_t vtable = 0;
  if (!read_pointer(read, object, 0, vtable)) {
    return false;
  }
  return expected_vtable
    ? vtable == expected_vtable && in_image(location, vtable, sizeof(uintptr_t))
    : type_matches(location, read, vtable, expected);
}

std::optional<uint16_t> hat_chart_index(const RangeLocation& location, const MemoryReader& read) {
  uintptr_t manager = 0, buckets = 0, nodes = 0, bucket = 0;
  uint32_t bucket_count = 0, node_count = 0, bucket_size = 0;
  const auto index_offset = location.chart.manager_index_offset;
  if (
    !read_pointer(read, location.chart.gimmick_info_slot, 0, manager) ||
    !has_type(location, read, manager, kGimmickInfoManagerType, location.chart.manager_vtable) ||
    !read_field(read, manager, index_offset, bucket_count) ||
    !bucket_count ||
    bucket_count > 65536 ||
    !read_field(read, manager, index_offset + 4, node_count) ||
    !node_count ||
    node_count > 65536 ||
    !read_pointer(read, manager, index_offset + 0x10, buckets) ||
    !read_pointer(read, manager, index_offset + 0x18, nodes) ||
    !add_address(buckets, (kHatGimmickKey % bucket_count) * 0x100, bucket) ||
    !read_field(read, bucket, 0, bucket_size) ||
    bucket_size > 31
  ) {
    return {};
  }

  // Resolve the public key using the same bucket and index table as the chart cache loader.
  std::optional<uint16_t> index;
  for (uint32_t i = 0; i < bucket_size; ++i) {
    std::array<uint32_t, 2> entry{};
    if (!read_field(read, bucket, 8 + i * 8, entry)) {
      return {};
    }
    if (entry[0] != kHatGimmickKey) {
      continue;
    }
    uintptr_t node = 0;
    uint32_t key = 0;
    uint16_t entry_index = 0;
    if (
      index ||
      entry[1] >= node_count ||
      !read_pointer(read, nodes, entry[1] * sizeof(uintptr_t), node) ||
      !read_field(read, node, 4, key) ||
      key != kHatGimmickKey ||
      !read_field(read, node, 8, entry_index) ||
      entry_index == UINT16_MAX
    ) {
      return {};
    }
    index = entry_index;
  }

  uintptr_t entries = 0, name = 0;
  uint32_t count = 0, key = 0;
  std::array<char, sizeof(kHatGimmickName)> text{};
  if (
    !index ||
    !read_field(read, manager, 0x20, count) ||
    *index >= count ||
    count > 65536 ||
    !read_pointer(read, manager, 0x18, entries) ||
    !read_field(read, entries, *index * 0x30, key) ||
    key != kHatGimmickKey ||
    !read_pointer(read, entries, *index * 0x30 + 8, name) ||
    !read_field(read, name, 0x18, text) ||
    std::memcmp(text.data(), kHatGimmickName, text.size()) != 0
  ) {
    return {};
  }
  return index;
}

bool has_chart_cache_owner(
  const RangeLocation& location,
  const MemoryReader& read,
  uintptr_t game_data,
  uintptr_t cache
) {
  constexpr size_t kCacheOffset = 0x180;
  if (
    !location.chart.resource_loader_vtable &&
    cache > kCacheOffset &&
    has_type(location, read, cache - kCacheOffset, kAnimationMetadataType)
  ) {
    return true;
  }
  // Some builds identify the cache by the ResourceLoader shared with GameData.
  uintptr_t cache_loader = 0, game_loader = 0;
  return location.chart.allow_resource_loader_owner &&
    read_pointer(read, cache, 0, cache_loader) &&
    read_pointer(read, game_data, 0x30, game_loader) &&
    cache_loader == game_loader &&
    has_type(
      location,
      read,
      cache_loader,
      kResourceLoaderType,
      location.chart.resource_loader_vtable
    );
}

uintptr_t find_hat_chart(const RangeLocation& location, const MemoryReader& read) {
  const auto hat_index = hat_chart_index(location, read);
  uintptr_t game_data = 0, cache = 0, charts = 0, chart = 0;
  uint32_t count = 0, capacity = 0;
  uint16_t index = 0;
  if (
    !hat_index ||
    !read_pointer(read, location.chart.game_data_slot, 0, game_data) ||
    !read_pointer(read, game_data, 0x20, cache) ||
    !has_chart_cache_owner(location, read, game_data, cache) ||
    !read_pointer(read, cache, 8, charts) ||
    !read_field(read, cache, 0x10, count) ||
    count <= *hat_index ||
    !read_field(read, cache, 0x14, capacity) ||
    capacity < count ||
    capacity > 65536 ||
    !read_pointer(read, charts, *hat_index * sizeof(uintptr_t), chart) ||
    !has_type(location, read, chart, kGimmickChartType, location.chart.chart_vtable) ||
    !read_field(read, chart, 0x60, index) ||
    index != *hat_index
  ) {
    return 0;
  }
  return chart;
}

std::optional<RangeTarget> find_in_chart(const RangeLocation& location, const MemoryReader& read) {
  const auto chart = find_hat_chart(location, read);
  uintptr_t states = 0, state = 0, group = 0, events = 0;
  uint32_t state_count = 0, state_capacity = 0, state_index = 0, condition = 0;
  uint32_t event_count = 0, event_capacity = 0;
  // Verify the initial state and its frame event group before following the event array.
  if (
    !chart ||
    !read_field(read, chart, 8, condition) ||
    condition != kEquipCondition ||
    !read_field(read, chart, 0x14, state_count) ||
    !state_count ||
    !read_field(read, chart, 0x18, state_capacity) ||
    state_capacity < state_count ||
    state_capacity > 4096 ||
    !read_pointer(read, chart, 0x28, states) ||
    !read_pointer(read, states, 0, state) ||
    !read_field(read, state, 0, state_index) ||
    state_index != 0 ||
    !read_field(read, state, 4, condition) ||
    condition != kEquipCondition ||
    !read_pointer(read, state, 8, group) ||
    !read_field(read, group, 8, condition) ||
    condition != kEquipCondition ||
    !read_pointer(read, group, 0x20, events) ||
    !read_field(read, group, 0x28, event_count) ||
    !event_count ||
    !read_field(read, group, 0x2C, event_capacity) ||
    event_capacity < event_count ||
    event_capacity > 4096
  ) {
    return {};
  }

  std::optional<RangeTarget> found;
  for (uint32_t i = 0; i < event_count; ++i) {
    uintptr_t object = 0, vtable = 0;
    if (
      !read_pointer(read, events, i * 0x10 + 8, object) ||
      !read_pointer(read, object, 0, vtable) ||
      !in_image(location, vtable, sizeof(uintptr_t))
    ) {
      return {};
    }
    if (
      vtable == location.data_vtable &&
      !read_finder(read, chart, object, location.chart.finder_command, {23, 24}, found)
    ) {
      return {};
    }
  }
  uintptr_t current_events = 0;
  uint32_t current_count = 0;
  return read_pointer(read, group, 0x20, current_events) &&
      current_events == events &&
      read_field(read, group, 0x28, current_count) &&
      current_count == event_count
        ? found
        : std::nullopt;
}

std::optional<RangeTarget> find_once(const RangeLocation& location, const MemoryReader& read) {
  // The fingerprinted chart layout validates the exact finder vtable in the event array.
  const bool fingerprinted_chart = location.chart.game_data_slot && location.chart.chart_vtable;
  if (!fingerprinted_chart && !type_matches(location, read, location.data_vtable, kDataType)) {
    return {};
  }
  return location.chart.game_data_slot
    ? find_in_chart(location, read)
    : find_in_pool(location, read);
}
} // namespace

bool RangeTarget::same_object(const RangeTarget& other) const {
  return owner == other.owner && object == other.object && keys == other.keys;
}

std::optional<RangeTarget>
find_range_target(const RangeLocation& location, const MemoryReader& read) {
  if (!read) {
    return {};
  }
  const auto first = find_once(location, read);
  const auto second = first ? find_once(location, read) : std::nullopt;
  return first && second && first->same_object(*second) && first->radius == second->radius
    ? second
    : std::nullopt;
}

bool exchange_range_float(uintptr_t address, float expected, float desired) noexcept {
  if (!address || address % alignof(LONG) || sizeof(float) > UINTPTR_MAX - address) {
    return false;
  }
  MEMORY_BASIC_INFORMATION region{};
  if (
    !VirtualQuery(reinterpret_cast<const void*>(address), &region, sizeof(region)) ||
    region.State != MEM_COMMIT ||
    (region.Protect & (PAGE_GUARD | PAGE_NOACCESS)) ||
    (region.Protect & 0xFF) != PAGE_READWRITE
  ) {
    return false;
  }
  const auto base = reinterpret_cast<uintptr_t>(region.BaseAddress);
  if (
    address < base ||
    address - base > region.RegionSize ||
    sizeof(float) > region.RegionSize - (address - base)
  ) {
    return false;
  }
  __try {
    return InterlockedCompareExchange(
             reinterpret_cast<volatile LONG*>(address),
             std::bit_cast<LONG>(desired),
             std::bit_cast<LONG>(expected)
           ) == std::bit_cast<LONG>(expected);
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    return false;
  }
}

RangeStatus RangeOverride::restore(
  const RangeLocation& location,
  const MemoryReader& read,
  const FloatExchange& exchange
) {
  if (!owned_) {
    return RangeStatus::disabled;
  }
  const auto current = find_range_target(location, read);
  if (!current) {
    return RangeStatus::waiting;
  }
  if (!owned_->same_object(*current) || current->radius != applied_) {
    owned_.reset();
    return RangeStatus::conflict;
  }
  if (!exchange || !exchange(current->object + kRadiusOffset, applied_, owned_->radius)) {
    return RangeStatus::write_failed;
  }
  owned_.reset();
  return RangeStatus::disabled;
}

RangeStatus RangeOverride::update(
  const RangeLocation& location,
  const MemoryReader& read,
  const FloatExchange& exchange,
  float requested
) {
  if (
    !std::isfinite(requested) ||
    requested < 0 ||
    requested > 1000 ||
    (requested > 0 && requested < 1)
  ) {
    return RangeStatus::conflict;
  }
  if (requested != requested_) {
    requested_ = requested;
    blocked_ = false;
  }
  if (requested == 0) {
    return restore(location, read, exchange);
  }
  if (blocked_) {
    return RangeStatus::conflict;
  }
  const auto current = find_range_target(location, read);
  if (!current) {
    return RangeStatus::waiting;
  }
  if (owned_ && !owned_->same_object(*current)) {
    owned_.reset(); // The game replaced the descriptor; never write through an old pointer.
  }
  if (owned_ && current->radius != applied_) {
    owned_.reset();
    blocked_ = true;
    return RangeStatus::conflict;
  }
  if (owned_ && applied_ == requested) {
    return RangeStatus::applied;
  }
  if (!exchange || !exchange(current->object + kRadiusOffset, current->radius, requested)) {
    return RangeStatus::write_failed;
  }
  if (!owned_) {
    owned_ = current;
  }
  applied_ = requested;
  return RangeStatus::applied;
}

float RangeOverride::original() const {
  return owned_ ? owned_->radius : 0;
}
} // namespace phi::detail
