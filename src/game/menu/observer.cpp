#include "game/menu_observer.hpp"
#include "game/menu/memory.hpp"
#include "game/menu/capture.hpp"
#include "game/menu/publication.hpp"
#include "game/shared/ui_poll.hpp"
#include "game/shared/observer_hooks.hpp"
#include "game/menu/scan.hpp"
#include <Windows.h>
#include <safetyhook.hpp>
#include <atomic>
#include <functional>

namespace phi {

namespace {
std::atomic<bool> g_claimed{false};
std::atomic<bool> g_capturing{false};
std::atomic<uintptr_t> g_root{0};
detail::MenuCapture g_events;

void capture_open(safetyhook::Context& ctx) {
  if (
    g_capturing.load(std::memory_order_acquire) && ctx.rbx == g_root.load(std::memory_order_acquire)
  ) {
    g_events.record(true);
  }
}

void capture_close(safetyhook::Context& ctx) {
  if (
    g_capturing.load(std::memory_order_acquire) && ctx.rcx == g_root.load(std::memory_order_acquire)
  ) {
    g_events.record(false);
  }
}
} // namespace

void detail::MenuPublication::publish(std::optional<MenuState> value, LogCallback logger) {
  if (!value) {
    return;
  }
  current = *value;
  if (current == published_) {
    return;
  }

  const auto previous = published_;
  published_ = current;
  if (logger) {
    logger(
      LogLevel::debug,
      current == MenuState::open
        ? "Menu open"
        : current == MenuState::closed
          ? "Menu closed"
          : "Menu unknown; icon hidden"
    );
  }
  changes.publish({previous, current});
}

struct MenuObserver::Impl {
  detail::ObserverHooks<safetyhook::MidHook> hooks;
  detail::MenuPublication state;
  uintptr_t module = 0;
  uintptr_t state_offset = 0;
  detail::UiIdentityCache identities;
  detail::UiLayoutSelection layout_selection;
  uint64_t consumed = 0;
  bool claimed = false;
  bool running = false;
  LogCallback logger = nullptr;

  void log_debug(const char* message) const {
    if (logger) {
      logger(LogLevel::debug, message);
    }
  }

  uintptr_t resolve_root() {
    detail::UiMemoryReader read(identities.stats);
    return layout_selection.sample(
      detail::UiLayoutSelection::Clock::now(),
      uintptr_t{0},
      [&](detail::UiLayout candidate) {
        return detail::find_menu_root(module, std::ref(read), &identities, candidate);
      }
    );
  }

  void log_layout() {
    const auto selected = layout_selection.layout();
    if (logger && selected) {
      logger(
        LogLevel::info,
        *selected == detail::UiLayout::original
          ? "Menu UI layout selected: original"
          : "Menu UI layout selected: expanded"
      );
    }
  }
};

MenuObserver::MenuObserver(LogCallback logger)
  : impl_(std::make_unique<Impl>()) {
  impl_->logger = logger;
}

MenuObserver::~MenuObserver() {
  stop();
}

bool MenuObserver::start(const UiRootLocation& location) {
  auto& impl = *impl_;

  if (impl.running) {
    return true;
  }

  if (impl.hooks.result().module_must_remain_loaded) {
    return false;
  }

  if (!location.available()) {
    if (impl.logger) {
      impl.logger(LogLevel::warn, "Menu observer unavailable: executable/root slot invalid");
    }
    return false;
  }

  bool available = false;

  if (!g_claimed.compare_exchange_strong(available, true)) {
    return false;
  }

  impl.claimed = true;
  impl.log_debug("Menu instruction scan begin");
  const auto scan = find_menu_hook_sites(reinterpret_cast<HMODULE>(location.module_));
  impl.log_debug("Menu instruction scan returned");

  if (scan.status != ScanStatus::found) {
    if (impl.logger) {
      impl.logger(
        LogLevel::warn,
        "Menu hooks unavailable: instruction pair missing, ambiguous or invalid image"
      );
    }

    stop();

    return false;
  }

  impl.module = location.module_;
  impl.identities = detail::make_ui_identity_cache(impl.module);
  impl.identities.root_slot = location.slot_;
  impl.state_offset = scan.state_offset;
  impl.log_debug("Menu initial state sample begin");
  const auto root = impl.resolve_root();
  impl.log_layout();
  g_root.store(root, std::memory_order_release);
  impl.state.current = detail::sample_menu(root, impl.state_offset, detail::read_memory);
  impl.log_debug("Menu initial state sample ready");
  impl.log_debug("Menu enter hook creation begin");
  auto clear = safetyhook::MidHook::create(
    reinterpret_cast<void*>(scan.sites.enter),
    capture_close,
    safetyhook::MidHook::StartDisabled
  );

  if (!clear) {
    impl.log_debug("Menu enter hook creation failed");
    stop();

    return false;
  }

  impl.hooks.hooks().enter = std::move(*clear);
  impl.log_debug("Menu enter hook creation ready");
  impl.log_debug("Menu leave hook creation begin");
  auto set = safetyhook::MidHook::create(
    reinterpret_cast<void*>(scan.sites.leave),
    capture_open,
    safetyhook::MidHook::StartDisabled
  );

  if (!set) {
    impl.log_debug("Menu leave hook creation failed");
    stop();

    return false;
  }

  impl.hooks.hooks().leave = std::move(*set);
  impl.log_debug("Menu leave hook creation ready");
  g_events.reset();
  g_capturing.store(true, std::memory_order_release);

  if (!impl.hooks.enable(impl.logger, "Menu")) {
    stop();

    return false;
  }

  impl.running = true;

  if (impl.logger) {
    impl.logger(LogLevel::info, "Menu hooks active; UI slot and state offset resolved from code");
  }

  return true;
}

bool MenuObserver::capture_pending() const noexcept {
  return impl_->running && g_events.pending_since(impl_->consumed);
}

detail::UiBinding MenuObserver::binding() {
  return {impl_->running ? impl_->module : 0, impl_->identities, impl_->layout_selection};
}

MenuPoll MenuObserver::poll() {
  auto& impl = *impl_;
  if (!impl.running) {
    impl.state.publish(MenuState::unknown, impl.logger);
    return {};
  }

  const auto previous = impl.layout_selection.layout();
  impl.identities.stats = {};
  MenuPoll result;
  const auto value = sample(impl.resolve_root(), result);
  result.stats = impl.identities.stats;
  publish(value, previous != impl.layout_selection.layout());
  return result;
}

void MenuObserver::publish(std::optional<MenuState> value, bool layout_changed) {
  if (layout_changed) {
    impl_->log_layout();
  }
  impl_->state.publish(value, impl_->logger);
}

std::optional<MenuState> MenuObserver::sample(uintptr_t root, MenuPoll& poll) {
  auto& impl = *impl_;
  const auto previous_root = g_root.load(std::memory_order_relaxed);
  g_root.store(root, std::memory_order_release);
  const auto before = g_events.take();
  const auto sampled = detail::sample_menu(root, impl.state_offset, detail::read_memory);
  const auto after = g_events.take();
  const auto captured = (after >> 1) != (impl.consumed >> 1);
  impl.consumed = after;

  poll = {
    {},
    captured,
    (before >> 1) != (after >> 1),
    ((before | after) & 1) != 0,
    root != previous_root,
  };
  return detail::menu_poll_state(sampled, before, after);
}

ObserverStopResult MenuObserver::stop() noexcept {
  auto& impl = *impl_;

  if (!impl.claimed) {
    return impl.hooks.result();
  }

  g_capturing.store(false, std::memory_order_release);
  const auto result = impl.hooks.stop();

  if (!result.module_must_remain_loaded) {
    g_claimed.store(false, std::memory_order_release);
  }

  g_root.store(0);
  impl.running = false;
  impl.claimed = false;
  impl.layout_selection = {};
  impl.state.current = MenuState::unknown;

  return result;
}

MenuState MenuObserver::state() const {
  return impl_->state.current;
}

Subscription MenuObserver::subscribe(std::function<void(const MenuStateChanged&)> callback) {
  return impl_->state.changes.subscribe(std::move(callback));
}
} // namespace phi
