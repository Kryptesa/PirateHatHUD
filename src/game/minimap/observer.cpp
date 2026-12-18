#include "game/minimap_observer.hpp"
#include "game/minimap/memory.hpp"
#include "game/shared/ui_poll.hpp"
#include <functional>

namespace phi {
struct MinimapObserver::Impl {
  Signal<MinimapStateChanged> changes;
  MinimapState sampled = MinimapState::unknown;
  MinimapState published = MinimapState::unknown;
  uintptr_t module = 0;
  detail::UiIdentityCache identities;
  detail::UiLayoutSelection layout_selection;
  bool running = false;
  bool logged_sample = false;
  LogCallback logger = nullptr;
};

MinimapObserver::MinimapObserver(LogCallback logger)
  : impl_(std::make_unique<Impl>()) {
  impl_->logger = logger;
}

MinimapObserver::~MinimapObserver() {
  stop();
}

bool MinimapObserver::start(const UiRootLocation& location) {
  if (impl_->running) {
    return true;
  }

  impl_->module = location.module_;
  impl_->logged_sample = false;
  impl_->running = location.available();

  if (impl_->running) {
    impl_->identities = detail::make_ui_identity_cache(impl_->module);
    impl_->identities.root_slot = location.slot_;
  }

  if (impl_->logger) {
    impl_->logger(
      impl_->running ? LogLevel::info : LogLevel::warn,
      impl_->running
        ? "Minimap observer started; native canvas and ancestor draw gates"
        : "Minimap observer unavailable: executable/root slot invalid"
    );
  }

  return impl_->running;
}

detail::UiBinding MinimapObserver::binding() {
  return {impl_->running ? impl_->module : 0, impl_->identities, impl_->layout_selection};
}

UiPollStats MinimapObserver::poll() {
  impl_->identities.stats = {};
  const auto previous_layout = impl_->layout_selection.layout();
  impl_->sampled = MinimapState::unknown;
  if (impl_->running) {
    detail::UiMemoryReader read(impl_->identities.stats);
    impl_->sampled = impl_->layout_selection.sample(
      detail::UiLayoutSelection::Clock::now(),
      MinimapState::unknown,
      [&](detail::UiLayout layout) {
        return detail::sample_minimap(impl_->module, std::ref(read), &impl_->identities, layout);
      }
    );
  }

  publish(impl_->sampled, previous_layout != impl_->layout_selection.layout());
  return impl_->identities.stats;
}

void MinimapObserver::publish(MinimapState state, bool layout_changed) {
  impl_->sampled = state;
  const auto layout = impl_->layout_selection.layout();
  if (impl_->logger && layout && layout_changed) {
    impl_->logger(
      LogLevel::info,
      *layout == detail::UiLayout::original
        ? "Minimap UI layout selected: original"
        : "Minimap UI layout selected: expanded"
    );
  }

  if (impl_->logger && (!impl_->logged_sample || impl_->sampled != impl_->published)) {
    impl_->logged_sample = true;
    impl_->logger(
      LogLevel::debug,
      impl_->sampled == MinimapState::unknown
        ? "Minimap sample unavailable; icon hidden"
        : impl_->sampled == MinimapState::visible
          ? "Minimap visible"
          : "Minimap hidden"
    );
  }

  if (impl_->sampled != impl_->published) {
    const auto previous = impl_->published;
    impl_->published = impl_->sampled;
    impl_->changes.publish({previous, impl_->sampled});
  }
}

void MinimapObserver::stop() noexcept {
  impl_->running = false;
  impl_->module = 0;
  impl_->layout_selection = {};
  impl_->sampled = MinimapState::unknown;
}

MinimapState MinimapObserver::state() const {
  return impl_->sampled;
}

Subscription MinimapObserver::subscribe(std::function<void(const MinimapStateChanged&)> callback) {
  return impl_->changes.subscribe(std::move(callback));
}
} // namespace phi
