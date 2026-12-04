# Pirate Hat HUD 1.2.9

## Fixed

- Restored the treasure icon and notification sound on Crimson Desert 2.06.01
  (game EXE 1.0.0.3850).
- Updated the optional Pirate King Hat detection radius override for the same
  game executable.

## Updating

Close the game and back up PirateHatHUD.ini. Import PirateHatHUD-1.2.9.zip into
CDUMM or DMM, enable the mod and ASI loader, then restart the game.

To use a custom radius, set `enabled=1` in the `[treasure]` section before
launching the game. Once enabled, saved edits to `radius` apply during gameplay.

## Validation

The Release build, architecture and formatting checks, all 31 CTest checks, and
all 25 research-tool tests passed.

The player confirmed the fix in game on Steam EXE 1.0.0.3850 at 2560×1440 HDR10.
The log recorded treasure activation and successful menu and minimap discovery.
The optional radius override passed regression tests and executable discovery
checks. Applying a custom radius, force-show, hotkeys and sound controls still
need a dedicated in-game check on this executable.
