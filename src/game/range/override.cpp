#include "game/range/override.hpp"
#include <Windows.h>
#include <bit>
#include <cmath>

namespace phi::detail {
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
