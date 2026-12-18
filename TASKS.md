# PirateHatHUD roadmap

## Current release

[2.0.0](https://github.com/Kryptesa/PirateHatHUD/releases/tag/v2.0.0) shipped on
GitHub on 2026-12-18. The last verified game build is Steam EXE 1.0.0.4090.
See the [release record](#200-release-record) for test coverage.

## Priorities

| When | Work | First step |
| --- | --- | --- |
| Now | [Nexus Mods](#nexus-mods) | Check the live file, description and changelog against the published release. |
| If a regression is reported | [Maintenance](#maintenance) | Reproduce it on 2.0.0 before scheduling a hotfix. |
| Next feature | [Custom icons and sounds](#custom-icons-and-sounds) | Prototype file controls and draft previews in the standalone editor. |
| When the game updates | [Game compatibility](#game-compatibility) | Run the existing probe before changing any patterns. Check detection and radius separately. |

No new version is scheduled. A confirmed game compatibility regression takes
priority over feature work.

## Nexus Mods

- [x] Prepare the [description](nexus_description.txt) and the
  [player changelog](nexus_changelog.txt). The release skill and metadata
  validator now cover the Nexus changelog for future releases.
- [ ] Check the [public listing](https://www.nexusmods.com/crimsondesert/mods/3602)
  for version 2.0.0 and the matching download. Compare the rendered description,
  links and INI example with the current template. Verify that each change
  renders as one item. Keep the AI disclosure in the dedicated Nexus field.

## Maintenance

Use these checks for relevant bug reports or changes to the affected code.
They are not prerequisites for starting the next feature.

- [ ] **Settings persistence.** Apply a non-default numeric value immediately
  after typing it. Reopen the editor, restart the game and verify the saved
  value. Check that Cancel and an unapplied Reset preserve it.
- [ ] **Audio.** Check mute and recovery near treasure. Unmuting must not
  replay a missed alert or block the next real detection.
- [ ] **Rendering.** Compare the startup `ResizeBuffers` error `0x80070057`
  with a control if rendering fails. The observed error preceded successful
  DX12 initialization. Check resize recovery, fast and slow icon drags,
  alignment, scaling and panel overlap in SDR and HDR with frame generation.
- [ ] **Input.** Check title dragging, focus and cursor recovery, short taps,
  remapped and disabled bindings, and scrolling at 720p.
- [ ] **Gameplay and shutdown.** Check normal detection, `force_show=1`,
  minimap suppression, live INI edits, radius restoration and normal exit
  with the editor closed. Test unload with a temporary binding and preserve
  the player's disabled unload setting.
- [ ] **Diagnostics.** Check all three modes, INI-only levels, clipboard
  contents across log rotation and the log folder action.

## Custom icons and sounds

Manual [PNG](README.md#custom-icon) and [WAV](README.md#custom-sound) overrides
already work. The proposed feature adds file management to the existing
RmlUi editor. Keep the current filenames and manual installation workflow.

### 1. Prototype the controls

- [ ] In the standalone preview, add Choose, Replace and Remove to Indicator
  and Sound. Show the current source, an icon thumbnail and a sound test.
  Cover built-in, custom and invalid files, including recovery from a broken
  override. Check the layout at 720p.
- [ ] Make changes visible in the draft only. Removing an override previews
  the built-in asset. Cancel and Escape discard the draft. Reset changes
  numeric settings without deleting files. Review these flows before adding
  disk writes or replacing live resources.

### 2. Select and validate files

- [ ] Open a local Windows file picker from the editor. Restore game focus
  and input without losing the draft. Keep dialogs, decoding and disk I/O
  off the render thread.
- [ ] Reuse the existing decoders. Accept PNGs up to 4096 × 4096 and PCM WAVs
  up to 8 MiB (mono/stereo, 8/16-bit, 8–192 kHz). Show a useful error and
  preserve the last working asset when validation fails.

### 3. Apply and recover

- [ ] On Apply, copy the selected files beside the ASI as
  `PirateHatHUD_treasure.png` and `PirateHatHUD_treasure.wav`. Remove a managed
  override only after explicit removal and Apply. Protect originals, handle a
  source that is already the destination and preserve external edits.
  Roll back failed writes.
- [ ] Replace assets live for active features. Retire DX12 textures only
  after pending frames finish. Stop playback before replacing audio buffers.
  Document restart requirements for features disabled at startup.
- [ ] Test import, replacement, removal, cancellation and restart persistence.
  Cover malformed and oversized files, read-only folders, active playback,
  repeated texture swaps, fullscreen focus and shutdown.

## Game compatibility

[Research notes](docs/hat-update-research.md) cover the offline experiments.
2.0.0 still uses verified profiles. The experiments do not establish support
for unknown builds.

- [x] **R0–R1, detection.** Mask the 4090 fingerprint and recover the saved
  descriptor slot and finder command `0xBF`. Cross-check the constructor
  against the factory table. Reject ambiguous matches and stale pointers.
- [x] **R2, radius.** Locate both chart roots and four vtables offline on
  4090. All six matched the verified profile.
- [ ] **R1, next patch.** Save the unchanged probe's results on the new EXE.
  Compare both command paths with an independently identified live descriptor
  in read-only mode, including a session with the override disabled. Check
  equipment changes and unrelated finders.
- [ ] **R2, runtime.** Compare candidates with trusted profiles without
  publishing events or writing game memory. Verify the manager index, shared
  loader, command, treasure kinds, duplicate matches and stale ownership.
- [ ] **R3, cross-build comparison.** Withhold each build in turn, using at
  least two recent real EXEs. Keep fingerprint-specific paths wherever the
  results are inconclusive.
- [ ] **R4, gameplay.** Test loading, equipping and removing the hat, competing
  finders, normal alerts, radius changes, restoration and conflicting edits.
  Record worker CPU and input latency. Report support for detection and
  radius separately.

Keep hook callbacks limited to capture and run discovery outside the polling
loop. Preserve identity checks, two coherent samples and guarded writes.
If radius lookup fails, leave the game value untouched and keep valid treasure
alerts working.

## Deferred work

- [ ] **Performance.** If changes warrant new measurements, compare three
  matched 60-second routes per build against 1.2.12 without a concurrent
  build. Record graphics settings, frame times, 1% lows, process CPU and
  worker CPU during gameplay, idle and background operation.
- [ ] **Latency.** Measure at least 20 holds per editor build. Use individual
  samples for the 550 ms p95 opening and 25 ms p99 input gap targets.
  Five-second maxima cannot establish p99. Include loading and UI recovery.
- [ ] **Route compatibility.** Repeat the inconclusive comparison only when
  the [control](docs/route-mod-compatibility.md) can draw a route on its own.
- **Observer experiments.** Keep P3b. Revisit P3c idle reads or P4 minimap
  hooks only if measurements justify them. Keep the rejected paired skips
  disabled. See the [observer audit](docs/observer-audit.md).
- **Editor ideas.** Screen-corner anchors across resolutions and aspect
  ratios, and configurable icon fades.

## 2.0.0 release record

- [x] Ship the Gilded + Glass RmlUi editor, 500 ms toggle hold, live settings,
  diagnostics, audio fixes and P3b. Keep the ImGui fallback and existing INI
  bindings. See the [changelog](CHANGELOG.md#200---2026-12-18) and
  [original implementation checklist](https://github.com/Kryptesa/PirateHatHUD/blob/v2.0.0/TASKS.md).
- [x] Check local builds on EXE 1.0.0.4090 at 2560×1440 HDR10. Confirm editor
  opening, Apply, treasure state changes, menu and minimap transitions, live
  radius adjustment and Alt+F4 input recovery. Check close button alignment
  and Diagnostics spacing in the preview. The final CI ZIP had no separate
  gameplay run.
- [x] Record [P3b measurements](docs/observer-audit.md#editor-and-route-session-2026-12-18).
  The worker averaged 1.81% of one logical processor in quiet gameplay and
  2.46% in a mixed editor and route session. These were different workloads.
- [x] Check both route load orders, the editor hotkey and stopping the HUD
  during play. See [test results and limitations](docs/route-mod-compatibility.md).
- [x] Publish [`v2.0.0`](https://github.com/Kryptesa/PirateHatHUD/releases/tag/v2.0.0)
  at `74022f1`. [Prepare release](https://github.com/Kryptesa/PirateHatHUD/actions/runs/50340272622)
  passed formatting, architecture checks, 35 CTest cases and 36 research tests.
  The public `PirateHatHUD-2.0.0.zip` matched the CI SHA-256 digest
  `b08e3391008ad1401085c832fcb3ca9d5444c320519d59a1162176e082493160`.
