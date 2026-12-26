# Module boundaries

The project builds one ASI and two static libraries linked into it.

## Required layout and dependencies

All project headers belong under `include/`; implementations belong under `src/`.
Module directories match across these roots. Internal headers use this same layout;
only explicitly documented interfaces are intended for library consumers.

| Module | Allowed project dependencies | External dependencies |
| --- | --- | --- |
| `core` | Its own headers | Standard library |
| `scanner` (`pattern_scan`) | Its own header | Windows, standard library |
| `game` / `game_observers` | Its own headers, `core`, scanner | Windows, SafetyHook |
| `features` / `treasure_indicator` | Its own headers, `game/observer_state.hpp`, `render/hud_state.hpp` | Standard library |
| `render` | Its own headers, including `HudState`, `core` | Windows, DX12/DXGI, D3DCompiler, WIC, ImGui, RmlUi Core with FreeType, SafetyHook for graphics hooks |
| `overlay` facade | Its own header, `render`, `core` | Standard library |
| `platform` | Its own headers, `core` | Standard library, Windows |
| `app` and DLL entry | All production modules for composition | Windows, standard library |
| `preview` (standalone) | Its own headers, `render/icon_rect.hpp`, `platform/wave_pcm.hpp` | RmlUi, FreeType, Win32, DX11 |

The optional [RmlUi preview](../preview/README.md) has its own CMake project.
Production modules cannot include preview headers or RmlUi platform backends.
Only production rendering can use RmlUi Core. The ASI embeds the panel markup
and styles from the preview at build time. The standalone preview shares icon
geometry and PCM utilities. It has no access to game observers, hooks or INI.

`game/observer_state.hpp` contains the shared state/event values and observer stop
result, independent of observer objects, Windows and SafetyHook. Features consume
these values without depending on observer lifecycle APIs. The source checker
rejects feature includes of concrete observer headers.

Game observers must not include rendering or mod configuration. Rendering receives
HUD state and must not read game memory or include game observers. Platform utilities
must not acquire game or graphics responsibilities. Application composition wires
the modules and owns their lifetimes. Adding a module requires an explicit place in
this matrix and `phi_module()` in `cmake/Architecture.cmake`.

The checker enforces direct literal project includes, layout, selected external
header restrictions, and the actual direct/interface link dependencies of the three
production CMake targets. It is not a full C++ dependency analyzer: macro-generated
includes, transitive standard-library includes, forward declarations and behavioral
thread/lifetime contracts still require review.

Run `cmake --build build --target architecture-check`, or run
`cmake -P cmake/Architecture.cmake` without configuring. The default build runs source
checks; CMake configuration validates target links. CTest runs both the source checker
and its regression cases. Changes to boundaries must update documentation and checks
in the same task, including any constraints passed to delegated agents.

- `pattern_scan`: generic masked byte matching, optional candidate validation and
  unique matching across executable PE sections. It has no game signatures, object
  types, hook sites or field offsets; dependencies on `game` are forbidden.
- `game/treasure/scan` and `game/menu/scan`: feature-specific hook signatures;
  menu scanning also validates the state displacement.
  `game/shared/ui_root_scan` resolves the launcher signature, decodes the RIP operand
  and validates the UI slot for the public `game/ui_root.hpp` interface.
  `game/treasure/patterns.hpp` holds the treasure constants. These use the generic scanner
  and expose explicit functions instead of boolean selectors.
- `game_observers`: game-specific scanning, hooks and safe memory reads. Public entry
  points: `include/game/treasure_observer.hpp`, `include/game/minimap_observer.hpp`,
  `include/game/menu_observer.hpp` and `include/game/audio_volume_observer.hpp`.
  No HUD, configuration or DirectX dependency.
  Internal files are grouped under `treasure/`, `minimap/`, `menu/` and `audio/`;
  their observer implementations follow the same grouping. Public observer headers
  and `observer_state.hpp` stay directly under `include/game/`.
  `shared/` contains guarded memory access, address arithmetic, UI identity resolution
  and hook retention used across observers. Feature-specific signatures and layout
  checks stay with their owner. Headers and implementations mirror these paths.
  The application calls `resolve_ui_root()` once per session and passes the same
  `UiRootLocation` to both `MinimapObserver::start` and `MenuObserver::start`.
  The location contains only the game image base and the validated slot address.
  Each observer copies those values, maintains its own identity cache and confirms
  its UI layout independently from live objects. An unavailable location leaves
  both states unknown and prevents installation of menu hooks.
  The owner calls `poll_ui(minimap, menu)` from `game/ui_root.hpp`.
  `game/shared/ui_poll` shares a table snapshot and at most one walk per
  requested layout for the duration of this call. Both observers classify
  each script independently. The normal case is one traversal. Recovery and
  different selected layouts can require two. Standalone observers retain
  their own `poll()` paths when the other feature is unavailable.
  The audio observer validates its two settings-manager candidates independently
  of the UI. Layout discovery retries during owner-thread polling.
  A shared `MemoryReader` callback allows simulated-memory tests to exercise
  the same compiled implementation as production. For a read within one resident
  page, the reader checks its current protection with `QueryWorkingSetEx`.
  A missing working-set entry or a request spanning pages requires a committed,
  readable region covering the entire request, verified with `VirtualQuery`.
  Failed queries reject the read. Every copy requires `ReadProcessMemory` to
  succeed with the full byte count. The UI reader counts requests and fallbacks
  without caching page permissions or sampled values.
  Observer files own lifecycle and event publication, while memory files own
  traversal and state interpretation.
  These directories remain one `game` module and one static library: they do not
  introduce new dependency boundaries. The architecture checker already classifies
  nested paths and continues to reject game dependencies on configuration or graphics.
- `core/signal.hpp`: reusable typed synchronous signals and move-only RAII subscriptions.
- `game/range`: the optional `TreasureRange` modifier is compiled into the existing
  `game_observers` library but has a separate responsibility and lifecycle. It installs
  no hooks and has no dependency on observers, HUD, sound or configuration. App passes
  a radius value on the owner thread. Older layouts use a unique loader signature
  to resolve the descriptor pool and vtable. On EXE 1.0.0.3840, 1.0.0.3850,
  1.0.0.3999 and 1.0.0.4090, the modifier
  resolves gimmick key 1001887 through the game's info table, checks the record name
  `TreasureBox_Finder_Emmisive`, and follows its cached chart to the initial state's
  frame events. The build fingerprint selects this layout. The chart cache is
  validated through its enclosing `AnimationMetaData` RTTI. On 1.0.0.3850 it can
  also be validated through the typed `ResourceLoader` shared with game data.
  EXE builds 1.0.0.3999 and 1.0.0.4090 use the public-key index at manager +0x58 and exact
  vtable identities for the manager, shared loader, chart and finder because these
  objects lack usable MSVC RTTI. The timestamp and image size select those RVAs.
  Both paths require a unique descriptor with the expected type, equip condition,
  treasure kinds and event hashes before changing the radius float. Two coherent
  samples and a guarded compare/exchange reject changed identities and values. It
  captures the native value and restores it on zero or stop only while it still owns
  the same descriptor/value. Other mod changes are left intact. Observer hooks remain
  capture-only; observers cannot include the modifier's headers, and the modifier
  cannot include observer headers or SafetyHook. The checker enforces these includes.
- `treasure_indicator`: presentation policy for this mod, producing a `HudState`.
- `features/treasure_sound`: notification policy using observer state values and a
  steady-clock cooldown, independent of HUD visibility and return delay.
- `overlay`: DX12 resources and drawing from a coherent `HudState` snapshot.
- `platform`: INI configuration, Windows hotkeys, file logging and asynchronous WAV
  playback through `platform/sound`.
  App polls one `LiveConfig` on the owner thread before sampling observers. It reads
  the selected INI on the first poll and then at most once per second, even if the
  file size and write time are unchanged. The startup values of `show_icon`,
  `sound.enabled` and `treasure.enabled` independently gate the live HUD, sound
  and radius fields. Startup and live reads share parsers.
  Each missing or invalid field retains its last valid value until a later poll.
  The application supplies a logging callback. Live edits log validated changes
  at debug level. Missing entries remain silent so older INIs can omit new keys.
  Repeated malformed entries for the same key do not produce a warning on each poll.
  App passes the radius to the modifier only if the override was enabled at startup.
  Sessions with the override disabled never scan for or write a radius and never
  watch its configuration. Zero remains an internal restoration sentinel.
  F9 controls presentation; it does not change the perk radius. F10
  and exception cleanup ask the modifier to restore before observer/graphics shutdown.
  Hotkeys register owner-thread WM_HOTKEY delivery with MOD_NOREPEAT while the game
  is foreground, falling back per unavailable binding to key-state edge detection.
  `HotkeyBinding` carries a virtual-key code and Windows-compatible modifier bits;
  zero disables an action without allocating an atom, registering or sampling a key.
  The platform parser accepts named keys, hexadecimal virtual keys and modifier
  combinations. Missing INI entries preserve defaults; empty, explicitly disabled,
  invalid or truncated entries disable the action. Identical bindings disable unload
  so toggling cannot also stop the mod. Hotkeys remain startup-only settings.
  Mouse buttons, modifier keys and F12 use polling directly. Polling compares the
  exact modifier set (excluding the main key itself when it is a modifier) and
  consumes main-key edges even when modifiers do not match, preventing a held key
  from retriggering when modifiers change. Parsing and registration remain within
  platform; app passes the configured bindings and logs their key/modifier values.
  Registrations and atom IDs are released on focus loss and during application
  cleanup on that same thread, including exceptional exits.
  With the editor available, registered or polled presses arm the same timed
  gesture. A short release toggles presentation. A 500 ms hold opens or
  closes the editor and consumes the release. A hold requires a sample with
  the key still down at or beyond the threshold. While editing, Mouse1 and
  numeric editing bindings belong to the editor. The owner thread releases
  conflicting registrations and resumes them after the editor closes and
  the key is up. Without graphics, switching stays immediate.
- `platform/editor_config` compares changed draft fields against the open-time
  baseline and latest INI, then stages a replacement in the same directory.
  Unrelated bytes survive. Ambiguous keys and conflicting edits fail the save.
  Before replacement, the startup reader verifies the changed values in the
  staged file. It also checks an unchanged file when the draft already matches.
  Startup and live reads share inline comment handling and a first-section
  fallback for UTF-8 BOM files that Windows profile reads can miss.
  The application requests a fresh live read after saving. The logging level
  has a separate owner-thread setter. Copying pins a readable file and byte
  count under the logger lock and releases the lock before clipboard access.
- `app`: composition, polling and exception-safe shutdown. The checker classifies
  `include/app/` and `src/app/` as application internals. `app/diagnostics` reports
  the environment, settings and loaded graphics modules.
  The owner services hotkeys at the start of each short turn and keeps polling
  treasure and audio independently of UI discovery. `app/ui_schedule` schedules
  routine paired samples 50 ms apart on a monotonic clock. Missed deadlines
  never accumulate. A pending menu capture, treasure or focus change, mod toggle,
  editor transition or newly visible HUD requests immediate validation. Only
  the actual menu poll drains the latch. A capture requires a follow-up on the
  next turn because hooks run before the corresponding write. The indicator
  advances its return timer even between samples. Publication and sound decisions
  use the validated state after any due sample. A visibility change without a
  capture can wait until the next routine sample plus owner-thread scheduling.
  Debug summaries separate input turns, UI samples and urgent requests.
  `app/ui_schedule_trial` retains the earlier replay experiments in tests only.
  `main.cpp` starts the
  worker and unloads only when the application explicitly permits it.
  App maps settings to a renderer-owned draft and publishes the live HUD independently.
  After processing input the renderer applies preview visibility and geometry to a
  frame-local copy for SDR and HDR. Dragging never waits for the application poll.
  Test playback bypasses the notification cooldown.
  Explorer suspends the draft and its baseline for the next editor session.

## Renderer internals

`src/overlay.cpp` is a small application-facing facade. Implementations live under
`src/render`, and their headers live under `include/render`, following the project-wide
header/source layout. The application uses `include/overlay.hpp` and `HudState`; the
DX12 and hook headers describe internal renderer implementation rather than a public
library API:

- `dxgi_hooks`: hook installation/removal, callbacks, renderer sequencing and callback draining.
  Both `Present` and `Present1` use the same selection, rendering, resize recovery and
  probe handoff path. A thread-local chain guard suppresses duplicate HUD work when
  one method routes through the other for the same object; calls for a different
  underlying chain still participate in selection. Test presentations never draw.
  `Present1` parameters are forwarded unchanged. Partial/scroll updates skip HUD drawing
  until dirty-rectangle composition is supported; successful calls still allow resize recovery.
  One process-lifetime `HookContext` owns hook storage, the graphics mutex, callback/resize
  counters, renderer/snapshot references, retained probe device, registry and diagnostics.
  This allocation has no automatic destructor during DLL detach. Probe handoff and stop
  inspect/move the retained reference under the same graphics mutex.
  `ExecuteCommandLists` shares a short lock with hook activation and deactivation.
  Each submission increments an atomic counter under this lock, calls the driver
  outside the lock and decrements the counter on return. This lets independent
  queues submit work while a paced Present waits inside the driver.
  The startup probe device stays alive until a successful non-test Present on the
  selected game chain with a ready renderer, bridging ReShade add-on lifetime until
  the game owns a working device. It is released outside the graphics mutex. If
  startup stops before this handoff, retain the probe until process exit and report
  that graphics resources and the module must remain; no DLL destructor releases it.
- `dxgi_probe`: temporary hidden window, DX12/DXGI objects and vtable method discovery.
  Its scoped cleanup releases only temporary references; the retained device reference
  belongs to the hook context. Cleanup precedes startup-failure hook shutdown.
- `dxgi_swapchains`: DXGI private identities, bounded queue/color-space registry,
  per-device queue fallback and window/chain selection. All operations require the
  hook context's graphics mutex; it adds no second lock and retains no swapchains.
- `dxgi_diagnostics`: bounded first-callback sampling and graphics hook diagnostics.
  Sampling and logger publication are atomic because callbacks run on multiple threads.
  These remain internal parts of the existing `render` module; the architecture checker
  already classifies their mirrored `include/render` and `src/render` paths.
- `dx12_renderer`: owns GPU/ImGui state, initialization, rendering and resize lifecycle.
- `dx12_frames`: frame buffers, fences and descriptor allocation for that renderer.
- `dx12_texture`: icon GPU allocation and upload commands for that renderer.
- `dx12_hdr` and `hdr_shader`: icon-only HDR pipeline, converting sRGB to linear
  scRGB or Rec.2020/ST.2084 at 203 nits. Graphics hooks track successful
  SetColorSpace1 calls per swapchain. FP16 defaults to scRGB; pre-existing 10-bit
  chains remain SDR until their color-space selection is observed. HDR10 alpha
  blending is performed in PQ space and is approximate at translucent edges.
- `hdr_bytecode`: compiles and validates shader bytecode on the application thread
  before hook activation. Bytecode survives resize and device replacement; graphics
  callbacks create device resources but never invoke the shader compiler.
- `image`: WIC decoding of files or the embedded PNG resource into CPU RGBA pixels, independent of DX12 and hooks.
- `hud_draw` emits the SDR icon using HUD placement and a texture handle.
  Both SDR and HDR use the same time-based visibility curve (180 ms in, 140 ms
  out) and retain the last visible placement through fade-out. The renderer
  resets transitions when releasing buffers. Detection and sound timing stay
  independent of opacity.
- `editor` and `editor_frame` exchange value snapshots and actions between the
  application and renderer. A session generation rejects stale edits. A pending
  action retains its draft until the application consumes it. Apply and Cancel
  stop interaction on release, independently of the visual fade. While Apply
  is pending, the renderer replays the pressed panel. After a successful save
  and any logging change, the application releases input immediately. RmlUi
  shows a read-only Applied confirmation for 680 ms before fading. A failed save
  or logging change restores the same draft with feedback. Window calls,
  UI drawing and application work run outside the exchange lock. A renderer
  fault, shutdown or two seconds without a successful submission ends editing.
- `rml_editor` owns the embedded Gilded + Glass document. The owner thread
  loads fonts and prepares shaders before hook installation. The renderer
  forwards the existing input session to RmlUi while editing. `editor_panel`
  shares preview dragging, reset and messages and provides the ImGui fallback.
  Clean shutdown destroys the context after callbacks and GPU work drain.
- `rml_backend` records only into the HUD command list. Geometry, gradients and
  glyphs use an upload buffer per fenced submission slot. One queue orders
  copies of the panel rectangle and samples of that texture for the glass blur.
  The panel fades in over 150 ms and out over 100 ms. During transitions the
  renderer blends the original scene over the finished panel. Closing replays
  the last CPU batches in the current fenced slot with a fresh scene copy,
  without keeping input active or running the document again. The SDR icon
  and preview handles use disjoint scissors outside the current panel bounds,
  including replay frames. The ImGui cursor remains above the panel. The HDR
  icon is already drawn before the panel.
  The backend adds no queue, swapchain, window hook or wait. It converts UI
  colors to scRGB or HDR10 in the pixel shader. `editor_color` handles ImGui.
- `editor_input` attaches a temporary subclass to the existing game window.
  A thread-local window hook installs it on the owning UI thread through a
  bounded message exchange. The subclass queues input edges and tracks cursor
  motion for the renderer. RmlUi receives key, character and pointer events
  in arrival order with their original coordinates and modifiers. Raw key
  presses held before capture retain game ownership until release. ImGui draws
  the latest cursor position and receives key and click events only for its
  fallback panel. Focus loss, resize and queue overflow cancel capture.
  The subclass releases capture before forwarding Alt+F4 or a window close
  request so the game can handle confirmation on the same window.
  A delayed subclass becomes inert on stop and removes itself on the next
  message. The application closes the editor before shutting down the hooks.

Swapchain creation records an explicit queue association but does not select a HUD
target. The first eligible Present must belong to the foreground, visible, unowned
top-level window in the current process. Selection then stays with that HWND while
unfocused; a newer creation-observed chain can replace the target only when it presents
to the same window. A late-discovered pre-existing chain cannot supersede it. Migration
to a different HWND is not supported by the renderer. Private DXGI generation data
prevents recycled COM addresses from inheriting queues/color spaces. The bounded
registry retains queues, not swapchains, preserves the active record, and suppresses
drawing when a known association has been lost. Fallback queue ambiguity is tracked
separately for each device and fails closed on capacity overflow.

The hook module serializes renderer access with its graphics mutex. The facade uses a
separate mutex for HUD snapshots, so publishing HUD state does not wait for GPU fences.
Descriptor callbacks recover their renderer from ImGui backend UserData rather than a
global graphics object. Image preparation and logger configuration happen before start;
logger clearing happens after stop. The facade prevents image replacement while running.
If decoding a custom PNG fails, the application logs a warning and retries once
with the embedded image. If the embedded image fails, the application disables
the icon for that session before constructing `LiveConfig` and starting observers.
No graphics hooks are installed and no INI values are written.

Stop results distinguish disabling hooks, draining callback bodies, and releasing GPU
resources from permission to unload the DLL. Once hook activation has been attempted,
generated hook code is retained until process exit, and this module instance cannot restart.
The facade retains the renderer allocation if callbacks or GPU work cannot safely release it.
Only explicit stop can destroy the renderer. If the process exits without stopping, the
trivially destructible owner leaves cleanup to the OS to avoid teardown under loader lock.
These process-lifetime allocations must not acquire automatic destructors that free them
during DLL detach.

After attempting to disable the other graphics hooks, the owner shares a two-second
deadline between waiting for active `ExecuteCommandLists` calls and draining callbacks.
It checks the counter and disables the hook under the same lock, releasing the lock
between checks so other queues can make progress. A timeout or failed disable retains
the renderer. The deadline excludes other hook operations and GPU fence waits.

The renderer tracks waiting, ready, resizing, faulted and stopped states. It does not
reacquire backbuffers inside ResizeBuffers/ResizeBuffers1: a successful resize
keeps the renderer in resizing state until a non-test Present returns S_OK. Graphics
wrappers can continue rebuilding after the hooked implementation returns. A graphics-mutex
protected count of in-flight resize callbacks suppresses Present-side renderer work across
threads during those calls. Failed or occluded presentations do not resume rendering.
Backbuffers own only render targets and RTVs. A separate 16-slot submission ring owns
allocators/command lists and mirrors the ImGui vertex/index buffer slots. Normal drawing
checks only the next submission slot's fence, so repeated or skipped swapchain indices
cannot force reuse of unfinished CPU resources. Writes to a backbuffer remain ordered
on the same captured queue. A full ring skips drawing without blocking Present and
logs cumulative skips at debug level at most once every five seconds. This reduces
resource-related omissions; it does not integrate the icon into a frame generator's UI buffers.
Backend recreation resets the ring; minimized frames do not advance it. Shutdown and
resize wait for the latest ordered submission with a bounded deadline; unresolved
submissions retain their resources. Device loss stops drawing. Retaining backbuffer
references can prevent ResizeBuffers from succeeding.

The ImGui path accepts the prepared icon and the current ImGui font atlas only.
It rejects callbacks and foreign texture handles before bypassing the backend's
unbounded texture-upload wait. `font_texture` records uploads on the same command
list as the HUD and shares an immutable texture across unchanged frames. Each
submission slot retains its own descriptor and reference to the sampled version
until its fence completes. The uploading slot also retains the staging buffer.
After draining the ring, resize and shutdown detach the atlas before backend
teardown. If ImGui repacks the atlas mid-frame, the renderer skips the mixed
commands and rebuilds them on the next frame.

## Using an observer

```cpp
phi::TreasureObserver observer;
auto subscription = observer.subscribe([](const phi::TreasureStateChanged& event) {
  // Respond to event.current (unknown, inactive or active).
});
if (observer.start()) {
  observer.poll(); // Call periodically from the same owner thread.
}
observer.stop();
```

Keep the subscription token alive while subscribed. Destruction or `reset()` unsubscribes.
A token may outlive its source. Query `state()` for the latest sampled state; subscribing
does not replay an event. `unknown` means no valid observation, not an inactive counter.
`stop()` resets the state to unknown; a subsequent `poll()` publishes that change if needed.
Once hook activation has been attempted, this observer instance and the linked library
are retired after stop; retries are supported only after failures before activation.

All observer operations, signal dispatch and token destruction happen on the owner
thread. Game hooks only capture data in atomics. Subscribers run synchronously inside
`poll()`, never on the game hook thread. Sampling reports the latest state and may miss
intermediate transitions between polls. Callback exceptions propagate to the caller.
Do not destroy an observer from its own callback or let subscriber exceptions escape
the application's worker entry point.

Treasure enter/leave instructions belong to the shared SearchNearLevelGimmick
handler. Before capturing RSI, both callbacks read the saved descriptor under SEH and
require the hat's condition hash, command/category, equip requirement, enter/exit
events and drop condition. Other finders use the same instructions and event hashes;
one also shares the equip condition, so event hashes or equip requirement alone
cannot identify the hat. Rejected or unreadable descriptors leave the last hat
capture intact. The equip requirement is descriptor identity, not an independent
live equipment sample; equipment gating still relies on the game's hat handler.
The saved argument is RBP+200 for EXE 1.0.0.3576, 1.0.0.3840, 1.0.0.3850, 1.0.0.3999 and 1.0.0.4090,
and RBP+1F0 for EXE 1.0.0.3663 and the original layout. Event dispatch
can overwrite the register holding that argument before the first enter instruction.
The hat descriptor uses command BF on EXE 1.0.0.3999 and 1.0.0.4090, C1 on
1.0.0.3840 and 1.0.0.3850, and C0 on the remaining builds. On EXE 1.0.0.3840,
another finder shares the hat's command,
equip condition and both event hashes. The drop condition distinguishes it.
Compiled checks with the hat on/off and after equipment changes remain required.

Signals preserve subscription order. Unsubscription takes effect during the current
dispatch; a new subscription participates starting with the next publish. Recursive
publish takes a new snapshot and may include subscribers added by the outer dispatch.
Future observers should expose their own typed events and current state, reusing Signal;
no global string-based bus is required.

## Reuse and lifecycle

`MinimapObserver` installs no hooks. It samples a guarded pointer chain in `poll()`
and publishes typed visibility changes on the owner thread. Unknown observations
suppress the icon, including in force_show mode. Treasure state is retained while
the minimap is hidden. Application composition polls due observers before
publishing HUD changes, then stops all observers and resets subscriptions
before graphics shutdown. The minimap observer may restart after stop; treasure
hook retirement rules do not apply to it. See [minimap observation](minimap-observation.md)
for the native canvas/ancestor checks, remaining layout limitations and validation evidence.

Another mod can link `game_observers` without linking the indicator or ImGui. The static
library still requires Windows x64, SafetyHook, and a compatible Crimson Desert build.
Public observer types hide SafetyHook and game addresses. Scanner headers and patterns
remain implementation details, even though they live under the shared include directory.

Only one observer can install treasure hooks per linked copy of the library. Separate
mods have separate copies and can still compete over the same instructions. A shared
DLL/ASI provider needs a separate design if simultaneous use becomes necessary.

Shutdown stops observation, releases subscriptions, stops graphics, then closes the log.
The application uses RAII and catches C++ exceptions at the worker boundary. Partial
startup is stopped too; any need to retain the module survives subsequent cleanup.
A drained C++ callback count does not prove all threads have exited generated hook code.
F10 therefore disables observation and rendering and finishes the worker, but retains the
DLL and any necessary hook/GPU allocations until process exit after hook activation.
Physical DLL unload is allowed only on paths that have not exposed hook code to execution.
Full in-game DLL unload safety is not established by these unit tests.

## Validation

CTest covers scanning, typed subscription lifetime/dispatch behavior, indicator policy,
observer startup failure without the game, hook retention and partial activation,
application cleanup under exceptions, bounded GPU wait policy, and WIC image decoding/retry.
WARP renderer tests hold the GPU queue behind a CPU-released fence, submit a full
16-slot burst to the same backbuffer in SDR and scRGB, reject overflow without advancing
the ring, and resume after completion. Resize and shutdown drain the submission ring.
Native WARP presentation tests activate both graphics hooks on a hidden test window,
verify test/full/partial calls and invalid intervals retain their original results and
parameters, check first-call sampling and nested-call suppression, and drain/disable
both hooks. They do not prove XeSS proxy behavior or visible in-game HUD output.
Minimap tests cover the pointer traversal, read failures, null pointers, address
overflow, canvas ownership, ancestor cycles/depth, draw flags, clipping, invalid
opacity and startup without the game. Indicator and app
tests cover minimap gating, force_show and minimap lifecycle exceptions. The chain
was separately verified in Cheat Engine on 2.03.02; compiled feature integration
still requires in-game validation.
Game-hook activation and DX12 drawing
require in-game verification: force_show, toggle/unload, normal treasure detection,
game version, graphics settings and logs.

## Menu gating and return delay

MenuObserver resolves Root_MainMenu by exact script MSVC RTTI in the current UI array,
using a unique RIP-relative launcher store signature for the UI root slot.
Menu and minimap share `game/shared/ui_memory` for bounded exact RTTI traversal and
immutable image classification caches. Neither uses a fixed outer array index.
A shared lookup follows the live owner and array, validates the requested
layouts and checks the owner, array and count again before accepting results.
A changed header discards both results, clears the hook filter and schedules
rediscovery. This check cannot detect an in-place mutation that preserves the
header. A broken shared link invalidates that layout for both targets. A
duplicate type or failed minimap canvas check affects only its own target.
Resolved roots are never reused for discovery on another turn. The menu hook
still uses the latest root solely to filter incoming captures.
The menu state displacement is extracted from the two exact MOV encodings and
must agree. Startup and every scheduled menu sample read that field, including an open menu.
A unique executable instruction pair (clear RCX / set RBX, delta 0x141) is required.
Hooks capture atomics only, filter by resolved root, and latch openings between polls.
Events and diagnostics run on the owner thread. Unknown or duplicate identities suppress
showing. Menu hooks use the same process-lifetime retention and single-instance rules
as treasure hooks. Replaced roots are resolved again; missed transitions during root
replacement remain an in-game validation limitation.

Menu identity resolution distinguishes successfully read empty links and other script
types from failed reads. A failed read of any potentially relevant entry invalidates
uniqueness and returns unknown even if another entry matched. Every poll still follows
all live heap links and checks the entire array for duplicates. Only RTTI classifications
whose vtable, locator and name are in non-writable, readable game image sections are
cached. If only the locator is immutable, its resolved name address is cached and the
writable name is read again every poll. Heap addresses and root ownership are never
cached. Type cache keys are image-relative vtable displacements, invalidated when the
image base or expected type changes. Absolute vtable keys in heap cache nodes can be
misidentified as native script objects by other mods' whole-process scanners. Relative
keys avoid these persistent false object signatures without changing live traversal.
All owner-thread samplers use the same guarded memory reader and overflow-checked
field reads; the treasure hook keeps its separate SEH capture path. RIP-relative
slot decoding is shared by UI-root and audio scanning, with each scanner retaining
its own image bounds and alignment validation.
Menu transitions use one atomic generation/opening latch; the poll decision is tested
separately for transitions before, during and after sampling and unknown samples.
Standalone and paired polls defer publication during an unsettled transition,
including when startup already seeded the first menu state.

The policy keeps independent treasure, minimap and menu states. Hidden/unknown minimap
or open/unknown menu immediately cancels return eligibility. When minimap is visible
and menu closed, update() starts a steady_clock deadline; show_delay_ms defaults to
1000. No sleeping implements the deadline. force_show bypasses treasure only.
The application maps each changed configuration snapshot to `IndicatorSettings`
before the next policy update. Pending waits retain their original start time.
Once the interface is ready, a delay edit takes effect on the next return.
The SDR and HDR paths both use `render/icon_rect.hpp` to position the scaled icon
from one coherent HUD snapshot. Negative Y anchors its bottom edge.
The startup `show_icon` preference gates HUD visibility independently of mod
enablement and overrides force_show. Application composition skips icon preparation,
graphics hook startup and HUD publication when this preference is false. Observation,
notification sound, optional hat radius and hotkey handling keep their usual lifecycle.
`AppSession` owns the F9 toggle and uses it for both `hud_state(enabled)` and
sound eligibility. Toggling leaves the icon preference, return timer and radius
override unchanged. Graphics cleanup remains safe after a skipped start.

With the icon enabled, the application publishes an initial `HudState` before
starting graphics hooks. Each loop polls the optional radius modifier, treasure,
the paired UI observers and optional audio observer in that order. The pair
collects both states before dispatching minimap then menu changes. It advances the indicator
timer and processes the toggle before comparing visibility, position and scale
with the last published snapshot. Only a change requires another publication.
An unload request then exits the loop before sound playback. The game's +25B
transition itself is delayed relative to input.

Menu implementation evidence and remaining game checks: [menu observation](menu-observation.md).

## Treasure sound

When sound is disabled at startup, the application skips WAV preparation, game
volume observation and playback decisions. If WAV preparation fails, the icon
and radius override remain available and the audio observer stays inactive.

The application passes the sampled treasure state and `SoundEligibility` to the
sound policy. A disabled mod, hidden or unknown minimap, open or unknown menu,
or unfocused game blocks the first gameplay sample. Once these conditions clear,
the first known sample initializes the policy. An active sample requests a sound
only when the effective gain is positive. Zero gain or unknown volume consumes
the detection silently without starting, extending or clearing the cooldown.
Later, only an observed inactive-to-active transition can request playback.
Recovery from unknown, unmuting and returning to gameplay do not replay events.
The cooldown starts when the policy requests audible playback. The policy does
not consume HUD visibility, show_icon, show_delay_ms or force_show.
Changing the cooldown preserves the previous request time and detection state.
The new interval applies to the next activation without replaying earlier ones.

The application tracks whether the WAV player has accepted a play request since
the last stop. Suppression or shutdown queues one stop for outstanding playback.
Subsequent suppressed polls leave the worker asleep until another request arrives.
The application thread queues playback/stop commands to a dedicated audio worker;
game hooks still capture data only. Device calls never run on the polling thread or
under the command mutex. A single pending command keeps the latest request, without
building a backlog; a stop cancels a play that has not started yet. Preparation and
destruction join any existing worker, which stops playback before PCM bytes are freed.
The worker is always joined before application exit and possible DLL unload.
The default WAV is embedded as RCDATA resource 102 in the ASI. An optional external
`PirateHatHUD_treasure.wav` overrides it; no standalone WAV is packaged. Both paths
validate PCM bytes before playback.
The embedded WAV was attenuated twice by a PCM gain of 0.75, for a combined gain
of approximately 0.5625 (about -5 dB relative to the original); custom WAV
files retain their own base amplitude. `AudioVolumeObserver` samples the game's master
and effects percentages at up to 20 Hz. It resolves an engine slot by unique signature,
validates object ownership and exact property names, and requires two matching live
option sets in two complete reads. Heap addresses are never cached. Unknown settings
or either slider at zero suppress playback and stop the current sound without deferring
notifications. This hook-free observer can restart after stop.

Application composition converts both percentages to linear PCM gain
(`master * effects / 10000`), multiplies it by `[sound] volume_percent / 100`
(default 100, range 0..100), and passes it to the platform player. Game observation
has no audio playback dependency, and the player has no game memory dependency.
The same `LiveSettings` snapshot supplies the radius and notification volume for
each polling iteration. A volume edit leaves observer settings and lifetimes
unchanged. Zero stops current playback without replaying events.
Each request scales a fresh copy of the prepared 8-bit or 16-bit PCM wave on the
worker. A successful play retains that copy until replacement or synchronous stop;
a refused play retains the previous buffer. Gain changes affect the next playback,
except mute or unknown settings, which queue a stop. This also applies to a
manual sound test while the editor is open. The PCM gain is linear.
Wwise's slider gain curve has not been measured.
See [audio volume observation](audio-volume-observation.md) for the supported layout
and validation limits.
Sound policy tests cover transitions, suppression and cooldown;
actual playback, focus changes and notification timing require in-game verification.
The player preloads bounded, validated PCM RIFF bytes and retains them until a
synchronous PlaySound stop completes on the audio worker. Tests use a blocked audio
backend to verify that play/stop requests remain responsive and cleanup drains playback.
WinMM PlaySound playback is process-wide:
another mod using the same API can compete with playback or be affected by stopping it.

## Logging

`core/log.hpp` defines only severity and the synchronous callback type. Observers and
rendering pass explicit severity through callbacks; they do not access file logging or
configuration. Application composition reads configuration before opening the platform
logger and wires the callback. Hook capture remains free of observer event logging.
The logger serializes writes and rotation, bounds records, and disables writing on I/O
failure without throwing. UTC timestamp files rotate on startup and size; retention
matches only the logger's exact filename pattern and includes the current file.
Every record includes the numeric writing thread ID. Game hook callbacks still only
capture state: owner-thread startup emits scan, hook creation and per-hook activation
markers. Diagnostic callback failures during activation cannot change hook retention
or skip activation. Graphics first-call markers use an atomic claim per callback type;
all stages come from one invocation and are written outside the graphics mutex. The
markers do not repeat each frame and exclude overlay-owned queue submissions and
test Present calls. They identify boundaries, not a stack trace or definitive cause.
At debug level, application composition snapshots selected already-loaded graphics
and loader modules before and after graphics-hook startup, logging only basenames and
file versions. It never loads a DLL for diagnostics; missing version resources and
snapshot failures are reported as unavailable. ReShade/RenoDX settings remain external
and are not collected by the mod.
Startup logs include the mod version, the executable's Windows file version,
and EXE/ASI basenames without installation paths. The executable file version may
differ from the game's public patch number. Successful hotkey registration is logged
at debug level; registration fallback remains a warning. Application composition
links the Windows version library to read the executable's version resource.
Renderer initialization logs the adapter matched to the game's actual DX12 device,
including its model, vendor/device IDs, dedicated video memory and software flag.
Swapchain size, format, buffer count, swap effect, flags and windowed mode are logged
at debug level at initialization and resize recovery. LUIDs are used only to resolve the adapter;
no LUID, serial number, username or installation path is added to these diagnostics.
Logs are local and are not uploaded by the mod. Adapter diagnostic failures do not
prevent renderer initialization.
Application composition records numeric Windows version information and a source-content
fingerprint generated by CMake, with build configuration and compiler version at info level.
The adapter UMD version is also logged at info level when DXGI exposes it. Safe mod
settings, startup begin/ready markers, resize requests, selected swapchain generations,
color-space changes and first-frame/submission progress are logged at debug level.
Resource failures are logged at error level and
include the operation, HRESULT and device removal reason where a device is available.
Repeated identical Present errors are suppressed until success or an error change.
Diagnostics neither install exception handlers nor enable the D3D12 debug layer; they
do not infer the game's active upscaler or upload logs.
