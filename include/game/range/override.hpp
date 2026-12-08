#pragma once

#include "game/range/memory.hpp"
#include <functional>

namespace phi::detail {
// Changes one aligned writable float only if its bits still equal the expected value.
using FloatExchange = std::function<bool(uintptr_t, float, float)>;
bool exchange_range_float(uintptr_t address, float expected, float desired) noexcept;

enum class RangeStatus { disabled, waiting, applied, conflict, write_failed };

class RangeOverride {
public:
  RangeStatus update(
    const RangeLocation& location,
    const MemoryReader& read,
    const FloatExchange& exchange,
    float requested
  );
  RangeStatus
  restore(const RangeLocation& location, const MemoryReader& read, const FloatExchange& exchange);
  float original() const;

private:
  std::optional<RangeTarget> owned_;
  float applied_ = 0;
  float requested_ = 0;
  bool blocked_ = false;
};
} // namespace phi::detail
