#pragma once

#include <cstddef>
#include <cstdint>

namespace phi::detail::hat_descriptor {
inline constexpr std::size_t kEquipConditionOffset = 0x40;
inline constexpr std::size_t kCommandOffset = 0x4C;
inline constexpr std::size_t kCategoryOffset = 0x4E;
inline constexpr std::size_t kEquipRequirementOffset = 0x58;
inline constexpr std::size_t kEnterEventOffset = 0x74;
inline constexpr std::size_t kExitEventOffset = 0x78;
inline constexpr std::size_t kDropConditionOffset = 0x7C;

inline constexpr std::uint32_t kEquipCondition = 0x52029BCF;
inline constexpr std::uint8_t kCategory = 2;
inline constexpr std::uint8_t kEquipRequirement = 1;
inline constexpr std::uint32_t kEnterEvent = 0x9B28835C;
inline constexpr std::uint32_t kExitEvent = 0xCC908146;
inline constexpr std::uint8_t kDropCondition = 1;
} // namespace phi::detail::hat_descriptor
