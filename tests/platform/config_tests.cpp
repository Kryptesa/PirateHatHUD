#include "platform/config.hpp"
#include <windows.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c)) {                                                                                    \
      return __LINE__;                                                                             \
    }                                                                                              \
  } while (false)

int main() {
  using namespace phi;
  namespace fs = std::filesystem;
  const auto folder =
    fs::current_path() / ("config-fixture-" + std::to_string(GetCurrentProcessId()));
  CHECK(fs::create_directory(folder));

  struct Cleanup {
    fs::path folder;
    ~Cleanup() {
      std::error_code error;
      fs::remove_all(folder, error);
    }
  } cleanup{folder};
  const auto ini = folder / "settings.ini";
  std::ofstream(ini) << "[logging]\nlevel=DeBuG\nmax_file_size_mb=7\nmax_files=4\n";
  auto settings = read_config(ini.wstring()).logging;
  CHECK(settings.level == LogLevel::debug);
  CHECK(settings.max_file_size == 7 * 1024 * 1024);
  CHECK(settings.max_files == 4);

  std::ofstream(ini) << "[logging]\nlevel=nonsense\nmax_file_size_mb=-1\nmax_files=0\n";
  settings = read_config(ini.wstring()).logging;
  CHECK(settings.level == LogLevel::info);
  CHECK(settings.max_file_size == 5 * 1024 * 1024);
  CHECK(settings.max_files == 3);
  CHECK(read_config((folder / "missing.ini").wstring()).logging.level == LogLevel::info);

  const auto defaults = read_config((folder / "missing.ini").wstring());
  CHECK(defaults.toggle_hotkey == HotkeyBinding{0x78});
  CHECK(defaults.unload_hotkey == HotkeyBinding{0x79});
  std::ofstream(ini) << "[hotkeys]\ntoggle=\nunload=\n";
  auto bindings = read_config(ini.wstring());
  CHECK(bindings.toggle_hotkey == HotkeyBinding{});
  CHECK(bindings.unload_hotkey == HotkeyBinding{});
  std::ofstream(ini) << "[hotkeys]\ntoggle=   \n";
  bindings = read_config(ini.wstring());
  CHECK(bindings.toggle_hotkey.key == 0);
  CHECK(bindings.unload_hotkey == defaults.unload_hotkey); // Missing is distinct from empty.
  std::ofstream(ini) << "[hotkeys]\nunload=\n";
  bindings = read_config(ini.wstring());
  CHECK(bindings.toggle_hotkey == defaults.toggle_hotkey);
  CHECK(bindings.unload_hotkey.key == 0);
  std::ofstream(ini) << "[hotkeys]\ntoggle=Ctrl+K\nunload=Alt+Mouse5\n";
  bindings = read_config(ini.wstring());
  CHECK((bindings.toggle_hotkey == HotkeyBinding{'K', kHotkeyCtrl}));
  CHECK((bindings.unload_hotkey == HotkeyBinding{0x06, kHotkeyAlt}));
  std::ofstream(ini) << "[hotkeys]\ntoggle=F11\nunload=F8\n";
  bindings = read_config(ini.wstring());
  CHECK(bindings.toggle_hotkey.key == 0x7A && bindings.unload_hotkey.key == 0x77);
  for (const auto* value : {"None", "OFF", "nope", "Ctrl+", "F25"}) {
    std::ofstream(ini) << "[hotkeys]\ntoggle=" << value << "\nunload=" << value << "\n";
    bindings = read_config(ini.wstring());
    CHECK(bindings.toggle_hotkey.key == 0 && bindings.unload_hotkey.key == 0);
  }
  std::ofstream(ini) << "[hotkeys]\ntoggle=\"\"\nunload=\" ctrl + f24 \"\n";
  bindings = read_config(ini.wstring());
  CHECK(bindings.toggle_hotkey.key == 0);
  CHECK((bindings.unload_hotkey == HotkeyBinding{0x87, kHotkeyCtrl}));
  std::ofstream(ini) << "[hotkeys]\ntoggle=F10\nunload=f10\n";
  bindings = read_config(ini.wstring());
  CHECK(bindings.toggle_hotkey.key == 0x79 && bindings.unload_hotkey.key == 0);
  std::ofstream(ini) << "[hotkeys]\ntoggle=Ctrl+F10\nunload=F10\n";
  bindings = read_config(ini.wstring());
  CHECK(bindings.toggle_hotkey.modifiers == kHotkeyCtrl && bindings.unload_hotkey.key == 0x79);
  std::ofstream(ini) << "[hotkeys]\ntoggle=F9" << std::string(128, ' ') << "\nunload=F10junk\n";
  bindings = read_config(ini.wstring());
  // A truncated value must not turn a malformed assignment into an enabled hotkey.
  CHECK(bindings.unload_hotkey.key == 0);
  std::ofstream(ini) << "[hotkeys]\ntoggle=" << std::string(128, 'F') << "\n";
  CHECK(read_config(ini.wstring()).toggle_hotkey.key == 0);
  CHECK(defaults.show_icon);
  CHECK(defaults.sound_enabled);
  CHECK(defaults.sound_cooldown_ms == 1000);
  CHECK(defaults.sound_volume_percent == 100);
  CHECK(!defaults.treasure_range.enabled && defaults.treasure_range.radius == 15);
  for (const auto* value : {"0", "1", "", "2", "-1", "nope", "0junk"}) {
    std::ofstream(ini) << "[indicator]\nenabled=1\nshow_icon=" << value << "\n[sound]\nenabled=1\n";
    const auto icon_settings = read_config(ini.wstring());
    CHECK(icon_settings.show_icon == (std::string(value) != "0"));
    CHECK(icon_settings.enabled && icon_settings.sound_enabled);
  }
  std::ofstream(ini) << "[indicator]\nenabled=0\n[sound]\nenabled=0\n";
  const auto legacy_icon_settings = read_config(ini.wstring());
  CHECK(legacy_icon_settings.show_icon); // Existing INIs without the setting still draw icons.
  CHECK(!legacy_icon_settings.enabled && !legacy_icon_settings.sound_enabled);

  for (const auto* text : {"0", "1", "30.5", "1000", "-1", "0.5", "1001", "nan", "inf", "30junk"}) {
    std::ofstream(ini) << "[treasure]\nenabled=1\nradius=" << text << "\n";
    const auto settings = read_config(ini.wstring()).treasure_range;
    const auto actual = settings.radius;
    if (std::string(text) == "1") {
      CHECK(settings.enabled && actual == 1);
    } else if (std::string(text) == "30.5") {
      CHECK(settings.enabled && actual == 30.5f);
    } else if (std::string(text) == "1000") {
      CHECK(settings.enabled && actual == 1000);
    } else {
      CHECK(!settings.enabled && actual == 15);
    }
  }
  for (const auto* disabled :
    {"[treasure]\nradius=30\n",
      "[treasure]\nenabled=nope\nradius=30\n",
      "[treasure]\nenabled=2\nradius=30\n",
      "[treasure]\nenabled=0\nradius=30\n"}) {
    std::ofstream(ini) << disabled;
    CHECK(!read_config(ini.wstring()).treasure_range.enabled);
  }
  for (int volume : {0, 25, 100, -1, 101}) {
    std::ofstream(ini) << "[sound]\nvolume_percent=" << volume << "\n";
    CHECK(
      read_config(ini.wstring()).sound_volume_percent ==
      (volume >= 0 && volume <= 100 ? volume : 100)
    );
  }

  std::ofstream(ini) << "[sound]\nenabled=0\ncooldown_ms=2500\n";
  auto sound_settings = read_config(ini.wstring());
  CHECK(!sound_settings.sound_enabled);
  CHECK(sound_settings.sound_cooldown_ms == 2500);

  std::ofstream(ini) << "[sound]\nenabled=1\ncooldown_ms=0\n";
  sound_settings = read_config(ini.wstring());
  CHECK(sound_settings.sound_enabled);
  CHECK(sound_settings.sound_cooldown_ms == 0);

  std::ofstream(ini) << "[sound]\ncooldown_ms=60000\n";
  CHECK(read_config(ini.wstring()).sound_cooldown_ms == 60000);

  std::ofstream(ini) << "[sound]\ncooldown_ms=-1\n";
  CHECK(read_config(ini.wstring()).sound_cooldown_ms == 1000);

  std::ofstream(ini) << "[sound]\ncooldown_ms=60001\n";
  CHECK(read_config(ini.wstring()).sound_cooldown_ms == 1000);
  using Clock = std::chrono::steady_clock;
  const auto now = Clock::now();
  SoundVolumeConfig live(ini.wstring(), 75);
  auto stamp = std::filesystem::last_write_time(ini);
  const auto save_volume = [&](const char* contents) {
    std::ofstream(ini) << contents;
    stamp += std::chrono::seconds(2);
    std::filesystem::last_write_time(ini, stamp);
  };
  save_volume("[sound]\nvolume_percent=25\n");
  CHECK(live.poll(now) == 25);
  save_volume("[sound]\nvolume_percent=50\n"); // Same-length edit must still be noticed.
  CHECK(live.poll(now + std::chrono::milliseconds(500)) == 25);
  CHECK(live.poll(now + std::chrono::seconds(1)) == 50);
  const auto size = fs::file_size(ini);
  std::ofstream(ini) << "[sound]\nvolume_percent=70\n";
  fs::last_write_time(ini, stamp);
  CHECK(fs::file_size(ini) == size && fs::last_write_time(ini) == stamp);
  CHECK(live.poll(now + std::chrono::seconds(2)) == 50);
  stamp += std::chrono::seconds(2);
  fs::last_write_time(ini, stamp);
  CHECK(live.poll(now + std::chrono::seconds(3)) == 70);

  save_volume("[sound]\nvolume_percent=0\n");
  CHECK(live.poll(now + std::chrono::seconds(4)) == 0);
  unsigned second = 5;
  for (const auto* invalid :
    {"",
      "[sound]\n",
      "[sound]\nvolume_percent=\n",
      "[sound]\nvolume_percent=nope\n",
      "[sound]\nvolume_percent=101\n",
      "[sound]\nvolume_percent=-1\n",
      "[sound]\nvolume_percent=25junk\n"}) {
    save_volume(invalid);
    CHECK(live.poll(now + std::chrono::seconds(second++)) == 0);
  }
  std::filesystem::remove(ini);
  CHECK(live.poll(now + std::chrono::seconds(second++)) == 0);
  save_volume("[sound]\nvolume_percent=100\n");
  CHECK(live.poll(now + std::chrono::seconds(second++)) == 100);

  TreasureRadiusConfig live_radius(ini.wstring(), 15);
  save_volume("[treasure]\nenabled=1\nradius=30.5\n");
  CHECK(live_radius.poll(now) == 30.5f);
  // Enabled is a startup setting. An editor may preserve both INI metadata fields.
  const auto radius_stamp = std::filesystem::last_write_time(ini);
  const auto radius_size = std::filesystem::file_size(ini);
  std::ofstream(ini) << "[treasure]\nenabled=0\nradius=40.5\n";
  std::filesystem::last_write_time(ini, radius_stamp);
  CHECK(std::filesystem::last_write_time(ini) == radius_stamp);
  CHECK(std::filesystem::file_size(ini) == radius_size);
  CHECK(live_radius.poll(now + std::chrono::milliseconds(500)) == 30.5f);
  CHECK(live_radius.poll(now + std::chrono::seconds(1)) == 40.5f);
  unsigned radius_second = 2;
  for (const auto* invalid :
    {"",
      "[treasure]\n",
      "[treasure]\nradius=\n",
      "[treasure]\nradius=0\n",
      "[treasure]\nradius=nan\n",
      "[treasure]\nradius=1001\n",
      "[treasure]\nradius=30junk\n"}) {
    save_volume(invalid);
    CHECK(live_radius.poll(now + std::chrono::seconds(radius_second++)) == 40.5f);
  }
  std::filesystem::remove(ini);
  CHECK(live_radius.poll(now + std::chrono::seconds(radius_second++)) == 40.5f);
  save_volume("[treasure]\nradius=50.5\n");
  CHECK(live_radius.poll(now + std::chrono::seconds(radius_second++)) == 50.5f);
}
