---
name: piratehathud-config
description: Edit the settings of an installed copy of PirateHatHUD for Crimson Desert. Use this for requests to change the HUD icon, notification sound, treasure detection radius, hotkeys, or logging.
---

# Configure PirateHatHUD

## Locate the active INI

Start with the installation the user specified, the path of the running `CrimsonDesert.exe`, or the Steam manifest at `steamapps/appmanifest_3321460.acf`. Steam lists its libraries in `steamapps/libraryfolders.vdf`. For CDUMM or DMM, check the game's `bin64` directory. For another ASI loader, find the directory from which it loads `PirateHatHUD.asi`. The active INI sits next to that ASI. The build directory and the repository's root `config.ini` contain templates.

Use `PirateHatHUD.ini` when present. If it is missing, the mod looks for `config.ini` in the same directory at startup. Inspect the legacy file's sections and values to identify which mod owns them.

- If the legacy file belongs to PirateHatHUD, pass `--legacy` to edit it.
- If several mods share it, copy the current PirateHatHUD settings to a separate `PirateHatHUD.ini` and preserve the shared file. If it belongs entirely to another plugin, create `PirateHatHUD.ini` from the template for the installed version. The mod picks up the new path at the next launch.
- If both files are missing, the script creates `PirateHatHUD.ini` with the requested settings. The mod supplies defaults for the remaining keys.

If the plugin is installed as `PirateHatHUD.asi.disabled`, you can edit its settings for the next time it is enabled.

## Check the settings for the installed version

Find the version in the latest `PirateHatHUD_*.log` or the installed package. Look up key names, ranges, dependencies, and accepted values in that version's README under **Settings and hotkeys**. Consult its `config.ini`, `src/platform/config.cpp`, or `src/platform/hotkey_binding.cpp` when needed. [Settings in the current checkout](../../../README.md#settings-and-hotkeys)

For “enable a 30 m detection radius,” set both `treasure.enabled=1` and `treasure.radius=30`. If the user asks only to store a new radius, edit `treasure.radius` alone. When changing a hotkey, check both bindings. Identical bindings disable the unload action. An empty value disables that binding, and removing the key restores its default.

## Apply and verify the changes

From this skill's directory, set `$plugins` to the installed plugin directory. Pass all requested `section.key=value` pairs in a single call. These examples show a volume change and a separate request to rebind toggle and disable unload.

```powershell
python ./scripts/configure.py --plugins "$plugins" --set sound.volume_percent=35
python ./scripts/configure.py --plugins "$plugins" --set hotkeys.toggle=Ctrl+K 'hotkeys.unload='
```

The script edits values within their sections and preserves unrelated lines, encoding, and line endings. Before replacing the INI, it reads the new values through the same Windows API the mod uses. When it changes an existing file, it leaves a backup alongside it. If another editor changes the file during the edit, reread it and reapply the requested settings.

Report the full INI path, the old and new values, and when they take effect. On versions with live reload, volume changes apply in about one second. Radius changes apply in about two seconds if the override was enabled at startup. In 1.3.0, force_show, x, y, scale_percent, show_delay_ms and sound cooldown_ms also reload in about one second if the corresponding feature was enabled at startup. In 1.2.10 these settings require a restart. Changing show_icon, replacing the PNG, enabling sound or the radius override, and changing hotkeys still require a restart. Verifying the saved file completes a configuration edit. Confirm an in-game effect only if it was observed.
