#include "app.hpp"
#include "game/treasure_observer.hpp"
#include "game/minimap_observer.hpp"
#include "game/menu_observer.hpp"
#include "game/audio_volume_observer.hpp"
#include "game/treasure_range.hpp"
#include "overlay.hpp"
#include "platform/config.hpp"
#include "platform/hotkeys.hpp"
#include "platform/logger.hpp"
#include "platform/sound.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c)) {                                                                                    \
      return __LINE__;                                                                             \
    }                                                                                              \
  } while (false)

namespace {
struct Scenario {
  std::string fail;
  std::wstring config_path;
  std::wstring sound_volume_path;
  std::wstring radius_config_path;
  std::wstring icon_path;
  std::wstring sound_path;
  bool embedded_icon = false;
  std::vector<std::string> calls;
  std::vector<std::string> messages;
  std::vector<phi::LogLevel> message_levels;
  phi::LogLevel log_level = phi::LogLevel::info;
  bool icon_valid = true;
  phi::Signal<phi::MinimapStateChanged>* minimap_signal = nullptr;
  unsigned minimap_subscriber_calls = 0;
  bool hud_visible = false;
  std::vector<phi::HudState> published_hud;
  phi::MinimapState minimap_state = phi::MinimapState::visible;
  bool force_show = false;
  bool show_icon = true;
  bool enabled = true;
  bool sound_enabled = true;
  int sound_volume_percent = 100;
  phi::TreasureRangeSettings treasure_range;
  std::vector<float> live_radii;
  unsigned range_config_constructions = 0;
  unsigned range_config_polls = 0;
  std::vector<float> applied_radii;
  std::vector<int> live_volumes;
  bool foreground = true;
  bool sound_valid = true;
  std::vector<phi::AudioVolumeState> volumes = {{true, 100, 100}};
  std::vector<float> sound_gains;
  std::vector<unsigned> sound_play_polls;
  std::vector<unsigned> toggle_polls;
  unsigned polls = 0;
  std::vector<phi::TreasureState> treasure_states = {phi::TreasureState::active};
  bool overlay_started = false;
  bool observer_started = false;
  bool observer_retained = false;
  bool menu_started = false;
  bool menu_retained = false;
  phi::MenuState menu_state = phi::MenuState::closed;
  phi::Signal<phi::MenuStateChanged>* menu_signal = nullptr;
  unsigned menu_subscriber_calls = 0;
  bool overlay_retained = false;
  bool drained = true;
  bool hooks_disabled = true;
  bool gpu_released = true;
  bool log_open = false;
  bool cleanup_order_valid = true;
  unsigned subscriber_calls = 0;
  phi::Signal<phi::TreasureStateChanged>* signal = nullptr;
} scenario;

void step(const char* name) {
  scenario.calls.emplace_back(name);

  if (scenario.fail == name) {
    throw std::runtime_error(name);
  }

  if (scenario.fail == "unknown" && std::string(name) == "poll") {
    throw 1;
  }

  if (
    scenario.fail == "diagnostics" &&
    (std::string(name) == "poll" ||
      (std::string(name) == "log" &&
        std::find(scenario.calls.begin(), scenario.calls.end(), "observer_stop") !=
          scenario.calls.end()))
  ) {
    throw std::runtime_error("diagnostic failure");
  }

  if (
    scenario.fail == "hud_runtime" &&
    std::string(name) == "hud" &&
    std::count(scenario.calls.begin(), scenario.calls.end(), "hud") > 1
  ) {
    throw std::runtime_error("HUD publication failure");
  }
}

bool has(const char* name) {
  return std::find(scenario.calls.begin(), scenario.calls.end(), name) != scenario.calls.end();
}

bool before(const char* first, const char* second) {
  return std::find(scenario.calls.begin(), scenario.calls.end(), first) <
    std::find(scenario.calls.begin(), scenario.calls.end(), second);
}

phi::AppExitDisposition run() {
  return phi::run_app(GetModuleHandleW(nullptr));
}
} // namespace

namespace phi {
struct TreasureRange::Impl {};
TreasureRange::TreasureRange(LogCallback)
  : impl_(std::make_unique<Impl>()) {}
TreasureRange::~TreasureRange() = default;
void TreasureRange::poll(float radius) {
  scenario.applied_radii.push_back(radius);
}
void TreasureRange::stop() noexcept {
  scenario.calls.emplace_back("range_stop");
}

struct AudioVolumeObserver::Impl {};
AudioVolumeObserver::AudioVolumeObserver(LogCallback)
  : impl_(std::make_unique<Impl>()) {}
AudioVolumeObserver::~AudioVolumeObserver() = default;
bool AudioVolumeObserver::start() {
  step("audio_volume_start");
  return true;
}
void AudioVolumeObserver::poll() {
  step("audio_volume_poll");
}
void AudioVolumeObserver::stop() noexcept {
  scenario.calls.emplace_back("audio_volume_stop");
}
AudioVolumeState AudioVolumeObserver::state() const {
  return scenario.volumes
    [std::min<size_t>(scenario.polls ? scenario.polls - 1 : 0, scenario.volumes.size() - 1)];
}
struct MenuObserver::Impl {
  Signal<MenuStateChanged> changes;
  bool stopped = false;
};

MenuObserver::MenuObserver(LogCallback) {
  step("menu_construct");
  impl_ = std::make_unique<Impl>();
  scenario.menu_signal = &impl_->changes;
}

MenuObserver::~MenuObserver() {
  stop();
  scenario.menu_signal = nullptr;
}

bool MenuObserver::start() {
  step("menu_start");

  return scenario.menu_started;
}

void MenuObserver::poll() {
  step("menu_poll");
  impl_->changes.publish({MenuState::unknown, scenario.menu_state});
}

ObserverStopResult MenuObserver::stop() noexcept {
  if (!impl_->stopped) {
    impl_->stopped = true;
    scenario.calls.emplace_back("menu_stop");
  }

  return {true, scenario.menu_retained};
}

MenuState MenuObserver::state() const {
  return MenuState::unknown;
}

Subscription MenuObserver::subscribe(std::function<void(const MenuStateChanged&)> callback) {
  step("menu_subscribe");

  return impl_->changes.subscribe([callback = std::move(callback)](const auto& event) {
    ++scenario.menu_subscriber_calls;
    callback(event);
  });
}

struct MinimapObserver::Impl {
  Signal<MinimapStateChanged> changes;
  bool stopped = false;
};

MinimapObserver::MinimapObserver(LogCallback) {
  step("minimap_construct");
  impl_ = std::make_unique<Impl>();
  scenario.minimap_signal = &impl_->changes;
}

MinimapObserver::~MinimapObserver() {
  stop();
  scenario.minimap_signal = nullptr;
}

bool MinimapObserver::start() {
  step("minimap_start");

  return true;
}

void MinimapObserver::poll() {
  step("minimap_poll");
  impl_->changes.publish({MinimapState::unknown, scenario.minimap_state});
}

void MinimapObserver::stop() noexcept {
  if (!impl_->stopped) {
    impl_->stopped = true;
    scenario.calls.emplace_back("minimap_stop");
    scenario.cleanup_order_valid &= scenario.log_open;
  }
}

MinimapState MinimapObserver::state() const {
  return MinimapState::unknown;
}

Subscription MinimapObserver::subscribe(std::function<void(const MinimapStateChanged&)> callback) {
  step("minimap_subscribe");

  return impl_->changes.subscribe([callback = std::move(callback)](const auto& event) {
    ++scenario.minimap_subscriber_calls;
    step("minimap_subscriber");
    callback(event);
  });
}

struct TreasureObserver::Impl {
  Signal<TreasureStateChanged> changes;
  bool stopped = false;
};

TreasureObserver::TreasureObserver(LogCallback) {
  step("observer_construct");
  impl_ = std::make_unique<Impl>();
  scenario.signal = &impl_->changes;
}

TreasureObserver::~TreasureObserver() {
  stop();
  scenario.signal = nullptr;
}

bool TreasureObserver::start() {
  step("observer_start");

  return scenario.observer_started;
}

void TreasureObserver::poll() {
  step("poll");
  const auto index = std::min<std::size_t>(scenario.polls++, scenario.treasure_states.size() - 1);
  impl_->changes.publish({TreasureState::unknown, scenario.treasure_states[index]});
}

ObserverStopResult TreasureObserver::stop() noexcept {
  if (!impl_->stopped) {
    impl_->stopped = true;
    scenario.calls.emplace_back("observer_stop");
    scenario.cleanup_order_valid &= scenario.log_open;
  }

  return {true, scenario.observer_retained};
}

TreasureState TreasureObserver::state() const {
  return TreasureState::unknown;
}

Subscription
TreasureObserver::subscribe(std::function<void(const TreasureStateChanged&)> callback) {
  step("subscribe");

  return impl_->changes.subscribe([callback = std::move(callback)](const auto& event) {
    ++scenario.subscriber_calls;

    if (scenario.fail == "subscriber") {
      throw std::runtime_error("subscriber");
    }

    callback(event);
  });
}

bool open_log(const std::wstring&, const LogConfig&) {
  scenario.log_open = true;
  step("open_log");

  return true;
}

void close_log() {
  scenario.calls.emplace_back("close_log");
  scenario.log_open = false;

  if (scenario.fail == "close_log") {
    throw std::runtime_error("close_log");
  }
}

void log(LogLevel level, const char* message) {
  scenario.messages.emplace_back(message);
  scenario.message_levels.push_back(level);
  step("log");
}

SoundVolumeConfig::SoundVolumeConfig(std::wstring path, int initial_volume)
  : path_(std::move(path)),
    volume_(initial_volume) {
  scenario.sound_volume_path = path_;
}
int SoundVolumeConfig::poll(std::chrono::steady_clock::time_point) {
  step("sound_volume_poll");
  if (!scenario.live_volumes.empty()) {
    volume_ =
      scenario.live_volumes[std::min<size_t>(scenario.polls - 1, scenario.live_volumes.size() - 1)];
  }
  return volume_;
}

Config read_config(const std::wstring& path) {
  scenario.config_path = path;
  step("config");
  Config config;
  config.force_show = scenario.force_show;
  config.show_icon = scenario.show_icon;
  config.enabled = scenario.enabled;
  config.sound_enabled = scenario.sound_enabled;
  config.sound_volume_percent = scenario.sound_volume_percent;
  config.treasure_range = scenario.treasure_range;
  config.show_delay_ms = 0;
  config.logging.level = scenario.log_level;

  return config;
}

TreasureRadiusConfig::TreasureRadiusConfig(std::wstring path, float initial_radius)
  : path_(std::move(path)),
    radius_(initial_radius) {
  scenario.radius_config_path = path_;
  ++scenario.range_config_constructions;
}
float TreasureRadiusConfig::poll(std::chrono::steady_clock::time_point) {
  step("radius_poll");
  ++scenario.range_config_polls;
  if (!scenario.live_radii.empty()) {
    radius_ = scenario.live_radii[std::min<size_t>(scenario.polls, scenario.live_radii.size() - 1)];
  }
  return radius_;
}

HotkeyActions poll_hotkeys(HotkeyBinding, HotkeyBinding) {
  step("hotkeys");

  return {
    std::ranges::find(scenario.toggle_polls, scenario.polls) != scenario.toggle_polls.end(),
    scenario.polls >= scenario.treasure_states.size()
  };
}

bool game_is_foreground() {
  return scenario.foreground;
}

void stop_hotkeys() noexcept {
  scenario.calls.emplace_back("hotkeys_stop");
}

SoundPlayer::~SoundPlayer() {
  stop();
}

bool SoundPlayer::prepare(const std::wstring& path) {
  scenario.sound_path = path;
  step("sound_prepare");

  return scenario.sound_valid;
}

bool SoundPlayer::prepare_embedded() {
  step("sound_prepare");

  return scenario.sound_valid;
}

bool SoundPlayer::play(float gain) noexcept {
  scenario.sound_gains.push_back(gain);
  scenario.sound_play_polls.push_back(scenario.polls);
  scenario.calls.emplace_back("sound_play");

  return scenario.sound_valid;
}

void SoundPlayer::stop() noexcept {
  scenario.calls.emplace_back("sound_stop");
}

bool prepare_overlay_icon(const wchar_t* path) {
  scenario.embedded_icon = path == nullptr;
  scenario.icon_path = path ? path : L"";
  step("icon");

  return scenario.icon_valid;
}

void set_overlay_hud(const HudState& hud) {
  step("hud");
  scenario.hud_visible = hud.visible;
  scenario.published_hud.push_back(hud);
}

void set_overlay_log(LogCallback logger) {
  step(logger ? "set_logger" : "clear_logger");
}

bool start_overlay() {
  step("overlay_start");

  return scenario.overlay_started;
}

OverlayStopResult stop_overlay() noexcept {
  scenario.calls.emplace_back("overlay_stop");
  scenario.cleanup_order_valid &= scenario.log_open && has("observer_stop");
  // All subscriptions must be inactive before graphics shutdown begins.
  const auto check_unsubscribed = [](auto* signal, const auto& event, const unsigned& calls) {
    const auto previous = calls;
    try {
      if (signal) {
        signal->publish(event);
      }
    } catch (...) {
      scenario.cleanup_order_valid = false;
    }
    scenario.cleanup_order_valid &= calls == previous;
  };
  check_unsubscribed(
    scenario.signal,
    TreasureStateChanged{TreasureState::active, TreasureState::unknown},
    scenario.subscriber_calls
  );
  check_unsubscribed(
    scenario.minimap_signal,
    MinimapStateChanged{MinimapState::visible, MinimapState::unknown},
    scenario.minimap_subscriber_calls
  );
  check_unsubscribed(
    scenario.menu_signal,
    MenuStateChanged{MenuState::closed, MenuState::unknown},
    scenario.menu_subscriber_calls
  );

  return {
    scenario.hooks_disabled,
    scenario.drained,
    scenario.gpu_released,
    scenario.overlay_retained
  };
}
} // namespace phi

int main() {
  using phi::AppExitDisposition;
  wchar_t module_path[MAX_PATH]{};
  CHECK(GetModuleFileNameW(nullptr, module_path, MAX_PATH) > 0);

  const auto folder = std::filesystem::path(module_path).parent_path();
  const auto config_path = folder / L"PirateHatHUD.ini";
  const auto legacy_path = folder / L"config.ini";
  const auto icon_path = folder / L"PirateHatHUD_treasure.png";
  const auto sound_path = folder / L"PirateHatHUD_treasure.wav";

  if (
    !std::filesystem::exists(config_path) &&
    !std::filesystem::exists(legacy_path) &&
    !std::filesystem::exists(icon_path) &&
    !std::filesystem::exists(sound_path)
  ) {
    struct Fixtures {
      std::vector<std::filesystem::path> paths;
      ~Fixtures() {
        for (const auto& path : paths) {
          std::error_code error;
          std::filesystem::remove(path, error);
        }
      }

      void create(const std::filesystem::path& path) {
        paths.push_back(path);

        std::ofstream file(path);
        file << "fixture";
      }
    } fixtures;
    scenario = {};
    CHECK(run() == AppExitDisposition::unload_allowed);
    CHECK(scenario.config_path == config_path.wstring());
    CHECK(scenario.embedded_icon);
    CHECK(scenario.sound_path.empty() && has("sound_prepare"));

    fixtures.create(legacy_path);
    scenario = {};
    scenario.treasure_range.enabled = true;
    CHECK(run() == AppExitDisposition::unload_allowed);
    CHECK(scenario.config_path == legacy_path.wstring());
    CHECK(scenario.sound_volume_path == legacy_path.wstring());
    CHECK(scenario.radius_config_path == legacy_path.wstring());

    fixtures.create(config_path);
    fixtures.create(icon_path);
    fixtures.create(sound_path);
    scenario = {};
    scenario.treasure_range.enabled = true;
    scenario.sound_valid = false;
    CHECK(run() == AppExitDisposition::unload_allowed);
    CHECK(scenario.config_path == config_path.wstring());
    CHECK(scenario.sound_volume_path == config_path.wstring());
    CHECK(scenario.radius_config_path == config_path.wstring());
    CHECK(!scenario.embedded_icon && scenario.icon_path == icon_path.wstring());
    CHECK(scenario.sound_path == sound_path.wstring());
    CHECK(before("sound_prepare", "poll") && scenario.hud_visible);
  }

  scenario = {};
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(scenario.cleanup_order_valid);
  CHECK(scenario.hud_visible);
  for (const auto* prefix : {"Build: source=", "Windows version: ", "Mod settings: "}) {
    CHECK(std::ranges::any_of(scenario.messages, [prefix](const auto& message) {
      return message.starts_with(prefix);
    }));
  }
  CHECK(std::ranges::any_of(scenario.messages, [](const auto& message) {
    return message.starts_with("Game EXE version: ");
  }));
  for (const auto* prefix : {"Process EXE: ", "Mod ASI: "}) {
    const auto entry = std::ranges::find_if(scenario.messages, [prefix](const auto& message) {
      return message.starts_with(prefix);
    });
    CHECK(entry != scenario.messages.end());
    CHECK(entry->substr(std::string(prefix).size()).find_first_of("\\/:") == std::string::npos);
  }
  CHECK(before("minimap_poll", "hotkeys"));
  CHECK(before("menu_poll", "hotkeys"));
  CHECK(before("overlay_start", "observer_start"));
  CHECK(before("observer_start", "minimap_start"));
  CHECK(before("minimap_start", "menu_start"));
  CHECK(before("menu_start", "audio_volume_start"));
  CHECK(before("poll", "minimap_poll"));
  CHECK(before("minimap_poll", "menu_poll"));
  CHECK(before("menu_poll", "audio_volume_poll"));
  CHECK(before("audio_volume_poll", "hotkeys"));
  CHECK(before("hotkeys_stop", "observer_stop"));
  CHECK(before("range_stop", "observer_stop"));
  CHECK(before("menu_stop", "overlay_stop"));
  CHECK(before("minimap_stop", "overlay_stop"));
  CHECK(before("observer_stop", "overlay_stop"));
  CHECK(before("observer_stop", "minimap_stop"));
  CHECK(before("minimap_stop", "audio_volume_stop"));
  CHECK(before("audio_volume_stop", "menu_stop"));
  CHECK(before("menu_stop", "sound_stop"));
  CHECK(before("overlay_stop", "clear_logger"));
  CHECK(before("clear_logger", "close_log"));
  CHECK(std::count(scenario.calls.begin(), scenario.calls.end(), "observer_stop") == 1);
  CHECK(std::count(scenario.calls.begin(), scenario.calls.end(), "overlay_stop") == 1);
  CHECK(std::count(scenario.calls.begin(), scenario.calls.end(), "hotkeys_stop") == 1);
  CHECK(!has("sound_play")); // Immediate unload suppresses audio.
  CHECK(before("sound_stop", "overlay_stop"));

  const std::string snapshot_before = "Graphics module snapshot before hook startup";
  const std::string snapshot_after = "Graphics module snapshot after hook startup";
  CHECK(std::ranges::find(scenario.messages, snapshot_before) == scenario.messages.end());
  CHECK(std::ranges::find(scenario.messages, snapshot_after) == scenario.messages.end());
  scenario = {};
  scenario.log_level = phi::LogLevel::debug;
  CHECK(run() == AppExitDisposition::unload_allowed);
  const auto before_hook = std::ranges::find(scenario.messages, snapshot_before);
  const auto after_hook = std::ranges::find(scenario.messages, snapshot_after);
  const auto hook_result =
    std::ranges::find(scenario.messages, "DX12 hooks unavailable; overlay disabled");
  CHECK(before_hook < hook_result && hook_result < after_hook);
  CHECK(after_hook != scenario.messages.end());
  CHECK(scenario.message_levels[before_hook - scenario.messages.begin()] == phi::LogLevel::debug);
  CHECK(scenario.message_levels[after_hook - scenario.messages.begin()] == phi::LogLevel::debug);

  scenario = {};
  scenario.enabled = false;
  scenario.toggle_polls = {1};
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(scenario.polls == 1 && scenario.published_hud.size() == 2);
  CHECK(!scenario.published_hud.front().visible && scenario.published_hud.back().visible);
  CHECK(!has("sound_volume_poll") && !has("sound_play"));

  scenario = {};
  scenario.enabled = false;
  scenario.sound_enabled = false;
  scenario.live_radii = {30, 40, 50};
  scenario.treasure_states =
    {phi::TreasureState::inactive, phi::TreasureState::inactive, phi::TreasureState::inactive};
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(scenario.applied_radii.empty());
  CHECK(scenario.range_config_constructions == 0 && scenario.range_config_polls == 0);
  CHECK(!scenario.hud_visible && !has("sound_play"));
  CHECK(before("range_stop", "observer_stop"));

  scenario = {};
  scenario.enabled = false;
  scenario.sound_enabled = false;
  scenario.treasure_range = {true, 30};
  scenario.live_radii = {30, 40, 50};
  scenario.treasure_states =
    {phi::TreasureState::inactive, phi::TreasureState::inactive, phi::TreasureState::inactive};
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(scenario.applied_radii == std::vector<float>({30, 40, 50}));
  CHECK(scenario.range_config_constructions == 1 && scenario.range_config_polls == 3);
  CHECK(before("radius_poll", "poll"));
  CHECK(!scenario.hud_visible && !has("sound_play"));
  CHECK(before("range_stop", "observer_stop"));

  scenario = {};
  scenario.treasure_states =
    {phi::TreasureState::active, phi::TreasureState::active, phi::TreasureState::active};
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(std::count(scenario.calls.begin(), scenario.calls.end(), "sound_play") == 1);

  for (const auto* graphics_failure : {"icon", "overlay_start", "set_logger", "hud"}) {
    scenario = {};
    scenario.show_icon = false;
    scenario.force_show = true;
    scenario.icon_valid = false;
    scenario.fail = graphics_failure;
    scenario.treasure_states =
      {phi::TreasureState::active, phi::TreasureState::active, phi::TreasureState::active};
    CHECK(run() == AppExitDisposition::unload_allowed);
    CHECK(!has("icon") && !has("overlay_start") && !has("set_logger") && !has("hud"));
    CHECK(!has("clear_logger") && !scenario.hud_visible);
    CHECK(has("observer_start") && has("minimap_start") && has("menu_start"));
    CHECK(has("audio_volume_start") && scenario.sound_gains == std::vector<float>{1.0f});
    CHECK(scenario.cleanup_order_valid);
  }

  scenario = {};
  scenario.show_icon = false;
  scenario.toggle_polls = {2, 3};
  scenario.treasure_states = {
    phi::TreasureState::inactive,
    phi::TreasureState::active,
    phi::TreasureState::inactive,
    phi::TreasureState::active,
    phi::TreasureState::active
  };
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(scenario.sound_play_polls == std::vector<unsigned>{4});
  CHECK(!scenario.hud_visible && !has("overlay_start"));
  CHECK(has("hotkeys_stop") && scenario.cleanup_order_valid);

  scenario = {};
  scenario.show_icon = false;
  scenario.enabled = false;
  scenario.treasure_states = {phi::TreasureState::active, phi::TreasureState::active};
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(!has("sound_play") && !has("overlay_start"));

  scenario = {};
  scenario.volumes = {{true, 50, 25}};
  scenario.treasure_states = {phi::TreasureState::active, phi::TreasureState::active};
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(scenario.sound_gains == std::vector<float>{0.125f});
  CHECK(before("audio_volume_poll", "sound_play"));
  CHECK(before("audio_volume_stop", "overlay_stop"));

  scenario = {};
  scenario.volumes = {{true, 50, 25}};
  scenario.sound_volume_percent = 50;
  scenario.treasure_states = {phi::TreasureState::active, phi::TreasureState::active};
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(scenario.sound_gains == std::vector<float>{0.0625f});

  scenario = {};
  scenario.sound_volume_percent = 0;
  scenario.treasure_states = {phi::TreasureState::active, phi::TreasureState::active};
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(!has("sound_play"));

  scenario = {};
  scenario.live_volumes = {0, 50, 0, 100};
  scenario.treasure_states = {
    phi::TreasureState::inactive,
    phi::TreasureState::active,
    phi::TreasureState::active,
    phi::TreasureState::active
  };
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(scenario.sound_gains == std::vector<float>{0.5f});

  for (const auto volume :
    {phi::AudioVolumeState{},
      phi::AudioVolumeState{true, 0, 100},
      phi::AudioVolumeState{true, 100, 0}}) {
    scenario = {};
    scenario.volumes = {volume, {true, 100, 100}};
    scenario.treasure_states =
      {phi::TreasureState::active, phi::TreasureState::active, phi::TreasureState::active};
    CHECK(run() == AppExitDisposition::unload_allowed);
    CHECK(!has("sound_play")); // Restoring volume does not replay the consumed notification.
  }

  for (int suppression = 0; suppression < 7; ++suppression) {
    scenario = {};
    scenario.treasure_states = {
      phi::TreasureState::inactive,
      phi::TreasureState::active,
      phi::TreasureState::active,
      phi::TreasureState::active
    };
    scenario.enabled = suppression != 1;
    scenario.sound_enabled = suppression != 2;
    scenario.foreground = suppression != 3;

    if (suppression == 4) {
      scenario.menu_state = phi::MenuState::open;
    }

    if (suppression == 5) {
      scenario.minimap_state = phi::MinimapState::hidden;
    }

    scenario.force_show = suppression == 6;
    CHECK(run() == AppExitDisposition::unload_allowed);
    CHECK(
      std::count(scenario.calls.begin(), scenario.calls.end(), "sound_play") ==
      (suppression == 0 || suppression == 6 ? 1 : 0)
    );
    CHECK(scenario.cleanup_order_valid);
  }

  scenario = {};
  scenario.sound_valid = false;
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(has("overlay_start") && has("observer_start"));

  for (const auto* failure : {
         "observer_construct",
         "subscribe",
         "hud",
         "set_logger",
         "overlay_start",
         "observer_start",
         "poll",
         "subscriber",
         "minimap_subscribe",
         "minimap_start",
         "minimap_poll",
         "minimap_subscriber",
         "menu_subscribe",
         "menu_start",
         "menu_poll",
         "hotkeys",
         "unknown",
         "diagnostics",
         "hud_runtime",
         "sound_prepare",
         "audio_volume_start",
         "audio_volume_poll",
       }) {
    scenario = {};
    scenario.fail = failure;
    CHECK(run() == AppExitDisposition::unload_allowed);
    CHECK(has("close_log"));
    CHECK(scenario.cleanup_order_valid);

    if (scenario.fail != "observer_construct") {
      CHECK(before("observer_stop", "overlay_stop"));
      CHECK(before("overlay_stop", "close_log"));
    }
  }

  for (auto state : {phi::MinimapState::hidden, phi::MinimapState::unknown}) {
    scenario = {};
    scenario.minimap_state = state;
    scenario.force_show = true;
    CHECK(run() == AppExitDisposition::unload_allowed);
    CHECK(!scenario.hud_visible);
    CHECK(scenario.cleanup_order_valid);
  }

  for (auto state : {phi::MenuState::open, phi::MenuState::unknown}) {
    scenario = {};
    scenario.menu_state = state;
    scenario.force_show = true;
    CHECK(run() == AppExitDisposition::unload_allowed);
    CHECK(!scenario.hud_visible);
    CHECK(scenario.cleanup_order_valid);
  }

  scenario = {};
  scenario.fail = "minimap_construct";
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(has("observer_stop"));
  CHECK(!has("overlay_stop"));
  CHECK(has("close_log"));

  for (const auto* failure : {"open_log", "log", "config", "icon"}) {
    scenario = {};
    scenario.fail = failure;
    CHECK(run() == AppExitDisposition::unload_allowed);
    CHECK(has("close_log") || scenario.fail == "config");
    CHECK(!has("overlay_start"));
    CHECK(!has("observer_start"));
  }

  scenario = {};
  scenario.icon_valid = false;
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(!has("observer_construct"));
  CHECK(has("close_log"));

  scenario = {};
  scenario.menu_started = true;
  CHECK(run() == AppExitDisposition::retain_module);
  CHECK(before("menu_stop", "close_log") && scenario.cleanup_order_valid);

  scenario = {};
  // The menu start returns false, while its stop result reports that it exposed hook code.
  scenario.menu_retained = true;
  CHECK(run() == AppExitDisposition::retain_module);
  CHECK(before("menu_start", "poll") && before("menu_stop", "close_log"));
  CHECK(scenario.cleanup_order_valid);

  for (int source = 0; source < 4; ++source) {
    scenario = {};
    scenario.overlay_started = source == 0;
    scenario.observer_started = source == 1;
    scenario.overlay_retained = source == 2;
    scenario.observer_retained = source == 3;
    CHECK(run() == AppExitDisposition::retain_module);
    CHECK(scenario.cleanup_order_valid);
  }

  for (const auto* failure : {"overlay_start", "observer_start", "poll", "subscriber"}) {
    scenario = {};
    scenario.fail = failure;
    scenario.overlay_retained = true;
    scenario.observer_retained = true;
    CHECK(run() == AppExitDisposition::retain_module);
    CHECK(scenario.cleanup_order_valid);
    CHECK(has("close_log"));
  }

  scenario = {};
  scenario.drained = false;
  CHECK(run() == AppExitDisposition::retain_module);
  CHECK(!has("clear_logger"));
  CHECK(has("close_log"));

  scenario = {};
  scenario.hooks_disabled = false;
  CHECK(run() == AppExitDisposition::retain_module);
  CHECK(!has("clear_logger"));
  CHECK(has("close_log"));

  scenario = {};
  scenario.gpu_released = false;
  CHECK(run() == AppExitDisposition::retain_module);

  scenario = {};
  scenario.fail = "clear_logger";
  CHECK(run() == AppExitDisposition::retain_module);
  CHECK(has("close_log"));

  scenario = {};
  scenario.fail = "close_log";
  CHECK(run() == AppExitDisposition::retain_module);
}
