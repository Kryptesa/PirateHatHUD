#include "game/minimap/memory.hpp"
#include "game/minimap_observer.hpp"
#include "game/menu/memory.hpp"
#include "game/menu_observer.hpp"
#include "game/shared/ui_poll.hpp"
#include <iostream>
#include <array>
#include <cstring>
#include <limits>
#include <map>
#include <vector>
#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c)) {                                                                                    \
      return __LINE__;                                                                             \
    }                                                                                              \
  } while (false)

int test_layout(phi::detail::UiLayout layout, uintptr_t name_offset) {
  using namespace phi;
  constexpr uintptr_t module = 0x140000000;
  const bool expanded = layout == detail::UiLayout::expanded;
  const uintptr_t root_offset = expanded ? 0x28 : 0x10;
  const uintptr_t definition_shift = expanded ? 8 : 0;
  const uintptr_t canvas_offset = expanded ? 0x410 : 0x3F0;
  std::map<uintptr_t, std::vector<uint8_t>> memory;
  auto put = [&](uintptr_t address, const auto& value) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&value);
    memory[address] = {bytes, bytes + sizeof(value)};
  };
  auto ptr = [&](uintptr_t address, uintptr_t value) { put(address, value); };
  auto text = [&](uintptr_t address, const char* value) {
    for (size_t i = 0; i <= std::strlen(value); ++i) {
      put(address + i, value[i]);
    }
  };
  uintptr_t failed = 0;
  size_t reads = 0;
  auto read = [&](uintptr_t address, void* out, size_t size) {
    ++reads;
    const auto it = memory.find(address);
    if (address == failed || it == memory.end() || it->second.size() < size) {
      return false;
    }
    std::memcpy(out, it->second.data(), size);
    return true;
  };
  detail::UiIdentityCache location;
  location.root_slot = module + 0x6C8CC00;
  uintptr_t owner = 0x100000;
  ptr(location.root_slot, owner);
  for (auto offset : {0x30u, 0x18u, 0x88u, 0x78u, 0u}) {
    ptr(owner + offset, owner + 0x10000);
    owner += 0x10000;
  }
  ptr(owner + 0x30EB8, 0x200000);
  put(owner + 0x30EC0, uint32_t{1});
  ptr(0x200000, 0x300000);
  ptr(0x3000A0, 0x400000);
  ptr(0x400000 + root_offset, 0x500000);
  ptr(0x500118, 0x600000);
  ptr(0x600000, 0x700000);
  ptr(0x6FFFF8, module + 0x1000);
  std::array<uint32_t, 6> col{1, 0, 0, 0x2000, 0, 0x1000};
  put(module + 0x1000, col);
  const char root_type[] = ".?AVUIGamePlayControlRootMiniMap@uiCommonScript@pa@@";
  put(module + 0x2010, root_type);

  constexpr uintptr_t canvas = 0x800000, first = 0x900000;
  constexpr uintptr_t body = first + 7 * 0x1000, view = first + 8 * 0x1000;
  ptr(0x500120, view);
  ptr(0x600008, body);
  ptr(0x600000 + canvas_offset, canvas);
  ptr(canvas + 8, first);
  ptr(first + 0xD8 + definition_shift, canvas);
  ptr(first + name_offset, 0xD00000);
  text(0xD00000, "MinimapCanvas");
  ptr(body + name_offset, 0xD01000);
  text(0xD01000, "MinimapHudBody");
  ptr(view + name_offset, 0xD02000);
  text(0xD02000, "MinimapView");
  for (size_t i = 0; i < 9; ++i) {
    const auto definition = first + i * 0x1000;
    const auto properties = 0xB00000 + i * 0x1000;
    put(definition + 0xB0 + definition_shift, uint8_t{0xD0});
    put(definition + 0x97, uint8_t{0x59});
    ptr(definition + 0xC0 + definition_shift, properties);
    put(properties + 0x40, 1.0f);
    if (i < 8) {
      ptr(definition + 0x38, definition + 0x1000);
    }
  }
  auto sample = [&] { return detail::sample_minimap(module, read, &location, layout); };
  CHECK(sample() == MinimapState::visible);
  const auto wrong_layout = expanded ? detail::UiLayout::original : detail::UiLayout::expanded;
  CHECK(detail::sample_minimap(module, read, &location, wrong_layout) == MinimapState::unknown);
  // Replay the same memory through separate and shared paths. Keep mutations
  // local so the original canvas and ancestor regression cases run unchanged.
  {
    using namespace std::chrono_literals;
    const auto original = memory;
    const auto other_offset = expanded ? 0x10 : 0x28;
    constexpr uint32_t count = 146;
    put(owner + 0x30EC0, count);
    memory[module + 0x2010].resize(96);
    const auto script = [&](uintptr_t vtable, uint32_t rva, const char* name) {
      ptr(vtable - 8, module + rva);
      put(module + rva, std::array<uint32_t, 6>{1, 0, 0, rva + 0x100, 0, rva});
      std::array<char, 96> bytes{};
      std::memcpy(bytes.data(), name, std::strlen(name) + 1);
      put(module + rva + 0x110, bytes);
    };
    script(0x710000, 0x3000, detail::kMenuScript);
    script(0x720000, 0x4000, "Other");
    for (uint32_t i = 0; i < count; ++i) {
      const auto offset = i * 0x400u;
      ptr(0x200000 + i * 8, 0x300000 + offset);
      ptr(0x3000A0 + offset, 0x400000 + offset);
      ptr(0x400000 + offset + root_offset, 0x500000 + offset);
      ptr(0x400000 + offset + other_offset, 0);
      ptr(0x500118 + offset, 0x600000 + offset);
      ptr(0x600000 + offset, i == 0 ? 0x700000 : i == 1 ? 0x710000 : 0x720000);
    }
    constexpr uintptr_t menu_root = 0x500400;
    detail::UiIdentityCache map_cache, menu_cache;
    map_cache.root_slot = menu_cache.root_slot = location.root_slot;
    map_cache.immutable_ranges = menu_cache.immutable_ranges = {
      {0x6FFFF8, 0x20010},
      {module + 0x1000, 0x4000},
    };
    detail::UiLayoutSelection map_selection, menu_selection;
    auto time = detail::UiLayoutSelection::Clock::time_point{};
    UiPollStats stats;
    auto pair = [&](const detail::MemoryReader& reader) {
      stats = {};
      return detail::sample_ui_pair(
        {module, map_cache, map_selection},
        {module, menu_cache, menu_selection},
        time,
        reader,
        stats
      );
    };
    auto shared = pair(read);
    CHECK(shared.minimap == MinimapState::visible && shared.menu_root == menu_root);
    CHECK(stats.walks == 2 && stats.shared_walks == 2);
    CHECK(map_selection.layout() == layout && menu_selection.layout() == layout);

    reads = 0;
    const auto single_map = detail::sample_minimap(module, read, &map_cache, layout);
    const auto single_menu = detail::find_menu_root(module, read, &menu_cache, layout);
    const auto independent_reads = reads;
    reads = 0;
    shared = pair(read);
    CHECK(shared.minimap == single_map && shared.menu_root == single_menu);
    CHECK(stats.walks == 1 && stats.shared_walks == 1 && stats.entries == count);
    CHECK(independent_reads == reads + 5 * count);
    std::cout << "146 entries: separate=" << independent_reads << ", paired=" << reads << '\n';

    // A readable null is an empty slot. Read failures in a private canvas field
    // must not discard the independently resolved menu.
    ptr(0x200010, 0);
    shared = pair(read);
    CHECK(shared.minimap == single_map && shared.menu_root == single_menu);
    ptr(0x200010, 0x300800);
    failed = body + 0x97;
    shared = pair(read);
    CHECK(shared.minimap == MinimapState::unknown && shared.menu_root == single_menu);
    failed = 0;
    time += 100ms;

    // Reordering and a changed ancestor must both be observed on the very next turn.
    std::swap(memory[0x200000], memory[0x200008]);
    put(body + 0x97, uint8_t{0x79});
    shared = pair(read);
    CHECK(shared.minimap == MinimapState::hidden && shared.menu_root == menu_root);
    put(body + 0x97, uint8_t{0x59});

    // Reuse a live script address, changing only its vtable. Ambiguity is per type.
    ptr(0x600800, 0x710000);
    shared = pair(read);
    CHECK(shared.menu_root == 0 && shared.minimap == MinimapState::visible);
    CHECK(!menu_selection.layout() && map_selection.layout() == layout);
    ptr(0x600800, 0x700000);
    time += 100ms;
    shared = pair(read);
    CHECK(shared.minimap == MinimapState::unknown && shared.menu_root == menu_root);
    CHECK(stats.walks == 2);
    ptr(0x600800, 0x720000);

    // Independent layout recovery must not traverse either layout twice.
    ptr(0x400400 + root_offset, 0);
    ptr(0x400400 + other_offset, menu_root);
    time += 100ms;
    shared = pair(read);
    CHECK(shared.minimap == MinimapState::visible && shared.menu_root == menu_root);
    CHECK(map_selection.layout() == layout && menu_selection.layout() == wrong_layout);
    CHECK(stats.walks == 2 && stats.shared_walks == 2);
    shared = pair(read);
    CHECK(stats.walks == 2 && stats.shared_walks == 0 && shared.minimap_only_walks == 1);
    ptr(0x400400 + root_offset, menu_root);
    ptr(0x400400 + other_offset, 0);
    time += 100ms;
    shared = pair(read);
    CHECK(shared.minimap == single_map && shared.menu_root == single_menu);
    CHECK(stats.walks == 2 && stats.shared_walks == 1);

    // A failed shared path after both matches invalidates the entire layout.
    failed = 0x500918;
    shared = pair(read);
    CHECK(shared.minimap == MinimapState::unknown && shared.menu_root == 0);
    failed = 0;

    // Change the header after both roots have already been read.
    for (const auto address : {owner + 0x30EB8, owner + 0x30EC0, owner - 0x10000}) {
      time += 100ms;
      shared = pair(read);
      CHECK(shared.minimap == single_map && shared.menu_root == single_menu);
      unsigned seen = 0;
      shared = pair([&](uintptr_t at, void* out, size_t size) {
        if (!read(at, out, size)) {
          return false;
        }
        if (at == address && ++seen == 2) {
          static_cast<uint8_t*>(out)[0] ^= 1;
        }
        return true;
      });
      CHECK(seen == 2);
      CHECK(shared.minimap == MinimapState::unknown && shared.menu_root == 0);
      CHECK(!map_selection.layout() && !menu_selection.layout());
      reads = 0;
      shared = pair(read);
      CHECK(!reads && !stats.walks);
    }
    // The same root and immutable locator can point at a writable type name.
    // Switching the name after warmup must not admit a stale menu.
    map_cache.types.clear();
    menu_cache.types.clear();
    map_cache.immutable_ranges = menu_cache.immutable_ranges = {
      {0x6FFFF8, 0x20010},
      {module + 0x1000, 0x2100},
    };
    time += 100ms;
    shared = pair(read);
    CHECK(shared.menu_root == single_menu && shared.minimap == single_map);
    memory[module + 0x3110][0] ^= 1;
    shared = pair(read);
    CHECK(shared.menu_root == 0 && shared.minimap == single_map);

    memory = original;
  }

  if (expanded) {
    const uintptr_t other_name_offset = name_offset == 0x100 ? 0x108 : 0x100;
    ptr(view + other_name_offset, 0xD02000);
    CHECK(sample() == MinimapState::unknown);
    memory.erase(view + other_name_offset);
    memory.erase(body + name_offset);
    ptr(body + other_name_offset, 0xD01000);
    CHECK(sample() == MinimapState::unknown);
    memory.erase(body + other_name_offset);
    ptr(body + name_offset, 0xD01000);
  }

  detail::UiLayoutSelection selection;
  using namespace std::chrono_literals;
  auto now = detail::UiLayoutSelection::Clock::time_point{};
  const auto resolve = [&] {
    return selection.sample(now, MinimapState::unknown, [&](detail::UiLayout candidate) {
      return detail::sample_minimap(module, read, &location, candidate);
    });
  };
  put(location.root_slot, uintptr_t{0});
  CHECK(resolve() == MinimapState::unknown);
  CHECK(!selection.layout());
  ptr(location.root_slot, 0x100000);
  reads = 0;
  CHECK(resolve() == MinimapState::unknown);
  CHECK(reads == 0); // A loading screen does not force both traversals every poll.
  now += 100ms;
  put(first + 0xB0 + definition_shift, uint8_t{0x50});
  CHECK(resolve() == MinimapState::hidden);
  CHECK(selection.layout() == layout);
  put(first + 0xB0 + definition_shift, uint8_t{0xD0});
  CHECK(resolve() == MinimapState::visible);
  put(location.root_slot, uintptr_t{0});
  CHECK(resolve() == MinimapState::unknown);
  CHECK(!selection.layout());
  ptr(location.root_slot, 0x100000);
  now += 100ms;
  CHECK(resolve() == MinimapState::visible);
  CHECK(selection.layout() == layout);

  // Every sampled link and field is required, even when a previous ancestor is hidden.
  for (const auto& [address, bytes] : memory) {
    failed = address;
    CHECK(sample() == MinimapState::unknown);
  }
  failed = 0;
  for (size_t i = 0; i < 9; ++i) {
    const auto definition = first + i * 0x1000;
    const auto properties = 0xB00000 + i * 0x1000;
    // Setting: cleared draw bit. Menu/cutscene: rejected display mode despite positive opacity.
    for (auto flags : {0x50u, 0x90u, 0xF0u, 0x40u}) {
      put(definition + 0xB0 + definition_shift, static_cast<uint8_t>(flags));
      CHECK(sample() == MinimapState::hidden);
    }
    put(definition + 0xB0 + definition_shift, uint8_t{0xD0});
    put(definition + 0x97, uint8_t{0x79});
    CHECK(sample() == MinimapState::hidden);
    put(definition + 0x97, uint8_t{0x59});
    put(properties + 0x40, 0.0f);
    CHECK(sample() == MinimapState::hidden);
    for (float opacity : {0.0885f, 0.5f, 1.0f}) {
      put(properties + 0x40, opacity);
      CHECK(sample() == MinimapState::visible);
    }
    for (float opacity : {
           -0.1f,
           1.1f,
           std::numeric_limits<float>::infinity(),
           std::numeric_limits<float>::quiet_NaN(),
         }) {
      put(properties + 0x40, opacity);
      CHECK(sample() == MinimapState::unknown);
    }
    put(properties + 0x40, 1.0f);
  }
  put(first + 0xB0 + definition_shift, uint8_t{0x50});
  failed = view + 0xC0 + definition_shift;
  CHECK(sample() == MinimapState::unknown);
  failed = 0;
  put(first + 0xB0 + definition_shift, uint8_t{0xD0});

  ptr(first + 0x38, first);
  CHECK(sample() == MinimapState::unknown);
  ptr(first + 0x38, 0);
  CHECK(sample() == MinimapState::unknown);
  ptr(first + 0x38, view); // An unrelated view cannot bypass the owning script body.
  CHECK(sample() == MinimapState::unknown);
  ptr(first + 0x38, first + 0x1000);
  ptr(first + 0xD8 + definition_shift, canvas + 0x100);
  CHECK(sample() == MinimapState::unknown);
  ptr(first + 0xD8 + definition_shift, canvas);
  text(0xD00000, "MinimapCanvasExtra");
  CHECK(sample() == MinimapState::unknown);
  text(0xD00000, "MinimapCanvas");
  ptr(first + 0xC0 + definition_shift, 0);
  CHECK(sample() == MinimapState::unknown);
  ptr(first + 0xC0 + definition_shift, 0xB00000);
  ptr(canvas + 8, UINTPTR_MAX - 4);
  CHECK(sample() == MinimapState::unknown);
  ptr(canvas + 8, first);

  // Outer order and replaced render roots do not change identity resolution.
  put(owner + 0x30EC0, uint32_t{2});
  ptr(0x200000, 0);
  ptr(0x200008, 0x300000);
  CHECK(sample() == MinimapState::visible);
  ptr(0x200000, 0x300000);
  CHECK(sample() == MinimapState::unknown);
  ptr(0x200000, 0);
  auto wrong_type = std::array<char, sizeof(root_type)>{};
  std::memcpy(wrong_type.data(), ".?AVUIGamePlayControlRootStatusGauge", 34);
  put(module + 0x2010, wrong_type);
  CHECK(sample() == MinimapState::unknown);
  put(module + 0x2010, root_type);
  ptr(0x400000 + root_offset, 0x520000);
  ptr(0x520118, 0x600000);
  ptr(0x520120, view);
  CHECK(sample() == MinimapState::visible);

  // A replacement canvas/definition/properties is read immediately without a heap cache.
  ptr(0x600000 + canvas_offset, 0x810000);
  ptr(0x810008, 0xA00000);
  ptr(0xA000D8 + definition_shift, 0x810000);
  ptr(0xA00000 + name_offset, 0xD00000);
  ptr(0xA00038, first + 0x1000);
  ptr(0xA000C0 + definition_shift, 0xC00000);
  put(0xA000B0 + definition_shift, uint8_t{0xD0});
  put(0xA00097, uint8_t{0x59});
  put(0xC00040, 0.0f);
  CHECK(sample() == MinimapState::hidden);
  put(0xC00040, 1.0f);
  CHECK(sample() == MinimapState::visible);
  ptr(0x600000 + canvas_offset, canvas);

  // Long/cyclic parent structures have a strict read budget.
  ptr(first + 0x38, 0xE00000);
  for (size_t i = 0; i < 24; ++i) {
    const auto node = 0xE00000 + i * 0x1000;
    ptr(node + 0x38, node + 0x1000);
    ptr(node + 0xC0 + definition_shift, 0xB00000);
    put(node + 0xB0 + definition_shift, uint8_t{0xD0});
    put(node + 0x97, uint8_t{0x59});
  }
  reads = 0;
  CHECK(sample() == MinimapState::unknown);
  CHECK(reads < 200);
  ptr(first + 0x38, first + 0x1000);
  CHECK(sample() == MinimapState::visible);
  ptr(0x600000 + canvas_offset, 0);
  CHECK(sample() == MinimapState::unknown);
  CHECK(detail::sample_minimap(0, read, &location, layout) == MinimapState::unknown);
  CHECK(detail::sample_minimap(module, read, nullptr, layout) == MinimapState::unknown);
  return 0;
}

int main() {
  using namespace phi;
  using phi::detail::UiLayout;
  const auto ui_root = resolve_ui_root();
  CHECK(!ui_root.available()); // The standalone process has no game image.
  MinimapObserver observer;
  CHECK(observer.state() == MinimapState::unknown);
  unsigned changes = 0;
  auto subscription = observer.subscribe([&](const auto&) { ++changes; });
  CHECK(!observer.start(ui_root));
  MenuObserver menu;
  const auto pair = poll_ui(observer, menu);
  CHECK(!pair.stats.walks && !pair.menu.captured && menu.state() == MenuState::unknown);
  observer.poll();
  CHECK(observer.state() == MinimapState::unknown);
  CHECK(changes == 0);
  observer.stop();
  observer.stop();
  observer.poll();
  CHECK(!observer.start(UiRootLocation{}));
  CHECK(changes == 0);

  if (const auto result = test_layout(UiLayout::original, 0xF8)) {
    return result;
  }
  if (const auto result = test_layout(UiLayout::expanded, 0x108)) {
    return result;
  }
  return test_layout(UiLayout::expanded, 0x100);
}
