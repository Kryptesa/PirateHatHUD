# HUD timing investigation handoff

Saved on September 26, 2026. Crimson Desert 2.03.02, Cheat Engine 7.7.

After MCP connected, we measured the Esc menu and the map. The measurements and the next experiment are in [mcp-results.md](minimap-menu-timing/mcp-results.md). `RootWorldMap +256` is a candidate for tracking the entire time the map is on screen, including its closing animation. `+252` is set later and clears in the same sample as `+256`. A reliable early signal for opening the Esc menu was still missing. The original handoff below records what was known before those measurements.

On September 27, a hardware breakpoint trace found an earlier instruction at `+108D2F9` that sets `RootHud` script field `+4A6=1`. On three Esc menu openings, it fired after 47 ms. `Root_MainMenu +25B` took 94–141 ms. This made the instruction a candidate for the start of the transition. At that point, the map and inventory still needed testing, and the function parameters still needed interpretation. The linked `mcp-results.md` includes the full results, caveats, and raw traces.

The subsequent M/I tests showed that `+108D2F9` never fired for the map or inventory and that `RootHud` script field `+4A6` stayed at 0. This rules it out as a hook for all menus. The shared `+25B` flag changed on both the world map and inventory roots regardless of which screen was open. It cannot establish the visibility of an individual screen. The user operates CE and runs the supplied Lua scripts manually through **Memory Viewer → Tools → Lua Engine**. The investigation remains open pending a reliable early menu-opening signal.

## Objective and current state at handoff

The icon should disappear as a menu opens and stay hidden until the map's closing animation finishes. The game updates the current visibility byte after a delay. The local change from `Sleep(30)` to `Sleep(5)` in `src/app.cpp` made polling slightly faster. The build via `cmake/Build.ps1`, `architecture-check`, and all 14 CTest checks passed. The delay in the game's own update persists. Check `git status` and preserve other contributors' changes before editing.

The original pointer chain starts at `CrimsonDesert.exe+6C8CC00`. Its dereference offsets are `30,18,88,78,0,30EB8,28,A0,10,48,0,290,18`, followed by the byte at `+BE`. All offsets are hexadecimal. The chain was checked after a restart, after teleporting, and while toggling the minimap setting and opening or closing menus. RTTI subsequently identified element 5 as `RootStatusGauge` and a separate `RootMiniMap` at element 6. The old byte tracked visibility in those tests, but its purpose and timing remain unverified.

The last recorded address of the reference byte was `561F9EE82BE`. All heap addresses in these notes are session-specific. Resolve them again after a restart.

## Previous checks

- A Byte scan using **Unknown initial value** and subsequent filtering yielded 198 candidates. Scripted measurements replaced visual estimates. Intermediate Lua `print` calls took focus away from the game, so output was reduced to a start message and `DONE` after 20 seconds.
- In `menu-timing-controller-esc.csv`, the first flag changed 93/157/125 ms after Esc, the second changed after 156/219/187 ms, and the reference byte indicated that the HUD was hidden after 406/469/437 ms. On closing, the first flag cleared after 188/172 ms, the reference byte indicated that the HUD was visible after 250/234 ms, and the second flag cleared after 719/672 ms. These are sampled delays with an interval of about 20 ms.
- The first flag was at `+25B`, set at `+3D35831` and cleared at `+3D356F0`. Its object was `RootMoveItem`. Its meaning as a menu-state signal remains unverified. On controller `5611295A500`, fields `+46` and `+2A` changed with the first flag. Fields `+36` and `+28` yielded no early signal.
- The controller queue stores its pointer at `+68` and its count at `+70`. Instruction `+6414B2` clears the count and `+64C410` increments it. The recorded producer path was `+63F4B7 → +A9CE078 → +CC498F → +CC46D0 → +CC3C21 → +B60EE3E → +2E1B7B9 → +2DF89D3 → +AD2499 → +6173F2`. In the command record, `+08` holds index `0D` and `+09` holds the incoming `R9B`.
- Object `561FC965A00` was a `Common_KeyGuideButton` owned by `Root_Logout` at `561FCBC6040`. The widget fields and owner pointers examined in `menu-timing-widget-esc.csv` stayed constant when Esc was pressed. Further work on this path would need new evidence.
- The user observed that both flags lagged on Esc and changed quickly for inventory. The second stayed set until the map disappeared. At this stage, a dedicated map measurement was still pending and the flag's purpose was unconfirmed.

## Latest finding and next experiment at handoff

`ui-roots.lua` enumerated 143 UI elements. From slot `6C8CC00`, follow `30→18→88→78→0` to reach the owner. Its array is at `+30EB8` and its count at `+30EC0`. Each entry is `pointer[array+i*8]`. Follow `+A0` to metadata, then `+10` to the render root. Render root `+118` points to the script, whose MSVC RTTI identifies its type.

| Index | Script type |
| --- | --- |
| 5 | RootStatusGauge |
| 6 | RootMiniMap |
| 7 | RootHud |
| 50 | RootGamePause |
| 61 | Root_MainMenuDimmed |
| 65 | RootInventoryEquipment |
| 66 | Root_Logout |
| 67 | RootWorldMap |
| 115 | Root_MainMenu |

The prepared script, `root-timing.lua`, resolves eight roots by RTTI on each run. For 20 seconds it samples the entry/root/script blocks (0x100/0x300/0x400 bytes, respectively) and records changes and Esc presses. These are diagnostic read ranges. The object sizes are unverified, so adjacent memory can produce false candidates.

**At the time of this handoff, there was no `root-timing.csv` and the run had yet to be confirmed.** The next step was for the user to start the script with the menu closed, return to the game, and open and close the Esc menu twice within 20 seconds, pausing about 4 seconds between actions. Then read `research/session-output/root-timing.csv` and correlate field changes with Esc. Look for an early signal in the named roots and check it with the map, inventory, minimap setting, and after a restart. Verify the candidate's meaning and behavior before integrating it into the mod. Hooks capture data only. Publish events from `poll()`.

## Archived materials

The full investigation is in [minimap-research.md](minimap-research.md). The mod's current behavior is documented in [minimap-observation.md](../docs/minimap-observation.md), and its architecture in [architecture.md](../docs/architecture.md).

The [research archive](minimap-menu-timing/) is outside the disposable build directory. It holds all 14 available Lua, CSV, and TXT files, including three named menu measurements, the most recent `menu-timing.csv`, function exports, RTTI for objects and roots, and the scripts. The first general measurement has no separate CSV. Its findings are recorded in the full investigation. The archived Lua scripts retain their original output paths under `research/session-output`. Make sure that directory exists before running them after a build cleanup. Update the old heap addresses in `menu-timing.lua` before reuse. `root-timing.lua` resolves the roots on each run.

In the exports, the stack value `+CC498F` falls inside an instruction. The virtual call starts at `+CC4988`. PE chained unwind information identifies the function at `+CC4750`, which includes the fragment at `+CC47DB`. `+D7D1E0` is a leaf jump to `+AA46AF0`. The long export at `+D6FFE0` contains jump-table data after `ret`.

## Prompt for a new chat

> Read research/minimap-menu-timing-handoff.md and, if needed, research/minimap-research.md. Let's continue looking for an early menu signal for the HUD. The next experiment is root-timing.lua. At the time of the handoff, root-timing.csv was still pending. I'll operate CE myself. Continue from the existing findings and resolve the saved heap addresses again after a restart. Check git status.
