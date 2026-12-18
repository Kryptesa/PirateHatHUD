# PirateHatHUD roadmap

## 2.0.0 — In-game editor and resilience to game updates

Target a single upgrade from 1.2.12 with the Gilded + Glass RmlUi editor,
live settings and P3b. Keep existing INI keys, defaults and user overrides.
Change the packaged version and release notes together at release time.

[Gameplay checks](#200-validation) on Steam EXE 1.0.0.4090 are complete for this
release. [Prepare the release draft](#release-preparation) using the existing
results. Track the remaining coverage separately.

### Game update research

Resume the cross-build experiments after the next game patch. The 2.0.0
candidate keeps the verified runtime paths. Support for unknown builds is
outside this release. If a patch lands before release, recheck compatibility
on the new EXE before claiming support.

- [x] **R0 — Baseline.** [Mask the EXE fingerprint](docs/hat-update-research.md).
  The 4090 instruction pair survived. The chart lookup failed and the default
  descriptor layout missed five of six replay fixtures.
- [x] **R1 — Detection experiment.** Infer the saved descriptor slot from
  4090 code. Reject scanning multiple stack slots for a valid descriptor.
  The stale pointer regression produces a unique but incorrect match.
- [x] **R1 — Offline command selection.** Recover the finder command from
  its constructor and cross-check the factory index. Reproduce BF on 4090
  with the fingerprint hidden. Reject inconsistent, ambiguous and missing
  evidence. Test renumbering and unrelated finders without a radius override.
- [ ] **R1 — Next game update.** Run the unchanged probe on the new EXE
  and save the results before adjusting any patterns. Verify both command
  paths against the live descriptor in read-only mode,
  including a session with the radius override disabled. Keep the existing
  hat identity checks and verify that unrelated finders stay silent.
- [x] **R2 — Radius experiment.** Locate two chart roots and four vtables
  offline on 4090. All six candidates match the verified profile.
- [ ] **R2 — Runtime validation.** Compare candidates with trusted profiles
  in read-only mode. Check manager index, shared loader, finder command,
  treasure kinds, duplicate matches and stale ownership before enabling writes.
- [ ] **R3 — Compare builds.** Withhold each build in turn, including at least
  two real recent EXEs. Verify the proposed selection against known results.
  Keep a fingerprint-specific path wherever the evidence is insufficient.
- [ ] **R4 — Validate in game.** Exercise equipping and removing the hat,
  competing finders, loading, normal alerts and the existing radius override.
  Check restoration, other mods' edits, P3b CPU and input latency. Report
  compatibility separately for detection and radius in diagnostics.

Keep the existing capture-only hooks and observer boundaries. Do discovery
outside the polling loop. A failed radius lookup must leave the game value
untouched and must not suppress a valid treasure event. Require the existing
identity checks, two coherent samples and guarded writes for any supported
radius path. Research alone does not enable writes on unknown builds.

## Observer CPU and input latency — P3b validated in gameplay

Keep P3b for 2.0.0. The worker averaged 1.81% of one logical processor in the
quiet sample and 2.46% in the mixed editor and route session. Both are below
the 5% gameplay target. The two runs had different workloads. See the
[observer audit](docs/observer-audit.md#editor-and-route-session-2026-12-18)
for sampling limits and the remaining performance checks.

### Completed work

- [x] Audit the released polling path and editor branch. Reproduce the region
  query cost locally and run the existing Release suite against the reader experiment.
- [x] **P0 field sample.** Measure editor latency and background CPU with the
  scoped reader. Hold the backport. The worker still used about 90% of one
  logical processor.
- [x] **P1a research.** Test cached roots against live discovery and check
  existing capture semantics. Reject target-only validation for admitting output.
- [x] **P1b replay.** Compare three schedules on synthetic observations with
  the production HUD and sound policies. Reject skipping both UI walks after
  a missed close. Keep the menu-first trial observational.
- [x] **P1b field sample.** Compare short and sustained openings, treasure
  detection, input gaps and worker CPU. Both paired schedules had stale samples.
- [x] **P2 implementation.** Share one validated pass per due layout. Compare
  with separate reads on both layouts and test independent recovery and ambiguity.
- [x] **P2 field sample.** Confirm one shared walk per steady poll. Worker
  CPU remained high as the loop ran more frequently. Record the input gap.
- [x] **P3a reader.** Check single resident pages with `QueryWorkingSetEx`.
  Preserve exact copies and strict validation for cold and cross-page reads.
  Keep P2 scheduling and the shared traversal for a controlled comparison.
- [x] **P3a field sample.** Worker CPU fell from 82.6% to 13.6% of one
  logical processor during focused gameplay. UI sampling rose to 161 Hz.
- [x] **P3b implementation.** Cap routine UI refresh at 20 Hz. Service input
  independently and validate immediately on menu captures, treasure state
  changes, focus, toggle, preview transitions and HUD return.
- [x] **P3b field sample.** Compare focused gameplay against P3a. Worker CPU
  fell from 13.62% to 1.81%. Routine UI checks ran at 19.2 Hz and input at
  178.8 Hz. The largest observed input gap was 8.52 ms. The player confirmed
  normal operation after testing.

### Performance and compatibility checks

- [x] Measure the worker with CrimsonRoute and editor activity. Capture all
  eight holds and check for read failures and missed editor openings.
- [ ] Compare three matched 60-second routes per build, including a 1.2.12
  gameplay control. Record frame times, 1% lows, process CPU and separate
  idle/background worker CPU. Repeat without a concurrent build.
- [ ] Measure at least 20 holds on the editor builds. Check the 550 ms p95
  opening target and the 25 ms p99 input gap target with individual samples.
  Five-second maxima alone cannot establish p99. Check loading and UI recovery.
- [x] Run the two-cache scanner regression and the first
  [route compatibility checks](docs/route-mod-compatibility.md) on EXE 1.0.0.4090.
  CrimsonRoute 9.6.1 with Crimson Mod Menu 1.6.1 passed both maps and F9.
  WaypointRoute 1.2.10 skipped every road tile both alone and with P3b.
- [x] Load PirateHatHUD before Crimson Mod Menu and CrimsonRoute. Stop the HUD
  in game and verify that the worker exits, F9 stops opening the editor and a
  new route appears on both maps. The DLL stays mapped for hook safety.
- [x] Recheck CrimsonRoute after the review fixes. It computed 88 points and
  reported the minimap drawable. Both mods received F9. CrimsonRoute rejected
  AutoMove because it was disabled.

### Independent compatibility follow-ups

- [ ] Repeat the WaypointRoute comparison when it can draw a route on its own.
  Revisit treasure alerts and editor input with a working baseline.

### Deferred experiments

- **P1b/P1c.** Keep the rejected paired skips disabled. Recheck menu-first
  ordering, root replacement and recovery before considering a minimap skip.
- **P3c.** Revisit idle audio and UI reads or message-aware waits only if
  measurements show a remaining cost. Separate radius and reader costs first.
- **P4.** Keep existing hooks. Revisit a minimap event source only if needed
  and only with coverage for ancestor visibility changes and UI replacement.

## 2.0.0 — Refactoring, fixes and live configuration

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
- [x] Service hotkeys first in `AppSession`. Preserve minimap-before-menu
  publication and shutdown behavior.
- [x] Publish the initial `HudState` and subsequent snapshots only when they change.
- [x] Resolve the shared UI root slot once per session. Keep live object validation
  and layout selection independent for the minimap and menu observers.

### 4. Apply saved INI edits during gameplay

- [x] Extend `LiveConfig` to apply the HUD and sound settings listed below.
- [x] Apply position and scale together in one HUD snapshot. Verify SDR and scRGB with WARP.
- [x] Allow live preview through `force_show` while respecting F9, `show_icon`,
  menu visibility and minimap visibility.
- [x] Verify that editing the INI preserves the current F9 toggle state.

| INI setting | 1.2.12 | 2.0.0 target |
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
- [x] Resolve the ten review findings in `a6136e9`, `2f42aeb`, `d20238d`
  and `8ed08fb`. Cover renderer lifetime, menu publication, editor input,
  hotkeys, settings persistence, preview overlap, mute and package licenses.
- [x] Make Close square and prevent header drags on button press in `9401cd6`.
  Verify the 40 px target at 125% density with the DX12 WARP test.

## 2.0.0 validation

### Completed checks

- [x] Validate stages 1–5 with a Release build, formatting, `architecture-check` and CTest.
- [x] Build Release, check formatting and architecture and run all 34 tests after stages 6–8.
- [x] Validate P3b in Release with formatting, architecture checks and all 35 tests.
- [x] Exercise ImGui controls, drag placement, numeric edits, scrolling, focus loss
  and input cleanup. Inspect WARP output at 720p and 1080p and exercise fenced
  atlas uploads in SDR, scRGB and HDR10 with the GPU queue held.
- [x] Run the post-review build `8ed08fb` on 1.0.0.4090 at 2560×1440 HDR10
  with CrimsonRoute. Confirm F9 holds, RmlUi rendering, three Apply actions,
  menu/minimap transitions, treasure state changes and a live radius change
  from 150 m to 15 m. The final INI has 100% scale. This session does not
  establish that 175% survived a restart.
- [x] Pass 36 research tests after review. Rebuild Release after the Close fix,
  check formatting and architecture, pass 35/35 CTest cases and package the ZIP.
- [x] Confirm that the Close button is square in game. Center the glyph and
  inset the Diagnostics arrow in `66c0d5b`. Check the layout in the preview.
- [x] Verify Alt+F4 with the editor open on EXE 1.0.0.4090. Build
  `44d2abda57fc6c96` logged editor open and close, and the player confirmed
  that the exit prompt accepted input. The startup resize error still occurred
  before successful DX12 initialization.

### Follow-up checks outside the 2.0.0 release

These checks remain open. The final archive has no separate gameplay run.

- [ ] **Editor.** Check hover, click,
  title dragging, short taps, rebinding, disabled bindings, focus loss and
  cursor recovery. Try numeric entry followed immediately by Apply, reopen,
  restart, Cancel and Reset. Scroll at 720p.
- [ ] **Rendering.** Check fast and slow icon drags, frame alignment, release
  position and live scale in SDR and HDR. Cover panel overlap, ReShade and
  frame generation with baseline settings. Check the startup resize error
  against the control and verify normal rendering after resize.
- [ ] **Gameplay and shutdown.** Verify normal alerts, `force_show=1`, hidden
  minimap suppression, sound mute and recovery, manual INI edits and radius
  restoration on stop. Test a configured unload binding separately. Leave
  the player's disabled unload setting intact. Exit normally with the editor
  closed. The editor-open Alt+F4 case passed.
- [ ] **Diagnostics.** Verify all three modes, INI-only levels, clipboard
  contents across log rotation and the log folder action.
- [ ] **Performance.** Complete the [matched runs](#performance-and-compatibility-checks). Record
  game and graphics settings, logs and remaining limitations.

### Release preparation

- [x] Update `CMakeLists.txt`, `README.md`, `CHANGELOG.md` and `release_notes.md`
  together. Explain the F9 overlap with CrimsonRoute AutoMove, upgrade behavior
  and verified game versions. Keep WaypointRoute compatibility unconfirmed.
- [x] Prepare [Nexus Mods BBCode](nexus_description.txt) for the editor,
  live settings, Diagnostics, hotkeys and compatibility notes.
- [ ] Update the Nexus Mods description from the reviewed BBCode when publishing
  2.0.0. Check the rendered lists, links and INI example.
- [x] Build the local 2.0.0 ZIP and pass formatting, architecture checks,
  35 CTest cases and 36 research-tool tests.
- [ ] Follow the [release procedure](docs/releases.md) for `Release 2.0.0`,
  annotated tag `v2.0.0` and the **Prepare release** workflow. Verify the draft
  and its ZIP before any publication.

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
