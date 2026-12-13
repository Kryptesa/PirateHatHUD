#include "features/treasure_indicator.hpp"

namespace phi {
TreasureIndicator::TreasureIndicator(IndicatorSettings settings, bool show_icon)
  : show_icon_(show_icon),
    settings_(settings) {}

void TreasureIndicator::set_settings(IndicatorSettings settings) {
  settings_ = settings;
}

void TreasureIndicator::set_treasure_state(TreasureState state) {
  treasure_state_ = state;
}

void TreasureIndicator::set_minimap_state(MinimapState state) {
  minimap_state_ = state;

  if (state != MinimapState::visible) {
    allowed_since_.reset();
    interface_ready_ = false;
  }
}

void TreasureIndicator::set_menu_state(MenuState state) {
  menu_state_ = state;

  if (state != MenuState::closed) {
    allowed_since_.reset();
    interface_ready_ = false;
  }
}

void TreasureIndicator::update(Clock::time_point now) {
  if (minimap_state_ != MinimapState::visible || menu_state_ != MenuState::closed) {
    allowed_since_.reset();
    interface_ready_ = false;
    return;
  }

  if (!allowed_since_) {
    allowed_since_ = now;
  }

  // Edits can shorten or extend a pending wait without hiding an already ready HUD.
  const auto delay =
    std::chrono::milliseconds(settings_.show_delay_ms < 0 ? 1000 : settings_.show_delay_ms);
  interface_ready_ = interface_ready_ || now - *allowed_since_ >= delay;
}

HudState TreasureIndicator::hud_state(bool enabled) const {
  const bool visible = enabled &&
    show_icon_ &&
    (settings_.force_show || treasure_state_ == TreasureState::active) &&
    minimap_state_ == MinimapState::visible &&
    menu_state_ == MenuState::closed &&
    interface_ready_;
  return {visible, settings_.x, settings_.y, settings_.scale};
}
} // namespace phi
