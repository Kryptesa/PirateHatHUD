# MCP measurements, September 26, 2026

The process was `CrimsonDesert.exe`, PID 44380, with module base `0x140000000`. The UI roots were resolved again from slot `+6C8CC00`, yielding `owner=561B8140000`, `array=56110714600`, and `count=143`. These measurements used read-only memory sampling without hooks, game-memory changes, or simulated input.

## Esc

The original `root-timing.lua` recorded five Esc presses at 2625, 4407, 8594, 11532, and 15250 ms. The user confirmed that focus had moved to CE. The first press produced no root changes and was excluded from the menu-response timings. The initial readings, `minimap +25B=0` and `mainmenu +25B=1`, also called into question the assumption that the menu started closed. The subsequent states establish the direction of each transition. [root-timing-esc-mcp.csv](root-timing-esc-mcp.csv)

On the closes at 4407/11532 ms, minimap `+25B` changed from 0→1 after 125/156 ms. Mainmenu `+25B` changed from 1→0 in the same samples. On the opens at 8594/15250 ms, minimap `+25B` changed from 1→0 after 188/157 ms, while mainmenu changed from 0→1. The initial analysis had mislabeled 4407/11532 as opens because of the uncertainty about the starting state and focus.

On closing, only the continuously changing mainmenu counter at `+1F4/+1F5` changed ahead of the transition. On opening, the HUD showed brief transitions at script `+BA` and root `+248/+249` after 63–94 ms. These pulses did not provide a persistent menu flag. `RootGamePause` stayed unchanged within the sampled ranges. A reliable early signal for opening the Esc menu remained unidentified. The script's nominal sampling interval was 20 ms, but most samples were about 31 ms apart.

## Map (M)

The script was extended to record M/Esc presses and the old reference byte. Startup and completion messages were removed to keep focus in the game. The initial state was `minimap +25B=1`, `worldmap +25B=0`, `reference=1`. The two M open/close cycles occurred at 5156/10062 and 14500/18687 ms. [root-timing-map-mcp.csv](root-timing-map-mcp.csv) and [root-timing-map-mcp.lua](root-timing-map-mcp.lua)

| Field | Open 1 | Close 1 | Open 2 | Close 2 |
| --- | ---: | ---: | ---: | ---: |
| worldmap +25B (0→1 / 1→0) | 94 | 188 | 218 | 156 |
| old reference +BE (1→0 / 0→1) | 406 | 250 | 500 | 188 |
| worldmap +244 (1→0 / 0→1) | 437 | 969 | 562 | 906 |
| worldmap +252 (0→1 / 1→0) | 437 | 1281 | 562 | 1250 |

All values are sampled delays in milliseconds from the observed M press. Worldmap `+252` cleared 1031/1062 ms after the old reference byte changed. This makes it a candidate for keeping the HUD hidden through map closure. Whether it clears when the closing animation visibly finishes still needs confirmation. Fields `+244` and `+252` differed on closing, with `+244` returning 312/344 ms earlier. Worldmap `+256` also changed earlier than `+252` on opening. Treat these fields separately.

After sampling, the worldmap addresses were `root=561B86B9300` and `script=561D6957000`. The minimap addresses were `root=561B86F1B80` and `script=561D740EA00`. The mainmenu addresses were `root=561B8E02700` and `script=561FDB7ED80`. These addresses apply only to this session. The render root's first qword did not look like that of a polymorphic MSVC object. The RTTI identification applies to the script pointer at root `+118`.

## Closing the map with Esc

This run used `root-timing-map-mcp.lua` with a different output CSV filename. M opened the map at 3063/13282 ms, and Esc closed it at 8000/18282 ms. [root-timing-map-esc-mcp.csv](root-timing-map-esc-mcp.csv)

| Field | Open 1 | Close 1 | Open 2 | Close 2 |
| --- | ---: | ---: | ---: | ---: |
| worldmap +25B | 156 | 157 | 187 | 187 |
| old reference +BE | 469 | 219 | 500 | 218 |
| worldmap +244 | 500 | 938 | 531 | 937 |
| worldmap +252 | 500 | 1250 | 531 | 1281 |
| worldmap +256 | 219 | 1250 | 218 | 1281 |

In the previous run, which used M to close the map, `+256` was set 125/250 ms after opening and cleared 1281/1250 ms after closing. Across all four cycles, `+256` was set 281–313 ms earlier than `+252` and cleared in the same sample. That makes `+256` the stronger candidate for the entire time the map is on screen and `+252` a candidate for the late phase. The measurements establish timing correlations. The field names remain unknown, and the moment the map disappears still needs to be compared visually with the sample in which the flags clear.

The architecture source check and all 14 CTest checks in the existing Release build passed. Production C++ was unchanged. Those checks leave the meaning of the UI fields unresolved.

## Next checks

Check visually whether worldmap `+256` keeps the HUD hidden until the map disappears completely. Closing with Esc has already been measured. Check inventory, the minimap setting, and behavior after a restart. For Esc, investigate the brief HUD script pulse at `+BA` and the sources of UI transitions before the shared `+25B` flag changes. Distinguish the input event, the target state, and the end of the animation. All candidates remain outside the production observer.

## Tracing the menu-open event, September 27

PE unwind information confirms the shared handler at `+3D35280..+3D35940`. It clears root `+25B` at `+3D356F0` (`RCX=root`) and sets it at `+3D35831` (`RBX=root`). After setting the flag, it calls the script's virtual function at `+30`. For `Root_MainMenu`, this resolves to `+D4B070`, a leaf jump to `+A95F910`. The code checks an associated object and returns script byte `+130`. The call occurs after the flag write. Its role as a menu-open event remains unproven.

A search for `E8` in the game file's executable sections found three candidate calls to the shared handler at `+63F12B`, `+640FC4`, and `+641701`. Live disassembly confirmed `+63F12B` in the function spanning `+63EF60..+63F1F4`. The other two addresses lie inside the previously investigated controller at `+640E20`. The exports are `menu-show-function.txt` and `menu-show-callers.txt`.

The prepared `menu-event-trace.lua` uses two conditional hardware execution breakpoints filtered to the current mainmenu root, records up to 64 entries, samples Esc, and removes the breakpoints automatically after 20 seconds. The `Stackwords` entries are raw stack words whose values fall within the module's address range. Reconstructing the call stack would require more than this snapshot. The return address at `RBP+5F` was calculated from the prologue of `+3D35280` specifically. The script requires `phiMenuProbeRoot`, previously resolved from the current UI array. Before a repeat run or after a restart, resolve the address again and verify the script's RTTI. At the time of this entry, the breakpoint list was empty and the trace was awaiting the user for two Esc cycles.

The user clarified that they had opened the map in the first run, archived as `menu-event-trace-unintended-map.txt`. The repeat run for the regular Esc menu is in `menu-event-trace-esc.txt`. With initial `+25B=1`, the first Esc at 63 ms closed the menu and the flag cleared at 157 ms. On opening, Esc was sampled at 3750/11594 ms and the flag was set at 3860/11766 ms (110/172 ms later). On closing, Esc was sampled at 7407/15719 ms and the flag cleared at 7516/15860 ms (109/141 ms later). Both paths returned to `+641706`. Hardware tracing still showed the delay before the flag write. After both runs, `debug_getBreakpointList` was empty and the timer and breakpoints had been removed. The next prepared experiment, `menu-queue-trace.lua`, correlates enqueue at `+63F4B2`, consumption at `+641701`, and the mainmenu flag being set at `+3D35831`.

### Completed queue and request traces

In `menu-queue-trace.txt`, the initial state was `mainmenu +25B=0`. Esc opened the menu at 4984/13203 ms. Index `D` with value `1` was enqueued at 5109/13328 ms, and consumption and flag setting occurred at 5109/13344 ms. Watching enqueue gained only 0/16 ms because the enqueue itself lagged Esc by 125 ms. On closing, enqueue for index `D`, value `0`, followed the previously observed path through `+A9CE078`. On opening, `+D7DAA2` was confirmed as the return address after the call at `+D7DA9D` to `+63F340`, inside `+D7D870..+D7E240`. The export is `menu-open-producer.txt`.

In `menu-request-trace.txt`, entry to `+D7D870`, the enqueue call at `+D7DA9D`, and the mainmenu flag being set were observed in the same millisecond sample, 125 ms after each of the two Esc presses. The actual return address at entry to `+D7D870` was `+108E7D5`. The export `menu-request-caller.txt` identifies the function spanning `+108C9F0..+108F29C`. It calls `+D7D870` at `+108E7D0` with the string literal `LogoutView` at `+5662668`. This identifies a request specific to the regular menu, though it still occurs late.

### An earlier point in RootHud

In `menu-transition-trace.txt`, the initial state was `mainmenu +25B=0`. The three Esc openings were sampled at 2968/10718/19281 ms. The breakpoint at `+108D2F9` fired at 3015/10765/19328 ms, a delay of 47 ms in all three cases. The mainmenu flag was set at 3062/10843/19422 ms, after 94/125/141 ms. The earlier point gained 47/78/94 ms. The instruction writes 1 to `[R14+4A6]`. The register held `R14=561D740F000`, and MSVC RTTI identified `pa::uiCommonScript::UIGamePlayControlRootHud`. The object resolves from UI index 7, with `entry=56195962E00`, render root `56195C0C000`, and the script pointer at `+118`. After sampling, script `+4A6=0`. The field's meaning remains unknown.

The breakpoint at `+108E7B3` never fired in this last run. The enclosing function contains other calls to `+D7D870`, so the evidence does not establish that every opening follows this particular `LogoutView` branch. The evidence for `+4A6` establishes an early correlation across three Esc openings. Its applicability to other menus remained open. The original `root-timing.lua` read script memory only through `+3FF`, leaving `+4A6` outside its range.

All timings are approximate. A timer sampled Esc, `getTickCount` supplied timestamps, and hardware breakpoints added debugger overhead. After each run, the breakpoint list was checked and found empty. Production code and game memory were left unpatched.

The next step was to check `+108D2F9` and the `RootHud +4A6` field on the map, in inventory, and when Esc was canceled or ignored. Other open questions were the parameters of `+108C9F0` and the earlier source of the event. Using the brief `+4A6` pulse to track persistent menu state would require capturing the event and verifying a closing signal.

### Checking the earlier point on the map and in inventory

The data are in `menu-transition-map-test.txt` and `menu-transition-inventory-test.txt`, alongside their Lua scripts. Each run resolves the UI roots again and verifies the RTTI of the RootHud script. Three hardware execution breakpoints cover the early write at `+108D2F9` and the instructions at `+3D35831/+3D356F0` that set or clear `+25B` for mainmenu, worldmap, and inventory. A timer also reads HUD script `+4A6`, worldmap `+256`, and inventory/mainmenu `+25B`, and tracks M/I/Esc/Tab.

The first run mixed inventory and map actions. The `I` presses were at 2875/5094 ms, the `M` presses at 6688/11594/15500 ms, and `Esc` at 18907 ms. The first `M` opened the map, the second closed it, the third opened it again, and `Esc` closed it. On `I`, mainmenu `+25B` was set after 141 ms. On map openings, it was set after 109/172 ms. The early breakpoint never fired, and HUD `+4A6` stayed at 0 throughout. Worldmap `+256` was active on the map and stayed inactive during the `I` cycle. The final closing animation outlasted the 20-second run, so its end was not recorded.

The first inventory-only run recorded no keypresses or UI transitions. It was saved as `menu-transition-inventory-empty.txt` and excluded from the conclusions. The repeat run recorded `I` at 3797/12360 ms and `Esc` at 7891/16516 ms. Mainmenu `+25B` was set at 3938/12469 ms (141/109 ms later) and cleared at 8000/16672 ms (109/156 ms later). Inventory `+25B` was set at 3922/12469 ms (125/109 ms later). The early breakpoint at `+108D2F9` again never fired. Every sample showed HUD `+4A6=0` and worldmap `+256=0`.

These runs rule out `+108D2F9` as a universal early menu event. It fired for the regular Esc menu. The map and inventory paths bypassed it. The worldmap and inventory `+25B` flags also changed together when only one screen was visible, so neither flag establishes which screen was displayed. Worldmap `+256` distinguished the measured scenarios better. Its purpose across other scenarios remains unverified. Breakpoint removal was automatic, and `debug_getBreakpointList` was empty after every run.

The remaining options are to look for earlier M/I request sources separately or to combine the early Esc hook with the later shared menu state and a verified signal for the end of the map's closing animation. The production observer had not been changed at the time of this entry.
