#include "platform/config.hpp"
#include "platform/editor_config.hpp"
#include <windows.h>
#include <chrono>
#include <climits>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <ranges>
#include <string>
#include <vector>

#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c)) {                                                                                    \
      return __LINE__;                                                                             \
    }                                                                                              \
  } while (false)

namespace {
int test_editor_save(const std::filesystem::path& folder) {
  using namespace phi;
  namespace fs = std::filesystem;
  const auto ini = folder / L"\u0448\u043b\u044f\u043f\u0430.ini";
  const auto path = ini.wstring();
  const auto save = [&](const std::string& bytes) {
    std::ofstream(ini, std::ios::binary) << bytes;
  };
  const auto read = [&] {
    std::ifstream input(ini, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), {});
  };
  const EditorConfig defaults{live_settings(Config{}), LogLevel::info};
  auto draft = defaults;
  draft.settings.force_show = true;
  CHECK(save_editor_config(path, defaults, draft));
  CHECK(!fs::exists(ini));
  draft.settings.x = 50;
  draft.settings.y = -125;
  draft.settings.scale = 1.25f;
  draft.settings.show_delay_ms = 25;
  draft.settings.sound_volume_percent = 15;
  draft.settings.sound_cooldown_ms = 350;
  draft.level = LogLevel::debug;
  CHECK(save_editor_config(path, defaults, draft));
  const auto loaded = read_config(path);
  CHECK(!loaded.force_show && !loaded.treasure_range.enabled);
  CHECK(loaded.x == 50 && loaded.y == -125 && loaded.scale == 1.25f);
  CHECK(loaded.show_delay_ms == 25 && loaded.sound_volume_percent == 15);
  CHECK(loaded.sound_cooldown_ms == 350 && loaded.logging.level == LogLevel::debug);
  CHECK(!read().contains("force_show") && !read().contains("[treasure]"));

  // An old INI may lack every field and section. Do not populate unrelated defaults.
  save("");
  draft = defaults;
  draft.settings.sound_volume_percent = 0;
  CHECK(save_editor_config(path, defaults, draft));
  CHECK(read() == "[sound]\r\nvolume_percent=0\r\n");
  CHECK(std::ranges::distance(fs::directory_iterator(folder), fs::directory_iterator{}) == 1);

  // Preserve external edits, mixed casing, spacing, quoting, comments and custom logging levels.
  const std::string before =
    "\xef\xbb\xbf; \xd0\xa8\xd0\xbb\xd1\x8f\xd0\xbf\xd0\xb0\n"
    "[InDiCaTor]\nenabled=0\nshow_icon=0\nforce_show=1\n  X  =  \"350\"  \ny=-888\n";
  const std::string after =
    "[hotkeys]\ntoggle=Q\n[logging]\nlevel=WaRn\n[treasure]\nenabled=0\nradius=45";
  save(before + after);
  draft = defaults;
  draft.settings.x = -12;
  draft.settings.show_delay_ms = 0;
  CHECK(save_editor_config(path, defaults, draft));
  auto expected = before;
  expected.replace(expected.find("350"), 3, "-12");
  CHECK(read() == expected + "show_delay_ms=0\n" + after);
  CHECK(save_editor_config(path, defaults, draft)); // Same edit already on disk.
  CHECK(read() == expected + "show_delay_ms=0\n" + after);

  // A conflicting changed key prevents all writes, including earlier fields.
  draft.settings.y = -60;
  const auto external = read();
  CHECK(!save_editor_config(path, defaults, draft));
  CHECK(read() == external);
  draft = defaults;
  draft.level = LogLevel::off;
  CHECK(!save_editor_config(path, defaults, draft));
  CHECK(read() == external);
  const EditorConfig custom{defaults.settings, LogLevel::warn};
  CHECK(save_editor_config(path, custom, draft));
  CHECK(read().contains("level=off\n"));

  const auto utf16 = [](const std::wstring& text) {
    return std::string("\xff\xfe") +
      std::string(reinterpret_cast<const char*>(text.data()), text.size() * sizeof(wchar_t));
  };
  const std::wstring unicode = L"; \u043a\u043b\u0430\u0434\r\n[treasure]\r\nenabled=1\r\nradius=";
  save(utf16(unicode + L"15.0\r\n"));
  draft = defaults;
  draft.settings.treasure_radius = 35.25f;
  CHECK(save_editor_config(path, defaults, draft));
  CHECK(read() == utf16(unicode + L"35.25\r\n"));
  CHECK(read_config(path).treasure_range.radius == 35.25f);

  draft = defaults;
  draft.settings.x = 12;
  save("[indicator]\nx=350 ; saved position\n");
  CHECK(save_editor_config(path, defaults, draft));
  CHECK(read().contains("; saved position"));
  CHECK(read_config(path).x == 12);

  // The first section must behave identically before Apply, on reload and on restart.
  const std::string bom = "\xef\xbb\xbf";
  const auto initial = bom + "[InDiCaTor]\r\nenabled=0\r\nx=501\r\ny=-123\r\n";
  const auto tail =
    "; \xd0\xa8\xd0\xbb\xd1\x8f\xd0\xbf\xd0\xb0\r\n[sound]\r\nvolume_percent=55\r\n";
  save(initial + tail);
  const auto startup = read_config(path);
  CHECK(!startup.enabled && startup.x == 501 && startup.y == -123);
  CHECK(startup.sound_volume_percent == 55);
  LiveConfig live(path, startup);
  CHECK(live.poll().x == 501);
  const EditorConfig baseline{live_settings(startup), startup.logging.level};
  draft = baseline;
  draft.settings.x = 412;
  CHECK(save_editor_config(path, baseline, draft));
  live.request_reload();
  CHECK(live.poll() == draft.settings);
  CHECK(live_settings(read_config(path)) == draft.settings);
  CHECK(read() == bom + "[InDiCaTor]\r\nenabled=0\r\nx=412\r\ny=-123\r\n" + tail);
  draft.settings.x = 400;
  CHECK(!save_editor_config(path, baseline, draft));
  CHECK(read_config(path).x == 412);

  for (const auto* suffix : {" ; horizontal", " # horizontal"}) {
    const auto already_saved = std::string("[indicator]\nx=412") + suffix + "\n";
    save(already_saved);
    draft = defaults;
    draft.settings.x = 412;
    CHECK(save_editor_config(path, defaults, draft));
    CHECK(read() == already_saved);
    LiveConfig incoming(path, Config{});
    CHECK(incoming.poll().x == 412);
    CHECK(read_config(path).x == 412);
    draft.settings.x = 413;
    CHECK(!save_editor_config(path, defaults, draft));
    CHECK(read() == already_saved);
  }
  save(bom + "[hotkeys]\ntoggle=\nunload=\"Ctrl+F7\"\n");
  CHECK(read_config(path).toggle_hotkey.key == 0);
  CHECK((read_config(path).unload_hotkey == HotkeyBinding{VK_F7, kHotkeyCtrl}));
  save(bom + "[logging]\nlevel=warn ; diagnostic\nmax_files=7\n");
  CHECK(read_config(path).logging.level == LogLevel::warn);
  CHECK(read_config(path).logging.max_files == 7);
  save(bom + "[treasure]\nenabled=1\nradius=\"35.25\" # game units\n");
  CHECK(read_config(path).treasure_range.radius == 35.25f);

  draft = defaults;
  draft.settings.x = 12;
  for (const std::string invalid : {
         "[indicator]\nx=350\nx=351\n",
         "[indicator]\nx=350\n[indicator]\nx=350\n",
         "[indicator]\nx=oops\n",
         "\xff\xfe\x01",
       }) {
    save(invalid);
    CHECK(!save_editor_config(path, defaults, draft));
    CHECK(read() == invalid);
  }

  save("[indicator]\nx=350\n");
  const auto original = read();
  CHECK(SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_READONLY));
  const auto saved = save_editor_config(path, defaults, draft);
  CHECK(SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL));
  CHECK(!saved && read() == original);
  draft.settings.scale = 5.0f;
  CHECK(!save_editor_config(path, defaults, draft));
  CHECK(read() == original);
  return 0;
}

std::vector<std::string> warnings;
std::vector<std::string> updates;

void record_log(phi::LogLevel level, const char* message) {
  if (level == phi::LogLevel::warn) {
    warnings.emplace_back(message);
  } else if (level == phi::LogLevel::debug) {
    updates.emplace_back(message);
  }
}

int test_live_diagnostics(const std::filesystem::path& ini) {
  using namespace phi;
  using namespace std::chrono_literals;
  const auto save = [&](const char* contents) { std::ofstream(ini) << contents; };
  const auto now = std::chrono::steady_clock::time_point{};
  Config initial;
  initial.treasure_range.enabled = true;
  LiveConfig live(ini.wstring(), initial, record_log);
  save("[indicator]\nx=350\n");
  CHECK(live.poll(now) == live_settings(initial));
  CHECK(warnings.empty() && updates.empty());

  save(
    "[indicator]\nx=private-text\ny=-27\nscale_percent=125\n"
    "[sound]\ncooldown_ms=\n[treasure]\nradius=30.5\n"
  );
  const auto changed = live.poll(now + 1s);
  CHECK(changed.x == initial.x && changed.sound_cooldown_ms == initial.sound_cooldown_ms);
  CHECK(warnings.size() == 2 && updates.size() == 3);
  CHECK(warnings[0].contains("indicator.x") && !warnings[0].contains("private-text"));
  CHECK(warnings[1].contains("sound.cooldown_ms"));
  CHECK(updates[0].contains("indicator.y=-27"));
  CHECK(updates[1].contains("indicator.scale_percent=125"));
  CHECK(updates[2].contains("treasure.radius=30.5"));
  CHECK(live.poll(now + 2s) == changed);
  CHECK(warnings.size() == 2 && updates.size() == 3);

  // A partial save keeps warning history. A changed invalid value only warns for its key.
  save("");
  CHECK(live.poll(now + 3s) == changed);
  save("[indicator]\nx=private-text\n[sound]\ncooldown_ms=-1\n");
  CHECK(live.poll(now + 4s) == changed);
  CHECK(warnings.size() == 3 && warnings.back().contains("sound.cooldown_ms"));
  save("[indicator]\nx=350\n[sound]\ncooldown_ms=-1\n");
  CHECK(live.poll(now + 5s) == changed);
  CHECK(warnings.size() == 3 && updates.size() == 3);
  save("[indicator]\nx=private-text\n[sound]\ncooldown_ms=-1\n");
  CHECK(live.poll(now + 6s) == changed);
  CHECK(warnings.size() == 4 && warnings.back().contains("indicator.x"));

  initial.show_icon = false;
  initial.treasure_range.enabled = false;
  LiveConfig sound_only(ini.wstring(), initial, record_log);
  save("[indicator]\nx=bad\ny=1\n[sound]\nvolume_percent=15\n[treasure]\nradius=bad\n");
  CHECK(sound_only.poll(now).sound_volume_percent == 15);
  CHECK(warnings.size() == 4 && updates.size() == 4);
  CHECK(updates.back().contains("sound.volume_percent=15"));
  return 0;
}

int test_live_hud_and_cooldown(const std::filesystem::path& ini) {
  using namespace phi;
  using namespace std::chrono_literals;
  namespace fs = std::filesystem;
  const auto save = [&](const char* contents) { std::ofstream(ini) << contents; };
  const auto now = std::chrono::steady_clock::time_point{};

  save(
    "[indicator]\nenabled=0\nshow_icon=1\nforce_show=0\nx=-40\ny=250\n"
    "scale_percent=125\nshow_delay_ms=999\n[sound]\nenabled=1\ncooldown_ms=1500\n"
  );
  const auto startup = read_config(ini.wstring());
  CHECK(!startup.enabled && startup.show_icon && startup.sound_enabled);
  CHECK(!startup.force_show && startup.x == -40 && startup.y == 250);
  CHECK(
    startup.scale == 1.25f && startup.show_delay_ms == 999 && startup.sound_cooldown_ms == 1500
  );
  LiveConfig live(ini.wstring(), startup);
  CHECK(live.poll(now) == live_settings(startup));

  // Keep the metadata unchanged and invert all startup gates. F9 does not disable INI edits.
  const auto stamp = fs::last_write_time(ini);
  const auto size = fs::file_size(ini);
  save(
    "[indicator]\nenabled=1\nshow_icon=0\nforce_show=1\nx=100\ny=-90\n"
    "scale_percent=400\nshow_delay_ms=250\n[sound]\nenabled=0\ncooldown_ms=2500\n"
  );
  fs::last_write_time(ini, stamp);
  CHECK(fs::file_size(ini) == size && fs::last_write_time(ini) == stamp);
  CHECK(live.poll(now + 999ms) == live_settings(startup));
  auto expected = live_settings(startup);
  expected.force_show = true;
  expected.x = 100;
  expected.y = -90;
  expected.scale = 4.0f;
  expected.show_delay_ms = 250;
  expected.sound_cooldown_ms = 2500;
  CHECK(live.poll(now + 1s) == expected);

  auto next = now + 2s;
  for (const auto* invalid : {
         "[indicator]\nforce_show=2\nx=2147483648\ny=-2147483649\nscale_percent=401\n"
         "show_delay_ms=60001\n[sound]\ncooldown_ms=500junk\n",
         "[indicator]\nforce_show=01\nx=10junk\ny=5.5\nscale_percent=24\n"
         "show_delay_ms=-1\n[sound]\ncooldown_ms=1.5\n",
         "[indicator]\nforce_show=1junk\nx=\ny=-\nscale_percent=150.5\n"
         "show_delay_ms=20junk\n[sound]\ncooldown_ms=-1\n",
         "",
       }) {
    save(invalid);
    CHECK(live_settings(read_config(ini.wstring())) == live_settings(Config{}));
    CHECK(live.poll(next) == expected);
    next += 1s;
  }

  // A bad coordinate leaves its previous value while valid edits still apply.
  save(
    "[indicator]\nx=invalid\ny=0\nscale_percent=25\nshow_delay_ms=0\n[sound]\ncooldown_ms=60000\n"
  );
  expected.y = 0;
  expected.scale = 0.25f;
  expected.show_delay_ms = 0;
  expected.sound_cooldown_ms = 60000;
  CHECK(live.poll(next) == expected);

  save(
    "[indicator]\nforce_show=0\nx=-2147483648\ny=2147483647\nscale_percent=25\n"
    "show_delay_ms=60000\n[sound]\ncooldown_ms=0\n"
  );
  expected.force_show = false;
  expected.x = INT_MIN;
  expected.y = INT_MAX;
  expected.show_delay_ms = 60000;
  expected.sound_cooldown_ms = 0;
  CHECK(live.poll(next + 1s) == expected);
  CHECK(live_settings(read_config(ini.wstring())) == expected);

  // Sessions started with the icon or sound off ignore edits for that feature only.
  auto disabled = startup;
  disabled.show_icon = false;
  LiveConfig sound_only(ini.wstring(), disabled);
  auto unchanged = live_settings(startup);
  unchanged.sound_cooldown_ms = 0;
  CHECK(sound_only.poll(now) == unchanged);
  disabled.show_icon = true;
  disabled.sound_enabled = false;
  LiveConfig hud_only(ini.wstring(), disabled);
  expected.sound_cooldown_ms = startup.sound_cooldown_ms;
  CHECK(hud_only.poll(now) == expected);
  return 0;
}

} // namespace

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
  if (const auto result = test_editor_save(folder)) {
    return result;
  }
  if (const auto result = test_live_diagnostics(ini)) {
    return result;
  }
  if (const auto result = test_live_hud_and_cooldown(ini)) {
    return result;
  }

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
