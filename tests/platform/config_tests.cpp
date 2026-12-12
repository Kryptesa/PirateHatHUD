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
  using namespace std::chrono_literals;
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

  Config initial;
  initial.sound_volume_percent = 75;
  initial.treasure_range = {true, 45};
  LiveConfig live(ini.wstring(), initial);
  const auto now = std::chrono::steady_clock::time_point{} + 1s;

  // An editor can replace the INI between startup and the first poll.
  CHECK(fs::remove(ini));
  const auto missing = live.poll(now - 1s);
  CHECK(missing.sound_volume_percent == 75 && missing.treasure_radius == 45);

  const auto save = [&](const char* contents) { std::ofstream(ini) << contents; };
  save("[sound]\nenabled=1\nvolume_percent=25\n[treasure]\nenabled=1\nradius=30.5\n");
  auto current = live.poll(now);
  CHECK(current.sound_volume_percent == 25 && current.treasure_radius == 30.5f);

  // Change only the volume while preserving both metadata fields.
  const auto stamp = fs::last_write_time(ini);
  const auto size = fs::file_size(ini);
  save("[sound]\nenabled=1\nvolume_percent=50\n[treasure]\nenabled=1\nradius=30.5\n");
  fs::last_write_time(ini, stamp);
  CHECK(fs::last_write_time(ini) == stamp);
  CHECK(fs::file_size(ini) == size);
  current = live.poll(now + 500ms);
  CHECK(current.sound_volume_percent == 25 && current.treasure_radius == 30.5f);
  current = live.poll(now + 1s);
  CHECK(current.sound_volume_percent == 50 && current.treasure_radius == 30.5f);

  // Enable flags apply only at startup. The same metadata rule holds for radius.
  save("[sound]\nenabled=0\nvolume_percent=50\n[treasure]\nenabled=0\nradius=40.5\n");
  fs::last_write_time(ini, stamp);
  CHECK(fs::last_write_time(ini) == stamp);
  CHECK(fs::file_size(ini) == size);
  current = live.poll(now + 1500ms);
  CHECK(current.treasure_radius == 30.5f);
  current = live.poll(now + 2s);
  CHECK(current.sound_volume_percent == 50 && current.treasure_radius == 40.5f);

  // One invalid field must not prevent a valid edit to the other.
  save("[sound]\nvolume_percent=0\n[treasure]\nradius=30junk\n");
  current = live.poll(now + 3s);
  CHECK(current.sound_volume_percent == 0 && current.treasure_radius == 40.5f);
  save("[sound]\nvolume_percent=25junk\n[treasure]\nradius=50.5\n");
  current = live.poll(now + 4s);
  CHECK(current.sound_volume_percent == 0 && current.treasure_radius == 50.5f);

  // Invalid startup values use defaults. Live updates retain the last valid values.
  auto next = now + 5s;
  for (const auto* invalid : {
         "",
         "[sound]\n",
         "[sound]\nvolume_percent=\n",
         "[sound]\nvolume_percent=nope\n",
         "[sound]\nvolume_percent=101\n",
         "[sound]\nvolume_percent=-1\n",
         "[sound]\nvolume_percent=25junk\n",
         "[sound]\nvolume_percent=4294967296\n",
         "[treasure]\n",
         "[treasure]\nradius=\n",
         "[treasure]\nradius=0\n",
         "[treasure]\nradius=nan\n",
         "[treasure]\nradius=1001\n",
         "[treasure]\nradius=30junk\n",
       }) {
    save(invalid);
    const auto startup = read_config(ini.wstring());
    CHECK(startup.sound_volume_percent == defaults.sound_volume_percent);
    CHECK(startup.treasure_range == defaults.treasure_range);
    current = live.poll(next);
    CHECK(current.sound_volume_percent == 0 && current.treasure_radius == 50.5f);
    next += 1s;
  }

  CHECK(fs::remove(ini));
  current = live.poll(next);
  CHECK(current.sound_volume_percent == 0 && current.treasure_radius == 50.5f);
  save("[sound]\nvolume_percent=100\n[treasure]\nradius=60.5\n");
  current = live.poll(next + 1s);
  CHECK(current.sound_volume_percent == 100 && current.treasure_radius == 60.5f);

  // A file edit cannot enable a setting that was disabled for this session.
  save("[sound]\nenabled=1\nvolume_percent=25\n[treasure]\nenabled=1\nradius=80\n");
  for (bool sound : {false, true}) {
    for (bool range : {false, true}) {
      initial.sound_enabled = sound;
      initial.treasure_range.enabled = range;
      LiveConfig session(ini.wstring(), initial);
      const auto values = session.poll(now);
      CHECK(values.sound_volume_percent == (sound ? 25 : initial.sound_volume_percent));
      CHECK(values.treasure_radius == (range ? 80 : initial.treasure_range.radius));
    }
  }
}
