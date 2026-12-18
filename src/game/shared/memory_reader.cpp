#include "game/shared/memory_reader.hpp"

#include <Windows.h>
#include <Psapi.h>
#include <limits>

namespace phi::detail {
namespace {
bool valid_request(uintptr_t address, void* destination, size_t size) {
  return address && destination && size && size <= std::numeric_limits<uintptr_t>::max() - address;
}

bool readable_protection(DWORD flags) {
  if (flags & (PAGE_GUARD | PAGE_NOACCESS)) {
    return false;
  }
  switch (flags & 0xFF) {
  case PAGE_READONLY:
  case PAGE_READWRITE:
  case PAGE_WRITECOPY:
  case PAGE_EXECUTE_READ:
  case PAGE_EXECUTE_READWRITE:
  case PAGE_EXECUTE_WRITECOPY:
    return true;
  default:
    return false;
  }
}

bool readable_region(uintptr_t address, size_t size) {
  MEMORY_BASIC_INFORMATION region{};
  if (
    !VirtualQuery(reinterpret_cast<const void*>(address), &region, sizeof(region)) ||
    region.State != MEM_COMMIT ||
    !readable_protection(region.Protect)
  ) {
    return false;
  }

  const auto base = reinterpret_cast<uintptr_t>(region.BaseAddress);

  return address >= base &&
    address - base <= region.RegionSize &&
    size <= region.RegionSize - (address - base);
}

bool readable(uintptr_t address, size_t size, UiPollStats* stats) {
  static const auto page_size = [] {
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    return static_cast<size_t>(info.dwPageSize);
  }();

  // Across a boundary we need proof that the whole request belongs to one region.
  if (size > page_size - address % page_size) {
    if (stats) {
      ++stats->boundary_queries;
    }
    return readable_region(address, size);
  }

  PSAPI_WORKING_SET_EX_INFORMATION page{};
  page.VirtualAddress = reinterpret_cast<void*>(address);
  if (!QueryWorkingSetEx(GetCurrentProcess(), &page, sizeof(page))) {
    return false;
  }
  if (page.VirtualAttributes.Valid) {
    return readable_protection(static_cast<DWORD>(page.VirtualAttributes.Win32Protection));
  }

  // An absent working-set entry can mean first touch, a guard, or an unmapped page.
  // Never bring it in by reading blindly.
  if (stats) {
    ++stats->cold_queries;
  }
  return readable_region(address, size);
}

bool copy_memory(uintptr_t address, void* destination, size_t size) {
  SIZE_T copied = 0;

  const auto succeeded = ReadProcessMemory(
    GetCurrentProcess(),
    reinterpret_cast<const void*>(address),
    destination,
    size,
    &copied
  );

  return succeeded && copied == size;
}

bool checked_read(uintptr_t address, void* destination, size_t size, UiPollStats* stats) {
  if (stats) {
    ++stats->reads;
  }
  if (!valid_request(address, destination, size) || !readable(address, size, stats)) {
    if (stats) {
      ++stats->rejected;
    }
    return false;
  }
  const bool copied = copy_memory(address, destination, size);
  if (!copied && stats) {
    ++stats->copy_failures;
  }
  return copied;
}
} // namespace

bool read_memory(uintptr_t address, void* destination, size_t size) noexcept {
  return checked_read(address, destination, size, nullptr);
}

bool UiMemoryReader::operator()(uintptr_t address, void* destination, size_t size) noexcept {
  return checked_read(address, destination, size, &stats_);
}

} // namespace phi::detail
