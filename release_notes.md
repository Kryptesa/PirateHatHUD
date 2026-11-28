# Pirate Hat HUD 1.2.7

## Fixed

- Restored the treasure icon and notification sound on Crimson Desert 2.06.00
  (game EXE 1.0.0.3840).
- Updated the minimap and menu observers to recognize the new game build.
  The treasure observer accepts the updated Pirate King Hat event while
  continuing to filter out other finder effects.

## Updating

Close the game and back up PirateHatHUD.ini. Import PirateHatHUD-1.2.7.zip into
CDUMM or DMM, enable the mod and ASI loader, then restart the game.

The optional hat radius override is unavailable on game EXE 1.0.0.3840.

## Validation

The Release build, architecture and formatting checks, all 31 CTest checks, and
all 25 research-tool tests passed.

On the Steam version of Crimson Desert 2.06.00, both the icon and sound triggered
when the Pirate King Hat feather lit up. The game log recorded the start and end
of treasure detection. The test used 2560×1440 HDR10 with the radius override
disabled. A separate pass for force_show and the toggle and unload hotkeys is
pending for this game build.
