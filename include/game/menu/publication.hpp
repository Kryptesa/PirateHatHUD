#pragma once

#include "core/log.hpp"
#include "core/signal.hpp"
#include "game/observer_state.hpp"
#include <optional>

namespace phi::detail {
// Startup can seed current before any event is published. Only a settled poll
// may publish a value, including an explicit unknown after stop.
class MenuPublication {
public:
  MenuState current = MenuState::unknown;
  Signal<MenuStateChanged> changes;

  void publish(std::optional<MenuState> value, LogCallback logger);

private:
  MenuState published_ = MenuState::unknown;
};
} // namespace phi::detail
