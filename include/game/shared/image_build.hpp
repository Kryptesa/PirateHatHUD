#pragma once

#include <cstdint>

namespace phi::detail {
constexpr bool is_exe_1_0_0_3576(uint32_t timestamp, uint32_t image_size) {
  return timestamp == 0x6AED2E85 && image_size == 0x13CC4000;
}

constexpr bool is_exe_1_0_0_3840(uint32_t timestamp, uint32_t image_size) {
  return timestamp == 0x6B07E5E9 && image_size == 0x13D05000;
}

constexpr bool is_exe_1_0_0_3850(uint32_t timestamp, uint32_t image_size) {
  return timestamp == 0x6B0D18E9 && image_size == 0x142F3000;
}

constexpr bool is_exe_1_0_0_3999(uint32_t timestamp, uint32_t image_size) {
  return timestamp == 0x6B196C20 && image_size == 0x13BA7000;
}

constexpr bool is_exe_1_0_0_4090(uint32_t timestamp, uint32_t image_size) {
  return timestamp == 0x6B2386B5 && image_size == 0x13C1F000;
}

inline constexpr uint8_t kExe3999HatFinderCommand = 0xBF;
inline constexpr uint8_t kExe4090HatFinderCommand = 0xBF;
} // namespace phi::detail
