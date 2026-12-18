# Pirate Hat HUD 2.0.0

**Hold F9 for half a second** to open the in-game editor. Tap it to toggle the
icon and sound. If you changed the toggle binding, use that key for both actions.

- Drag the chest into place, adjust its size and return delay, and test the
  alert volume. Choose **Apply** to save or **Cancel** to discard changes.
- Adjust the alert cooldown and, if enabled at startup, the hat's detection
  radius. You can also save icon and sound settings in the INI during play.
- Open **Diagnostics** to change logging, copy the log or open its folder.
- Menu and minimap checks now share work. A muted alert no longer starts the
  cooldown, and a broken custom PNG falls back to the built-in chest.

## Updating from 1.2.12

Close the game and back up `PirateHatHUD.ini`. Your existing settings still work.
In CDUMM or DMM, enable the existing mod before importing `PirateHatHUD-2.0.0.zip`.
Keep one copy of the ASI and make sure the loader is enabled.

## Compatibility

Tested on Steam EXE **1.0.0.4090**. CrimsonRoute 9.6.1 drew routes on both maps
in either load order. If you use its AutoMove feature, avoid sharing F9 by setting
`toggle=Ctrl+K` under `[hotkeys]` and restarting. WaypointRoute 1.2.10 compatibility
is unconfirmed.

Local builds passed in-game checks for the editor, Apply, Alt+F4, treasure detection,
menu and minimap visibility, and live radius changes. The final ZIP, settings after
restart and mute recovery have no separate in-game verification. The Release build,
formatting and architecture checks, 35 CTest cases and 36 research tests passed.
