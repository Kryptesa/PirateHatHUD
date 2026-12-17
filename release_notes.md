# Pirate Hat HUD 1.2.12

## Fixed

- The treasure icon and notification sound work again when the Pirate King Hat
  detects treasure on Crimson Desert (Steam EXE 1.0.0.4090).
- The hat once again uses your configured detection radius when the override is enabled.

## Updating

Close the game and back up `PirateHatHUD.ini`. In CDUMM or DMM, enable the
existing mod before importing `PirateHatHUD-1.2.12.zip`. Check that the mod and
ASI loader are enabled, then restart the game. Your existing settings still work.

## Validation

The Release build, architecture and formatting checks, all 31 CTest checks,
and all 25 research-tool tests passed.

An in-game test of the fix on Steam EXE 1.0.0.4090 confirmed that detection
started and stopped with the radius set to 15 m. After a live change to 30 m,
the log confirmed the new setting and another detection. The final release ZIP,
menu and minimap behavior, and sound controls still need an in-game check.
