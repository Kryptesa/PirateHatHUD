# Minimap visibility observation

The icon requires a valid visible minimap sample, including in force_show mode.
Unknown memory hides the icon; polling retries naturally. Treasure state is
retained while menus or cutscenes hide the minimap.

## Runtime sampling

The UI root pointer slot comes from a unique executable launcher constructor
signature covering the vtable initialization, root store and ready flag write.
Crimson Desert 2.06.00 (EXE 1.0.0.3840) changed the instructions after these stores.
The RIP-relative root store supplies the slot address, which must be
aligned and inside the loaded image. Missing or ambiguous code rejects startup;
there is no historical RVA fallback.

The observer follows the shared guarded UI owner chain and enumerates the live
UI array. Exact game-module MSVC script RTTI
`.?AVUIGamePlayControlRootMiniMap@uiCommonScript@pa@@`
selects exactly one render root. Array position is irrelevant; duplicate roots
or failed relevant reads yield unknown. Only immutable RTTI information is cached.

From the render root, +118 supplies the script and +120 the native definition
named `MinimapView`. Script +8 must identify `MinimapHudBody`; its +3F0 binding
supplies the native minimap canvas. Canvas +8 must identify `MinimapCanvas`,
and definition +D8 must point back to that canvas. Definition names are exact,
including their terminators, through the C-string pointer at +F8.

Sampling follows definition +38 parents from the canvas to the identified view.
The chain must include the owning script body. At most 24 definitions are read;
null links, cycles, excessive depth and an unrelated view yield unknown. Every
definition in the chain must pass these native draw admission conditions:

- Definition +B0: `(flags & 0x60) == 0x40` and bit 0x80 set.
- Definition +97: clipping bit 0x20 clear.
- Definition +C0 points to computed properties; float +40 is positive.

Zero opacity or a rejected draw flag yields hidden. Missing properties,
non-finite opacity, opacity outside [0, 1], or any failed relevant read yields
unknown, even if another ancestor already indicated hidden. All required reads
are completed before publishing a known state.

All heap links, names and properties are read afresh on each poll. The binding
and field offsets depend on the game version. Transient changes between reads
can yield unknown. The observer samples draw flags, clipping and opacity.

## UI layout selection

The root slot comes from the unique launcher signature. The minimap observer
tries both layouts and selects the only one that verifies the exact script type,
widget names, canvas ownership and ancestor fields. Either a visible or a hidden
minimap can validate the layout. The observer samples the selected layout until
its data becomes unavailable. It then retries both layouts at most once every
100 ms. The observer logs a successful selection at info level.

EXE 1.0.0.3576 and 1.0.0.3663 use the expanded UI layout. On EXE 1.0.0.3840,
the expanded layout puts the definition name at +108. The sampler requires
one exact `MinimapView` name match and uses that offset for the body and canvas.

On 2026-11-18 the compiled samplers on EXE 1.0.0.3663 reported a visible minimap
and a closed menu with the expanded layout. Both returned unknown with the original layout.
With the corrected ASI installed, the log recorded valid volume, a visible minimap
and a treasure activation at 10:40:25 UTC. The tester saw the icon and heard the alert.

| Field | Original | Expanded |
| --- | --- | --- |
| Binding node to render root | +10 | +28 |
| Script to native minimap canvas | +3F0 | +410 |
| Definition name pointer | +F8 | +100 or +108 |
| Definition canvas backlink | +D8 | +E0 |
| Definition draw flags | +B0 | +B8 |
| Definition computed properties | +C0 | +C8 |

The definition parent (+38), clipping byte (+97), canvas definition (+8),
computed opacity (+40), render-root script (+118) and view (+120) are unchanged.
Read-only inspection on 2026-11-07 found exactly one minimap and one main-menu
script among 147 entries. The expanded canvas backlink and all nine named
ancestors were coherent. Native instructions still test clipping at +97 and
the same visibility bits at the new +B8. Automated fixtures exercise the full
minimap suite with both layouts, including failed reads and replacement objects.
On 2026-11-07 the user confirmed that the patched test build resolved the missing
icon and sound. Its debug log records valid audio samples, menu transitions,
visible minimap samples and treasure counter transitions from inactive to active
and back.

## Live evidence on Crimson Desert 2.03.02

Read-only research traced the native canvas virtual draw dispatch to the UI
draw admission function, which checks flags, clipping and computed opacity.
The observed parent chain was:

`MinimapCanvas -> NoStickyIconContainer -> MinimapScaleLayer ->
MinimapMaskContainer -> MinimapDisplayWrap -> MinimapHud ->
UIHudScaleMinimapHudWrap -> MinimapHudBody -> MinimapView`.

A 100-second capture at 100 ms intervals sampled the canvas and five ancestors,
plus the old proxy and menu state. All 20 fields remained readable:

- Visible gameplay: sampled draw flags D0, opacity 1.0.
- Hide setting enabled in gameplay: canvas and sampled ancestors changed to 50.
- Menu open: canvas could retain D0 and positive opacity, while the view changed
  to 90 and its opacity became zero.
- Returning to gameplay and disabling hiding restored the relevant flags.

A second capture sampled 270 times over 42 seconds at 150 ms intervals, with no
unreadable fields. During a dialogue/cutscene, the view changed
D0 -> 90 -> D0 while the menu byte stayed zero. Sampled opacity fell to about
0.0885, then returned to 1.0. The minimap disappeared and reappeared during
the same sequence. Positive opacity alone would incorrectly report visible;
the view's rejected draw flag supplies the necessary ancestor gating.

Earlier research used byte +BE of a CommonInfoDescription named
`CoolTimeToolIcon4` beneath RootStatusGauge as an empirical proxy. That byte
tracked several transitions but belonged to a status icon. The current observer
has replaced it with the native minimap canvas and ancestor checks.

## Validation and remaining checks

Unit tests cover canvas/ancestor draw gates, clipping, opacity, failed reads,
exact names, ownership, nulls, cycles, bounded depth, duplicate roots, outer
array reordering, replaced render roots/canvases and startup without the game.

The compiled ASI passed the in-game check on 2026-09-27 after a full game restart
with force_show enabled: visible gameplay; hiding in menus and the map; delayed
return; the hide-minimap setting; dialogue/cutscene hiding and return; continued
operation after save loading and teleport. Return timing was checked visually,
without an instrumented measurement. Game version, graphics settings and logs
were not recorded for this pass.

Remaining compiled checks: F9/F10 and normal treasure detection with force_show
disabled.

MinimapObserver belongs to game_observers and has no rendering/config dependency.
It publishes typed state changes from poll on the owner thread. Stop resets state
to unknown; the observer can restart. Application composition polls all sources
before publishing a coherent HUD snapshot and resets subscriptions before
graphics shutdown. The guarded memory reader validates committed readable
regions and uses ReadProcessMemory to tolerate unmapping races.
