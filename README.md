# Pirate Hat HUD

A small HUD mod for Crimson Desert. When the Pirate King Hat detects treasure nearby,
a chest icon appears on screen and a short sound plays when detection becomes active.
The icon hides while the minimap is off or a menu is open,
and returns after a short delay when you get back to the game.

**Current version: 2.0.0** · Windows x64 · DirectX 12

## Installation

With [CDUMM](https://github.com/faisalkindi/CrimsonDesert-UltimateModsManager) or
[Definitive Mod Manager (DMM)](https://www.nexusmods.com/crimsondesert/mods/633), drag
`PirateHatHUD-2.0.0.zip` into the manager, enable the mod on the ASI page, and make
sure the ASI loader is enabled. Restart the game.

If you use another ASI loader, put `PirateHatHUD.asi` and `PirateHatHUD.ini` together
in its plugin folder. The default icon and sound are built into the mod, so you don't
need to copy a PNG or WAV.

Version 2.0.0 accepts your existing 1.2.12 settings. Back up your INI and check
that you have only one ASI installed. Older versions used `config.ini`. Move those settings into
`PirateHatHUD.ini`. The old filename is still accepted if the new file is missing.

For CDUMM or DMM updates, close the game and enable the mod in the manager before
importing the new archive. In CDUMM, updating a disabled mod can leave an extra ASI
behind when it is later uninstalled. If that happens, check `bin64` for `PirateHatHUD.asi` and
`PirateHatHUD.asi.disabled`.

## Settings and hotkeys

### In-game editor

Hold the toggle binding (F9 by default) for half a second to open the editor.
A quick tap toggles the HUD and sound on release. Holding the key keeps the
toggle state intact, even if the HUD is currently off. A custom combination
such as Ctrl+K works the same way. An empty binding disables both gestures.

- Drag the title bar to move the panel. Gold corners mark the preview icon.
  Hover to see its draggable border. Drag the icon or click a
  number, type a value and press Enter. Negative Y anchors to the bottom.
  Scroll inside the panel to reach the lower sections on smaller screens.
- Preview is temporary and leaves `force_show` alone. Test Sound uses the
  draft volume and game volume. Enable the radius override in the INI before
  launch to edit its range. Reset changes the draft only.
- Apply saves changed fields to the active INI. A conflicting edit or failed
  write leaves the draft open. If another editor replaces the file during the
  final save operation, check for a recovery copy ending in `.tmp.bak` beside the INI.
  Cancel, Escape, the close button, a second hold
  or switching away from the game discards unsaved changes.
  Alt+F4 also discards the draft and returns control to the game's exit prompt.
- Expand Diagnostics to select Off, Normal (Info) or Detailed (Debug).
  Changes take effect on Apply. Manual Trace, Warn and Error levels remain
  intact when editing unrelated fields. Copy Log copies the current file
  as text. Open Folder opens Explorer and suspends the draft until the next hold.

The editor uses RmlUi with the Gilded and Glass design in the game's DirectX 12
frame. If the panel cannot render, the Dear ImGui editor takes over. It opens on the
right and shares the game's window. While the editor is open, it reserves Mouse1,
numeric input, editing keys and Ctrl+A, including when bound to toggle or unload.
Use Escape to close the editor if your binding is reserved.
Resizing the game window or losing the renderer cancels the draft.
The editor is available in English only.
Sound-only sessions and sessions without graphics hooks keep immediate toggling
and INI editing. No additional key is reserved.

### Other mods

On Steam EXE **1.0.0.4090**, CrimsonRoute 9.6.1 drew routes on the minimap and world
map with the editor installed in both load orders. CrimsonRoute AutoMove can also
receive F9. If you use it, choose a different toggle such as `toggle=Ctrl+K` under
`[hotkeys]` and restart the game. WaypointRoute 1.2.10 did not draw a route even
when tested alone, so compatibility with that version is unconfirmed.

### INI settings

Edit `PirateHatHUD.ini` next to the ASI. Save the file during gameplay to adjust
the icon, sound and optional hat radius. The table below lists which settings
require a restart.

```ini
[indicator]
enabled=1
show_icon=1
force_show=0
x=350
y=-310
scale_percent=100
show_delay_ms=1000

[sound]
enabled=1
cooldown_ms=1000
volume_percent=100

[treasure]
enabled=0
radius=15

[hotkeys]
toggle=F9
unload=F10

[logging]
level=info
max_file_size_mb=5
max_files=3
```

The table uses `section.setting` to identify each INI entry. **Restart** means the
next game launch. **Live** means saved edits apply without restarting.

| Setting | Default | Purpose and accepted values | Applies |
| --- | --- | --- | --- |
| `indicator.enabled` | `1` | Initial icon/sound state: `0` off, `1` on. The toggle hotkey changes it during play. | Restart |
| `indicator.show_icon` | `1` | Allow the icon: `0` hides it independently of sound and skips PNG loading and graphics hooks, `1` allows normal display. `force_show` and F9 do not override `0`. | Restart |
| `indicator.force_show` | `0` | Test icon without hat/treasure detection: `0` off, `1` on. Still hidden in menus and when the minimap is hidden. | Live, about 1 second |
| `indicator.x` | `350` | Horizontal position in pixels from the left edge. | Live, about 1 second |
| `indicator.y` | `-310` | Vertical position in pixels: negative counts up from the bottom; zero or positive counts from the top. | Live, about 1 second |
| `indicator.scale_percent` | `100` | Icon size: 25-400 percent. At 100, the icon is 56 × 56 pixels. | Live, about 1 second |
| `indicator.show_delay_ms` | `1000` | Icon return delay after the minimap appears and menus close: 0-60000 ms. Zero removes the delay. | Live, about 1 second |
| `sound.enabled` | `1` | Treasure notifications: `0` off, `1` on. | Restart |
| `sound.cooldown_ms` | `1000` | Minimum interval between notifications: 0-60000 ms. | Live, about 1 second |
| `sound.volume_percent` | `100` | Additional volume after game master/effects scaling: 0-100 percent. Zero mutes; 50 halves amplitude. | Live, about 1 second |
| `treasure.enabled` | `0` | Optional hat range override: `0` off, `1` on. When off at startup, no radius lookup, write or settings polling occurs. | Restart |
| `treasure.radius` | `15` | Hat detection radius: 1-1000 meters; decimals allowed. For example, 30 doubles the stock range. | Live, about 2 seconds, if enabled at startup |
| `hotkeys.toggle` | `F9` | Tap to toggle the icon and sound. Hold for the editor. An empty value disables both. Does not change hat range. | Restart |
| `hotkeys.unload` | `F10` | Stop the mod until the next launch and restore its radius override. Any key or combination described below; empty disables. | Restart |
| `logging.level` | `info` | Log detail: trace, debug, info, warn, error, off. State transitions and detailed diagnostics require debug or trace. | Live via editor, restart for manual INI edits |
| `logging.max_file_size_mb` | `5` | Maximum size of one log file: 1-100 MB. Logs also rotate at startup. | Restart |
| `logging.max_files` | `3` | Total log files to keep, including the current file: 1-20. | Restart |

### Preview and position the icon

1. Start the game with `show_icon=1`. Load a save, close menus and keep the minimap visible.
2. Set `force_show=1` in the INI and save. If you turned the mod off with F9, turn it back on.
3. Edit `x`, `y` and `scale_percent` together. Save to see the new placement in about a second.
   For example, `x=100`, `y=-80` and `scale_percent=150` place an 84 × 84 pixel icon
   100 pixels from the left and 80 pixels above the bottom.
4. Save `force_show=0` to return to normal detection.

Saving the INI preserves the F9 toggle. Changing `show_delay_ms` adjusts a pending
wait from the moment the interface became available. A longer delay will not hide
an icon that has already returned. The default position targets 2560 × 1440.

### Sound and detection range

To keep treasure sounds without an icon, set `[indicator] show_icon=0`, keep
`[indicator] enabled=1` and `[sound] enabled=1`, then restart the game. F9 still
toggles notifications; the icon stays hidden. Existing INIs without `show_icon`
keep the icon enabled by default.

At startup, a missing or invalid `volume_percent` defaults to 100. A missing or
invalid `radius` keeps the range override off for that session.
During play, the mod checks each enabled feature's settings about once a second,
even if the file size and modification time stay the same. A missing or invalid
field keeps its last valid value while other edits still apply. Set
`[logging] level=debug` before launch to see which changes took effect.
The log warns about invalid live values without repeating the same warning every second.

Setting notification volume to zero stops current playback. Other volume changes
apply to the next notification. Cooldown edits use the time of the last audible
request and never trigger a notification on their own.

The range override changes the hat's native detection, including its feather effect,
and still requires wearing the hat. It works independently of the icon and sound.
The mod changes memory only and leaves game files and saves untouched. The unload hotkey restores
the captured original radius if the mod still owns the same descriptor and value.
If the finder cannot be identified uniquely, no radius is changed. If another mod
changes an owned value, this override stops writing until the radius setting changes
and leaves that other value intact during shutdown.

The sound plays once when observed treasure detection changes from inactive to active.
On startup, an already active perk also notifies once when gameplay first becomes
eligible for sound. After this initial sample, detection while the mod is disabled,
the game is unfocused, a menu is open or unknown, or the minimap is hidden or unknown
is silent and is not replayed later. Sound is independent of the icon's return delay;
`force_show` does not trigger it.

Both embedded and custom notification sounds follow the game's overall and effects
volume sliders. Either slider at zero mutes the notification. If the game settings
cannot be read safely, sound is suppressed and a diagnostic is logged; the icon still
works. Muted detections do not start or extend the cooldown. Restoring volume
does not replay missed notifications. A new detection can notify immediately
unless a previous audible request is still on cooldown. Nonzero changes apply
to the next sound, using linear scaling of both sliders.

Hotkeys accept case-insensitive key names, optionally preceded by `Ctrl`, `Alt`,
`Shift` and/or `Win`, separated by `+`. For example:

```ini
[hotkeys]
toggle=Ctrl+K
unload=
```

This assigns toggle to Ctrl+K and disables the stop hotkey. Restart the game after
editing hotkeys. Empty values, `None`, `Off` and `Disabled` disable a binding;
missing entries keep the F9/F10 defaults. Invalid values disable the affected binding
instead of restoring its default. If both bindings are identical, only toggle is enabled.

Supported names include `A`-`Z`, `0`-`9` (top row), `F1`-`F24`, `Space`, `Tab`,
`Enter`, `Escape`/`Esc`, `Backspace`, `Insert`/`Ins`, `Delete`/`Del`, `Home`, `End`,
`PageUp`/`PgUp`, `PageDown`/`PgDn`, `Left`, `Right`, `Up`, `Down`, `PrintScreen`,
`Pause`, `CapsLock`, `NumLock`, `ScrollLock`, `Numpad0`-`Numpad9`, `Add`, `Subtract`,
`Multiply`, `Divide`, `Decimal`, `Separator`, `Apps`, `Ctrl`, `Alt`, `Shift`,
`LCtrl`/`RCtrl`, `LAlt`/`RAlt`, `LShift`/`RShift`, `LWin`/`RWin`, and `Mouse1`-`Mouse5`
(left, right, middle, X1, X2). Media keys use names such as `Volume_Mute`, `Volume_Up`,
`Volume_Down`, `Media_Play_Pause`, `Media_Stop`, `Media_Next_Track` and `Media_Prev_Track`.
Punctuation keys use `OEM_1`-`OEM_8`, `OEM_102`, `OEM_Plus`, `OEM_Minus`, `OEM_Comma`
and `OEM_Period`; their physical meaning depends on the keyboard layout. An optional
`VK_` prefix is accepted for these names. Other keys can use a hexadecimal
[Windows virtual-key code](https://learn.microsoft.com/en-us/windows/win32/inputdev/virtual-key-codes)
from `0x01` to `0xFE`, for example `Ctrl+0xC0`. `0` is the digit key, not a disable value.

Hotkeys operate only while the game is focused. Keyboard bindings register with
Windows and release registration when focus is lost or the mod stops. Mouse buttons,
standalone modifier keys and F12 use key-state polling; unavailable keyboard bindings
also fall back to polling and log a warning. Polling requires the exact configured
modifiers and triggers on the main key's press, without repeating while held.
Windows-reserved shortcuts may still perform their system action or be unavailable
to the mod; see [Windows hotkey restrictions](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-registerhotkey).

### Custom icon

The default chest is embedded in the ASI and isn't included as a separate PNG
in the archive. To use your own icon:

1. Save it as a **PNG**, preferably **128 × 128 pixels** with a transparent background.
2. Name the file **`PirateHatHUD_treasure.png`** and place it next to **`PirateHatHUD.asi`**
   (in the game's `bin64` folder when using CDUMM or DMM).
3. Restart the game.

Other sizes work too, up to **4096 × 4096 pixels**, but use a square image: the HUD
draws every icon as a square. Its on-screen size is 56 × 56 pixels at
`scale_percent=100`, regardless of the source image size.

Install and remove this custom file manually when using CDUMM or DMM.
If the custom image fails to load, the mod logs a warning and tries the built-in
icon. If that also fails, sound and the optional radius override still work.
With `show_icon=0`, the mod skips both images. On 1.2.10, remove a broken custom
PNG and restart the game to restore the mod.

### Custom sound

The default sound is embedded in the ASI. To override it, place a short PCM WAV named
`PirateHatHUD_treasure.wav` next to the ASI, then restart the game. Remove the file to
restore the embedded sound. Custom sounds must be installed manually.
Supported files are mono or stereo, 8-bit or 16-bit PCM, 8–192 kHz, up to 8 MiB.
An invalid custom WAV disables sound only and writes a warning to the log.

## Troubleshooting

If the game started with `show_icon=0`, set it to `1` and restart the game.
Load a save, set `force_show=1` and save the INI.
Make sure the minimap is on, close any menus, wait a second, and try F9.
If that works, set `force_show=0` and test again with the Pirate King Hat near treasure.

Logs are saved next to the ASI as `PirateHatHUD_*.log`. Check the newest file first.
At the default `info` level, logs include mod/game versions, build identity, Windows
build and the active GPU model, vendor/device IDs, dedicated video memory and driver
UMD version when available. The UMD version may differ from the driver package version
shown by AMD/NVIDIA software. Graphics errors include the failing operation, HRESULT
and device removal reason when a game device is available.
Set `[logging] level=debug` for startup and first-frame progress, effective mod
settings, swapchain settings, resize requests and color-space transitions, alongside
treasure, minimap and menu diagnostics. These details are not logged every frame.
Each log record includes the writing thread's numeric ID. Debug startup diagnostics
separate instruction scanning, hook creation and activation. The first call of each
graphics callback type records entry, the original call and completion, with all stages
belonging to the same sampled invocation. Later calls do not repeat these markers.
Debug logs also list selected loaded graphics/loader DLL basenames and file versions
before and after graphics-hook startup. This list is not a complete module inventory;
an available file version does not prove that an add-on is active. GPU details require
renderer initialization and may be absent when startup stops earlier.
These diagnostics stay in local files; the mod does not upload them. GPU serial
numbers, adapter LUIDs, usernames and installation paths are not included. Review
logs before sharing them publicly. The default
keeps three log files of up to 5 MB each. You can change the size to 1–100 MB and
the file count to 1–20, or use `level=off` to disable logging.

If you're reporting a problem, include the log, your game version, and graphics
settings—especially HDR, upscaler and frame generation.

For a flickering icon, compare frame generation off/on and test `[indicator] force_show=1`
while the minimap is visible and menus are closed. With `[logging] level=debug`,
`DX12 HUD submission skipped: GPU ring busy` identifies resource-related draw skips;
its cumulative count is logged at most once every five seconds. Flicker with no such
messages and stable treasure/minimap/menu state may need frame-generation integration
that this renderer does not provide.

If ReShade/RenoDX is involved, also include `ReShade.log` from the same launch,
`ReShade.ini` and the active preset named by its `PresetPath` setting, if applicable.
ReShade's log reports runtime/add-on versions and initialization but does not replace
the configuration files. The mod does not collect or copy these files automatically.

The mod does not automatically identify the active upscaler. A game update may change the
memory layout the mod relies on. The original UI layout was checked on **2.03.02**.
Version 1.2.1 adds the updated UI and audio settings layout for game executable
**1.0.0.3576**, restoring the treasure icon and notification sound after the update.
Version 1.2.2 filters unrelated detection effects that could trigger sound or the icon
without the Pirate King Hat equipped.
Version 1.2.3 prevents UI cache entries from being mistaken for native map objects
by whole-process scanners, addressing a potential source of incorrect WaypointRoute
coordinates and routes. Local checks passed with WaypointRoute 1.2.8 and CrimsonRoute
9.1.0 separately; confirmation on the originally failing setup remains pending.
Version 1.2.5 restores the treasure icon and sound on **2.05.00** (**1.0.0.3663**).
Version 1.2.6 detects the known minimap, menu and audio settings layouts at runtime.
The log records each selected layout at info level.
Version 1.2.7 restores the treasure icon and sound on **2.06.00** (**1.0.0.3840**).
Version 1.2.8 restores the optional hat radius override on that executable.
Version 1.2.9 updates treasure alerts and the optional hat radius override for
**2.06.01** (**1.0.0.3850**).
Version 1.2.10 fixes a case on that build where the hat kept its default radius.
It also picks up radius edits when an editor preserves the INI's size and modification time.
Version 1.2.11 updates Pirate King Hat treasure alerts and the optional detection
radius override for **2.07.00** (**1.0.0.3999**).
Version 1.2.12 restores both features on Steam EXE **1.0.0.4090**.
The executable file version can differ from the public patch number.

SDR, scRGB and HDR10 output are supported. If the icon looks wrong in HDR10, try
turning HDR off and back on so the mod can pick up the game's color-space setting.

## Building

Game research tools, event investigation notes and a compatibility checklist are in
[tools/game-research](tools/game-research/README.md).

You'll need Visual Studio 2022 or Build Tools with the x64 C++ toolchain, a Windows
SDK, the C++ CMake tools, and Git. From PowerShell:

```powershell
./cmake/Build.ps1
```

This builds Release, runs the architecture checks and tests, and creates
`dist/PirateHatHUD-2.0.0.zip`. The unpacked mod is in
`build/ninja/Release/PirateHatHUD/`. For Debug, add `-Configuration Debug`.
Dependencies are downloaded on the first build. The ASI embeds the editor markup,
styles, RmlUi Core and FreeType. No separate UI installation is needed.

To build with your own CMake installation (3.28 or newer):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
cmake --build build --config Release --target architecture-check
ctest --test-dir build -C Release --output-on-failure
cmake --build build --config Release --target package
```

The code uses C++23 and clang-format 22.1.8. To install and run the formatter:

```powershell
python -m pip install --target build/format-tools -r requirements-format.txt
cmake -P cmake/Format.cmake
cmake -DCHECK=ON -P cmake/Format.cmake
```

See [AGENTS.md](AGENTS.md) for contribution guidelines and
[docs/architecture.md](docs/architecture.md) for module boundaries and hook lifetimes.

## Credits

- Icons by [Icons8](https://icons8.com/).
- Sound: "Subscribe alert - metal dings" by Roy's Noise, via [Uppbeat](https://uppbeat.io/).

## License

[MIT](LICENSE). Third-party licenses are included in the archive and listed in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

[Release workflow](docs/releases.md) · [Release notes](release_notes.md) · [Changelog](CHANGELOG.md)
