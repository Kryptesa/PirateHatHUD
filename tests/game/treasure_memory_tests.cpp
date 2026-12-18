#include "game/treasure/memory.hpp"
#include "game/treasure/patterns.hpp"

#include <cstring>
#include <array>
#include <initializer_list>
#include <limits>

#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c)) {                                                                                    \
      return __LINE__;                                                                             \
    }                                                                                              \
  } while (false)

int main() {
  using namespace phi;
  const auto original = detail::treasure_descriptor_layout(0x6AF5D198, 0x144E9000);
  const auto moved = detail::treasure_descriptor_layout(0x6AED2E85, 0x13CC4000);
  const auto current = detail::treasure_descriptor_layout(0x6B07E5E9, 0x13D05000);
  const auto hotfix = detail::treasure_descriptor_layout(0x6B0D18E9, 0x142F3000);
  const auto patch207 = detail::treasure_descriptor_layout(0x6B196C20, 0x13BA7000);
  const auto build_4090 = detail::treasure_descriptor_layout(0x6B2386B5, 0x13C1F000);
  CHECK(original.stack_offset == 0x1F0 && original.command == 0xC0);
  CHECK(moved.stack_offset == 0x200 && moved.command == 0xC0);
  CHECK(current.stack_offset == 0x200 && current.command == 0xC1);
  CHECK(hotfix.stack_offset == 0x200 && hotfix.command == 0xC1);
  CHECK(patch207.stack_offset == 0x200 && patch207.command == 0xBF);
  CHECK(build_4090.stack_offset == 0x200 && build_4090.command == 0xBF);
  const auto unmatched = detail::treasure_descriptor_layout(0x6B07E5E9, 0x13D05001);
  CHECK(unmatched.stack_offset == 0x1F0 && unmatched.command == 0xC0);
  CHECK(detail::treasure_descriptor_layout(0, 0).stack_offset == 0x1F0);
  CHECK(detail::treasure_descriptor_layout(0x6AED2E85, 0x13CC4001).stack_offset == 0x1F0);
  CHECK(detail::treasure_descriptor_layout(0x6AED2E84, 0x13CC4000).stack_offset == 0x1F0);
  CHECK(detail::treasure_descriptor_layout(0x6B0D18E9, 0x142F3001).stack_offset == 0x1F0);
  CHECK(detail::treasure_descriptor_layout(0x6B0D18E8, 0x142F3000).stack_offset == 0x1F0);
  CHECK(detail::treasure_descriptor_layout(0x6B196C20, 0x13BA7001).stack_offset == 0x1F0);
  CHECK(detail::treasure_descriptor_layout(0x6B196C21, 0x13BA7000).stack_offset == 0x1F0);
  CHECK(detail::treasure_descriptor_layout(0x6B2386B5, 0x13C1F001).stack_offset == 0x1F0);
  CHECK(detail::treasure_descriptor_layout(0x6B2386B4, 0x13C1F000).command == 0xC0);
  std::array<std::uint8_t, 0x80> descriptor{};
  auto write_descriptor = [&](std::size_t offset, auto value) {
    std::memcpy(descriptor.data() + offset, &value, sizeof(value));
  };
  // Descriptor fields from the runtime hat-range investigation.
  write_descriptor(0x40, std::uint32_t{0x52029BCF});
  descriptor[0x4C] = 0xC0;
  descriptor[0x4E] = 2;
  descriptor[0x58] = 1;
  write_descriptor(0x74, std::uint32_t{0x9B28835C});
  write_descriptor(0x78, std::uint32_t{0xCC908146});
  descriptor[0x7C] = 1;
  std::array<std::uint8_t, 0x210> frame{};
  const auto frame_address = reinterpret_cast<std::uintptr_t>(frame.data());
  auto source = reinterpret_cast<std::uintptr_t>(descriptor.data());
  // Replay a command renumbering without adding a build or widening the filter.
  constexpr detail::TreasureDescriptorLayout renumbered{0x200, 0x42};
  for (const auto layout : {original, moved, current, hotfix, patch207, build_4090, renumbered}) {
    frame.fill(0);
    descriptor[0x4C] = layout.command;
    std::memcpy(frame.data() + layout.stack_offset, &source, sizeof(source));
    CHECK(detail::is_hat_treasure_source(frame_address, layout));
    if (layout.command == renumbered.command) {
      CHECK(!detail::is_hat_treasure_source(frame_address, build_4090));
    }
    const auto other_stack = layout.stack_offset == 0x200 ? original : moved;
    CHECK(!detail::is_hat_treasure_source(frame_address, other_stack));

    // A non-hat finder shares both event hashes and the equip condition, but
    // uses drop condition 2. It must not become the source of icon/sound events.
    const auto stale_hat = descriptor;
    const auto stale_address = reinterpret_cast<std::uintptr_t>(stale_hat.data());
    descriptor[0x7C] = 2;
    CHECK(!detail::is_hat_treasure_source(frame_address, layout));

    // The alternate slot can retain a valid hat while the active finder is unrelated.
    // A unique match across both slots would still give a false positive.
    const detail::TreasureDescriptorLayout stale_layout{other_stack.stack_offset, layout.command};
    std::memcpy(frame.data() + stale_layout.stack_offset, &stale_address, sizeof(stale_address));
    CHECK(detail::is_hat_treasure_source(frame_address, stale_layout));
    CHECK(!detail::is_hat_treasure_source(frame_address, layout));
    std::memset(frame.data() + stale_layout.stack_offset, 0, sizeof(stale_address));
    descriptor[0x7C] = 1;
    for (const auto field : {0x40u, 0x4Cu, 0x4Eu, 0x58u, 0x74u, 0x78u}) {
      descriptor[field] ^= 1;
      CHECK(!detail::is_hat_treasure_source(frame_address, layout));
      descriptor[field] ^= 1;
    }
    CHECK(detail::is_hat_treasure_source(frame_address, layout));
  }
  CHECK(!detail::is_hat_treasure_source(frame_address, moved));
  CHECK(!detail::is_hat_treasure_source(0, current));
  CHECK(!detail::is_hat_treasure_source(frame_address, {}));
  CHECK(!detail::is_hat_treasure_source(UINTPTR_MAX, current));
  CHECK(!detail::is_hat_treasure_source(1, current));
  for (const auto invalid : {std::uintptr_t{0}, std::uintptr_t{1}, UINTPTR_MAX}) {
    std::memcpy(frame.data() + 0x200, &invalid, sizeof(invalid));
    CHECK(!detail::is_hat_treasure_source(frame_address, current));
  }

  constexpr std::uintptr_t base = 0x100000;
  std::uint32_t counter = 0;
  bool available = true;
  bool partial_failure = false;
  unsigned reads = 0;
  detail::MemoryReader read = [&](std::uintptr_t address, void* destination, std::size_t size) {
    ++reads;

    if (!available || address != base + patterns::kStateOffset || size != sizeof(counter)) {
      return false;
    }

    std::memcpy(destination, &counter, sizeof(counter));
    return !partial_failure;
  };

  CHECK(detail::sample_treasure_state(base, read) == TreasureState::inactive);
  counter = 1;
  CHECK(detail::sample_treasure_state(base, read) == TreasureState::active);
  counter = (std::numeric_limits<std::uint32_t>::max)();
  CHECK(detail::sample_treasure_state(base, read) == TreasureState::active);

  available = false;
  CHECK(detail::sample_treasure_state(base, read) == TreasureState::unknown);
  available = true;
  partial_failure = true;
  CHECK(detail::sample_treasure_state(base, read) == TreasureState::unknown);
  partial_failure = false;
  counter = 0;
  CHECK(detail::sample_treasure_state(base, read) == TreasureState::inactive);
  CHECK(detail::sample_treasure_state(base + 0x100, read) == TreasureState::unknown);

  const auto before_invalid = reads;
  CHECK(detail::sample_treasure_state(0, read) == TreasureState::unknown);
  CHECK(detail::sample_treasure_state(UINTPTR_MAX, read) == TreasureState::unknown);
  CHECK(
    detail::sample_treasure_state(
      UINTPTR_MAX - patterns::kStateOffset - sizeof(counter) + 1,
      read
    ) == TreasureState::unknown
  );
  CHECK(reads == before_invalid);
  CHECK(detail::sample_treasure_state(base, {}) == TreasureState::unknown);

  return 0;
}
