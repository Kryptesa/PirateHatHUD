#pragma once

#include "core/log.hpp"
#include "core/signal.hpp"
#include "game/observer_state.hpp"
#include "game/ui_root.hpp"
#include <functional>
#include <memory>

namespace phi {
// Operations and subscriptions belong to the owner thread. poll() samples memory and
// publishes changes synchronously; unknown means no valid sample. No game hooks.
class MinimapObserver {
public:
  explicit MinimapObserver(LogCallback logger = nullptr);
  ~MinimapObserver();
  MinimapObserver(const MinimapObserver&) = delete;
  MinimapObserver& operator=(const MinimapObserver&) = delete;

  bool start(const UiRootLocation& location);

  UiPollStats poll();

  void stop() noexcept;

  MinimapState state() const;

  Subscription subscribe(std::function<void(const MinimapStateChanged&)> callback);

private:
  friend UiPollResult poll_ui(MinimapObserver&, MenuObserver&);
  detail::UiBinding binding();
  void publish(MinimapState state, bool layout_changed);

  struct Impl;
  std::unique_ptr<Impl> impl_;
};
} // namespace phi
