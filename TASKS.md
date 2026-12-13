# PirateHatHUD roadmap

## 1.3.0 — Refactoring, fixes and live configuration

Ship all five stages together in one update from 1.2.10. Keep each stage in a
focused commit with regression tests.

### 1. Configuration

- [x] Replace `SoundVolumeConfig` and `TreasureRadiusConfig` with a single
  `LiveConfig` in `platform`. Poll only settings enabled for the current session.
- [x] Detect volume edits even when the editor preserves both file size and
  modification time. Cover a change from 25 to 50 with both metadata values unchanged.
- [x] Share parsing and validation between startup and live updates. Use defaults
  at startup and keep the last valid value for each missing or invalid live setting.
- [x] Retry after incomplete saves and verify that the next valid edit takes effect.
- [x] Move configuration cases from `logger_tests.cpp` to `config_tests.cpp` and
  register the new test with CTest.

### 2. Sound

- [x] Consume muted detections without starting the cooldown. Restoring volume
  must stay silent until a new detection occurs.
- [x] Test a muted detection followed by an inactive sample and a new audible
  detection within the cooldown interval.
- [x] Stop pending or active playback once when sound becomes unavailable.
  Avoid waking the audio worker on every poll while sound remains suppressed.
- [x] Skip volume polling and playback work when sound is disabled at startup.

### 3. Application and observer lifecycle

- [x] Move environment and loaded-module diagnostics out of `src/app.cpp`.
- [x] Give the icon and sound a single source of truth for F9 enablement.
  Keep the radius override independent of F9.
- [x] Simplify the `AppSession` loop while preserving observer polling order,
  hotkey handling and shutdown behavior.
- [x] Publish the initial `HudState` and subsequent snapshots only when they change.
- [x] Resolve the shared UI root slot once per session. Keep live object validation
  and layout selection independent for the minimap and menu observers.

### 4. Apply saved INI edits during gameplay

- [x] Extend `LiveConfig` to apply the HUD and sound settings listed below.
- [x] Apply position and scale together in one HUD snapshot. Verify SDR and scRGB with WARP.
- [x] Allow live preview through `force_show` while respecting F9, `show_icon`,
  menu visibility and minimap visibility.
- [x] Verify that editing the INI preserves the current F9 toggle state.

| INI setting | 1.2.10 | 1.3.0 target |
| --- | --- | --- |
| `indicator.enabled` | Startup, then F9 | Startup, then F9 |
| `indicator.show_icon` | Startup | Startup |
| `indicator.force_show` | Startup | Live |
| `indicator.x`, `indicator.y` | Startup | Live |
| `indicator.scale_percent` | Startup | Live |
| `indicator.show_delay_ms` | Startup | Live |
| `sound.enabled` | Startup | Startup |
| `sound.cooldown_ms` | Startup | Live |
| `sound.volume_percent` | Live | Live |
| `treasure.enabled` | Startup | Startup |
| `treasure.radius` | Live if enabled at startup | Live if enabled at startup |
| Hotkey bindings | Startup | Startup |

`show_icon` determines whether to load the PNG and install graphics hooks at startup.
Keep the existing F9 and F10 defaults. Live editing uses the INI without adding
hotkeys, intercepting input or opening an in-game menu.

### 5. Feedback and recovery

- [ ] Pick up saved INI changes within about one second.
- [ ] Log applied changes at debug level and avoid repeating warnings for the
  same invalid value on every poll.
- [ ] Fall back to the embedded icon if the custom PNG cannot be decoded.
  Log a warning and keep sound and radius handling available.
- [ ] Update `README.md` and `config.ini` comments to explain live settings,
  preview steps, startup-only settings and PNG fallback.

## 1.3.0 validation

- [ ] Build Release and run formatting checks, `architecture-check` and CTest.
- [ ] Verify normal treasure detection, `force_show=1`, menu and minimap transitions,
  F9 toggle and F10 shutdown in game.
- [ ] Check visible icon placement and live scale changes in SDR and HDR in game.
- [ ] Check sound suppression and recovery, live INI edits, and radius restoration
  on shutdown when the override is enabled and still owned.
- [ ] Record the game version, graphics settings, relevant logs and outstanding checks.

## Future ideas

- In-game settings with drag-to-position editing and an optional user-defined hotkey.
- Screen-corner anchors for different resolutions and aspect ratios.
- Configurable icon fade animations.
