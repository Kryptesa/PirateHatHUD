# Pirate Hat HUD 1.2.10

## Fixed

- On Crimson Desert 2.06.01 (Steam EXE 1.0.0.3850), the Pirate King Hat could
  keep its default detection radius even with the override enabled. The mod now
  applies the configured radius once it identifies the hat's treasure finder.
- With the override enabled, the mod checks `[treasure] radius` once per second
  during gameplay, including saves that preserve the INI's size and modification time.
  An empty or invalid value keeps the last valid radius.

## Updating

Close the game and back up `PirateHatHUD.ini`. In CDUMM or DMM, enable the
existing mod before importing `PirateHatHUD-1.2.10.zip`. Check that the mod and
ASI loader are enabled, then restart the game.

To use a custom radius, set `enabled=1` in the `[treasure]` section before
launching the game. Once enabled, saved edits to `radius` apply during gameplay.

## Validation

The Release build, architecture and formatting checks, all 31 CTest checks, and
all 25 research-tool tests passed.

In a manual run of the fix on Steam EXE 1.0.0.3850, the mod applied the startup
setting of 50 m. After the INI was saved during play, it applied 15 m. The game
log confirmed both writes. The run did not measure the distance to the treasure
or separately exercise the icon, sound, or hotkeys.
