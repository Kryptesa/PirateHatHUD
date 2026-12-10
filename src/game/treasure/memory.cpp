#include "game/treasure/memory.hpp"
#include "game/treasure/patterns.hpp"
#include "game/shared/hat_descriptor.hpp"
#include "game/shared/image_build.hpp"
#include <windows.h>

namespace phi::detail {

TreasureDescriptorLayout
treasure_descriptor_layout(std::uint32_t timestamp, std::uint32_t image_size) {
  if (is_exe_1_0_0_3999(timestamp, image_size)) {
    return {0x200, kExe3999HatFinderCommand};
  }
  if (is_exe_1_0_0_3840(timestamp, image_size) || is_exe_1_0_0_3850(timestamp, image_size)) {
    return {0x200, 0xC1};
  }
  if (is_exe_1_0_0_3576(timestamp, image_size)) {
    return {0x200, 0xC0};
  }
  return {0x1F0, 0xC0};
}

bool is_hat_treasure_source(std::uintptr_t frame, TreasureDescriptorLayout layout) noexcept {
  if (
    !frame ||
    !layout.stack_offset ||
    frame > UINTPTR_MAX - layout.stack_offset - sizeof(std::uintptr_t)
  ) {
    return false;
  }

  // Use the saved descriptor argument: the register holding it can be clobbered
  // by event dispatch before the enter instruction executes.
  __try {
    const auto descriptor =
      *reinterpret_cast<volatile const std::uintptr_t*>(frame + layout.stack_offset);
    if (!descriptor || descriptor > UINTPTR_MAX - 0x80) {
      return false;
    }
    return *reinterpret_cast<volatile const std::uint32_t*>(
             descriptor + hat_descriptor::kEquipConditionOffset
           ) == hat_descriptor::kEquipCondition &&
      *reinterpret_cast<volatile const std::uint8_t*>(
        descriptor + hat_descriptor::kCommandOffset
      ) == layout.command &&
      *reinterpret_cast<volatile const std::uint8_t*>(
        descriptor + hat_descriptor::kCategoryOffset
      ) == hat_descriptor::kCategory &&
      *reinterpret_cast<volatile const std::uint8_t*>(
        descriptor + hat_descriptor::kEquipRequirementOffset
      ) == hat_descriptor::kEquipRequirement &&
      *reinterpret_cast<volatile const std::uint32_t*>(
        descriptor + hat_descriptor::kEnterEventOffset
      ) == hat_descriptor::kEnterEvent &&
      *reinterpret_cast<volatile const std::uint32_t*>(
        descriptor + hat_descriptor::kExitEventOffset
      ) == hat_descriptor::kExitEvent &&
      *reinterpret_cast<volatile const std::uint8_t*>(
        descriptor + hat_descriptor::kDropConditionOffset
      ) == hat_descriptor::kDropCondition;
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    return false;
  }
}

TreasureState sample_treasure_state(std::uintptr_t base, const MemoryReader& read) {
  if (!base || base > UINTPTR_MAX - patterns::kStateOffset - sizeof(std::uint32_t)) {
    return TreasureState::unknown;
  }

  std::uint32_t counter = 0;

  if (!read_field(read, base, patterns::kStateOffset, counter)) {
    return TreasureState::unknown;
  }

  return counter > 0 ? TreasureState::active : TreasureState::inactive;
}

} // namespace phi::detail
