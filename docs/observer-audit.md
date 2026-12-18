# Observer audit and migration plan

The original review compared `v1.2.12`, `ed430dc` and the UI reader experiment.
[Architecture](architecture.md) describes the current implementation.

**Decision after P3b.** Keep the shared traversal, page checks, 20 Hz routine
UI schedule and existing hooks for 1.3.0. The foreground worker met the CPU
target. Prioritize release validation and compatibility. Keep P1c on hold
because both paired trials returned stale samples. Defer P3c and P4 unless
further measurements show a need.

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

### P1a. Test object lifetime and existing captures (2026-12-18)

**Reject a persistent target as proof of uniqueness.** The
[menu fixture](../tests/game/menu_tests.cpp) compares normal discovery with
a lookup restricted to the previously matched slot. Both see the same owner,
array, count, target path, immutable type and closed byte. Making a neighboring
script unreadable or changing only its type to a second menu leaves the restricted
lookup closed. Full discovery correctly returns unknown in both cases. Replacing
the target also leaves the old byte readable and closed while the new menu is
open. Checking the path catches replacement but misses the two neighboring
changes. A periodic refresh would leave a window for incorrect HUD or audio.

Keep the immutable image-relative identity cache. Cache the resolved pair only
for one validated pass in P2. Across turns use the last confirmed blocking
state to defer optional work with a recovery deadline. Never admit output
using an old root. Reconsider persistent roots only with evidence of a reliable
generation covering replacement, membership, type changes and invalidation.
Even such a generation would not replace live minimap ancestor checks.

| Existing signal | Evidence and limits | Scheduling consequence |
| --- | --- | --- |
| Menu | Both callbacks filter by the last resolved root. The new `MenuCapture::pending_since` test inspects a rapid open/close without clearing the opening latch and detects a close during sampling. | Use the non-consuming check for work due. Only the owner takes the latch. A racing close or latched open needs a follow-up even with no later event. A replacement can bypass the filter. |
| Treasure | In the P0 log at 12:00:52 and 12:01:04 UTC the two captured pre-values 0 and 1 preceded observed states active and inactive. The hooks run before the write. | Schedule a counter sample and follow-up. Two transitions do not establish coverage. Neither event count nor pre-value proves the final count. |
| Minimap | In the same log the menu opened at 12:09:39.035, the minimap became hidden at .355, the menu closed at 12:09:40.536 and visibility returned at .568. These are publication times on the owner thread. | Do not infer minimap state from menu events. Keep testing the live canvas and ancestors before output resumes. |

**Blocked interval.** With menu open and minimap hidden, all 61 focus samples
were in the background from 12:10:03.336 to 12:11:03.320 UTC. The worker used
54.203 CPU seconds in 59.992 s (90.35% of one logical processor). Eleven complete
diagnostic windows covered 56.42 s with 906 polls and 1,812 walks of 146 entries
each. No menu or minimap state change was published in that interval.
The installed P0 build has no per-capture menu trace. Silence cannot establish
how many callbacks ran or how many walks were safe to skip.

**Visible minimap control.** The next menu close and visible minimap were
published at 12:13:51.134 and .166 UTC. From 12:14:15.413 to 12:15:04.398
the worker used 43.500 CPU seconds in 48.989 s (88.80% of one logical processor).
All 50 focus samples were outside the game. Eight complete diagnostic windows
contained 762 polls and 1,524 walks in 40.87 s. Both samples show two walks
per poll regardless of the last published menu state. Neither measures foreground
gameplay, FPS impact or a speedup from the proposed scheduler.

### P1b. Compare schedules before changing runtime behavior

Start with a confirmed open menu and hidden minimap. Compare 100 and 250 ms
recovery deadlines independently. At 250 ms, a hypothetical uninterrupted
56.42 s blocked interval with an immediate first check and no extra triggers
would need at most 226 paired checks (452 walks before P2). This is a work
estimate, not a CPU result. Force an earlier check on a close, changed capture,
focus return, unknown state or pending output. Keep the opening latch and
return timer intact. Continue consuming blocked detections without replay.

Run the reference and candidate on the same recorded observations. Include
monotonic times, non-consuming generation checks, before/after latch samples,
validation results, causes of forced work and policy outcomes. Record no raw
objects or absolute vtable values. Use the reference for actual output. Compare
the candidate's skipped walks, stale intervals, first eligible HUD time and
notification decisions. Include a replaced root that never triggered a hook.
Do not enable a skip if a recovery deadline delays a required transition.
P0 aggregates alone cannot drive this replay.

**Replay result.** The [fake-clock regression](../tests/app/ui_schedule_trial_tests.cpp)
feeds a steady blocked UI every 10 ms for one second. With one walk per
observer per turn, the 100 and 250 ms paired schedules would skip 180 and 192
of 200 walks. In a separate trace the menu root is replaced and closes without
a matching callback at 10 ms. With treasure already active, both trials miss
the first eligible notification and request it at the next deadline instead.
They also delay the icon with a 40 ms return delay. Reject both paired
schedules even if a real session shows no mismatch. Counts of different
decisions are per sampled turn, not counts of distinct treasures.

The third trial always pays for menu validation. It can defer only the minimap,
for up to a 100 ms deadline, while the last pair was open/hidden and the current
menu remains open without a changed root or capture. In the 50 ms cadence
fixture this saves 50 of 202 walks over 101 samples. The replacement trace has
no HUD or sound disagreement. A minimap that becomes visible before the menu
closes still produces a stale observation. The trial does not simulate changes
in memory between reordered reads, layout rediscovery, or input timing after
skips. Require a fresh paired validation on resume and recheck captures before
publication if the real order ever changes.

**Field check procedure.** At debug or trace, [application diagnostics](../src/app/ui_schedule_trial.cpp)
compare all three schedules online. Every five seconds look for three
`Observer P1b` summaries alongside P0. Keep the game focused for a visible
minimap baseline, hold a menu open for ten seconds, close and reopen quickly,
then resume gameplay and trigger a detection. Repeat around loading a save and
focus changes. Check the following before considering P1c.

- `walks_saved` counts hypothetical skipped traversals. `forced` and `deadline`
  count checks of a previously blocked pair. `capture_polls`, `openings` and
  `races` count turns with capture activity, latched opens and late captures.
- Inspect `stale`, `max_stale_ms` and `replacements_missed` even with zero
  `hud_diff` and `sound_diff`. Differences compare normal HUD state and sound
  policy requests, before rendering or playback. `max_input_gap_ms` is the
  observed reference interval immediately before servicing hotkeys.
- All walks still run. Neither the comparison nor its logs demonstrate CPU
  savings. Disable debug instrumentation for a later CPU comparison.

#### P1b field sample, 2026-12-18

Release source `637be53369bd9d9e`, ASI SHA-256
`1F8D7912B777A9566FBEA54A063B80F5D277E53DD2BDC54CFFF5DF1F33941487`.
EXE 1.0.0.4090, RTX 5080, 2560×1440, format 24, color space 12, debug logging.
The session started at 12:28:02 UTC. All three trials ran on the owner thread
with reference output. No actual walks were disabled.

Windows thread counters sampled once a second from 12:29:54.933 to 12:31:34.914
gave 89.094 CPU seconds over 99.986 seconds. Grouping by matching focus at
both ends of each interval gives 42.000 CPU seconds in 46.982 seconds in
focus (89.4% of one logical processor) and 44.469 in 49.995 seconds outside
focus (88.9%). Three intervals crossed focus transitions. Further excluding
menu or minimap transitions leaves 31.997 seconds in focus with a closed menu
and visible minimap (89.3%). These are cumulative samples, not a continuous
route or a measurement of FPS.

The 24 P1b windows ending from 12:29:36.021 through 12:31:32.296 covered
1,912 polls per trial, nine opening latches, eight closes in the reference log
and one positive treasure transition. Fourteen of 17 capture turns had a
late capture or a transition during sampling. The longest reference gap before
input service was 386.59 ms. No trial reported a changed HUD or playback
decision, or a skipped menu root replacement.

| Proposed skip | Hypothetical walks saved | Stale polls | Longest stale interval |
| --- | ---: | ---: | ---: |
| Both, 100 ms | 1,252 | 1 | 100.24 ms |
| Both, 250 ms | 1,716 | 7 | 130.39 ms |
| Minimap only, 100 ms | 625 | 0 | 0 ms |

The minimap-only trial would skip 184 minimap walks in 298 polls during three
stable menu windows ending at 12:30:46.539. This helps only while blocked.
The independently timed P0 windows ended at 12:31:32.835 and covered 1,922 polls,
3,844 walks of 146 entries each and no reported UI copy failures. Menu and
minimap averaged 22.64 and 22.61 ms per turn, together 71.6% of elapsed time.
Do not use the offset P0 windows as the exact denominator for P1b.

Keep both paired skips disabled. The minimap-only result warrants further
testing around UI replacement and layout recovery. The reference still read
the minimap first, so it cannot validate an actual order change. Prioritize
the shared traversal for ordinary visible gameplay. No matched release,
frame-time or route-mod comparison was made in this session.

### P1c. Use the existing captures to schedule work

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
| Visible gameplay or pending HUD return | Preserve current checks until P2 timings justify a cadence. Two P0 walks already exceed 33 ms on average. Validate immediately on a relevant transition or before a new alert. Preserve readiness timing while idle. |
| Menu open, focus lost or toggle off | Suppress ineligible sound. Reduce discovery to 100–250 ms only where output and readiness semantics permit. Revalidate before resuming. Focus loss alone must not change HUD policy. |
| UI unavailable | Publish unknown, retry discovery at 100 ms initially, back off to 500 ms during prolonged loading. Reset backoff on a useful capture or focus return. |

A deadline does not bound a single synchronous walk. If the measured tail still
blocks input after P0 and P2, split long traversals into bounded work units with
owner/array and generation revalidation. Discard changed or incomplete results.
If coherence cannot be demonstrated, keep complete passes and address input
isolation in a separate design. Never move game reads into Present or the hooks.

**P1 gate.** Require the P1b comparison with a fake clock. Include an activation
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

#### P2 implementation and test baseline

[Paired polling](../src/game/shared/ui_poll.cpp) retains both independent
layout selectors and the original hook sites. A turn performs at most one
walk per requested layout. The [146-entry fixture](../tests/game/minimap_tests.cpp)
compares both paths on the same simulated memory after warming immutable RTTI.
The original layout used 1,570 separate reader calls versus 840 paired. Both
expanded name placements used 1,571 versus 841. These counts include the live
minimap gates and table recheck. They exclude the menu state byte, which is
sampled separately in both paths. Writable names and fragmented regions can
change the result in game.

For the next matched sample use `Observer P2`. In healthy same-layout play,
expect `ui_walks` and `shared_walks` close to `polls`, with roughly 146 entries
per walk on the reference save. Compare `ui_ms / polls` with the sum of the
two P0 UI timers per poll. Check wall time, worker CPU and input gaps separately.
A faster poll can start more polls per second. P1b remains diagnostic only.
Its minimap-only trial can now save only passes the menu would not also need.
Check replacement, loading, capture races and route drawing in game before
treating the change as validated.

#### P2 field sample, 2026-12-18

Release source `d304685c2be9d6f8`, ASI SHA-256
`991DD72C0C3675F9ED1D5787CCB795EE88915F691E755300B40FF5F7790AC51C`.
Session started at 12:41:16 UTC on EXE 1.0.0.4090, RTX 5080, 2560×1440,
format 24, color space 12, debug logging. Both observers selected the
expanded layout. The initial resize returned 0x80070057 before successful
overlay initialization.

Windows sampled worker TID 40000 once per second from 12:43:16.946 to
12:45:06.917. Exclude one interval spanning a focus change and, for the
gameplay row, intervals with menu or minimap transitions. Values below are
percentages of one logical processor. Durations are cumulative.

| State | P1b | P2 |
| --- | ---: | ---: |
| In focus, including menus | 89.4% over 46.982 s | 80.7% over 41.982 s |
| In focus, menu closed and minimap visible | 89.3% over 31.997 s | 82.6% over 19.002 s |
| Background, menu open and minimap hidden | 88.9% over 49.995 s | 78.6% over 66.995 s |

Compare the first 24 full observer windows after minimap discovery in each
session. P2 windows ended at 12:42:59.368 through 12:44:55.083. Each of the
4,113 polls made exactly one shared traversal of 146 entries. No UI copy
failures were reported. The samples mix gameplay and menu time in different
proportions. They do not isolate the effect of this change on FPS.

| Diagnostic | P1b | P2 |
| --- | ---: | ---: |
| Wall seconds covered | 121.48 | 120.48 |
| Worker CPU time per poll | 56.94 ms | 23.63 ms |
| UI elapsed time per poll | 45.25 ms | 17.53 ms |
| UI reader requests per poll (queries + hits) | 1,851 | 1,124 |
| Polls per second | 15.82 | 34.14 |
| UI reader requests per second | 29,286 | 38,373 |
| Worker CPU share of one logical processor | 90.1% | 80.7% |
| Maximum observed owner gap | 386.59 ms | 534.65 ms |

The 24 parallel schedule summaries covered 4,109 polls, nine opening latches
and a positive treasure transition. No HUD or notification decision differed.
The paired 100 and 250 ms trials produced two and three stale polls respectively.
The minimap-only trial would defer 1,994 samples but save **zero** shared
walks. The maximum measured input-service gap was 534.69 ms. No key-to-open
measurement was recorded. Review times outside the UI pass, including radius
checks, before attributing the outlier to a specific source.

Retain the shared traversal for further testing. The worker still misses
the CPU target. Prioritize input servicing and a bounded work rate with
capture-driven validation. Do not enable either rejected paired skip. A
matched foreground route, loading and replacement cases, actual sound and
HUD output, frame times and route-mod compatibility remain unverified.

### P3a. Check the addressed page on routine reads

The common reader now checks the current page with `QueryWorkingSetEx` and
requires a full `ReadProcessMemory` copy. The previous 32-range UI cache is
gone. A local protection probe allowed a copy from an execute-only page, so
the reader still verifies protection before copying. A failed page query
rejects the request. An invalid working-set entry can represent an untouched
page or a guard. Use `VirtualQuery` in this case and for reads spanning pages
to preserve the single-region contract. Keep startup section checks and
the separate range-write validation. Persist no new game pointers.

Local Release check, 2,000 eight-byte reads across a touched 128 MiB allocation,
starting at its first page. All checksums were 2,000.

| Reader | Old (ms) | P3a (ms) |
| --- | ---: | ---: |
| Common | 271.370 | 1.312 |
| UI | 1.213 | 1.260 |

The old UI cache needed just one region query in this favorable order. The new
UI path made zero region queries. Measure the actual effect in game. Keep P2
timing, the observational trials and the same foreground route. For each
five-second `Observer P3` window compare worker CPU divided by elapsed time,
poll rate, UI time per poll, shared walks and maximum gap. UI counters cover
only the instrumented reader. Divide `cold_queries + boundary_queries` by
`reads` for fallback frequency. Check `rejected` and `copy_failures` against
discovery and recovery logs. Check 500 ms holds and first visible draw separately.

#### P3a field sample, 2026-12-18

Game 1.0.0.4090, Release source b0b167f5d31c91fb, session starting at
13:04:13 UTC. The game stayed focused with the menu closed and minimap visible
during 62.990 s of Windows thread sampling. Worker CPU totaled 8.578 s
(13.62% of one logical processor). P2 measured 82.64% across 19.002 s in
the same UI state. These were separate sessions with different activity.

The 11 complete diagnostic windows inside that interval covered 55.024 s.
They recorded 8,853 shared walks (160.9 Hz), 0.818 ms per UI sample and a
maximum input gap of 9.11 ms. Of 9,950,772 UI reads, 17,706 crossed a page
boundary, exactly two per walk. No cold queries, rejections or copy failures
were recorded. The player reported a responsive editor. Hold-to-open latency
and frame times were not measured. Keep this build as the P3b control.

### P3b. Bound UI work independently of input

Schedule routine UI sampling every 50 ms without catch-up bursts. Service keys
and releases before the next UI deadline. Wake early for relevant captures and
revalidate before admitting HUD or sound output. Preserve existing unknown-state
handling, blocked detections, return delay and the full 500 ms hold. Compare
against P3a separately. Continue measuring input gaps even if worker CPU falls.

#### P3b implementation and field checks

The owner drains hotkeys first on every short turn. Treasure polling, editor
actions and the HUD timer continue between UI samples. A menu capture requests
a paired walk on the current turn and a follow-up on the next. Treasure state,
focus, toggle and editor transitions also request validation. The owner checks
for a newly visible HUD before publication, including a shortened return delay.
A missed hook or independent visibility change can remain unseen for one
routine interval plus scheduling delay. Test that bound on quick menu changes.
The P1b replay remains available offline. Skipped turns have no fresh UI ground
truth for a live replay.

Use five-second `Observer P3b` summaries. Divide `ui_samples - urgent` by
elapsed seconds for the routine rate and `ui_ms` by `ui_samples` for cost per
sample. `polls` counts input turns. `max_input_gap_ms` measures the time between
turn starts, including work and sleep. Compare thread CPU with the P3a field
sample under the same conditions. Check sustained gameplay and then rapid
opening and closing, loading, tabbing away, F9 taps and 500 ms holds. Verify
that a hidden minimap prevents new alerts and that muted or blocked detections
are consumed according to the existing policy.

#### P3b field sample, 2026-12-18

Game 1.0.0.4090, Release source `d6ae315fe9af7555`. Windows thread counters
covered 13:21:09.985–13:22:12.963 UTC. The game stayed in focus with the menu
closed and the minimap visible. The worker used 1.141 CPU seconds in 62.978
wall seconds. The table compares separate sessions in the same UI state.

| Metric | P3a | P3b |
| --- | ---: | ---: |
| Worker CPU share of one logical processor | 13.62% | 1.81% |
| Shared walks per second | 160.9 | 19.2 |
| Mean elapsed time per UI sample | 0.818 ms | 0.858 ms |
| Maximum observed input gap | 9.11 ms | 8.52 ms |

The 11 complete P3b diagnostic windows covered 55.024 s. They recorded 9,841
input turns (178.8 Hz), 1,057 paired samples and no urgent requests. Of
1,188,068 UI reads, 2,114 crossed a page boundary. There were no cold queries,
rejections or copy failures. The player subsequently confirmed normal operation.
The quiet sample did not exercise urgent scheduling or measure frame times,
background CPU or physical key-down to first visible editor frame.

#### Editor and route session, 2026-12-18

Release `8ed08fb` (source `60dda171095a71c6`), game 1.0.0.4090, i7-12700KF,
RTX 5080, 2560×1440 HDR10, debug logging. The session predates the square Close
button. Local logs were `PirateHatHUD_2026-12-18_15-49-28-625.log` and
`CrimsonRoute-20261218-224929-509.log`. A startup `ResizeBuffers` call returned
`0x80070057` before the HUD selected the swapchain and initialized. The same
error appeared in the two previous runs. Its cause remains unconfirmed.

Use the 71 complete P3b windows ending from 15:51:11.403 through 15:57:01.997
UTC, after the first visible minimap and before leaving the world. The sample
includes menu transitions, editing, a route, idle time and concurrent local
build activity. Focus was not tracked continuously.

| Metric | Measurement |
| --- | ---: |
| Sum of worker kernel and user time / elapsed time | 8.7342 s / 355.207 s |
| Mean CPU share of one logical processor | 2.46% |
| Highest five-second CPU share | 4.37% |
| Input turns / routine UI samples per second | 178.3 / 19.2 |
| Urgent samples / total UI samples | 40 / 6,858 |
| Maximum observed input gap | 34.60 ms |
| Cold queries / rejected reads / copy failures | 0 / 0 / 0 |

The original 90.045 s excerpt averaged 2.43%. The longer sample uses the
same ratio of sums from `GetThreadTimes`. It excludes work on render and
other threads. It cannot establish an FPS delta or a regression against
the earlier quiet 1.81% run. Two windows had input gaps above 25 ms.
Window maxima do not give a per-turn percentile.

Eight F9 holds produced eight editor openings. From hotkey dequeue to first
recorded RmlUi commands took 519–540 ms. Adding the logged coarse Windows
message age gives an estimated 504–538 ms to the open log and 519–555 ms
to the first recorded commands, including the 500 ms hold. Display latency,
background cost and matched frame times remain unmeasured.

### P3c. Remove idle reads where the consumer supplies a trigger (deferred)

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
  Use 0.20 worker CPU seconds per second as the first milestone. Longer-term
  experimental targets are below 0.05 in gameplay and 0.005 in the background
  on the reference machine, p99 input gaps below 25 ms and p95 F9 down to
  editor-open log within 550 ms for a 500 ms hold. Record first draw separately.
  Require no lost or duplicate alerts, false UI candidates, new route failures
  or reproducible frame-time
  regression beyond baseline variation. Include separate active-gameplay and
  idle results. Repeat noisy comparisons before deciding.
  Stop at the first failing stage and revert that stage only. Keep the last
  verified build and INI for rollback.

## P0 field result — 2026-12-18

**Hold the backport.** The instrumented editor build passed 34 Release tests
but missed the worker CPU target. The optimized loop can spend the saved time
starting more walks. Range reuse alone does not control work per second.

Release source `27c837009c522b20`, EXE 1.0.0.4090, i7-12700KF, RTX 5080,
2560×1440, DXGI format 24, color space 12, detailed logging. The session
started at 11:57:57 UTC. The initial resize reported 0x80070057, followed by
successful overlay initialization. Upscaling and frame generation were unverified.

| Sample | Result |
| --- | --- |
| Six holds from 12:00:35 to 12:01:11 | Estimated 541–625 ms to the open log (median 587 ms), 555–647 ms to the first recorded DX12 commands (median 603 ms). Estimate uses the dequeue timestamp minus the coarse Windows message age. This is not a physical key-to-display measurement. Two other presses toggled the mod. |
| Independent OS thread counters from 12:01:13.698 to 12:02:13.687 | Game unfocused at all 61 samples. Worker used 54.547 CPU seconds in 60.004 seconds, or 90.9% of one logical processor. Kernel time accounted for 99.6% of that CPU time. |
| Eleven complete diagnostic windows inside that interval | 56.30 s, 864 polls, 1,728 UI walks, 146 entries per walk, 50,292 queries, 1,548,972 hits, zero reported copy failures. Mean cycle about 65 ms, maximum observed gap 395 ms. |
| Mean elapsed time per owner iteration | Minimap 22.39 ms, menu 20.73 ms, audio 4.22 ms, treasure 0.40 ms. Minimap and menu together occupied 66.2% of elapsed time. These timers are wall time, not per-observer CPU counters. |

Two UI walks alone averaged 43 ms, already longer than the proposed 33 ms
interval. A simple 33 ms start-to-start throttle would often skip nothing.
Before picking a cadence, measure individual query and copy costs in aggregate,
the separate radius check, and input-service gaps. Compare a shared traversal
and demand-based scheduling independently. Keep the CPU and compatibility
gates above. Matched foreground runs, frame times, a release-only comparison,
hook-to-consumption latency and route-mod validation remain outstanding.
