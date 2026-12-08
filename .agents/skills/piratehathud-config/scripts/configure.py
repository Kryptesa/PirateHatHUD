"""Edit selected settings next to the installed PirateHatHUD ASI, preserving other INI text."""

import argparse
import codecs
import ctypes
import os
from pathlib import Path
import re
import tempfile


def decode_ini(data):
    if data.startswith((codecs.BOM_UTF16_LE, codecs.BOM_UTF16_BE)):
        encoding = "utf-16-le" if data.startswith(codecs.BOM_UTF16_LE) else "utf-16-be"
        return data[:2], data[2:].decode(encoding), encoding
    if data.startswith(codecs.BOM_UTF8):
        return codecs.BOM_UTF8, data[3:].decode("utf-8"), "utf-8"
    if b"\0" in data:
        raise ValueError("Unrecognized INI encoding.")
    # All setting names and values are ASCII. Round-trip any unmarked comment bytes verbatim.
    return b"", data.decode("latin-1"), "latin-1"


def edit_setting(text, section, key, value):
    eol = re.search(r"\r\n|\n|\r", text)
    newline = eol.group() if eol else "\r\n"
    lines = re.findall(r"[^\r\n]*(?:\r\n|\n|\r)|[^\r\n]+$", text)
    headers = []
    for index, line in enumerate(lines):
        match = re.match(r"[ \t]*\[([^\]]+)\]", line)
        if match:
            headers.append((index, match[1].strip(" \t").casefold()))
    starts = [index for index, name in headers if name == section]
    if len(starts) > 1:
        raise ValueError(f"Ambiguous section [{section}].")
    if not starts:
        prefix = newline if text and not text.endswith(("\r", "\n")) else ""
        return text + prefix + f"[{section}]{newline}{key}={value}{newline}", None
    end = next((index for index, _ in headers if index > starts[0]), len(lines))
    pattern = re.compile(rf"([ \t]*{re.escape(key)}[ \t]*=[ \t]*)(.*?)([ \t]*)([\r\n]*)", re.I)
    matches = []
    for index in range(starts[0] + 1, end):
        match = pattern.fullmatch(lines[index])
        if match:
            matches.append((index, match))
    if len(matches) > 1:
        raise ValueError(f"Ambiguous setting {section}.{key}.")
    if matches:
        index, match = matches[0]
        old = match[2]
        # Windows profile APIs read inline comments as part of the value. Preserve as a comment line.
        comment = re.search(r"[ \t]+([;#].*)", old)
        prefix = comment[1] + newline if comment else ""
        lines[index] = prefix + match[1] + value + match[3] + match[4]
        return "".join(lines), old
    if not lines[end - 1].endswith(("\r", "\n")):
        lines[end - 1] += newline
    lines.insert(end, f"{key}={value}{newline}")
    return "".join(lines), None


def verify_values(path, expected):
    # Read through the same Win32 profile API as the mod, including empty hotkeys.
    read_value = ctypes.windll.kernel32.GetPrivateProfileStringW
    for (section, key), value in expected.items():
        buffer = ctypes.create_unicode_buffer(len(value) + 3)
        read_value(section, key, "\x01", buffer, len(buffer), str(path))
        if buffer.value != value:
            raise ValueError(f"Windows reads {section}.{key} as {buffer.value!r}, expected {value!r}.")


def configure(plugins, settings, legacy):
    plugins = plugins.resolve(strict=True)
    if not any((plugins / name).is_file() for name in ("PirateHatHUD.asi", "PirateHatHUD.asi.disabled")):
        raise ValueError(f"Installed PirateHatHUD plugin missing from {plugins}")
    path = plugins / "PirateHatHUD.ini"
    if not path.exists() and (plugins / "config.ini").exists():
        if not legacy:
            raise ValueError("Verify the legacy config.ini belongs to PirateHatHUD, then use --legacy.")
        path = plugins / "config.ini"
    if path.is_symlink():
        raise ValueError(f"Inspect the linked configuration before editing: {path}")
    original = path.read_bytes() if path.exists() else None
    bom, text, encoding = decode_ini(original or b"")
    changes = []
    expected = {}
    for setting in settings:
        match = re.fullmatch(r"([a-zA-Z0-9_]+)\.([a-zA-Z0-9_]+)=([\x20-\x7e]*)", setting)
        if not match:
            raise ValueError(f"Expected section.key=value: {setting!r}")
        section, key, value = match.groups()
        section, key = section.lower(), key.lower()
        if (section, key) in expected:
            raise ValueError(f"Repeated argument: {section}.{key}")
        expected[section, key] = value
        text, old = edit_setting(text, section, key, value)
        changes.append(f"{section}.{key}: {old!r} -> {value!r}")
    result = bom + text.encode(encoding)
    if original != result:
        with tempfile.TemporaryDirectory(prefix="PirateHatHUD-", dir=plugins) as staging:
            candidate = Path(staging) / "settings.ini"
            candidate.write_bytes(result)
            verify_values(candidate, expected)
            if (path.read_bytes() if path.exists() else None) != original:
                raise ValueError(f"Concurrent edit detected: {path}")
            if original is not None:
                with tempfile.NamedTemporaryFile(prefix=path.name + ".", suffix=".bak", dir=plugins,
                                                 delete=False) as backup:
                    backup.write(original)
                print(f"Backup: {backup.name}", flush=True)
                os.replace(candidate, path)
            else:
                # Windows rename fails if another writer created the destination.
                candidate.rename(path)
    if path.read_bytes() != result:
        raise OSError("INI verification failed. Inspect the current file before retrying.")
    verify_values(path, expected)
    print(f"Verified {path}")
    print(*changes, sep="\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--plugins", type=Path, required=True)
    parser.add_argument("--legacy", action="store_true")
    parser.add_argument("--set", dest="settings", nargs="+", required=True)
    args = parser.parse_args()
    try:
        configure(args.plugins, args.settings, args.legacy)
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")
