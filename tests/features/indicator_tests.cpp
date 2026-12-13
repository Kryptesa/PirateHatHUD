#include "features/treasure_indicator.hpp"

#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c)) {                                                                                    \
      return __LINE__;                                                                             \
    }                                                                                              \
  } while (false)

int main() {
  phi::TreasureIndicator indicator({false, 123, -45, 1.5f, 0});
  indicator.set_menu_state(phi::MenuState::closed);
  indicator.update();
  CHECK(!indicator.hud_state(true).visible);

  indicator.set_treasure_state(phi::TreasureState::inactive);
  indicator.update();
  CHECK(!indicator.hud_state(true).visible);

  indicator.set_treasure_state(phi::TreasureState::active);
  indicator.update();
  CHECK(!indicator.hud_state(true).visible);

  indicator.set_minimap_state(phi::MinimapState::visible);
  indicator.update();
  CHECK(indicator.hud_state(true).visible);

  CHECK(!indicator.hud_state(false).visible);
  CHECK(indicator.hud_state(true).visible);

  indicator.set_treasure_state(phi::TreasureState::unknown);
  indicator.update();
  CHECK(!indicator.hud_state(true).visible);

  indicator.set_treasure_state(phi::TreasureState::active);
  indicator.set_minimap_state(phi::MinimapState::hidden);
  indicator.update();
  CHECK(!indicator.hud_state(true).visible);

  indicator.set_minimap_state(phi::MinimapState::unknown);
  indicator.update();
  CHECK(!indicator.hud_state(true).visible);

  indicator.set_minimap_state(phi::MinimapState::visible);
  indicator.update();
  CHECK(indicator.hud_state(true).visible);

  const auto hud = indicator.hud_state(true);
  CHECK((hud == phi::HudState{true, 123, -45, 1.5f}));
  CHECK((hud != phi::HudState{false, 123, -45, 1.5f}));
  CHECK((hud != phi::HudState{true, 124, -45, 1.5f}));
  CHECK((hud != phi::HudState{true, 123, -44, 1.5f}));
  CHECK((hud != phi::HudState{true, 123, -45, 2.0f}));

  phi::TreasureIndicator forced({true, 0, 0, 1.0f, 0});
  forced.set_menu_state(phi::MenuState::closed);
  forced.update();
  CHECK(!forced.hud_state(true).visible);

  forced.set_minimap_state(phi::MinimapState::hidden);
  forced.update();
  CHECK(!forced.hud_state(true).visible);

  forced.set_minimap_state(phi::MinimapState::visible);
  forced.update();
  CHECK(forced.hud_state(true).visible);

  forced.set_treasure_state(phi::TreasureState::inactive);
  forced.update();
  CHECK(forced.hud_state(true).visible);

  CHECK(!forced.hud_state(false).visible);

  forced.set_treasure_state(phi::TreasureState::active);
  CHECK(!forced.hud_state(false).visible);

  forced.update();
  CHECK(forced.hud_state(true).visible);

  phi::TreasureIndicator disabled({false, 350, -310, 1.0f, 0});
  disabled.set_menu_state(phi::MenuState::closed);
  disabled.set_treasure_state(phi::TreasureState::active);
  disabled.update();
  CHECK(!disabled.hud_state(false).visible);

  disabled.set_minimap_state(phi::MinimapState::visible);
  disabled.update();
  CHECK(!disabled.hud_state(false).visible);
  CHECK(disabled.hud_state(true).visible);

  for (bool force_show : {false, true}) {
    phi::TreasureIndicator hidden({force_show, 123, -45, 1.5f, 0}, false);
    hidden.set_treasure_state(phi::TreasureState::active);
    hidden.set_minimap_state(phi::MinimapState::visible);
    hidden.set_menu_state(phi::MenuState::closed);
    hidden.update();
    CHECK(!hidden.hud_state(false).visible);
    CHECK(!hidden.hud_state(true).visible); // F9 cannot override the icon preference.
  }

  using Clock = phi::TreasureIndicator::Clock;
  using namespace std::chrono_literals;
  const auto t = Clock::time_point{};

  phi::TreasureIndicator live({false, 350, -310, 1.0f, 1000});
  live.set_minimap_state(phi::MinimapState::visible);
  live.set_menu_state(phi::MenuState::closed);
  live.set_treasure_state(phi::TreasureState::inactive);
  live.update(t);
  live.set_settings({true, 40, -80, 2.0f, 500});
  live.update(t + 499ms);
  CHECK(!live.hud_state(true).visible);
  live.update(t + 500ms);
  CHECK((live.hud_state(true) == phi::HudState{true, 40, -80, 2.0f}));
  live.set_settings({true, 60, 10, 0.5f, 2000});
  live.update(t + 501ms);
  CHECK((live.hud_state(true) == phi::HudState{true, 60, 10, 0.5f}));
  live.set_menu_state(phi::MenuState::open);
  live.set_menu_state(phi::MenuState::closed);
  live.update(t + 1s);
  CHECK(!live.hud_state(true).visible);
  live.set_settings({true, 60, 10, 0.5f, 3000});
  live.update(t + 3s);
  CHECK(!live.hud_state(true).visible);
  live.update(t + 4s);
  CHECK(live.hud_state(true).visible);
  live.set_settings({false, 60, 10, 0.5f, 3000});
  CHECK(!live.hud_state(true).visible);

  for (bool menu_first : {false, true}) {
    phi::TreasureIndicator timed({true, 0, 0, 1});
    timed.update(t);
    CHECK(!timed.hud_state(true).visible);

    if (menu_first) {
      timed.set_menu_state(phi::MenuState::closed);
    } else {
      timed.set_minimap_state(phi::MinimapState::visible);
    }

    timed.update(t + 2s);
    CHECK(!timed.hud_state(true).visible);

    if (menu_first) {
      timed.set_minimap_state(phi::MinimapState::visible);
    } else {
      timed.set_menu_state(phi::MenuState::closed);
    }

    timed.update(t + 3s);
    timed.update(t + 3999ms);
    CHECK(!timed.hud_state(true).visible);

    timed.update(t + 4s);
    CHECK(!timed.hud_state(false).visible);
    CHECK(timed.hud_state(true).visible); // F9 does not restart the return delay.

    timed.set_menu_state(phi::MenuState::open);
    CHECK(!timed.hud_state(true).visible);

    timed.set_menu_state(phi::MenuState::closed);
    timed.update(t + 5s);
    timed.set_minimap_state(phi::MinimapState::hidden);
    timed.set_minimap_state(phi::MinimapState::visible);
    timed.update(t + 5500ms);
    timed.update(t + 6s);
    CHECK(!timed.hud_state(true).visible);

    timed.update(t + 6500ms);
    CHECK(timed.hud_state(true).visible);

    for (bool menu_unknown : {false, true}) {
      if (menu_unknown) {
        timed.set_menu_state(phi::MenuState::unknown);
      } else {
        timed.set_minimap_state(phi::MinimapState::unknown);
      }

      timed.update(t + 10s);
      CHECK(!timed.hud_state(true).visible);

      timed.set_menu_state(phi::MenuState::closed);
      timed.set_minimap_state(phi::MinimapState::visible);
      timed.update(t + 11s);
      CHECK(!timed.hud_state(true).visible);

      timed.update(t + 12s);
      CHECK(timed.hud_state(true).visible);
    }
  }
}
