# PirateHatHUD roadmap

## Priority — Observer CPU cost and input latency

See the [observer audit and migration plan](docs/observer-audit.md) for evidence,
compatibility requirements, performance targets and rollback criteria.
Test P3a first, then P3b and P3c separately. Keep the existing hooks.
Target less than 5% of one logical processor during normal gameplay.

- [x] Audit the released polling path and editor branch. Reproduce the region
  query cost locally and run the existing Release suite against the reader experiment.
- [x] **P0 field sample.** Measure editor latency and background CPU with the
  scoped reader. Hold the backport. The worker still used about 90% of one
  logical processor.
- [ ] **P0 controls.** Separate query, copy and radius costs. Collect matched
  foreground CPU and frame times and an isolated 1.2.12 baseline before shipping.
- [x] **P1a research.** Test cached roots against live discovery and check
  existing capture semantics. Reject target-only validation for admitting output.
- [x] **P1b replay.** Compare three schedules on synthetic observations with
  the production HUD and sound policies. Reject skipping both UI walks after
  a missed close. Keep the menu-first trial observational.
- [x] **P1b field sample.** Compare short and sustained openings, treasure
  detection, input gaps and worker CPU. Both paired schedules had stale samples.
- [ ] **P1b remaining checks.** Verify root replacement, layout recovery and
  actual menu-first ordering before enabling any minimap skips.
- [ ] **P1c (on hold).** Enable only proven skips. Service input first, prioritize capture
  changes and revalidate before resuming. Preserve the 500 ms hold, HUD return
  delay, blocked detections and sound suppression.
- [x] **P2 implementation.** Share one validated pass per due layout. Compare
  with separate reads on both layouts and test independent recovery and ambiguity.
- [x] **P2 field sample.** Confirm one shared walk per steady poll. Worker
  CPU remained high as the loop ran more frequently. Record the input gap.
- [ ] **P2 remaining checks.** Compare matched foreground routes, loading,
  HUD return, alerts, frame times and route compatibility against P1b.
- [x] **P3a reader.** Check single resident pages with `QueryWorkingSetEx`.
  Preserve exact copies and strict validation for cold and cross-page reads.
  Keep P2 scheduling and the shared traversal for a controlled comparison.
- [x] **P3a field sample.** Worker CPU fell from 82.6% to 13.6% of one
  logical processor during focused gameplay. UI sampling rose to 161 Hz.
- [ ] **P3a remaining checks.** Measure hold-to-open latency and exercise
  map transitions, HUD return, alerts and radius changes.
- [ ] **P3b.** Cap routine UI refresh at 20 Hz. Service input independently
  and validate immediately on relevant captures and before admitting output.
- [ ] **P3c.** Use existing treasure captures and consumer demand to reduce
  idle audio and UI reads. Keep recovery, radius ownership and live INI behavior.
  Test a message-aware wait with bounded wakeups for captures and key releases.
- [ ] **P4.** Only pursue a minimap event source if measured costs justify it
  and it covers ancestor visibility changes and UI replacement.
- [ ] Before shipping each candidate, run isolated CrimsonRoute and WaypointRoute
  comparisons, both load orders, scanner regressions, resize and shutdown checks.

## 1.3.0 — Refactoring, fixes and live configuration

Ship the refactoring, live INI updates and in-game editor together in one update
from 1.2.12. Keep each stage in focused commits with regression tests.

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
Keep the existing F9 and F10 defaults. Live INI editing remains available even
when the toggle binding is empty or the graphics hooks are unavailable.

### 5. Feedback and recovery

- [x] Pick up saved INI changes within about one second.
- [x] Log applied changes at debug level and avoid repeating warnings for the
  same invalid value on every poll.
- [x] Fall back to the embedded icon if the custom PNG cannot be decoded.
  Log a warning and keep sound and radius handling available.
- [x] Update `README.md` and `config.ini` comments to explain live settings,
  preview steps, startup-only settings and PNG fallback.

### 6. Open the editor with the existing toggle binding

- [x] Use `hotkeys.toggle` (default F9), including remapped keys, modifiers and
  mouse buttons. An empty binding disables both gestures. Add no new hotkey.
- [x] Toggle the icon and sound on short release. Holding for half a second opens
  or closes the editor once, even when the mod is toggled off. Preserve the
  toggle state on hold and suppress the following release.
- [x] Cancel pending gestures on focus loss. Restore game input and cursor state
  on close, focus loss and shutdown. Keep the unload binding independent.
- [x] Preserve normal toggling when the editor cannot render, including
  sound-only sessions with `show_icon=0`.

### 7. In-game settings editor (variant C)

- [x] Render one movable Dear ImGui panel in the game's existing DX12 frame.
  Include Indicator, Sound, Radius and Diagnostics sections.
  Limit height to 80% of the screen. Keep the header and action buttons fixed.
  Scroll the settings with the mouse wheel and show a thin gold scrollbar on overflow.
- [x] Preview the icon, drag it to reposition it and allow precise X/Y edits.
  Preserve negative Y anchoring. Expose scale, return delay, volume, sound
  cooldown and detection radius. Include a sound test and mark startup-only changes.
- [x] Keep edits in a draft. Apply saves changed fields to the active INI.
  Cancel, Escape and the close button discard the draft and revert previews.
  Opening the log folder suspends the draft until the next hold.
  Reset restores defaults in the draft. Keep preview separate from saved `force_show`.
- [x] Preserve comments, unrelated settings and external INI edits. Handle
  concurrent changes and failed saves without losing the user's draft.

### 8. Diagnostics and logging

- [x] Add a collapsible Diagnostics section below Radius. Show the current
  logging mode when collapsed. Offer exactly three choices in the editor.

  | Menu option | `logging.level` | Messages |
  | --- | --- | --- |
  | Off | `off` | None |
  | Normal (default) | `info` | Info, warnings and errors |
  | Detailed | `debug` | Normal plus diagnostic details |

- [x] Keep `trace`, `warn` and `error` valid in the INI. Display the exact custom
  value as read-only status. Preserve it when saving unrelated edits.
- [x] Apply a logging mode change without restarting the game. Support turning
  logging off and back on. Keep existing size and retention limits.
- [x] Copy the current session's active log to the clipboard. Follow rotation,
  handle missing logs and report copy failures. Open the log directory next to
  the ASI in Explorer. Keep file and clipboard operations off the render thread.
- [x] Document the gestures, editor controls, logging modes and INI compatibility
  in `README.md` and `config.ini`.

### 9. Embed the Gilded + Glass RmlUi editor

- [x] Merge the 1.2.11 and 1.2.12 fixes from main.
- [x] Share the preview panel and styles. Keep the existing DX12 queue, input
  session, HUD icon and ImGui fallback. Embed the document and UI dependencies.
- [x] Exercise WARP resize, fenced submissions, panel readback and editing.
- [ ] Verify the game with CrimsonRoute and WaypointRoute, including queue
  selection, menu and minimap discovery, editor input and normal treasure alerts.
  Check ReShade and frame generation with the same settings as the baseline.

## 1.3.0 validation

- [x] Validate stages 1–5 with a Release build, formatting, `architecture-check` and CTest.
- [x] Build Release, check formatting and architecture and run all 34 tests after stages 6–8.
- [x] Exercise ImGui controls, drag placement, numeric edits, scrolling, focus loss
  and input cleanup. Inspect WARP output at 720p and 1080p and exercise fenced
  atlas uploads in SDR, scRGB and HDR10 with the GPU queue held.
- [ ] Check that the preview icon, gold frame and cursor move together during
  fast and slow drags at high frame rates. Check the final position on release.
- [ ] In game, test short taps, sustained holds, rebinding, empty bindings and focus loss.
  Check cursor recovery, scrolling at 720p, drag positioning and Apply/Cancel/Reset.
- [ ] Verify all three logging modes, preservation of INI-only levels, clipboard
  contents before and after rotation, and opening the correct folder in game.
- [ ] Verify normal treasure detection, `force_show=1`, menu and minimap transitions,
  F9 toggle and F10 shutdown in game.
- [ ] Check visible icon placement and live scale changes in SDR and HDR in game.
- [ ] Check sound suppression and recovery, live INI edits, and radius restoration
  on shutdown when the override is enabled and still owned.
- [ ] Record the game version, graphics settings, relevant logs and outstanding checks.

## Deferred feature — Custom icons and notification sounds

- [ ] Add file controls to Indicator and Sound in variant C. Show the current
  source (embedded or custom), an icon thumbnail or a sound test, and actions
  to choose, replace or remove a custom file. Allow recovery from broken overrides.
- [ ] Use a local Windows file picker. Keep file dialogs, decoding and disk I/O
  off the render thread. Restore game focus and editor input after the dialog.
- [ ] Validate before replacing anything. Accept PNGs up to 4096 × 4096 and
  PCM WAVs up to 8 MiB (mono/stereo, 8/16-bit, 8–192 kHz). Reuse the existing
  decoders and show actionable errors. Keep the last working asset on failure.
- [ ] Preview drafts in the HUD and sound test. Removing an override previews
  the embedded asset. Cancel or Escape discards file changes. Resetting numeric
  settings must never delete files.
- [ ] On Apply, copy to the existing `PirateHatHUD_treasure.png` or
  `PirateHatHUD_treasure.wav` next to the ASI. Only remove the managed override
  after explicit removal and Apply. Protect originals, handle a source that is
  already the destination and preserve external edits. Roll back failed writes.
- [ ] Support live replacement for active features. Safely retire in-flight DX12
  textures and stop playback before replacing audio buffers. Document restart
  requirements for features disabled at startup and preserve manual installation.

- [ ] Test import, replacement, removal, cancellation and restart persistence
  for both asset types. Cover malformed and oversized files, read-only folders,
  active audio, repeated texture swaps, fullscreen focus and shutdown.

## Future ideas

- Screen-corner anchors for different resolutions and aspect ratios.
- Configurable icon fade animations.
