# Pirate Hat HUD 2.0.1

This patch fixes a source of uneven frame pacing in DirectX 12. It could
cause occasional stutter even when the average frame rate looked steady.

It also fixes a case where stopping the HUD during a slow frame could block
window resizing. The default unload hotkey is **F10**.

## Updating from 2.0.0

Close the game and back up `PirateHatHUD.ini`. Your settings and hotkeys still
work. If you use CDUMM or DMM, enable the existing mod before importing
`PirateHatHUD-2.0.1.zip`. Keep only one copy of the ASI installed.

## Compatibility and testing

We checked frame pacing in Crimson Desert on Steam EXE **1.0.0.4090** with
a local build of the fix. A separate DirectX 12 test verified that buffers
can be resized after a delayed submission finishes during shutdown.

The Release build, formatting and architecture checks, 35 CTest cases and
36 research tests passed. The final ZIP and the unload hotkey still need
an in-game check.
