# Changelog

## Unreleased

## 2.0.1 - 2026-12-26

- Fixed a source of uneven frame pacing that could cause stutter even at a
  steady average frame rate.
- Fixed a case where stopping the HUD with the unload hotkey (F10 by default)
  during a slow frame could prevent the game from resizing its window.

## 2.0.0 - 2026-12-18

- Hold the toggle hotkey for half a second to open the in-game editor. Drag the
  preview icon, adjust placement, sound and range, then apply or cancel changes.
  A short tap still toggles the HUD and sound.
- Fade the editor and treasure icon in and out. Closing the editor releases
  control without waiting for the animation.
- Switch logging modes during play, copy the active log or open its folder from
  Diagnostics.
- Adjust icon position, scale, preview and return delay during gameplay by saving
  `PirateHatHUD.ini`. Changes preserve the F9 toggle and apply in about one second.
- Edit the notification cooldown during play. Muted detections no longer start
  the cooldown, and restoring volume does not replay a missed notification.
- Pick up volume edits even when an editor preserves the INI size and timestamp.
  Invalid live edits keep the previous value. Debug logs show applied changes.
- Fall back to the embedded icon when the custom PNG cannot be decoded. Sound
  and the optional radius override remain available even if both images fail.
- Reduce CPU use by sharing menu and minimap checks and skipping unchanged HUD updates.
- Return keyboard and mouse control to the game's exit prompt when you press
  Alt+F4 with the editor open. Unsaved changes are discarded.

## 1.2.12 - 2026-12-17

- Restored the treasure icon and notification sound on Crimson Desert
  (Steam EXE 1.0.0.4090).
- Restored the optional Pirate King Hat detection radius override on the same build.

## 1.2.11 - 2026-12-10

- Updated Pirate King Hat treasure alerts and the optional detection radius
  override for Crimson Desert 2.07.00 (Steam EXE 1.0.0.3999).

## 1.2.10 - 2026-12-08

- Fixed a case where the Pirate King Hat kept its default detection radius despite
  a valid `[treasure] radius` setting on Crimson Desert 2.06.01 (Steam EXE 1.0.0.3850).
- With the override enabled, the mod now picks up radius edits during gameplay even
  when the editor preserves both the INI's file size and its modification time.

## 1.2.9 - 2026-12-05

- Restored the treasure icon and notification sound on Crimson Desert 2.06.01
  (game EXE 1.0.0.3850).
- Updated the optional Pirate King Hat detection radius override for the same
  game executable.

## 1.2.8 - 2026-11-29

- Restored the optional Pirate King Hat detection radius override on Crimson
  Desert 2.06.00 (game EXE 1.0.0.3840).

## 1.2.7 - 2026-11-28

- Restored the treasure icon and notification sound on Crimson Desert 2.06.00
  (game EXE 1.0.0.3840) by updating UI discovery, minimap sampling and the
  Pirate King Hat detection filter.
- The optional hat radius override is unavailable on this game executable.

## 1.2.6 - 2026-11-18

- Detect the known minimap, menu and audio settings layouts automatically.
  The mod validates UI and audio separately, retries when game data is
  unavailable during loading, and logs each selected layout.

## 1.2.5 - 2026-11-18

- Restored the treasure icon and notification sound after the Crimson Desert
  2.05.00 update (game EXE 1.0.0.3663).

## 1.2.4 - 2026-11-09

- Empty hotkey values now disable the action instead of restoring F9/F10. Added
  arbitrary virtual keys, named keyboard and mouse buttons, and Ctrl/Alt/Shift/Win
  combinations. Missing entries preserve defaults; invalid assignments disable the
  affected action. Identical bindings keep toggle and disable unload.

## 1.2.3 - 2026-11-09

- Prevented UI cache entries from resembling extra native minimap and world-map
  objects to whole-process scanners, addressing a potential source of incorrect
  WaypointRoute coordinates and routes. A regression test reproduces and removes
  the extra matches. Local checks passed with WaypointRoute 1.2.8 and CrimsonRoute
  9.1.0 separately; confirmation on the originally failing setup remains pending.

## 1.2.2 - 2026-11-08

- Fixed false treasure notification sounds and icon activation from unrelated
  object finders when the Pirate King Hat is not equipped. Shared detection hooks
  now accept only the hat effect's descriptor.

## 1.2.1 - 2026-11-07

- Restored minimap, menu and audio-volume observation on game EXE 1.0.0.3576 after
  the UI binding, minimap canvas and audio settings-manager fields moved. The layout is
  selected only for its verified executable fingerprint; the original layout and
  exact identity, ownership and visibility checks remain in place.

## 1.2.0 - 2026-10-10

- Added `[indicator] show_icon` (default `1`) to hide the icon while keeping treasure
  sounds. Setting it to `0` skips PNG loading and graphics hooks; `force_show` and
  F9 cannot reveal the icon. F9 still toggles notifications in this mode.

- Added `Present1` graphics interception with the same HUD rendering and resize
  recovery as `Present`, covering a previously unhandled presentation path.
  Nested calls for the same swapchain run HUD work once; partial updates are
  forwarded without drawing outside the application's dirty rectangles.
  Icon visibility with XeSS frame generation was confirmed in a user test on
  an RTX 5080; broader compatibility and hotkey scenarios remain unverified.

- Decoupled HUD command resources from swapchain backbuffers and expanded the
  submission ring to 16 slots to reduce skipped icon draws during GPU backlog or
  repeated backbuffer indices. Added throttled debug diagnostics for a full ring.
  The reported camera-motion flicker at 6x frame generation still requires
  in-game verification.

## 1.1.0 - 2026-09-29

- Added an optional Pirate King Hat detection radius setting, independent of the
  icon and sound toggle, disabled by default. Enable state is read at startup;
  enabled sessions apply saved radius edits during gameplay. Stopping the mod restores
  the captured native value when it is still owned by the mod. The configurable range
  is 1 to 1000 meters.
- Validated the finder pool and descriptor before modifying the radius; unknown or
  ambiguous layouts and conflicting value changes are left untouched.

## 1.0.3 - 2026-09-28

- Fixed a startup crash with Clear Vision caused by premature ReShade add-on
  unloading. The DX12 probe device now stays alive until the game renderer is ready.
- Separated DXGI probe creation, swapchain tracking and diagnostics from hook
  callbacks, with explicit shared-state ownership and probe lifetime handling.
- Added regression coverage for real graphics-hook startup and stopping before
  the first game frame, plus concurrent diagnostic callback sampling.

## 1.0.2 ? 2026-09-28

- Added thread IDs, detailed game-hook startup markers and bounded first-call graphics
  progress diagnostics to locate startup failures. Debug logs also record selected
  loaded graphics/loader module names and file versions without installation paths.
- Added local diagnostics for the active GPU model, vendor/device IDs, dedicated
  video memory, driver UMD version, Windows build and build identity.
- Added debug-level startup and first-frame progress markers, mod settings, resize
  and color-space details, plus error-level graphics codes with device removal reasons.
  Repeated identical Present
  errors are suppressed until presentation recovers or the error changes.

## 1.0.1 — 2026-09-28

- Fixed crashes when switching upscalers or frame generation by deferring overlay
  backbuffer recreation until a successful presentation after resize.

## 1.0.0 — 2026-09-28

- Fixed F9/F10 input with Windows hotkey messages while the game is focused.
  Keys are released on focus loss and shutdown; unavailable bindings use polling.
- Prevented the mod from starting in the game's crash handler.
- Added the executable file version and EXE/ASI names to startup logs without
  installation paths. Successful hotkey registration now uses debug logging.
- Added installation instructions for DMM alongside CDUMM.

- Grouped game observation internals by responsibility and shared guarded address
  and memory reads across observers. Public observer header paths are unchanged.
- Added `[sound] volume_percent` (0 to 100, default 100) for additional notification
  volume control after the game sliders. Saved volume changes apply without a restart.
- Notification sound now follows the game's overall and effects volume sliders,
  including custom WAV files. Muted or unreadable settings suppress sound without
  replaying notifications later.

## 0.5.0 — 2026-09-27

- Added a single sound notification when treasure detection becomes active.
  The first active state after loading also notifies once when gameplay is ready.
- Embedded the default sound in the ASI, so no separate WAV installation is needed.
  An optional `PirateHatHUD_treasure.wav` beside the ASI overrides it.
- Added `[sound] enabled` and `cooldown_ms`; F9 toggles both the icon and sound.
- Suppressed sound in menus, with a hidden or unknown minimap, while the mod is
  disabled, and while the game is unfocused. Later menu exits do not replay it.
- Moved audio device calls off the HUD polling thread to keep observation responsive.
- Added icon and sound credits and regression tests for notification and audio lifetime.

## 0.4.0 — 2026-09-27

- The icon now hides when the minimap is off or the main menu is open. It returns
  after a configurable delay (`show_delay_ms`, one second by default).
- Test mode (`force_show`) follows the same menu and minimap rules.
- Improved frame resource handling to reduce icon flicker.
- Added recovery when graphics settings replace the game's swapchain, and support
  for both DX12 resize methods.
- Fixed swapchain selection so creating an auxiliary window doesn't take over the HUD.
- Made menu detection more conservative when game memory can't be read. Cached
  static type information to reduce repeated reads without keeping stale menu objects.
- Fixed capture of short menu open/close transitions between polls.
- Added configurable log levels, UTC timestamps and log rotation.
- Embedded the default icon. A `PirateHatHUD_treasure.png` beside the ASI can replace it.
- Switched to `PirateHatHUD.ini` and added CDUMM package metadata and bundled licenses.
  Older `config.ini` files are still accepted when the new file is missing.
- Moved HDR shader compilation out of graphics callbacks and pinned the SafetyHook
  dependency to a specific commit.
- Shared memory-reading code and observer state types, tightened module boundaries,
  and expanded regression tests.

## 0.3.0 — DX12 overlay preview

- Added a DirectX 12 HUD renderer with swapchain and command queue detection.
- Added frame synchronization, resize handling and F9/F10 controls.
- Added `force_show` to test the overlay without nearby treasure.

## 0.2.0 — diagnostic preview

- Added runtime scanning for the treasure counter's instruction pair.
- Added read-only counter observation and transition logging.
- Added scanner tests for missing, unique and ambiguous matches.

## 0.1.0 — 2026-09-25

- Initial implementation with a treasure counter scanner, observation hooks
  and a DX11/ImGui icon.
- Added INI settings, hotkeys, logging and installation instructions.
