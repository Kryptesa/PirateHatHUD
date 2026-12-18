#include "app.hpp"
#include "app/ui_schedule.hpp"
#include "game/treasure_observer.hpp"
#include "game/minimap_observer.hpp"
#include "game/menu_observer.hpp"
#include "game/ui_root.hpp"
#include "game/audio_volume_observer.hpp"
#include "game/treasure_range.hpp"
#include "overlay.hpp"
#include "platform/config.hpp"
#include "platform/editor_config.hpp"
#include "platform/hotkeys.hpp"
#include "platform/logger.hpp"
#include "platform/sound.hpp"
#include "render/editor.hpp"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c)) {                                                                                    \
      return __LINE__;                                                                             \
    }                                                                                              \
  } while (false)

namespace {
using HudPublications = std::vector<std::pair<unsigned, bool>>;
using phi::render::EditorAction;
using phi::render::EditorValues;

struct Scenario {
  std::string fail;
  std::wstring config_path;
  std::wstring custom_icon_path;
  bool custom_icon_valid = true;
  bool embedded_icon_valid = true;
  std::vector<std::string> calls;
  std::vector<std::string> messages;
  std::vector<std::string> warnings;
  std::vector<std::string> errors;
  phi::LogLevel log_level = phi::LogLevel::info;
  const phi::UiRootLocation* minimap_location = nullptr;
  bool shared_ui_location = false;
  phi::Signal<phi::MinimapStateChanged>* minimap_signal = nullptr;
  unsigned minimap_subscriber_calls = 0;
  phi::HudState hud;
  HudPublications hud_publications;
  phi::MinimapState minimap_state = phi::MinimapState::visible;
  bool force_show = false;
  bool show_icon = true;
  bool enabled = true;
  bool sound_enabled = true;
  int sound_cooldown_ms = 1000;
  int sound_volume_percent = 100;
  phi::TreasureRangeSettings treasure_range;
  std::wstring live_config_path;
  phi::LogCallback live_config_logger = nullptr;
  void (*edit_settings)(phi::LiveSettings&, unsigned poll) = nullptr;
  unsigned live_config_polls = 0;
  std::vector<float> applied_radii;
  bool foreground = true;
  bool sound_valid = true;
  std::vector<phi::AudioVolumeState> volumes = {{true, 100, 100}};
  std::vector<float> sound_gains;
  std::vector<unsigned> sound_play_polls;
  std::vector<unsigned> sound_stop_polls;
  std::vector<unsigned> toggle_polls;
  std::vector<unsigned> editor_polls;
  unsigned cancel_poll = 0;
  bool editor_open = false;
  EditorValues initial_editor;
  EditorValues draft;
  std::vector<EditorAction> editor_actions;
  void (*edit_draft)(EditorValues&) = nullptr;
  unsigned action_count = 0;
  bool save_ok = true;
  bool log_change_ok = true;
  std::wstring save_path;
  phi::EditorConfig baseline{};
  phi::EditorConfig saved{};
  std::vector<phi::LogLevel> changed_levels;
  unsigned polls = 0;
  unsigned input_polls = 0;
  std::vector<unsigned> ui_polls;
  std::vector<unsigned> menu_captures;
  std::vector<phi::TreasureState> treasure_states = {phi::TreasureState::active};
  bool overlay_started = false;
  bool observer_started = false;
  bool observer_retained = false;
  bool menu_retained = false;
  phi::MenuState menu_state = phi::MenuState::closed;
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
  step("range_poll");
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
  step("audio_volume_state");
  return scenario.volumes
    [std::min<size_t>(scenario.polls ? scenario.polls - 1 : 0, scenario.volumes.size() - 1)];
}

UiRootLocation resolve_ui_root() {
  step("resolve_ui_root");
  return {};
}

UiPollResult poll_ui(MinimapObserver& minimap, MenuObserver& menu) {
  step("ui_poll");
  scenario.ui_polls.push_back(scenario.polls);
  const auto map = minimap.poll();
  return {map, menu.poll(), map.walks};
}

struct MenuObserver::Impl {
  Signal<MenuStateChanged> changes;
  bool stopped = false;
};

MenuObserver::MenuObserver(LogCallback) {
  step("menu_construct");
  impl_ = std::make_unique<Impl>();
}

MenuObserver::~MenuObserver() {
  stop();
}

bool MenuObserver::start(const UiRootLocation& location) {
  step("menu_start");
  scenario.shared_ui_location = scenario.minimap_location == &location;
  scenario.minimap_location = nullptr;

  return false;
}

bool MenuObserver::capture_pending() const noexcept {
  return std::ranges::contains(scenario.menu_captures, scenario.polls);
}

MenuPoll MenuObserver::poll() {
  step("menu_poll");
  impl_->changes.publish({MenuState::unknown, scenario.menu_state});
  return {.captured = capture_pending()};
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

  return impl_->changes.subscribe(std::move(callback));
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

bool MinimapObserver::start(const UiRootLocation& location) {
  step("minimap_start");
  scenario.minimap_location = &location;

  return true;
}

UiPollStats MinimapObserver::poll() {
  step("minimap_poll");
  impl_->changes.publish({MinimapState::unknown, scenario.minimap_state});
  return {};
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

bool set_log_level(LogLevel level) {
  step("set_log_level");
  scenario.changed_levels.push_back(level);
  return scenario.log_change_ok;
}

bool copy_current_log() {
  step("copy_log");
  return true;
}

bool open_log_folder() {
  step("open_folder");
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
  if (level == LogLevel::warn) {
    scenario.warnings.emplace_back(message);
  } else if (level == LogLevel::error) {
    scenario.errors.emplace_back(message);
  }
  step("log");
}

LiveConfig::LiveConfig(std::wstring path, const Config& initial, LogCallback logger)
  : settings_(live_settings(initial)) {
  scenario.live_config_path = std::move(path);
  scenario.live_config_logger = logger;
}

LiveSettings LiveConfig::poll(std::chrono::steady_clock::time_point) {
  ++scenario.live_config_polls;
  if (scenario.save_ok && !scenario.save_path.empty()) {
    settings_ = scenario.saved.settings;
  }
  if (scenario.edit_settings) {
    scenario.edit_settings(settings_, scenario.live_config_polls);
  }
  return settings_;
}

bool save_editor_config(
  const std::wstring& path,
  const EditorConfig& baseline,
  const EditorConfig& draft
) {
  step("save_editor");
  scenario.save_path = path;
  scenario.baseline = baseline;
  scenario.saved = draft;
  return scenario.save_ok;
}

Config read_config(const std::wstring& path) {
  scenario.config_path = path;
  step("config");
  Config config;
  config.logging.level = scenario.log_level;
  config.force_show = scenario.force_show;
  config.show_icon = scenario.show_icon;
  config.enabled = scenario.enabled;
  config.sound_enabled = scenario.sound_enabled;
  config.sound_cooldown_ms = scenario.sound_cooldown_ms;
  config.sound_volume_percent = scenario.sound_volume_percent;
  config.treasure_range = scenario.treasure_range;
  config.show_delay_ms = 0;

  return config;
}

HotkeyActions poll_hotkeys(HotkeyBinding, HotkeyBinding, bool editor_available, bool editor_open) {
  step("hotkeys");
  const auto turn = ++scenario.input_polls;

  return {
    std::ranges::contains(scenario.toggle_polls, turn),
    turn >= scenario.treasure_states.size(),
    editor_available && std::ranges::contains(scenario.editor_polls, turn),
    editor_open && turn == scenario.cancel_poll,
    scenario.foreground
  };
}

bool game_is_foreground() {
  step("foreground");
  return scenario.foreground;
}

void stop_hotkeys() noexcept {
  scenario.calls.emplace_back("hotkeys_stop");
}

SoundPlayer::~SoundPlayer() {
  scenario.calls.emplace_back("sound_destroy");
}

bool SoundPlayer::prepare(const std::wstring&) {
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
  scenario.sound_stop_polls.push_back(scenario.polls);
  scenario.calls.emplace_back("sound_stop");
}

namespace render {
Editor::Editor() = default;
Editor::~Editor() = default;

bool Editor::available() const noexcept {
  return scenario.overlay_started;
}

bool Editor::show(const EditorValues& initial) {
  step("editor_show");
  scenario.editor_open = true;
  scenario.initial_editor = initial;
  scenario.draft = initial;
  return true;
}

void Editor::close(EditorResult result) noexcept {
  if (scenario.editor_open) {
    if (result == EditorResult::applied) {
      scenario.calls.emplace_back("editor_applied");
    }
    scenario.calls.emplace_back("editor_close");
    scenario.editor_open = false;
  }
}

bool Editor::active() const noexcept {
  return scenario.editor_open;
}

EditorAction Editor::poll() {
  step("editor_poll");
  const auto index = scenario.action_count++;
  if (index == 0 && scenario.edit_draft) {
    scenario.edit_draft(scenario.draft);
  }
  return index < scenario.editor_actions.size()
    ? scenario.editor_actions[index]
    : EditorAction::none;
}

const EditorValues& Editor::values() const {
  return scenario.draft;
}

void Editor::feedback(EditorMessage) {
  step("editor_feedback");
}
} // namespace render

bool prepare_overlay_icon(const wchar_t* path) {
  step("icon");
  if (path) {
    step("custom_icon");
    scenario.custom_icon_path = path;
    return scenario.custom_icon_valid;
  }
  step("embedded_icon");
  return scenario.embedded_icon_valid;
}

void set_overlay_hud(const HudState& hud) {
  step("hud");
  scenario.hud = hud;
  scenario.hud_publications.emplace_back(scenario.polls, hud.visible);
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
  const auto minimap_callbacks = scenario.minimap_subscriber_calls;

  if (scenario.minimap_signal) {
    try {
      scenario.minimap_signal->publish({MinimapState::visible, MinimapState::unknown});
    } catch (...) {
      scenario.cleanup_order_valid = false;
    }
  }

  scenario.cleanup_order_valid &= minimap_callbacks == scenario.minimap_subscriber_calls;
  const auto callbacks = scenario.subscriber_calls;

  if (scenario.signal) {
    // A token reset must take effect before graphics shutdown begins.
    try {
      scenario.signal->publish({TreasureState::active, TreasureState::unknown});
    } catch (...) {
      scenario.cleanup_order_valid = false;
    }
  }

  scenario.cleanup_order_valid &= callbacks == scenario.subscriber_calls;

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
  {
    using namespace std::chrono_literals;
    using Request = phi::UiSchedule::Request;
    phi::UiSchedule schedule;
    phi::UiDemand demand{phi::TreasureState::inactive, true, false, true};
    const phi::UiSchedule::Clock::time_point start{};
    const auto at = [&](auto offset, bool capture = false, bool revealing = false) {
      return schedule.request(start + offset, demand, capture, revealing);
    };

    // 200 input opportunities per second, including a 500 ms hold, need only 20 walks.
    unsigned walks = 0;
    for (auto elapsed = 0ms; elapsed < 1s; elapsed += 5ms) {
      const auto request = at(elapsed);
      CHECK(request == (elapsed % 50ms == 0ms ? Request::periodic : Request::skip));
      walks += request != Request::skip;
    }
    CHECK(walks == 20);
    CHECK(at(2s) == Request::periodic);
    CHECK(at(2049ms) == Request::skip);
    CHECK(at(2050ms) == Request::periodic);

    CHECK(at(2051ms, true) == Request::urgent);
    schedule.follow_up();
    CHECK(at(2052ms) == Request::urgent);
    CHECK(at(2053ms) == Request::skip);
    demand.treasure = phi::TreasureState::active;
    CHECK(at(2054ms) == Request::urgent);
    demand.enabled = false;
    CHECK(at(2055ms) == Request::urgent);
    demand.enabled = true;
    CHECK(at(2056ms) == Request::urgent);
    demand.preview = true;
    CHECK(at(2057ms) == Request::urgent);
    demand.preview = false;
    CHECK(at(2058ms) == Request::urgent);
    demand.foreground = false;
    CHECK(at(2059ms) == Request::urgent);
    demand.foreground = true;
    CHECK(at(2060ms) == Request::urgent);
    CHECK(at(2061ms, false, true) == Request::urgent);
    CHECK(at(2110ms) == Request::skip);
    CHECK(at(2111ms) == Request::periodic);
  }

  wchar_t module_path[MAX_PATH]{};
  CHECK(GetModuleFileNameW(nullptr, module_path, MAX_PATH) > 0);

  const auto folder = std::filesystem::path(module_path).parent_path();
  const auto config_path = folder / L"PirateHatHUD.ini";
  const auto legacy_path = folder / L"config.ini";
  const auto icon_path = folder / L"PirateHatHUD_treasure.png";

  if (
    !std::filesystem::exists(config_path) &&
    !std::filesystem::exists(legacy_path) &&
    !std::filesystem::exists(icon_path)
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
    CHECK(has("embedded_icon") && !has("custom_icon"));

    fixtures.create(legacy_path);
    scenario = {};
    CHECK(run() == AppExitDisposition::unload_allowed);
    CHECK(scenario.config_path == legacy_path.wstring());
    CHECK(scenario.live_config_path == scenario.config_path);

    fixtures.create(config_path);
    // Missing or damaged artwork must not disable unrelated features.
    for (const bool custom : {false, true}) {
      if (custom) {
        fixtures.create(icon_path);
      }
      for (const bool embedded_valid : {false, true}) {
        scenario = {};
        scenario.custom_icon_valid = false;
        scenario.embedded_icon_valid = embedded_valid;
        scenario.treasure_range = {true, 45};
        scenario.treasure_states.assign(3, phi::TreasureState::active);
        CHECK(run() == AppExitDisposition::unload_allowed);
        CHECK(std::ranges::count(scenario.calls, "embedded_icon") == 1);
        CHECK(std::ranges::count(scenario.calls, "custom_icon") == (custom ? 1 : 0));
        if (custom) {
          CHECK(scenario.custom_icon_path == icon_path.wstring());
          CHECK(before("custom_icon", "embedded_icon"));
        }
        const auto warnings = std::ranges::count_if(scenario.warnings, [](const auto& text) {
          return text.contains("PirateHatHUD_treasure.png");
        });
        CHECK(warnings == (custom ? 1 : 0));
        const auto errors = std::ranges::count_if(scenario.errors, [](const auto& text) {
          return text.contains("Embedded icon");
        });
        CHECK(errors == (embedded_valid ? 0 : 1));

        if (embedded_valid) {
          CHECK(before("embedded_icon", "overlay_start"));
          CHECK(has("overlay_start") && scenario.hud.visible);
        } else {
          CHECK(!has("overlay_start") && !has("set_logger") && !has("hud"));
        }
        CHECK(has("observer_start") && has("minimap_start") && has("menu_start"));
        CHECK(scenario.sound_play_polls == std::vector<unsigned>{1});
        CHECK(scenario.applied_radii == std::vector<float>(3, 45));
        CHECK(has("hotkeys") && has("hotkeys_stop") && has("range_stop"));
        CHECK(scenario.cleanup_order_valid && has("close_log"));
      }
    }

    scenario = {};
    CHECK(run() == AppExitDisposition::unload_allowed);
    CHECK(scenario.config_path == config_path.wstring());
    CHECK(scenario.live_config_path == scenario.config_path);
    CHECK(!has("embedded_icon") && scenario.custom_icon_path == icon_path.wstring());
  }

  scenario = {};
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(scenario.cleanup_order_valid);
  CHECK(scenario.live_config_logger == phi::log);
  CHECK(scenario.hud.visible);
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
  CHECK(before("hud", "overlay_start"));
  CHECK(std::ranges::count(scenario.calls, "resolve_ui_root") == 1);
  CHECK(before("resolve_ui_root", "minimap_start"));
  CHECK(before("minimap_start", "menu_start") && scenario.shared_ui_location);
  CHECK(before("poll", "minimap_poll"));
  CHECK(before("minimap_poll", "menu_poll"));
  CHECK(before("audio_volume_poll", "minimap_poll"));
  CHECK(before("hotkeys", "poll"));
  CHECK(before("hotkeys_stop", "observer_stop"));
  CHECK(before("range_stop", "observer_stop"));
  CHECK(before("menu_stop", "overlay_stop"));
  CHECK(before("minimap_stop", "overlay_stop"));
  CHECK(before("observer_stop", "overlay_stop"));
  CHECK(before("overlay_stop", "clear_logger"));
  CHECK(before("clear_logger", "close_log"));
  CHECK(std::count(scenario.calls.begin(), scenario.calls.end(), "observer_stop") == 1);
  CHECK(std::count(scenario.calls.begin(), scenario.calls.end(), "overlay_stop") == 1);
  CHECK(std::count(scenario.calls.begin(), scenario.calls.end(), "hotkeys_stop") == 1);
  CHECK(!has("sound_play") && !has("sound_stop")); // Immediate unload suppresses audio.

  constexpr auto before_hooks = "Graphics module snapshot before hook startup";
  constexpr auto after_hooks = "Graphics module snapshot after hook startup";
  CHECK(std::ranges::count(scenario.messages, before_hooks) == 0);
  CHECK(std::ranges::count(scenario.messages, after_hooks) == 0);
  for (bool show_icon : {false, true}) {
    scenario = {};
    scenario.log_level = phi::LogLevel::debug;
    scenario.show_icon = show_icon;
    CHECK(run() == AppExitDisposition::unload_allowed);
    CHECK(std::ranges::count(scenario.messages, before_hooks) == (show_icon ? 1 : 0));
    CHECK(std::ranges::count(scenario.messages, after_hooks) == (show_icon ? 1 : 0));
  }

  // A new detection must recheck the minimap before allowing either HUD or sound.
  scenario = {};
  scenario.treasure_states = {
    phi::TreasureState::inactive,
    phi::TreasureState::active,
    phi::TreasureState::active,
    phi::TreasureState::active
  };
  scenario.edit_settings = [](phi::LiveSettings&, unsigned turn) {
    scenario.minimap_state = turn == 2 ? phi::MinimapState::hidden : phi::MinimapState::visible;
  };
  scenario.menu_captures = {3};
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(scenario.ui_polls == std::vector<unsigned>({1, 2, 3, 4}));
  CHECK(scenario.hud_publications == HudPublications({{0, false}, {3, true}}));
  CHECK(!has("sound_play"));

  // Never publish a newly ready HUD against stale visibility, even without a hook.
  scenario = {};
  scenario.treasure_states.assign(3, phi::TreasureState::active);
  scenario.edit_settings = [](phi::LiveSettings& settings, unsigned turn) {
    settings.show_delay_ms = turn == 1 ? 60000 : 0;
    if (turn == 2) {
      scenario.minimap_state = phi::MinimapState::unknown;
    }
  };
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(std::ranges::contains(scenario.ui_polls, 2u));
  CHECK(scenario.hud_publications == HudPublications({{0, false}}));

  // Recheck on focus return before the first eligible notification.
  scenario = {};
  scenario.foreground = false;
  scenario.treasure_states.assign(3, phi::TreasureState::active);
  scenario.edit_settings = [](phi::LiveSettings&, unsigned turn) {
    if (turn == 1) {
      scenario.foreground = true;
    } else {
      scenario.menu_state = phi::MenuState::open;
    }
  };
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(std::ranges::contains(scenario.ui_polls, 2u));
  CHECK(!has("sound_play"));

  // A capture on turn two requests a follow-up for a close with no second hook.
  for (const auto level : {phi::LogLevel::info, phi::LogLevel::debug}) {
    scenario = {};
    scenario.log_level = level;
    scenario.menu_captures = {2};
    scenario.treasure_states.assign(4, phi::TreasureState::active);
    scenario.edit_settings = [](phi::LiveSettings&, unsigned turn) {
      scenario.menu_state = turn < 3 ? phi::MenuState::open : phi::MenuState::closed;
      scenario.minimap_state = turn < 3 ? phi::MinimapState::hidden : phi::MinimapState::visible;
    };
    CHECK(run() == AppExitDisposition::unload_allowed);
    CHECK(scenario.input_polls == 4);
    CHECK(scenario.ui_polls.size() >= 3 && scenario.ui_polls.size() <= 4);
    CHECK(scenario.ui_polls[0] == 1 && scenario.ui_polls[1] == 2 && scenario.ui_polls[2] == 3);
    CHECK(std::ranges::count(scenario.calls, "menu_poll") == scenario.ui_polls.size());
    CHECK(std::ranges::count(scenario.calls, "minimap_poll") == scenario.ui_polls.size());
    CHECK(scenario.hud_publications == HudPublications({{0, false}, {3, true}}));
    CHECK(scenario.sound_play_polls == std::vector<unsigned>{3});
  }

  scenario = {};
  scenario.enabled = false;
  scenario.sound_enabled = false;
  const auto edit_radius = [](phi::LiveSettings& settings, unsigned poll) {
    settings.treasure_radius = std::array{30.0f, 40.0f, 50.0f}.at(poll - 1);
  };
  scenario.edit_settings = edit_radius;
  scenario.treasure_states =
    {phi::TreasureState::inactive, phi::TreasureState::inactive, phi::TreasureState::inactive};
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(scenario.applied_radii.empty());
  CHECK(!has("audio_volume_start") && !has("audio_volume_poll"));
  CHECK(!scenario.hud.visible && !has("sound_play"));
  CHECK(scenario.hud_publications == HudPublications({{0, false}}));
  CHECK(before("range_stop", "observer_stop"));

  scenario = {};
  scenario.enabled = false;
  scenario.sound_enabled = false;
  scenario.treasure_range = {true, 30};
  scenario.edit_settings = edit_radius;
  scenario.treasure_states =
    {phi::TreasureState::inactive, phi::TreasureState::inactive, phi::TreasureState::inactive};
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(scenario.applied_radii == std::vector<float>({30, 40, 50}));
  CHECK(before("range_poll", "poll"));
  CHECK(scenario.live_config_polls == 3);
  CHECK(!scenario.hud.visible && !has("sound_play"));
  CHECK(before("range_stop", "observer_stop"));

  scenario = {};
  scenario.treasure_states =
    {phi::TreasureState::active, phi::TreasureState::active, phi::TreasureState::active};
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(std::count(scenario.calls.begin(), scenario.calls.end(), "sound_play") == 1);
  CHECK(scenario.hud_publications == HudPublications({{0, false}, {1, true}}));
  CHECK(std::ranges::count(scenario.calls, "resolve_ui_root") == 1);
  CHECK(scenario.shared_ui_location);
  CHECK(scenario.sound_stop_polls == std::vector<unsigned>{3});
  CHECK(before("sound_stop", "overlay_stop"));

  // Only actual visibility changes reach the renderer, even across repeated samples.
  scenario = {};
  scenario.treasure_states = {
    phi::TreasureState::active,
    phi::TreasureState::active,
    phi::TreasureState::inactive,
    phi::TreasureState::inactive,
    phi::TreasureState::active,
    phi::TreasureState::active
  };
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(
    scenario.hud_publications == HudPublications({{0, false}, {1, true}, {3, false}, {5, true}})
  );

  const auto open_editor = [] {
    scenario = {};
    scenario.overlay_started = true;
    scenario.editor_polls = {1};
    scenario.treasure_states.assign(6, phi::TreasureState::inactive);
    scenario.edit_draft = [](EditorValues& draft) {
      draft.preview.x = 510;
      draft.preview.y = -220;
      draft.preview.scale = 1.5f;
      draft.delay_ms = 250;
      draft.volume = 25;
      draft.cooldown_ms = 750;
      draft.radius = 45;
      draft.level = phi::LogLevel::debug;
    };
  };

  // The renderer owns the preview. Neither dragging nor cancellation changes the live HUD.
  enum class Dismiss { button, escape, hold };
  for (const auto dismiss : {Dismiss::button, Dismiss::escape, Dismiss::hold}) {
    open_editor();
    scenario.enabled = false;
    scenario.treasure_states.assign(5, phi::TreasureState::active);
    if (dismiss == Dismiss::button) {
      scenario.editor_actions = {EditorAction::none, EditorAction::cancel};
    } else if (dismiss == Dismiss::escape) {
      scenario.cancel_poll = 3;
    } else {
      scenario.editor_polls.push_back(3);
    }
    CHECK(run() == AppExitDisposition::retain_module);
    CHECK(scenario.initial_editor.preview.visible);
    CHECK(scenario.initial_editor.volume == 100 && scenario.initial_editor.sound_available);
    CHECK(!scenario.initial_editor.radius_available);
    CHECK(scenario.hud_publications == HudPublications({{0, false}}));
    CHECK(scenario.hud == phi::HudState{});
    CHECK(!has("save_editor") && !has("set_log_level") && !has("sound_play"));
    CHECK(!has("editor_applied"));
    CHECK(!scenario.editor_open && before("editor_close", "overlay_stop"));
  }

  open_editor();
  scenario.treasure_range = {true, 20};
  scenario.editor_actions = {EditorAction::none, EditorAction::apply};
  CHECK(run() == AppExitDisposition::retain_module);
  CHECK(scenario.initial_editor.radius_available && scenario.initial_editor.radius == 20);
  CHECK(scenario.save_path == scenario.config_path);
  CHECK(scenario.baseline.settings.treasure_radius == 20);
  CHECK(scenario.baseline.settings.sound_volume_percent == 100);
  CHECK(scenario.baseline.level == phi::LogLevel::info);
  CHECK(scenario.saved.settings.x == 510 && scenario.saved.settings.y == -220);
  CHECK(scenario.saved.settings.scale == 1.5f && !scenario.saved.settings.force_show);
  CHECK(scenario.saved.settings.show_delay_ms == 250);
  CHECK(scenario.saved.settings.sound_volume_percent == 25);
  CHECK(scenario.saved.settings.sound_cooldown_ms == 750);
  CHECK(scenario.saved.settings.treasure_radius == 45);
  CHECK(scenario.saved.level == phi::LogLevel::debug);
  CHECK(scenario.changed_levels == std::vector<phi::LogLevel>{phi::LogLevel::debug});
  CHECK(before("save_editor", "set_log_level") && before("set_log_level", "editor_applied"));
  CHECK(before("editor_applied", "editor_close") && !scenario.editor_open);
  CHECK(!scenario.applied_radii.empty() && scenario.applied_radii.back() == 45);
  CHECK(!scenario.hud.visible);

  // Failed Apply leaves the draft editable and the previous runtime values intact.
  open_editor();
  scenario.save_ok = false;
  scenario.treasure_range = {true, 20};
  scenario.editor_actions = {EditorAction::apply, EditorAction::apply, EditorAction::cancel};
  CHECK(run() == AppExitDisposition::retain_module);
  CHECK(std::ranges::count(scenario.calls, "save_editor") == 2);
  CHECK(before("save_editor", "editor_feedback") && before("editor_feedback", "editor_close"));
  CHECK(scenario.saved.settings.x == 510 && scenario.saved.settings.treasure_radius == 45);
  CHECK(!has("set_log_level") && !scenario.editor_open);
  CHECK(!has("editor_applied"));
  CHECK(scenario.applied_radii == std::vector<float>(6, 20));
  CHECK(scenario.hud == phi::HudState{});

  open_editor();
  scenario.editor_actions = {
    EditorAction::test_sound,
    EditorAction::copy_log,
    EditorAction::open_folder,
    EditorAction::cancel
  };
  CHECK(run() == AppExitDisposition::retain_module);
  CHECK(scenario.sound_gains == std::vector<float>{0.25f});
  CHECK(scenario.sound_play_polls == std::vector<unsigned>{2});
  CHECK(has("copy_log") && has("open_folder") && !has("save_editor"));

  // A test clip is still playing when volume changes on the next poll.
  for (const auto volume : {
         phi::AudioVolumeState{true, 0, 100},
         phi::AudioVolumeState{true, 100, 0},
         phi::AudioVolumeState{false, 100, 100},
       }) {
    open_editor();
    scenario.editor_actions =
      {EditorAction::test_sound, EditorAction::none, EditorAction::none, EditorAction::cancel};
    scenario.volumes = {{true, 100, 100}, {true, 100, 100}, volume};
    CHECK(run() == AppExitDisposition::retain_module);
    CHECK(scenario.sound_play_polls == std::vector<unsigned>{2});
    CHECK(scenario.sound_stop_polls == std::vector<unsigned>{3});
  }

  // Opening Explorer suspends the draft until the next hold, including its conflict baseline.
  open_editor();
  scenario.editor_polls.push_back(3);
  scenario.editor_actions = {EditorAction::open_folder, EditorAction::apply};
  CHECK(run() == AppExitDisposition::retain_module);
  CHECK(scenario.initial_editor.preview.x == 510);
  CHECK(scenario.baseline.settings.x == 350 && scenario.saved.settings.x == 510);
  CHECK(std::ranges::count(scenario.calls, "editor_close") == 2);

  // The INI can be saved even if the logger rejects a new level.
  open_editor();
  scenario.log_change_ok = false;
  scenario.editor_actions = {EditorAction::apply, EditorAction::cancel};
  CHECK(run() == AppExitDisposition::retain_module);
  CHECK(before("set_log_level", "editor_feedback") && !has("editor_applied"));
  CHECK(before("editor_feedback", "editor_close"));

  // A mute committed on the detection tick is effective before sound dispatch.
  open_editor();
  scenario.edit_draft = [](EditorValues& draft) { draft.volume = 0; };
  scenario.treasure_states[1] = phi::TreasureState::active;
  scenario.editor_actions = {EditorAction::apply};
  CHECK(run() == AppExitDisposition::retain_module);
  CHECK(!has("sound_play") && scenario.saved.settings.sound_volume_percent == 0);
  CHECK(has("editor_applied") && !has("set_log_level"));

  // Detections during preview must not replay when the editor closes.
  open_editor();
  scenario.treasure_states.assign(6, phi::TreasureState::active);
  scenario.editor_actions = {EditorAction::none, EditorAction::cancel};
  CHECK(run() == AppExitDisposition::retain_module);
  CHECK(!has("sound_play"));

  // An unload during a preview releases the editor before graphics shutdown.
  open_editor();
  CHECK(run() == AppExitDisposition::retain_module);
  CHECK(!scenario.editor_open && before("editor_close", "overlay_stop"));
  CHECK(!has("save_editor"));

  open_editor();
  scenario.overlay_started = false;
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(!has("editor_show"));

  // A single edit moves and scales the visible icon without replaying the notification.
  scenario = {};
  scenario.sound_cooldown_ms = 0;
  scenario.treasure_states.assign(4, phi::TreasureState::active);
  scenario.edit_settings = [](phi::LiveSettings& settings, unsigned poll) {
    if (poll == 2) {
      settings.x = 123;
      settings.y = -456;
      settings.scale = 1.5f;
    }
  };
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(scenario.hud_publications == HudPublications({{0, false}, {1, true}, {2, true}}));
  CHECK((scenario.hud == phi::HudState{true, 123, -456, 1.5f}));
  CHECK(scenario.sound_play_polls == std::vector<unsigned>{1});

  // F9 stays off across a preview edit. The preview never counts as a detection.
  const auto edit_preview = [](phi::LiveSettings& settings, unsigned poll) {
    settings.force_show = poll >= 2 && poll < 5;
  };
  scenario = {};
  scenario.treasure_states.assign(6, phi::TreasureState::inactive);
  scenario.edit_settings = edit_preview;
  scenario.toggle_polls = {1, 3};
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(scenario.hud_publications == HudPublications({{0, false}, {3, true}, {5, false}}));
  CHECK(!has("sound_play"));

  struct PreviewGate {
    phi::MenuState menu = phi::MenuState::closed;
    phi::MinimapState minimap = phi::MinimapState::visible;
    bool show_icon = true;
  };
  for (const auto gate : {
         PreviewGate{.menu = phi::MenuState::open},
         PreviewGate{.menu = phi::MenuState::unknown},
         PreviewGate{.minimap = phi::MinimapState::hidden},
         PreviewGate{.minimap = phi::MinimapState::unknown},
         PreviewGate{.show_icon = false},
       }) {
    scenario = {};
    scenario.treasure_states.assign(4, phi::TreasureState::inactive);
    scenario.edit_settings = edit_preview;
    scenario.menu_state = gate.menu;
    scenario.minimap_state = gate.minimap;
    scenario.show_icon = gate.show_icon;
    CHECK(run() == AppExitDisposition::unload_allowed);
    CHECK(!has("sound_play"));
    if (scenario.show_icon) {
      CHECK(scenario.hud_publications == HudPublications({{0, false}}));
    } else {
      CHECK(!has("hud") && !has("overlay_start"));
    }
  }

  // Shorten a pending wait, then extend the delay without hiding an already visible HUD.
  scenario = {};
  scenario.treasure_states.assign(5, phi::TreasureState::active);
  scenario.edit_settings = [](phi::LiveSettings& settings, unsigned poll) {
    settings.show_delay_ms = poll == 3 ? 0 : 60000;
  };
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(scenario.hud_publications == HudPublications({{0, false}, {3, true}}));
  CHECK(scenario.sound_play_polls == std::vector<unsigned>{1});

  scenario = {};
  scenario.sound_enabled = false;
  scenario.treasure_states = {phi::TreasureState::active, phi::TreasureState::active};
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(scenario.hud.visible);
  CHECK(!has("sound_prepare") && !has("audio_volume_start"));
  CHECK(!has("audio_volume_poll") && !has("audio_volume_state"));
  CHECK(!has("foreground") && !has("sound_play") && !has("sound_stop"));

  for (const auto* graphics_failure : {"icon", "overlay_start", "set_logger", "hud"}) {
    scenario = {};
    scenario.show_icon = false;
    scenario.force_show = true;
    scenario.custom_icon_valid = false;
    scenario.embedded_icon_valid = false;
    scenario.fail = graphics_failure;
    scenario.treasure_states =
      {phi::TreasureState::active, phi::TreasureState::active, phi::TreasureState::active};
    CHECK(run() == AppExitDisposition::unload_allowed);
    CHECK(!has("icon") && !has("overlay_start") && !has("set_logger") && !has("hud"));
    CHECK(!has("clear_logger") && !scenario.hud.visible);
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
  CHECK(!scenario.hud.visible && !has("overlay_start"));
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
  CHECK(!has("sound_play") && !has("sound_stop"));

  scenario = {};
  scenario.treasure_range = {true, 15};
  scenario.edit_settings = [](phi::LiveSettings& settings, unsigned poll) {
    settings.treasure_radius = std::array{20.0f, 30.0f, 40.0f, 50.0f}.at(poll - 1);
    settings.sound_volume_percent = std::array{0, 50, 0, 100}.at(poll - 1);
  };
  scenario.treasure_states = {
    phi::TreasureState::inactive,
    phi::TreasureState::active,
    phi::TreasureState::active,
    phi::TreasureState::active
  };
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(scenario.sound_gains == std::vector<float>{0.5f});
  CHECK(scenario.sound_stop_polls == std::vector<unsigned>{3});
  CHECK(scenario.applied_radii == std::vector<float>({20, 30, 40, 50}));
  CHECK(scenario.live_config_polls == 4);

  // An unrelated HUD edit preserves the cooldown. Shortening it allows a new detection.
  scenario = {};
  scenario.sound_cooldown_ms = 60000;
  scenario.treasure_states = {
    phi::TreasureState::active,
    phi::TreasureState::inactive,
    phi::TreasureState::active,
    phi::TreasureState::active,
    phi::TreasureState::inactive,
    phi::TreasureState::active,
    phi::TreasureState::active
  };
  scenario.edit_settings = [](phi::LiveSettings& settings, unsigned poll) {
    if (poll == 2) {
      settings.x = 500;
    }
    if (poll == 4) {
      settings.sound_cooldown_ms = 0;
    }
  };
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(scenario.sound_play_polls == std::vector<unsigned>({1, 6}));

  // The muted first detection is consumed. The next detection can notify immediately.
  const std::vector<phi::TreasureState> muted_then_reactivated = {
    phi::TreasureState::active,
    phi::TreasureState::active,
    phi::TreasureState::inactive,
    phi::TreasureState::active,
    phi::TreasureState::active
  };
  scenario = {};
  scenario.sound_cooldown_ms = 60000;
  scenario.edit_settings = [](phi::LiveSettings& settings, unsigned poll) {
    settings.sound_volume_percent = poll == 1 ? 0 : 100;
  };
  scenario.treasure_states = muted_then_reactivated;
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(scenario.sound_play_polls == std::vector<unsigned>{4});

  for (const auto volume :
    {phi::AudioVolumeState{},
      phi::AudioVolumeState{true, 0, 100},
      phi::AudioVolumeState{true, 100, 0}}) {
    scenario = {};
    scenario.sound_cooldown_ms = 60000;
    scenario.volumes = {volume, {true, 100, 100}};
    scenario.treasure_states = muted_then_reactivated;
    CHECK(run() == AppExitDisposition::unload_allowed);
    CHECK(scenario.sound_play_polls == std::vector<unsigned>{4});
  }

  // Stop each queued play once, even across many suppressed polls and shutdown.
  scenario = {};
  scenario.sound_cooldown_ms = 0;
  scenario.treasure_range = {true, 30};
  scenario.toggle_polls = {2, 6, 8};
  scenario.treasure_states.assign(11, phi::TreasureState::active);
  scenario.treasure_states[5] = phi::TreasureState::inactive;
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(scenario.sound_play_polls == std::vector<unsigned>({1, 7}));
  CHECK(scenario.sound_stop_polls == std::vector<unsigned>({2, 8}));
  CHECK(
    scenario.hud_publications ==
    HudPublications({{0, false}, {1, true}, {2, false}, {7, true}, {8, false}})
  );
  CHECK(scenario.applied_radii == std::vector<float>(11, 30));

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
    if (!has("sound_play")) {
      CHECK(!has("sound_stop"));
    }
    CHECK(scenario.cleanup_order_valid);
  }

  scenario = {};
  scenario.sound_valid = false;
  scenario.treasure_states = {phi::TreasureState::active, phi::TreasureState::active};
  CHECK(run() == AppExitDisposition::unload_allowed);
  CHECK(has("overlay_start") && has("observer_start") && scenario.hud.visible);
  CHECK(has("sound_prepare") && !has("audio_volume_start") && !has("audio_volume_poll"));
  CHECK(!has("audio_volume_state") && !has("sound_play") && !has("sound_stop"));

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
         "resolve_ui_root",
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
    CHECK(!scenario.hud.visible);
    CHECK(scenario.cleanup_order_valid);
  }

  for (auto state : {phi::MenuState::open, phi::MenuState::unknown}) {
    scenario = {};
    scenario.menu_state = state;
    scenario.force_show = true;
    CHECK(run() == AppExitDisposition::unload_allowed);
    CHECK(!scenario.hud.visible);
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

  for (int source = 0; source < 5; ++source) {
    scenario = {};
    scenario.overlay_started = source == 0;
    scenario.observer_started = source == 1;
    scenario.overlay_retained = source == 2;
    scenario.observer_retained = source == 3;
    scenario.menu_retained = source == 4;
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
