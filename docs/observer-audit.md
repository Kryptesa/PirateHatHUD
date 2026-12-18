# Observer audit and migration plan

Reviewed 2026-12-18 against `v1.2.12`, `ed430dc` and the uncommitted UI reader experiment.
This is a proposal. [Architecture](architecture.md) describes the implementation.

**Decision.** Make existing hook captures trigger work. Keep one bounded, validated
UI traversal when visibility actually needs checking. Keep the current hook sites,
thread ownership and public state semantics. A fully event-driven minimap requires
evidence of a reliable visibility and lifetime signal that we do not have today.

## What we measured

| Evidence | Interpretation |
| --- | --- |
| EXE 1.0.0.4090, Release source `bb536f6b2d27e037`, i7-12700KF. The polling thread accumulated 749.7 CPU seconds in 777.9 seconds. Two six-second background samples used 98.8% and 98.7% of one logical processor, almost entirely in kernel time. | The worker can occupy roughly one logical processor even while unfocused. This measures a thread in one editor build. It gives no FPS delta or population estimate. |
| Three F9 down edges to `Settings editor opened` took 1,532, 1,290 and 1,285 ms. The configured hold is 500 ms. The first logged DX12 recording was 51 ms after its open log. | The delay is already present before that rendering marker. The open log follows input attachment. Split time spent waiting for input processing, attaching and recording before attributing each millisecond. |
| The 257-entry menu fixture performs 2,064 uncached and 1,293 cached reader calls. The scanner regression found one native candidate per tested type with both observer caches populated. | Immutable type caching helps. It still leaves a linear walk of live entries for each observer. These are fixture counts. |
| Local Release microbenchmark, 2,000 eight-byte reads across a touched 128 MiB allocation. Baseline 307.23 ms vs 1.34 ms with range reuse. Audit rerun 259.63 ms vs 1.06 ms, identical checksums. | Repeated `VirtualQuery` is a strong suspect. This workload starts at the first page of one allocation, favorable to reuse. Real allocation order, fragmentation and per-observer costs remain unmeasured. |

The released tag has the same repeated region checks, two UI traversals and
observer-before-hotkey order. Its startup discovery and sound policy differ.
Test the release separately. Do not extrapolate the editor build's timings to it.

## Where the work happens

[AppSession](../src/app.cpp) subscribes to three typed signals. The owner calls
`poll()` before handling input and sleeps 5 ms **after** the work. The interval
therefore includes every read, validation and callback. Moving the hotkey check
earlier alone still leaves it waiting behind the previous iteration.

| Source | Current behavior | Work to remove or retain |
| --- | --- | --- |
| [Treasure](../src/game/treasure/observer.cpp) | Both pre-instruction hooks filter the hat source and capture a base, pre-state and event count. Once a base exists, each poll rereads the counter even with no new capture. | Read on a generation change, follow up until settled and reconcile occasionally. A hook is evidence of a possible change. The authoritative state is `counter > 0`. |
| [Menu](../src/game/menu/observer.cpp) | Open and close hooks match the last resolved root. Every poll still resolves the root, brackets a byte read with [capture samples](../include/game/menu/capture.hpp) and publishes changes. | Consume the open latch promptly. Confirm closure and root identity before admitting the HUD or sound. A replaced root can evade the old hook filter. |
| [Minimap](../src/game/minimap/memory.cpp) | No visibility hook. Each sample resolves a unique root and checks the canvas, backlink, names and the ancestor chain. | Schedule visibility checks by demand. A dialogue can hide an ancestor while the menu byte stays closed and opacity stays positive. Preserve the [draw gates](minimap-observation.md). |
| [Audio](../src/game/audio/observer.cpp) | When sound is available, check at most every 50 ms. The app reads `state()` directly. The observer also publishes a signal. | Move to a fresh validated sample on a possible playback and monitor while playing. Preserve [both matching snapshots](audio-volume-observation.md) and stop on unknown or mute. |
| [Radius](../src/game/range/modifier.cpp) and [INI](../src/platform/config.cpp) | The modifier checks on change or after one second. Live configuration rereads enabled settings once a second and after Apply. | Retain these independent deadlines. They protect against ownership changes and edits preserving file size and timestamp. |
| [Hotkeys](../src/platform/hotkeys.cpp) and [editor](../src/render/editor.cpp) | Registered WM_HOTKEY edges, key-state fallback, release/hold, focus, Escape and editor actions share the owner loop. | Keep servicing input independently of expensive sampling. The renderer consumes a HUD snapshot and owns presentation only. |

### Findings in priority order

1. **High — unbounded input latency relative to the 500 ms gesture.**
   [ToggleGesture](../src/platform/hotkey_binding.cpp) starts timing when the owner
   consumes a press. It tests elapsed time before processing a release. A delayed
   sample can classify a tap as a hold. An already released queued press can
   instead look like a tap. Timestamps alone cannot recover an unobserved release.
2. **High — duplicate discovery in steady state.** The branch shares the initial
   UI slot, but [find_ui_root](../src/game/shared/ui_memory.cpp) follows the owner
   and walks up to 4,096 entries separately for each target. The 100 ms retry
   limit in [UiLayoutSelection](../include/game/shared/ui_memory.hpp) applies to
   discovery after failure. Healthy selections are sampled every call. The game
   continues to do this work in the background and with the toggle off.
3. **High — trusting a cached root or the most recent hook can show stale UI.**
   Another entry can become a duplicate without changing the array address,
   count or previously matched entry. A brief menu opening must reset the HUD
   return timer even if the menu closes before the next poll. Treasure enter and
   leave can both leave a positive counter. No hook provides a complete snapshot.
4. **Medium — some periodic work has no consumer.** Sound can be idle for minutes.
   Conversely, sound-only operation still needs menu and minimap visibility.
   The indicator tracks how long the interface has been ready even when no
   treasure is active. Turning all observation off in idle gameplay would change
   the next icon's return delay.

## Implementation order

### P0. Isolate the cost and validate the small fix

- Collect owner-side, fixed-size aggregates for time per observer, UI entry count,
  full traversals, region queries, reuse hits, failed copies, poll gaps and
  hook-to-consumption delay. Split F9 down, dequeue, hold decision, input attach,
  first editor recording and close. Log summaries at debug level, never per
  pointer, hook or frame. Keep the comparison instrumentation identical.
- A/B the current [reader experiment](../src/game/shared/memory_reader.cpp)
  alone. It uses 32 stack-local readable ranges per traversal, performs a fresh
  `ReadProcessMemory` for every value and invalidates a hit on copy failure.
  No addresses survive in this reader across polls. Keep the original reader
  for other modules. Count misses with descending addresses and over 32 regions.
- Recheck invalid ranges, overflows, guard/no-access pages, protection changes,
  split reads and unmapping between query and copy. A successful copy cannot
  prove unchanged protection. If reprotection breaks a safety invariant, narrow
  or drop reuse. Never substitute unchecked pointer dereferences.
- If the release reproduces the cost, test a minimal backport on `v1.2.12`
  separately from the editor and scheduling work. Report the observed gain
  and remaining costs before choosing a hotfix. Revert the reader alone on failure.
- If region queries no longer dominate, rank remaining costs from the measurements
  before changing cadence. Keep an uninstrumented control for the final timings.

### P1. Use the existing captures to schedule work

Keep `start / poll / state / subscribe / stop`. The owner still calls `poll()`,
but an idle call normally checks only local generation numbers and deadlines.
Keep callbacks capture-only. No callback dispatch, waits, allocation, file I/O,
new Windows hooks or calls into the editor. Keep [hook retirement](../include/game/shared/observer_hooks.hpp)
and all existing subscription and shutdown rules.

1. Drain input and inspect captures before optional work. Prioritize stop, focus
   loss and cancellation. Keep one owner for registration, draft application and
   publication. Recheck input after a costly pass without dispatching an action
   twice. Schedule from a monotonic clock and skip missed periods instead of
   replaying overdue polls. Keep input responsive during loading and unknown UI.
2. **Treasure.** Use the capture sequence as a dirty flag. Sample the latest
   valid base with a sequence check before and after the read. A changed
   sequence or base requires another pass. Preserve the compare/exchange that
   protects a newer base. The current separate atomics cannot guarantee a
   coherent multi-writer record. Never derive state by counting hook calls.
   Even with a stable sequence, the write can still be pending. Schedule a
   follow-up on the next owner turn and a bounded retry for an unsettled read.
   Keep a slow reconciliation when a base is known. Before the first capture,
   stay unknown. Test bursts, nested counts, base reuse and missed transitions.
3. **Menu.** Latch an opening immediately to suppress output. Preserve the
   generation and opening bit together through the subsequent read. Do not
   clear the latch just to ask whether work is due. Revalidate on close, startup,
   focus return, root change or inconsistent reads. Defer a racing close.
   Keep a periodic identity and state check even while latched open, because
   hooks filtered by a stale root cannot announce its replacement.
4. Commit related observer changes before one policy update and HUD publication.
   Never combine an old visible minimap with an unverified close. Continue
   advancing the return timer without events. Preserve the
   [sound policy](../src/features/treasure_sound.cpp) for first eligible gameplay,
   muted versus blocked detections, cooldown, editor preview and no replay.
   Apply merged settings before HUD or playback for that turn.

Proposed starting budgets for experiments, not measured guarantees or INI options:

| Situation | Work due |
| --- | --- |
| Input, editor or pending hook | Service cheap local state on the existing short owner turn, targeting ≤5 ms between opportunities. Measure actual gaps. |
| Treasure stable with a valid base | Reconcile at 250 ms initially, sooner on capture or recovery. Reduce this interval if transitions are missed. |
| Visible gameplay or pending HUD return | Validate UI at most every 33 ms in steady state, immediately on a relevant transition or before a new alert. Preserve readiness timing while idle. |
| Menu open, focus lost or toggle off | Suppress ineligible sound. Reduce discovery to 100–250 ms only where output and readiness semantics permit. Revalidate before resuming. Focus loss alone must not change HUD policy. |
| UI unavailable | Publish unknown, retry discovery at 100 ms initially, back off to 500 ms during prolonged loading. Reset backoff on a useful capture or focus return. |

A deadline does not bound a single synchronous walk. If the measured tail still
blocks input after P0 and P2, split long traversals into bounded work units with
owner/array and generation revalidation. Discard changed or incomplete results.
If coherence cannot be demonstrated, keep complete passes and address input
isolation in a separate design. Never move game reads into Present or the hooks.

**P1 gate.** First run the scheduler in observation mode on the existing samples.
Record which reads it would skip, and compare the resulting transition sequence
and timestamps against the current policy with a fake clock. Feed the same captured
values to both decisions so neither consumes an event twice. Include an activation
between two scheduled UI checks and a visible-to-hidden-to-visible transition.
If a short transition changes a notification or resets the return timer only in
the reference trace, retain the faster check for that source. Observation mode
must neither publish a second signal nor play sound. Disable it for CPU measurements.

### P2. Share a traversal, keep independent decisions

Put shared discovery in the existing `game/shared` module. Supply the two observers
with the same owner-turn lookup, using the existing `MemoryReader` seam for both
live data and fixtures. Keep the lookup inside `game_observers`. The app supplies
time and demand, never raw pointers. No new dependency on config, rendering or
platform. Preserve separate `UiLayoutSelection` state and typed publications.

- Resolve the owner, array and bounded count once per due pass. For each requested
  layout, traverse the common chain once per entry. Classify both exact script
  names in that traversal when both are needed. Do not mix names in the existing
  single-name identity cache. Keep independent classifications or explicitly
  key a combined result by image and type. Recheck writable names every pass.
- A null link is an empty slot. Failure to read a non-null shared path invalidates
  both affected results. A duplicate for one target invalidates that target even
  if the other is unique. An unvalidated layout must not displace a valid one.
  Check the owner, array and count again before accepting a pass. Never publish
  partially collected pairs. Revalidate canvas ownership and ancestor draw gates.
- Do not persist a native script object, absolute vtable key, copied object prefix
  or array index as a shortcut. Keep image-relative type keys and process-lifetime
  capture storage. Clear the menu hook's root on invalidation. Invalidate previous
  results on replacement, reordered entries, changed image or a failed read.
  No cross-turn fast path based solely on a live pointer, array count or hash.
- Compare old and new results on the **same recorded synthetic input**, including
  original and expanded layouts, mixed layout selection, reordering, duplicates
  introduced after warmup and a replacement at a reused address. Count traversals
  per due layout, including layout recovery. Restore separate walks if results diverge.

### P3. Remove idle reads where the consumer supplies a trigger

- Ask for a volume sample when a detection could notify, including the first
  eligible sample after loading and manual sound tests. Continue checking at
  50 ms while a sound is pending or playing. Verify completion is observable
  before using it to stop polling. `sound_requested_` alone is not a completion
  signal. Keep the existing cadence until that is solved. Do not replay a missed
  notification or start cooldown on a muted one.
- When no HUD or sound consumer exists for the session, skip unnecessary UI
  discovery only after testing startup, disabled bindings, and cleanup. Keep
  treasure range ownership checks independent. A temporary toggle-off still
  needs correct state on return. Do not skip detections the sound policy must consume.
- Keep INI reads at one second and explicit reload on Apply. File notifications
  alone would miss supported edits. Avoid new hooks for volume, files or focus.
- If CPU is still material after these steps, evaluate a message-aware owner wait
  for registered hotkeys and the earliest policy deadline. Keep a bounded timeout
  for capture atomics, polled keys, focus, release and held gestures. An indefinite
  message wait would miss changes that never enqueue a Windows message.

### P4. Research only if the residual minimap cost warrants it

Look for an existing reliable signal for UI rebuilds and actual minimap visibility.
Require coverage of settings, map, dialogue, cutscenes, ancestor clipping and opacity,
loading, teleport, resolution changes and UI replacement. A draw callback cannot
prove hiding by its absence during occlusion or a stalled renderer. An unchanged
root does not prove unchanged visibility. Retain the bounded sampler unless a
candidate passes side-by-side comparison without changing another mod's behavior.
Any new hook needs its own review, collision tests, opt-out and rollback. No new
game or graphics hook is part of P0–P3.

## Compatibility and release gates

The [route investigation](route-mod-compatibility.md) documents two distinct risks.
Absolute vtable keys once looked like extra game objects to a third-party scanner.
The separate CrimsonRoute `queue_unavailable` symptom also appeared without
PirateHatHUD. Historical isolated successes on EXE 1.0.0.3576 do not certify 4090.

- **Scanner safety.** Extend the existing two-cache [candidate test](../tests/game/menu_tests.cpp)
  to all new long-lived storage, queues and diagnostics. Exactly one real minimap
  and world-map candidate must remain in the fixture after warmup and replacement.
  Keep unique executable matches, command filters and immutable RTTI rules.
  A conflicting or ambiguous site leaves that feature unavailable. No fixed-address
  fallback, third-party patch replacement or process-wide scan.
- **Hook lifetime.** Keep partial activation, disable failure, late callback and
  process-lifetime retention tests. A retained DLL alone does not protect a later
  patch at the same address. Test both load orders and stop in isolation. If a
  test demonstrates ownership loss, block rollout and review safe teardown separately.
  Preserve graphics probe lifetime, DXGI queue selection, input subclass chaining
  and radius restore-only-if-owned behavior.
- **Deterministic tests.** Use a fake monotonic clock and counted `MemoryReader`.
  Prove zero treasure reads before a base, zero redundant walks between deadlines,
  one common walk per due layout, and bounded retries after failure. Test a new
  capture during a read, open/close in one turn, stale roots, unknown recovery,
  499/500 ms holds, delayed dequeue, tap/release during a slow turn, focus loss,
  editor cancellation and failed saves. Preserve [sound](../tests/features/treasure_sound_tests.cpp),
  [HUD](../tests/features/indicator_tests.cpp) and [app](../tests/app/app_tests.cpp)
  outcomes. Run formatting, architecture checks, Release build and CTest per stage.
- **Real sessions.** Use the same save, route, camera, graphics and warmup. Compare
  loader only, the released ASI, its isolated candidate, the editor baseline and
  its candidate in separate launches. For each route mod first run that mod alone,
  then add one HUD build at a time. Start with distinct bindings. Test overlapping
  F9/F10 separately with an intentional stop. Try the combined stack last.
  Include `show_icon=0` to isolate graphics, then SDR/HDR, ReShade and frame
  generation where available. Record EXE, build ID, ASI hash, mod versions,
  load order, settings and paired logs. Redact personal paths before sharing.
- **Attribution.** Compare each candidate with its own baseline. Use the same
  route mod alone as the control for a missing route. Distinguish menu/minimap
  discovery failures from graphics queue failures using both logs. A failure only
  after unload or resize needs a separate reproduction. Roll back to the last
  verified ASI with the same INI before attributing a regression to a stage.
- **Exercise behavior.** Check actual minimap and world-map routes, treasure
  activation/deactivation, `force_show=1`, Esc/M/I, quick reopen, map transitions,
  hidden minimap, cutscenes, loading a save, teleport, resize, alt-tab, mute,
  sound-only, radius conflicts and stop. Check editor input and Apply on the
  editor branch only. Do not treat successful route calculation as proof of drawing.
- **Measure acceptance.** Start with three matched 60-second foreground runs per
  build and separate idle/background runs. Record worker CPU seconds per wall
  second, process CPU, median FPS, 1% lows, p95/p99 frame times, input-service gaps
  and an instrumented hold-to-open distribution over at least 20 attempts.
  Proposed targets on the reference machine are below 0.20 CPU seconds/second
  for the worker, p99 input gap below 25 ms and p95 F9 down to editor-open log
  within 600 ms. Record first draw separately. Require no lost or duplicate
  alerts, false UI candidates, new route failures or reproducible frame-time
  regression beyond baseline variation. Include separate active-gameplay and
  idle results. Repeat noisy comparisons before deciding.
  Stop at the first failing stage and revert that stage only. Keep the last
  verified build and INI for rollback.

**Current status.** The local reader candidate passed all 34 Release tests,
including architecture and cache regressions. Its in-game CPU, frame times,
input latency and route compatibility are unverified. P1–P4 remain proposals.
