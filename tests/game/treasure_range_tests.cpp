#include "game/range/memory.hpp"
#include "game/range/scan.hpp"
#include <Windows.h>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <string_view>
#include <vector>

#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c)) {                                                                                    \
      return __LINE__;                                                                             \
    }                                                                                              \
  } while (false)

namespace {
constexpr uint16_t kFixtureChartIndex = 6;
constexpr uintptr_t kFixtureGimmickEntry = 0x210000 + kFixtureChartIndex * 0x30;

struct Fixture {
  phi::detail::RangeLocation location{0x100100, 0x100000, 0x10000, 0x101000};
  std::map<uintptr_t, uint8_t> memory;
  unsigned writes = 0;
  bool reject_write = false;

  void put_bytes(uintptr_t address, const void* value, size_t size) {
    const auto* bytes = static_cast<const uint8_t*>(value);
    for (size_t i = 0; i < size; ++i) {
      memory[address + i] = bytes[i];
    }
  }
  template <typename T> void put(uintptr_t address, const T& value) {
    put_bytes(address, &value, sizeof(value));
  }
  bool read(uintptr_t address, void* destination, size_t size) const {
    auto* bytes = static_cast<uint8_t*>(destination);
    for (size_t i = 0; i < size; ++i) {
      const auto it = memory.find(address + i);
      if (it == memory.end()) {
        return false;
      }
      bytes[i] = it->second;
    }
    return true;
  }
  auto reader() {
    return [this](auto address, auto destination, auto size) {
      return read(address, destination, size);
    };
  }
  auto exchange() {
    return [this](uintptr_t address, float expected, float desired) {
      float current = 0;
      if (reject_write || !read(address, &current, sizeof(current)) || current != expected) {
        return false;
      }
      put(address, desired);
      ++writes;
      return true;
    };
  }
  float radius(uintptr_t object = 0x500000) const {
    float value = 0;
    read(object + 0x70, &value, sizeof(value));
    return value;
  }
  void type(uintptr_t vtable, uintptr_t locator, uintptr_t descriptor, const char* name) {
    put(vtable - 8, locator);
    put(
      locator,
      std::array<uint32_t, 6>{
        1,
        0,
        0,
        static_cast<uint32_t>(descriptor - location.image_base),
        0,
        static_cast<uint32_t>(locator - location.image_base)
      }
    );
    put_bytes(descriptor + 16, name, std::strlen(name) + 1);
  }
  void descriptor(uintptr_t object, uintptr_t keys, float radius, bool hat) {
    put(object, location.data_vtable);
    put(object + 0x40, hat ? uint32_t{0x52029BCF} : uint32_t{0});
    put(object + 0x4C, uint8_t{0xC0});
    put(object + 0x4E, uint8_t{2});
    put(object + 0x58, uint8_t{1});
    put(object + 0x60, keys);
    put(object + 0x68, uint32_t{2});
    put(object + 0x6C, uint32_t{2});
    put(object + 0x70, radius);
    put(object + 0x74, uint32_t{0x9B28835C});
    put(object + 0x78, uint32_t{0xCC908146});
    put(object + 0x7C, static_cast<uint8_t>(hat ? 1 : 2));
    put(keys, hat ? std::array<uint32_t, 2>{18, 19} : std::array<uint32_t, 2>{16, 17});
  }
  Fixture() {
    type(0x101000, 0x102000, 0x103000, ".?AVGimmickEventHandlerData_SearchNearLevelGimmick@pa@@");
    type(
      0x104000,
      0x105000,
      0x106000,
      ".?AV?$CompressedObjectMemoryPool@VGimmickEventHandlerData_SearchNearLevelGimmick@pa@@"
      "W4GimmickChartObjectType@2@@pa@@"
    );
    put(location.pool_slot, uintptr_t{0x400000});
    put(0x400000, uintptr_t{0x104000});
    put(0x400008, uint32_t{2});
    put(0x40000C, uint32_t{2});
    put(0x400010, uintptr_t{0x410000});
    put(0x400018, uint32_t{1});
    put(0x400054, uint32_t{2});
    put(0x410000, uintptr_t{0x500000});
    descriptor(0x500000, 0x600000, 15, true);
    descriptor(0x500080, 0x600100, 5, false);
  }

  void use_chart() {
    location.pool_slot = 0;
    location.chart = {0x100108, 0x100110};
    type(0x107000, 0x108000, 0x109000, ".?AVGimmickInfoManager@pa@@");
    type(0x10A000, 0x10B000, 0x10C000, ".?AVAnimationMetaData@pa@@");
    type(0x10D000, 0x10E000, 0x10F000, ".?AVGimmickChart@pa@@");

    put(0x100110, uintptr_t{0x200000});
    put(0x200000, uintptr_t{0x107000});
    put(0x200018, uintptr_t{0x210000});
    put(0x200020, uint32_t{10});
    put(0x200048, uint32_t{1});
    put(0x20004C, uint32_t{2});
    put(0x200058, uintptr_t{0x230000});
    put(0x200060, uintptr_t{0x240000});
    put(0x230000, uint32_t{2});
    put(0x230008, std::array<uint32_t, 2>{1001888, 0});
    put(0x230010, std::array<uint32_t, 2>{1001887, 1});
    put(0x240008, uintptr_t{0x250000});
    put(0x250004, uint32_t{1001887});
    put(0x250008, kFixtureChartIndex);
    put(kFixtureGimmickEntry, uint32_t{1001887});
    put(kFixtureGimmickEntry + 8, uintptr_t{0x220000});
    put_bytes(0x220018, "TreasureBox_Finder_Emmisive", sizeof("TreasureBox_Finder_Emmisive"));

    put(0x100108, uintptr_t{0x300000});
    put(0x300020, uintptr_t{0x310180});
    put(0x310000, uintptr_t{0x10A000});
    put(0x310188, uintptr_t{0x320000});
    put(0x310190, uint32_t{10});
    put(0x310194, uint32_t{10});
    put(0x320000 + kFixtureChartIndex * sizeof(uintptr_t), uintptr_t{0x330000});
    put(0x330000, uintptr_t{0x10D000});
    put(0x330008, uint32_t{0x52029BCF});
    put(0x330014, uint32_t{21});
    put(0x330018, uint32_t{24});
    put(0x330028, uintptr_t{0x340000});
    put(0x330060, kFixtureChartIndex);
    put(0x340000, uintptr_t{0x350000});
    put(0x350000, uint32_t{0});
    put(0x350004, uint32_t{0x52029BCF});
    put(0x350008, uintptr_t{0x360000});
    put(0x360008, uint32_t{0x52029BCF});
    put(0x360020, uintptr_t{0x370000});
    put(0x360028, uint32_t{2});
    put(0x36002C, uint32_t{2});
    put(0x370008, uintptr_t{0x500080});
    put(0x370018, uintptr_t{0x500000});
    put(0x50004C, uint8_t{0xC1});
    put(0x5000CC, uint8_t{0xC1});
    put(0x600000, std::array<uint32_t, 2>{23, 24});
    put(0x600100, std::array<uint32_t, 2>{21, 22});
  }
};

std::vector<uint8_t> loader() {
  std::vector<uint8_t> code(0xC0, 0x90);
  constexpr uint8_t anchor[] =
    {0x41, 0xBC, 0xC2, 0, 0, 0, 0x41, 0xBF, 1, 0, 0, 0, 0x45, 0x39, 0x6E, 0x54};
  constexpr uint8_t registry[] = {
    0x41,
    0x8B,
    0xD4,
    0x48,
    0x8D,
    0x0D,
    5,
    0,
    0,
    0,
    0xE8,
    0,
    0,
    0,
    0,
    0x48,
    0x8B,
    0xC8,
    0x48,
    0x85,
    0xC0
  };
  constexpr uint8_t vtable[] = {0x48, 0x8D, 0x05, 8, 0, 0, 0, 0x48, 0x89, 0x03};
  std::memcpy(code.data(), anchor, sizeof(anchor));
  std::memcpy(code.data() + 0x51, registry, sizeof(registry));
  std::memcpy(code.data() + 0xA9, vtable, sizeof(vtable));
  return code;
}
} // namespace

int main() {
  using namespace phi::detail;
  Fixture chart;
  chart.use_chart();
  RangeOverride chart_override;
  CHECK(
    chart_override.update(chart.location, chart.reader(), chart.exchange(), 30) ==
    RangeStatus::applied
  );
  CHECK(chart.radius() == 30 && chart.radius(0x500080) == 5 && chart_override.original() == 15);
  CHECK(
    chart_override.update(chart.location, chart.reader(), chart.exchange(), 40.5f) ==
    RangeStatus::applied
  );
  CHECK(chart.radius() == 40.5f && chart.radius(0x500080) == 5);
  CHECK(
    chart_override.restore(chart.location, chart.reader(), chart.exchange()) ==
    RangeStatus::disabled
  );
  CHECK(chart.radius() == 15 && chart.writes == 3);

  Fixture hotfix_chart;
  hotfix_chart.use_chart();
  hotfix_chart.put(0x310000, uintptr_t{0}); // No AnimationMetaData owner at cache - 0x180.
  constexpr uintptr_t resource_loader = 0x380000;
  constexpr uintptr_t resource_loader_vtable = 0x101100;
  hotfix_chart.type(resource_loader_vtable, 0x102100, 0x103100, ".?AVResourceLoader@pa@@");
  hotfix_chart.put(resource_loader, resource_loader_vtable);
  hotfix_chart.put(0x300030, resource_loader);
  hotfix_chart.put(0x310180, resource_loader);
  CHECK(!find_range_target(hotfix_chart.location, hotfix_chart.reader()));

  hotfix_chart.location.chart.allow_resource_loader_owner = true;
  auto different_loader = hotfix_chart;
  different_loader.put(0x310180, resource_loader + 0x100);
  different_loader.put(resource_loader + 0x100, resource_loader_vtable);
  CHECK(!find_range_target(different_loader.location, different_loader.reader()));
  auto unrelated_type = hotfix_chart;
  unrelated_type.put(resource_loader, hotfix_chart.location.data_vtable);
  CHECK(!find_range_target(unrelated_type.location, unrelated_type.reader()));

  RangeOverride hotfix_override;
  CHECK(
    hotfix_override
      .update(hotfix_chart.location, hotfix_chart.reader(), hotfix_chart.exchange(), 30) ==
    RangeStatus::applied
  );
  CHECK(hotfix_chart.radius() == 30 && hotfix_chart.radius(0x500080) == 5);
  CHECK(
    hotfix_override
      .update(hotfix_chart.location, hotfix_chart.reader(), hotfix_chart.exchange(), 30.5f) ==
    RangeStatus::applied
  );
  CHECK(hotfix_chart.radius() == 30.5f);
  CHECK(
    hotfix_override
      .restore(hotfix_chart.location, hotfix_chart.reader(), hotfix_chart.exchange()) ==
    RangeStatus::disabled
  );
  CHECK(hotfix_chart.radius() == 15 && hotfix_chart.writes == 3);

  Fixture patch207_chart;
  patch207_chart.use_chart();
  auto& patch207_layout = patch207_chart.location.chart;
  patch207_layout.allow_resource_loader_owner = true;
  patch207_layout.manager_index_offset = 0x58;
  patch207_layout.finder_command = 0xBF;
  patch207_layout.manager_vtable = 0x107000;
  patch207_layout.resource_loader_vtable = resource_loader_vtable;
  patch207_layout.chart_vtable = 0x10D000;
  for (const auto vtable : {0x101000, 0x107000, 0x10D000}) {
    patch207_chart.put(vtable - 8, uintptr_t{0}); // No MSVC RTTI on the target build.
  }
  patch207_chart.put(resource_loader, resource_loader_vtable);
  patch207_chart.put(0x300030, resource_loader);
  patch207_chart.put(0x310180, resource_loader);
  patch207_chart.put(0x200058, uint32_t{1});
  patch207_chart.put(0x20005C, uint32_t{2});
  patch207_chart.put(0x200068, uintptr_t{0x230000});
  patch207_chart.put(0x200070, uintptr_t{0x240000});
  patch207_chart.put(0x50004C, uint8_t{0xBF});

  RangeOverride patch207_override;
  CHECK(
    patch207_override
      .update(patch207_chart.location, patch207_chart.reader(), patch207_chart.exchange(), 50) ==
    RangeStatus::applied
  );
  CHECK(patch207_chart.radius() == 50 && patch207_override.original() == 15);
  CHECK(
    patch207_override
      .restore(patch207_chart.location, patch207_chart.reader(), patch207_chart.exchange()) ==
    RangeStatus::disabled
  );
  CHECK(patch207_chart.radius() == 15 && patch207_chart.writes == 2);

  for (const auto field :
    std::array<uintptr_t, 5>{0x200000, resource_loader, 0x330000, 0x500000, 0x200068}) {
    auto invalid = patch207_chart;
    invalid.put(field, uintptr_t{0x104000});
    CHECK(!find_range_target(invalid.location, invalid.reader()));
  }
  auto ambiguous207 = patch207_chart;
  ambiguous207.put(0x5000CC, uint8_t{0xBF});
  ambiguous207.put(0x5000C0, uint32_t{0x52029BCF});
  ambiguous207.put(0x5000FC, uint8_t{1});
  ambiguous207.put(0x600100, std::array<uint32_t, 2>{23, 24});
  CHECK(!find_range_target(ambiguous207.location, ambiguous207.reader()));

  for (const auto& [address, value] : std::array<std::pair<uintptr_t, uint32_t>, 7>{
         {{kFixtureGimmickEntry, 1001888},
           {0x230000, 32},
           {0x250004, 1001888},
           {0x310190, kFixtureChartIndex},
           {0x330008, 0},
           {0x360028, 4097},
           {0x600000, 18}}
       }) {
    auto invalid = chart;
    invalid.put(address, value);
    CHECK(!find_range_target(invalid.location, invalid.reader()));
  }
  auto legacy_command = chart;
  legacy_command.put(0x50004C, uint8_t{0xC0});
  CHECK(!find_range_target(legacy_command.location, legacy_command.reader()));
  auto duplicate_finder = chart;
  duplicate_finder.descriptor(0x500080, 0x600100, 5, true);
  duplicate_finder.put(0x5000CC, uint8_t{0xC1});
  duplicate_finder.put(0x600100, std::array<uint32_t, 2>{23, 24});
  CHECK(!find_range_target(duplicate_finder.location, duplicate_finder.reader()));

  auto no_chart = chart;
  const auto chart_slot = 0x320000 + kFixtureChartIndex * sizeof(uintptr_t);
  no_chart.put(chart_slot, uintptr_t{0});
  CHECK(
    chart_override.update(no_chart.location, no_chart.reader(), no_chart.exchange(), 30) ==
    RangeStatus::waiting
  );
  CHECK(no_chart.writes == chart.writes);
  no_chart.put(chart_slot, uintptr_t{0x330000});
  CHECK(
    chart_override.update(no_chart.location, no_chart.reader(), no_chart.exchange(), 30) ==
    RangeStatus::applied
  );
  CHECK(no_chart.radius() == 30);

  Fixture fixture;
  auto target = find_range_target(fixture.location, fixture.reader());
  CHECK(target && target->object == 0x500000 && target->radius == 15);
  CHECK(fixture.writes == 0);
  for (const auto& field :
    std::array<std::pair<uintptr_t, uint32_t>, 6>{
      {{0x400054, 4097}, {0x400008, 0}, {0x400018, 65}, {0x500040, 0}, {0x500074, 0}, {0x50007C, 2}}
    }) {
    auto broken = fixture;
    broken.put(field.first, field.second);
    CHECK(!find_range_target(broken.location, broken.reader()));
  }
  auto broken = fixture;
  broken.put(0x106010, 'x');
  CHECK(!find_range_target(broken.location, broken.reader()));
  broken = fixture;
  broken.put(0x500070, std::numeric_limits<float>::quiet_NaN());
  CHECK(!find_range_target(broken.location, broken.reader()));
  broken = fixture;
  broken.descriptor(0x500080, 0x600100, 15, true);
  CHECK(!find_range_target(broken.location, broken.reader()));
  RangeOverride ambiguous;
  CHECK(
    ambiguous.update(broken.location, broken.reader(), broken.exchange(), 30) ==
    RangeStatus::waiting
  );
  CHECK(broken.writes == 0);

  // Objects in a subsequent block are found without scanning spare/uninitialized slots.
  broken = fixture;
  broken.put(0x400054, uint32_t{3});
  broken.put(0x400018, uint32_t{2});
  broken.put(0x410008, uintptr_t{0x700000});
  broken.put(0x500040, uint32_t{0});
  broken.descriptor(0x700000, 0x600200, 15, true);
  target = find_range_target(broken.location, broken.reader());
  CHECK(target && target->object == 0x700000);

  // A changed second sample rejects torn chart data before writing.
  unsigned reads = 0;
  CHECK(!find_range_target(fixture.location, [&](auto a, auto d, auto n) {
    if (a == fixture.location.pool_slot && ++reads == 3) {
      fixture.put(0x500070, 16.0f);
    }
    return fixture.read(a, d, n);
  }));
  fixture.put(0x500070, 15.0f);

  RangeOverride override;
  CHECK(
    override.update(fixture.location, fixture.reader(), fixture.exchange(), 0) ==
    RangeStatus::disabled
  );
  CHECK(fixture.writes == 0);
  CHECK(
    override.update(fixture.location, fixture.reader(), fixture.exchange(), 30) ==
    RangeStatus::applied
  );
  CHECK(fixture.radius() == 30 && fixture.radius(0x500080) == 5 && override.original() == 15);
  const auto writes = fixture.writes;
  CHECK(
    override.update(fixture.location, fixture.reader(), fixture.exchange(), 30) ==
    RangeStatus::applied
  );
  CHECK(fixture.writes == writes);
  CHECK(
    override.update(fixture.location, fixture.reader(), fixture.exchange(), 40) ==
    RangeStatus::applied
  );
  CHECK(override.original() == 15);
  CHECK(
    override.update(fixture.location, fixture.reader(), fixture.exchange(), 0) ==
    RangeStatus::disabled
  );
  CHECK(fixture.radius() == 15 && fixture.radius(0x500080) == 5);

  fixture.reject_write = true;
  CHECK(
    override.update(fixture.location, fixture.reader(), fixture.exchange(), 30) ==
    RangeStatus::write_failed
  );
  CHECK(fixture.radius() == 15);
  fixture.reject_write = false;
  CHECK(
    override.update(fixture.location, fixture.reader(), fixture.exchange(), 30) ==
    RangeStatus::applied
  );
  fixture.reject_write = true;
  CHECK(
    override.restore(fixture.location, fixture.reader(), fixture.exchange()) ==
    RangeStatus::write_failed
  );
  fixture.reject_write = false;
  CHECK(
    override.restore(fixture.location, fixture.reader(), fixture.exchange()) ==
    RangeStatus::disabled
  );
  CHECK(fixture.radius() == 15);

  CHECK(
    override.update(fixture.location, fixture.reader(), fixture.exchange(), 30) ==
    RangeStatus::applied
  );
  fixture.put(0x500070, 45.0f); // A third-party write must survive polling and shutdown.
  CHECK(
    override.update(fixture.location, fixture.reader(), fixture.exchange(), 30) ==
    RangeStatus::conflict
  );
  CHECK(
    override.update(fixture.location, fixture.reader(), fixture.exchange(), 30) ==
    RangeStatus::conflict
  );
  CHECK(
    override.restore(fixture.location, fixture.reader(), fixture.exchange()) ==
    RangeStatus::disabled
  );
  CHECK(fixture.radius() == 45);
  CHECK(
    override.update(fixture.location, fixture.reader(), fixture.exchange(), 60) ==
    RangeStatus::applied
  );
  CHECK(override.original() == 45);
  CHECK(
    override.restore(fixture.location, fixture.reader(), fixture.exchange()) ==
    RangeStatus::disabled
  );
  CHECK(fixture.radius() == 45);

  CHECK(
    override.update(fixture.location, fixture.reader(), fixture.exchange(), 30) ==
    RangeStatus::applied
  );
  fixture.memory.erase(0x400054);
  CHECK(
    override.update(fixture.location, fixture.reader(), fixture.exchange(), 0) ==
    RangeStatus::waiting
  );
  fixture.put(0x400054, uint32_t{2});
  CHECK(
    override.update(fixture.location, fixture.reader(), fixture.exchange(), 0) ==
    RangeStatus::disabled
  );
  CHECK(fixture.radius() == 45);

  fixture.put(0x500070, 15.0f);
  CHECK(
    override.update(fixture.location, fixture.reader(), fixture.exchange(), 30) ==
    RangeStatus::applied
  );
  fixture.put(0x410000, uintptr_t{0x700000});
  fixture.descriptor(0x700000, 0x600200, 15, true);
  fixture.descriptor(0x700080, 0x600300, 5, false);
  CHECK(
    override.update(fixture.location, fixture.reader(), fixture.exchange(), 30) ==
    RangeStatus::applied
  );
  CHECK(fixture.radius() == 30 && fixture.radius(0x700000) == 30);
  CHECK(
    override.restore(fixture.location, fixture.reader(), fixture.exchange()) ==
    RangeStatus::disabled
  );
  CHECK(
    fixture.radius() == 30 && fixture.radius(0x700000) == 15
  ); // Old address never written again.

  auto code = loader();
  CHECK(phi::scan_treasure_range_code(code, 0x100000).status == phi::ScanStatus::found);
  auto duplicate = code;
  duplicate.insert(duplicate.end(), code.begin(), code.end());
  CHECK(phi::scan_treasure_range_code(duplicate, 0x100000).status == phi::ScanStatus::ambiguous);
  code.resize(0xB0);
  CHECK(phi::scan_treasure_range_code(code, 0x100000).status == phi::ScanStatus::no_match);
  code = loader();
  code[2] = 0xC1;
  CHECK(phi::scan_treasure_range_code(code, 0x100000).status == phi::ScanStatus::no_match);
  code = loader();
  code[0xAC] = 9; // Misaligned vtable operand.
  CHECK(phi::scan_treasure_range_code(code, 0x100000).status == phi::ScanStatus::no_match);

  alignas(IMAGE_NT_HEADERS64) std::array<uint8_t, 4096> image{};
  IMAGE_DOS_HEADER dos{};
  dos.e_magic = IMAGE_DOS_SIGNATURE;
  dos.e_lfanew = 0x80;
  std::memcpy(image.data(), &dos, sizeof(dos));
  IMAGE_NT_HEADERS64 nt{};
  nt.Signature = IMAGE_NT_SIGNATURE;
  nt.FileHeader.TimeDateStamp = 0x6B07E5E9;
  nt.OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
  nt.OptionalHeader.SizeOfImage = 0x13D05000;
  std::memcpy(image.data() + dos.e_lfanew, &nt, sizeof(nt));
  const auto module = reinterpret_cast<HMODULE>(image.data());
  const auto image_base = reinterpret_cast<uintptr_t>(module);
  const auto location = phi::find_treasure_range_location(module);
  CHECK(location.available() && !location.pool_slot && location.image_base == image_base);
  CHECK(location.chart.game_data_slot == image_base + 0x73F10E8);
  CHECK(location.chart.gimmick_info_slot == image_base + 0x73F2200);
  CHECK(!location.chart.allow_resource_loader_owner);
  CHECK(location.data_vtable == image_base + 0x5F47058);

  nt.FileHeader.TimeDateStamp = 0x6B0D18E9;
  nt.OptionalHeader.SizeOfImage = 0x142F3000;
  std::memcpy(image.data() + dos.e_lfanew, &nt, sizeof(nt));
  const auto hotfix = phi::find_treasure_range_location(module);
  CHECK(hotfix.available() && !hotfix.pool_slot && hotfix.image_base == image_base);
  CHECK(hotfix.chart.game_data_slot == image_base + 0x73F1068);
  CHECK(hotfix.chart.gimmick_info_slot == image_base + 0x73F2180);
  CHECK(hotfix.chart.allow_resource_loader_owner);
  CHECK(hotfix.data_vtable == image_base + 0x5F46FC8);

  nt.FileHeader.TimeDateStamp = 0x6B196C20;
  nt.OptionalHeader.SizeOfImage = 0x13BA7000;
  std::memcpy(image.data() + dos.e_lfanew, &nt, sizeof(nt));
  const auto patch207 = phi::find_treasure_range_location(module);
  CHECK(patch207.available() && !patch207.pool_slot && patch207.image_base == image_base);
  CHECK(patch207.chart.game_data_slot == image_base + 0x70A6888);
  CHECK(patch207.chart.gimmick_info_slot == image_base + 0x70A70D8);
  CHECK(patch207.chart.allow_resource_loader_owner);
  CHECK(patch207.chart.manager_index_offset == 0x58 && patch207.chart.finder_command == 0xBF);
  CHECK(patch207.chart.manager_vtable == image_base + 0x5DB7B08);
  CHECK(patch207.chart.resource_loader_vtable == image_base + 0x5D0C848);
  CHECK(patch207.chart.chart_vtable == image_base + 0x5F08418);
  CHECK(patch207.data_vtable == image_base + 0x5F48930);

  ++nt.OptionalHeader.SizeOfImage;
  std::memcpy(image.data() + dos.e_lfanew, &nt, sizeof(nt));
  CHECK(!phi::find_treasure_range_location(module).available());
  --nt.OptionalHeader.SizeOfImage;
  ++nt.FileHeader.TimeDateStamp;
  std::memcpy(image.data() + dos.e_lfanew, &nt, sizeof(nt));
  CHECK(!phi::find_treasure_range_location(module).available());

  // Exercise the new image fingerprint and the existing shared-loader traversal together.
  nt.FileHeader.TimeDateStamp = 0x6B2386B5;
  nt.OptionalHeader.SizeOfImage = 0x13C1F000;
  std::memcpy(image.data() + dos.e_lfanew, &nt, sizeof(nt));
  auto build_4090 = patch207_chart;
  build_4090.location = phi::find_treasure_range_location(module);
  CHECK(build_4090.location.available() && !build_4090.location.pool_slot);
  build_4090.put(image_base + 0x70AA948, uintptr_t{0x300000});
  build_4090.put(image_base + 0x70AB198, uintptr_t{0x200000});
  build_4090.put(0x200000, image_base + 0x5DBB708);
  build_4090.put(resource_loader, image_base + 0x5D10408);
  build_4090.put(0x330000, image_base + 0x5F0C2C8);
  build_4090.put(0x500000, image_base + 0x5F4E150);
  build_4090.put(0x500080, image_base + 0x5F8F120);
  const auto finder = find_range_target(build_4090.location, build_4090.reader());
  CHECK(finder && finder->object == 0x500000 && finder->radius == 15);
  // A new command must still match exactly. Discovery requires no radius write.
  auto renumbered = build_4090;
  renumbered.put(0x50004C, uint8_t{0x42});
  CHECK(!find_range_target(renumbered.location, renumbered.reader()));
  renumbered.location.chart.finder_command = 0x42;
  const auto replay = find_range_target(renumbered.location, renumbered.reader());
  CHECK(replay && replay->same_object(*finder) && replay->radius == finder->radius);
  CHECK(renumbered.writes == build_4090.writes);

  build_4090.put(0x500000, image_base + 0x5F48930);
  CHECK(!find_range_target(build_4090.location, build_4090.reader()));

  ++nt.OptionalHeader.SizeOfImage;
  std::memcpy(image.data() + dos.e_lfanew, &nt, sizeof(nt));
  CHECK(!phi::find_treasure_range_location(module).available());
  --nt.OptionalHeader.SizeOfImage;
  ++nt.FileHeader.TimeDateStamp;
  std::memcpy(image.data() + dos.e_lfanew, &nt, sizeof(nt));
  CHECK(!phi::find_treasure_range_location(module).available());

  // Real guarded writes refuse wrong expected values and read-only memory.
  auto* page =
    static_cast<float*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
  CHECK(page);
  *page = 15;
  const auto address = reinterpret_cast<uintptr_t>(page);
  CHECK(exchange_range_float(address, 15, 30) && *page == 30);
  CHECK(!exchange_range_float(address, 15, 40) && *page == 30);
  CHECK(!exchange_range_float(address + 1, 30, 40));
  DWORD old = 0;
  CHECK(VirtualProtect(page, 4096, PAGE_READONLY, &old));
  CHECK(!exchange_range_float(address, 30, 15) && *page == 30);
  CHECK(VirtualFree(page, 0, MEM_RELEASE));
  CHECK(!exchange_range_float(address, 30, 15));
}
