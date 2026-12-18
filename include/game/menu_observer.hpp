#pragma once

#include "core/log.hpp"
#include "core/signal.hpp"
#include "game/observer_state.hpp"
#include "game/ui_root.hpp"
#include <functional>
#include <memory>

namespace phi {
class MenuObserver {
public:
  explicit MenuObserver(LogCallback logger = nullptr);
  ~MenuObserver();
  MenuObserver(const MenuObserver&) = delete;
  MenuObserver& operator=(const MenuObserver&) = delete;

  bool start(const UiRootLocation& location);

  bool capture_pending() const noexcept;
  MenuPoll poll();

  ObserverStopResult stop() noexcept;

  MenuState state() const;

  Subscription subscribe(std::function<void(const MenuStateChanged&)> callback);

private:
  friend UiPollResult poll_ui(MinimapObserver&, MenuObserver&);
  detail::UiBinding binding();
  MenuPoll sample(uintptr_t root);
  void publish(bool layout_changed);

  struct Impl;
  std::unique_ptr<Impl> impl_;
};
} // namespace phi
