#include "app.hpp"
#include "app/diagnostics.hpp"
#include "features/treasure_indicator.hpp"
#include "features/treasure_sound.hpp"
#include "game/treasure_observer.hpp"
#include "game/minimap_observer.hpp"
#include "game/menu_observer.hpp"
#include "game/audio_volume_observer.hpp"
#include "game/treasure_range.hpp"
#include "game/ui_root.hpp"
#include "overlay.hpp"
#include "platform/config.hpp"
#include "platform/hotkeys.hpp"
#include "platform/logger.hpp"
#include "platform/sound.hpp"
#include <exception>
#include <optional>
#include <string>

namespace phi {

namespace {
struct ExitState {
  bool retain = false;
};

IndicatorSettings indicator_settings(const LiveSettings& settings) {
  return {settings.force_show, settings.x, settings.y, settings.scale, settings.show_delay_ms};
}

bool prepare_icon(const std::wstring& folder) {
  log(LogLevel::debug, "Startup: icon preparation begin");
  const auto path = folder + L"PirateHatHUD_treasure.png";
  if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
    if (prepare_overlay_icon(path.c_str())) {
      return true;
    }
    log(LogLevel::warn, "Could not load PirateHatHUD_treasure.png; trying the embedded icon");
  }

  if (prepare_overlay_icon(nullptr)) {
    return true;
  }
  log(LogLevel::error, "Embedded icon unavailable; continuing without graphics hooks");
  return false;
}

void report_exception(const char* message) noexcept {
  try {
    log(LogLevel::error, message);
  } catch (...) {
    // Diagnostics must never interrupt cleanup.
  }
}

class LogSession {
public:
  explicit LogSession(ExitState& exit)
    : exit_(exit) {}

  ~LogSession() noexcept {
    if (attempted_) {
      try {
        close_log();
      } catch (...) {
        exit_.retain = true;
      }
    }
  }

  void open(const std::wstring& path, const LogConfig& config) {
    attempted_ = true;
    open_log(path, config);
  }

private:
  ExitState& exit_;
  bool attempted_ = false;
};

class AppSession {
public:
  AppSession(const Config& config, ExitState& exit)
    : exit_(exit),
      indicator_(indicator_settings(live_settings(config)), config.show_icon),
      sound_policy_(config.sound_enabled, config.sound_cooldown_ms),
      enabled_(config.enabled),
      observer_(log),
      minimap_(log),
      menu_(log),
      audio_volume_(log),
      treasure_range_(log) {}

  ~AppSession() noexcept {
    finish();
  }

  void run(const Config& config, const std::wstring& folder, const std::wstring& config_path) {
    LiveConfig live_config(config_path, config, log);
    auto applied = live_settings(config);
    const bool sound_ready = config.sound_enabled && prepare_sound(folder);

    subscribe_observers();
    if (config.show_icon) {
      start_graphics(config.logging.level);
    }
    start_observers(sound_ready);

    log(LogLevel::debug, "Startup: polling loop begin");

    for (;;) {
      const auto settings = live_config.poll();
      if (settings != applied) {
        indicator_.set_settings(indicator_settings(settings));
        sound_policy_.set_cooldown(settings.sound_cooldown_ms);
        applied = settings;
      }

      if (config.treasure_range.enabled) {
        treasure_range_.poll(settings.treasure_radius);
      }
      poll_observers(sound_ready);
      indicator_.update();

      const auto actions = poll_hotkeys(config.toggle_hotkey, config.unload_hotkey);
      if (actions.toggle) {
        enabled_ = !enabled_;
        log(LogLevel::info, enabled_ ? "Mod enabled by hotkey" : "Mod disabled by hotkey");
      }

      if (config.show_icon) {
        publish_hud();
      }

      if (actions.unload) {
        log(LogLevel::info, "Stop requested by hotkey");
        break;
      }

      if (sound_ready) {
        update_sound(settings.sound_volume_percent);
      }

      // Keep menu visibility sampling responsive without busy-waiting. Windows may
      // round this timeout up according to the system timer resolution.
      Sleep(5);
    }
  }

private:
  void subscribe_observers() {
    subscription_ = observer_.subscribe([this](const TreasureStateChanged& event) {
      treasure_state_ = event.current;
      indicator_.set_treasure_state(event.current);
    });

    minimap_subscription_ = minimap_.subscribe([this](const MinimapStateChanged& event) {
      minimap_state_ = event.current;
      indicator_.set_minimap_state(event.current);
    });

    menu_subscription_ = menu_.subscribe([this](const MenuStateChanged& event) {
      menu_state_ = event.current;
      indicator_.set_menu_state(event.current);
    });

    menu_state_ = menu_.state();
    minimap_state_ = minimap_.state();
    treasure_state_ = observer_.state();
    indicator_.set_menu_state(menu_state_);
    indicator_.set_minimap_state(minimap_state_);
    indicator_.set_treasure_state(treasure_state_);
  }

  void start_graphics(LogLevel level) {
    publish_hud();
    logger_configured_ = true;
    set_overlay_log(log);
    log(LogLevel::debug, "Startup: graphics hooks begin");
    if (level <= LogLevel::debug) {
      log_graphics_modules("Graphics module snapshot before hook startup");
    }
    const bool overlay_started = start_overlay();
    exit_.retain |= overlay_started;
    log(
      overlay_started ? LogLevel::info : LogLevel::error,
      overlay_started
        ? "DX12 hooks installed; waiting for swapchain"
        : "DX12 hooks unavailable; overlay disabled"
    );
    if (level <= LogLevel::debug) {
      log_graphics_modules("Graphics module snapshot after hook startup");
    }
  }

  void start_observers(bool sound_ready) {
    log(LogLevel::debug, "Startup: treasure observer begin");
    const bool treasure_started = observer_.start();
    exit_.retain |= treasure_started;
    log(
      LogLevel::debug,
      treasure_started
        ? "Startup: treasure observer ready"
        : "Startup: treasure observer unavailable"
    );

    log(LogLevel::debug, "Startup: shared UI slot scan begin");
    const auto ui_root = resolve_ui_root();
    log(LogLevel::debug, "Startup: shared UI slot scan returned");

    log(LogLevel::debug, "Startup: minimap observer begin");
    const bool minimap_started = minimap_.start(ui_root);
    log(
      LogLevel::debug,
      minimap_started ? "Startup: minimap observer ready" : "Startup: minimap observer unavailable"
    );
    log(LogLevel::debug, "Startup: menu observer begin");
    const bool menu_started = menu_.start(ui_root);
    exit_.retain |= menu_started;
    log(
      LogLevel::debug,
      menu_started ? "Startup: menu observer ready" : "Startup: menu observer unavailable"
    );
    if (sound_ready) {
      log(LogLevel::debug, "Startup: audio volume observer begin");
      const bool audio_started = audio_volume_.start();
      log(
        LogLevel::debug,
        audio_started
          ? "Startup: audio volume observer ready"
          : "Startup: audio volume observer unavailable"
      );
    }
  }

  void poll_observers(bool sound_ready) {
    observer_.poll();
    minimap_.poll();
    menu_.poll();
    if (sound_ready) {
      audio_volume_.poll();
    }
  }

  void publish_hud() {
    const auto hud = indicator_.hud_state(enabled_);
    if (last_hud_ != hud) {
      set_overlay_hud(hud);
      last_hud_ = hud;
    }
  }

  bool prepare_sound(const std::wstring& folder) {
    const auto path = folder + L"PirateHatHUD_treasure.wav";
    const bool custom = GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
    if (custom ? sound_.prepare(path) : sound_.prepare_embedded()) {
      return true;
    }

    log(LogLevel::warn, "Embedded or custom treasure WAV invalid; sound unavailable");
    return false;
  }

  void update_sound(int volume_percent) {
    auto eligibility = SoundEligibility::blocked;
    float gain = 0.0f;
    if (
      enabled_ &&
      minimap_state_ == MinimapState::visible &&
      menu_state_ == MenuState::closed &&
      game_is_foreground()
    ) {
      const auto volume = audio_volume_.state();
      if (volume.known) {
        gain = static_cast<float>(volume.master_percent * volume.effects_percent) /
          10000.0f *
          (volume_percent / 100.0f);
      }
      eligibility = gain > 0.0f ? SoundEligibility::audible : SoundEligibility::muted;
    }

    if (eligibility != SoundEligibility::audible) {
      stop_sound();
    }
    if (sound_policy_.update(treasure_state_, eligibility) && sound_.play(gain)) {
      sound_requested_ = true;
    }
  }

  void stop_sound() noexcept {
    if (sound_requested_) {
      sound_.stop();
      sound_requested_ = false;
    }
  }

  void finish() noexcept {
    if (finished_) {
      return;
    }

    finished_ = true;
    stop_hotkeys();
    treasure_range_.stop();
    const auto observer_stop = observer_.stop();
    exit_.retain |= observer_stop.module_must_remain_loaded || !observer_stop.hooks_disabled;

    minimap_.stop();
    audio_volume_.stop();
    const auto menu_stop = menu_.stop();
    exit_.retain |= menu_stop.module_must_remain_loaded || !menu_stop.hooks_disabled;

    subscription_.reset();
    minimap_subscription_.reset();
    menu_subscription_.reset();
    stop_sound();

    // Failed starts can leave partially installed hooks; always ask both owners to stop.
    const auto overlay_stop = stop_overlay();
    exit_.retain |= overlay_stop.module_must_remain_loaded ||
      !overlay_stop.hooks_disabled ||
      !overlay_stop.callbacks_drained ||
      !overlay_stop.gpu_resources_released;

    if (logger_configured_ && overlay_stop.hooks_disabled && overlay_stop.callbacks_drained) {
      try {
        set_overlay_log(nullptr);
      } catch (...) {
        exit_.retain = true;
      }
    }
  }

  ExitState& exit_;
  TreasureIndicator indicator_;
  std::optional<HudState> last_hud_;
  TreasureSound sound_policy_;
  SoundPlayer sound_;
  bool sound_requested_ = false;
  bool enabled_;
  TreasureState treasure_state_ = TreasureState::unknown;
  MinimapState minimap_state_ = MinimapState::unknown;
  MenuState menu_state_ = MenuState::unknown;
  TreasureObserver observer_;
  MinimapObserver minimap_;
  MenuObserver menu_;
  AudioVolumeObserver audio_volume_;
  TreasureRange treasure_range_;
  Subscription menu_subscription_;
  Subscription subscription_;
  Subscription minimap_subscription_;
  bool logger_configured_ = false;
  bool finished_ = false;
};
} // namespace

AppExitDisposition run_app(HMODULE module) noexcept {
  ExitState exit;
  {
    LogSession logging(exit);

    try {
      wchar_t path[MAX_PATH]{};
      const auto length = GetModuleFileNameW(module, path, MAX_PATH);

      if (!length || length >= MAX_PATH) {
        return AppExitDisposition::unload_allowed;
      }

      std::wstring folder(path, length);
      folder.resize(folder.find_last_of(L"\\/") + 1);
      const auto config_path = folder + L"PirateHatHUD.ini";
      const auto legacy_config_path = folder + L"config.ini";
      const bool legacy_config =
        GetFileAttributesW(config_path.c_str()) == INVALID_FILE_ATTRIBUTES &&
        GetFileAttributesW(legacy_config_path.c_str()) != INVALID_FILE_ATTRIBUTES;
      const auto& selected_path = legacy_config ? legacy_config_path : config_path;
      auto config = read_config(selected_path);
      logging.open(folder, config.logging);
      log(LogLevel::info, PHI_VERSION);
      log_startup_diagnostics(module, config);

      if (legacy_config) {
        log(
          LogLevel::warn,
          "Using legacy config.ini; rename it to PirateHatHUD.ini before installing an update"
        );
      }

      if (!config.show_icon) {
        log(LogLevel::info, "Icon disabled by show_icon=0; graphics hooks skipped");
      } else if (prepare_icon(folder)) {
        log(LogLevel::debug, "Startup: icon preparation ready");
      } else {
        config.show_icon = false;
      }
      {
        AppSession session(config, exit);
        session.run(config, folder, selected_path);
      }

      log(LogLevel::info, exit.retain ? "Stopped; DLL retained" : "Stopped; DLL unload allowed");
    } catch (const std::exception& error) {
      report_exception("Application stopped after a C++ exception");
      report_exception(error.what());
    } catch (...) {
      report_exception("Application stopped after an unknown C++ exception");
    }
  }

  return exit.retain ? AppExitDisposition::retain_module : AppExitDisposition::unload_allowed;
}
} // namespace phi
