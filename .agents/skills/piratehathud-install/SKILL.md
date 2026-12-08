---
name: piratehathud-install
description: Install, reinstall, or update PirateHatHUD for Crimson Desert on Windows from a release or a local build. Use this for requests to install the mod from the PirateHatIndicator project.
---

# Install or reinstall PirateHatHUD

## Select the package and game installation

1. **Choose the package.** Use the archive or build the user selected. For “install my changes,” run `./cmake/Build.ps1` from the repository root. It produces `build/ninja/Release/PirateHatHUD/` and a ZIP in `dist/`. For a first installation with no version specified, use the `PirateHatHUD-X.Y.Z.zip` asset from the latest published release. For a reinstall, prefer the installed version, which the mod records in its latest `PirateHatHUD_*.log`. Check the package name and version in `PirateHatHUD/modinfo.json` and confirm that the ASI and INI are present. [PirateHatHUD releases](https://github.com/Kryptesa/PirateHatHUD/releases)
2. **Locate the game and its ASI loader.** Start with the path supplied by the user or the path of the running `CrimsonDesert.exe`. For Steam, look for `steamapps/appmanifest_3321460.acf` in the libraries listed in `steamapps/libraryfolders.vdf`. Read `installdir` from the manifest and verify that `steamapps/common/<installdir>/bin64/CrimsonDesert.exe` exists. On this machine, start with the library under `%ProgramFiles(x86)%\Steam`. Check the loader's plugin directories for `PirateHatHUD.asi` and `PirateHatHUD.asi.disabled`. If you find multiple installations or active copies, identify the one used by the selected game. Before replacing files, run `Get-Process CrimsonDesert -ErrorAction SilentlyContinue`. If that installation is running, give the user time to save and exit.
3. **Identify the files to preserve.** The active INI sits next to the ASI. `PirateHatHUD.ini` takes precedence. If only the legacy `config.ini` exists, compare its sections and keys with the settings for the installed version. If several mods share the file, copy the recognized PirateHatHUD settings into a separate INI and preserve the original shared file. Treat `PirateHatHUD_treasure.png` and `PirateHatHUD_treasure.wav` as the player's custom assets.

## Install with CDUMM or DMM

Use the manager the user selected or the one that manages this copy of PirateHatHUD. Check the manager's mod list to establish ownership. Before importing, back up the active INI and any custom PNG or WAV to a separate directory.

When updating, enable the existing mod on the manager's ASI page before importing the ZIP. CDUMM can leave a second copy if the mod is disabled during an update. Import the ZIP with the manager's command or interface, then enable both the mod and the ASI loader. Restore the saved settings to the active INI and verify the custom assets. If an import is interrupted, check the manager's state before retrying. If you cannot access its interface, report the remaining step.

## Install in the loader's plugin directory

For a manual installation, use the unpacked package directory containing `modinfo.json`. Extract a ZIP to a separate temporary directory first. Set `$bundle` to that directory, `$plugins` to the confirmed plugin directory, `$skillDir` to this skill's directory, and `$repo` to the repository root. If the game has no ASI loader, use the manager the user selected or clarify which of CDUMM and DMM to use. [Supported installation methods](../../../README.md#installation)

```powershell
python "$skillDir/scripts/install.py" --bundle "$bundle" --plugins "$plugins" --backups "$repo/build/install-backups"
```

The script installs the ASI, creates the INI when needed, backs up existing files before replacement, and verifies the installed contents. If only a legacy `config.ini` exists, pass `--initial-ini` with the verified legacy file or an INI containing the migrated settings. If the legacy file belongs entirely to another mod, pass the package's INI instead. If you find a disabled copy, check which loader or manager owns it and whether the mod is enabled there.

## Verify the installation

For either method, compare the installed ASI's SHA-256 with the package ASI's and confirm there is exactly one active copy across the loader's plugin directories. Report the installed version and path, what happened to the INI, and the backup path if one was created. If the game has since been launched with logging enabled, use the new session's log to confirm that the mod loaded.
