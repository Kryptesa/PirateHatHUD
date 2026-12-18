#include "game/shared/memory_reader.hpp"

#include <Windows.h>
#include <cstdint>
#include <limits>

#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c)) {                                                                                    \
      return __LINE__;                                                                             \
    }                                                                                              \
  } while (false)

int main() {
  SYSTEM_INFO system{};
  GetSystemInfo(&system);
  const auto page_size = static_cast<size_t>(system.dwPageSize);

  struct Allocation {
    void* memory;
    ~Allocation() {
      if (memory) {
        VirtualFree(memory, 0, MEM_RELEASE);
      }
    }
  } allocation{VirtualAlloc(nullptr, page_size * 3, MEM_RESERVE, PAGE_NOACCESS)};
  CHECK(allocation.memory);

  auto* bytes = static_cast<uint8_t*>(allocation.memory);
  CHECK(VirtualAlloc(bytes, page_size * 2, MEM_COMMIT, PAGE_READWRITE));

  bytes[0] = 0x31;
  bytes[page_size - 1] = 0x42;
  bytes[page_size] = 0x53;
  const auto address = reinterpret_cast<uintptr_t>(bytes);
  uint8_t result[2]{};
  CHECK(phi::detail::read_memory(address, result, 1) && result[0] == 0x31);
  CHECK(phi::detail::read_memory(address + page_size - 1, result, 2));
  CHECK(result[0] == 0x42 && result[1] == 0x53);
  CHECK(!phi::detail::read_memory(0, result, 1));
  CHECK(!phi::detail::read_memory(address, nullptr, 1));
  CHECK(!phi::detail::read_memory(address, result, 0));
  CHECK(!phi::detail::read_memory(std::numeric_limits<uintptr_t>::max(), result, 2));
  CHECK(!phi::detail::read_memory(address + page_size * 2, result, 1));

  phi::UiPollStats first{};
  phi::detail::UiMemoryReader first_poll(first);
  CHECK(first_poll(address, result, 1) && result[0] == 0x31);
  bytes[0] = 0x65;
  CHECK(first_poll(address, result, 1) && result[0] == 0x65);
  for (unsigned i = 0; i < 2000; ++i) {
    CHECK(first_poll(address, result, 1) && result[0] == 0x65);
  }
  CHECK(first.reads == 2002 && first.cold_queries == 0 && first.boundary_queries == 0);
  CHECK(first_poll(address + page_size - 1, result, 2));
  CHECK(first.boundary_queries == 1 && first.rejected == 0 && first.copy_failures == 0);
  CHECK(result[0] == 0x42 && result[1] == 0x53);
  CHECK(!first_poll(address, nullptr, 1));
  CHECK(!first_poll(address, result, 0));
  CHECK(!first_poll(std::numeric_limits<uintptr_t>::max(), result, 2));
  CHECK(!first_poll(address + page_size * 2 - 1, result, 2));

  DWORD previous = 0;
  CHECK(VirtualProtect(bytes + page_size, page_size, PAGE_READONLY, &previous));
  CHECK(phi::detail::read_memory(address + page_size, result, 1) && result[0] == 0x53);

  // Both pages are readable, but a read must stay inside the queried region.
  phi::UiPollStats next{};
  phi::detail::UiMemoryReader next_poll(next);
  CHECK(next_poll(address, result, 1));
  CHECK(next.reads == 1 && next.boundary_queries == 0);
  CHECK(!next_poll(address + page_size - 1, result, 2));
  CHECK(next_poll(address + page_size, result, 1) && result[0] == 0x53);
  CHECK(!phi::detail::read_memory(address + page_size - 1, result, 2));
  CHECK(VirtualProtect(bytes + page_size, page_size, PAGE_NOACCESS, &previous));
  // Detect protection changes within the same traversal before attempting the copy.
  CHECK(!next_poll(address + page_size, result, 1));
  CHECK(next.rejected == 2 && next.copy_failures == 0);
  CHECK(!phi::detail::read_memory(address + page_size, result, 1));
  CHECK(VirtualProtect(bytes + page_size, page_size, PAGE_READWRITE | PAGE_GUARD, &previous));
  CHECK(!next_poll(address + page_size, result, 1));
  CHECK(!phi::detail::read_memory(address + page_size, result, 1));

  // A rejected guard read must not consume the game's one-shot guard protection.
  MEMORY_BASIC_INFORMATION region{};
  CHECK(VirtualQuery(bytes + page_size, &region, sizeof(region)));
  CHECK(region.Protect & PAGE_GUARD);
  CHECK(VirtualProtect(bytes + page_size, page_size, PAGE_EXECUTE, &previous));
  CHECK(!next_poll(address + page_size, result, 1));
  CHECK(!phi::detail::read_memory(address + page_size, result, 1));
  CHECK(VirtualProtect(bytes + page_size, page_size, PAGE_EXECUTE_READ, &previous));
  CHECK(next_poll(address + page_size, result, 1) && result[0] == 0x53);
  CHECK(phi::detail::read_memory(address + page_size, result, 1) && result[0] == 0x53);

  // Each page must still be checked in descending order and after decommit.
  phi::UiPollStats descending{};
  phi::detail::UiMemoryReader reverse(descending);
  CHECK(VirtualProtect(bytes + page_size, page_size, PAGE_READWRITE, &previous));
  CHECK(reverse(address + page_size, result, 1));
  CHECK(reverse(address, result, 1));
  CHECK(descending.reads == 2 && descending.boundary_queries == 0);
  CHECK(VirtualFree(bytes, page_size * 2, MEM_DECOMMIT));
  CHECK(!reverse(address, result, 1) && descending.rejected == 1);

  // A committed page that has never been touched must still be readable.
  Allocation fragmented{VirtualAlloc(nullptr, page_size * 66, MEM_RESERVE, PAGE_NOACCESS)};
  CHECK(fragmented.memory);
  auto* base = static_cast<uint8_t*>(fragmented.memory);
  phi::UiPollStats many{};
  phi::detail::UiMemoryReader scan(many);
  for (unsigned i = 0; i < 33; ++i) {
    auto* page = base + 2 * i * page_size;
    CHECK(VirtualAlloc(page, page_size, MEM_COMMIT, PAGE_READWRITE));
    CHECK(scan(reinterpret_cast<uintptr_t>(page), result, 1));
  }
  CHECK(scan(reinterpret_cast<uintptr_t>(base), result, 1));
  CHECK(many.reads == 34 && many.rejected == 0 && many.copy_failures == 0);
}
