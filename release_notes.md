# Pirate Hat HUD 1.2.8

## Fixed

- Restored the optional Pirate King Hat detection radius on Crimson Desert
  2.06.00 (game EXE 1.0.0.3840).

## Updating

Close the game and back up PirateHatHUD.ini. Import PirateHatHUD-1.2.8.zip into
CDUMM or DMM, enable the mod and ASI loader, then restart the game.

To use a custom radius, set `enabled=1` in the `[treasure]` section before
launching the game. Once enabled, saved edits to `radius` apply during gameplay.

## Validation

The Release build, architecture and formatting checks, all 31 CTest checks, and
all 25 research-tool tests passed.

On Steam EXE 1.0.0.3840, the mod found the hat's finder and applied radii of 30,
40.5 and 40 during the same session. The player confirmed the 40 m setting worked
in game, and the stock radius of 15 was restored during the test. The test used
2560×1440 HDR10. F10, menu and minimap gating, and sound controls were not
retested in this session.
