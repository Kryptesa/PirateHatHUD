"""Install an unpacked PirateHatHUD bundle into a confirmed manual ASI installation."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import tempfile


ASI = "PirateHatHUD.asi"
INI = "PirateHatHUD.ini"


def install(bundle, plugins, backups, initial_ini):
    bundle = bundle.resolve(strict=True)
    plugins = plugins.resolve(strict=True)
    if not plugins.is_dir() or plugins == bundle:
        raise ValueError("Select the game's plugin directory and a separate package directory.")
    metadata = json.loads((bundle / "modinfo.json").read_text(encoding="utf-8-sig"))
    if metadata["name"] != "Pirate Hat HUD" or not metadata["version"]:
        raise ValueError("Unexpected package metadata.")
    for name in (ASI, INI):
        if not (bundle / name).is_file() or not (bundle / name).stat().st_size:
            raise ValueError(f"Missing or empty package file: {name}")
    asi = plugins / ASI
    ini = plugins / INI
    legacy = plugins / "config.ini"
    if (plugins / (ASI + ".disabled")).exists():
        raise ValueError("Resolve the disabled plugin in its loader before installing.")
    for path in (asi, ini):
        if path.is_symlink() or (path.exists() and not path.is_file()):
            raise ValueError(f"Inspect the deployment target: {path}")
    if not ini.exists() and legacy.exists() and initial_ini is None:
        raise ValueError("Inspect config.ini and select the settings to preserve with --initial-ini.")
    source_ini = initial_ini or bundle / INI
    expected_ini = ini.read_bytes() if ini.exists() else source_ini.read_bytes()
    expected_hash = hashlib.sha256((bundle / ASI).read_bytes()).hexdigest()
    replace_asi = not asi.exists() or hashlib.sha256(asi.read_bytes()).hexdigest() != expected_hash
    new_ini = not ini.exists()
    previous = [path for path in (asi, ini) if path.is_file()]
    if new_ini and initial_ini and legacy.is_file() and initial_ini.samefile(legacy):
        previous.append(legacy)
    if (replace_asi or new_ini) and previous:
        backups.mkdir(parents=True, exist_ok=True)
        backup = Path(tempfile.mkdtemp(prefix="PirateHatHUD-", dir=backups))
        for path in previous:
            shutil.copy2(path, backup / path.name)
        print(f"Backup: {backup.resolve()}", flush=True)

    # Stage beside the destination so replacing a locked ASI leaves the old binary intact.
    with tempfile.TemporaryDirectory(prefix="PirateHatHUD-", dir=plugins) as staging:
        staged = Path(staging) / "plugin.tmp"
        if replace_asi:
            shutil.copyfile(bundle / ASI, staged)
            if hashlib.sha256(staged.read_bytes()).hexdigest() != expected_hash:
                raise OSError("Staged ASI does not match the package.")
        created_ini = False
        try:
            if new_ini:
                with ini.open("xb") as target:
                    created_ini = True
                    target.write(expected_ini)
            if replace_asi:
                os.replace(staged, asi)
        except OSError:
            if created_ini:
                ini.unlink()
            raise

    if (hashlib.sha256(asi.read_bytes()).hexdigest() != expected_hash
            or ini.read_bytes() != expected_ini):
        raise OSError("Installed files differ from expected contents. Inspect before retrying.")
    print(f"Verified {metadata['version']}  {asi}  SHA-256 {expected_hash}")
    print(f"INI {'created' if new_ini else 'preserved'}: {ini}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("bundle", "plugins", "backups"):
        parser.add_argument("--" + arg, required=True, type=Path)
    parser.add_argument("--initial-ini", type=Path)
    args = parser.parse_args()
    try:
        install(args.bundle, args.plugins, args.backups, args.initial_ini)
    except (OSError, ValueError, KeyError) as error:
        parser.exit(1, f"{error}\n")
