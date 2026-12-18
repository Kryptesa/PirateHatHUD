"""Verify the ZIP attached to a PirateHatHUD draft release. Run from the repository root."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import zipfile


REPOSITORY = "Kryptesa/PirateHatHUD"
TEXT_FILES = {
    "PirateHatHUD.ini": "config.ini",
    "LICENSE": "LICENSE",
    "THIRD_PARTY_NOTICES.md": "THIRD_PARTY_NOTICES.md",
}
DEPENDENCY_LICENSES = {"LICENSE-SafetyHook.txt", "LICENSE-DearImGui.txt", "LICENSE-Zydis.txt"}


def tagged_file(commit, path):
    return subprocess.check_output(["git", "show", f"{commit}:{path}"])


def workflow_digest(run_id, tag, commit, filename):
    run = json.loads(subprocess.check_output(
        ["gh", "api", f"repos/{REPOSITORY}/actions/runs/{run_id}"]
    ))
    if (run["path"] != ".github/workflows/prepare-release.yml" or run["head_branch"] != "main"
            or run["event"] != "workflow_dispatch" or run["conclusion"] != "success"):
        raise ValueError(f"Run {run_id} is not a successful Prepare release dispatch from main.")
    log = subprocess.check_output(["gh", "run", "view", str(run_id), "--repo", REPOSITORY, "--log"])
    marker = f"Prepared release ZIP {tag} {commit} {filename} ".encode("ascii")
    hashes = set(re.findall(re.escape(marker) + rb"(sha256:[0-9a-f]{64})(?=\s|$)", log))
    if len(hashes) != 1:
        raise ValueError(f"Cannot identify the ZIP digest for {tag} at {commit} in run {run_id}.")
    return hashes.pop().decode("ascii")


def read_draft(tag, filename, notes):
    fields = "id,url,name,tagName,isDraft,isPrerelease,body,assets"
    result = subprocess.check_output(
        ["gh", "release", "view", tag, "--repo", REPOSITORY, "--json", fields]
    )
    release = json.loads(result)
    if not release["isDraft"]:
        raise ValueError(f"Release is already public: {release['url']}")
    if (release["isPrerelease"] or release["tagName"] != tag
            or release["name"] != f"Pirate Hat HUD {tag[1:]}"):
        raise ValueError("Unexpected draft title, tag, or prerelease flag.")
    if release["body"].replace("\r\n", "\n").rstrip("\n") != notes:
        raise ValueError("Draft notes differ from the tagged release_notes.md.")
    assets = release["assets"]
    if len(assets) != 1 or assets[0]["name"] != filename or assets[0]["state"] != "uploaded":
        raise ValueError(f"Expected one uploaded asset named {filename}.")
    asset = assets[0]
    if not re.fullmatch(r"sha256:[0-9a-f]{64}", asset.get("digest") or ""):
        raise ValueError("GitHub did not supply a SHA-256 digest for the uploaded asset.")
    return release["id"], release["url"], asset["id"], asset["size"], asset["digest"]


def verify_zip(path, commit, version, size, digest):
    if path.stat().st_size != size or "sha256:" + hashlib.sha256(path.read_bytes()).hexdigest() != digest:
        raise ValueError("Downloaded ZIP differs from the GitHub asset.")
    prefix = "PirateHatHUD/"
    licenses = DEPENDENCY_LICENSES.copy()
    if b"LICENSE-RmlUi.txt" in tagged_file(commit, "CMakeLists.txt"):
        licenses.update({"LICENSE-RmlUi.txt", "LICENSE-FreeType.txt"})
    expected = set(TEXT_FILES) | licenses | {"PirateHatHUD.asi", "modinfo.json"}
    with zipfile.ZipFile(path) as archive:
        members = [entry.filename for entry in archive.infolist() if entry.filename != prefix]
        if sorted(members) != sorted(prefix + name for name in expected):
            raise ValueError("Unexpected ZIP layout, missing file, or duplicate entry.")
        if archive.testzip() is not None:
            raise ValueError("ZIP CRC check failed.")
        metadata = json.loads(archive.read(prefix + "modinfo.json"))
        if metadata["name"] != "Pirate Hat HUD" or metadata["version"] != version:
            raise ValueError("modinfo.json does not identify the requested mod version.")
        for name, source in TEXT_FILES.items():
            contents = archive.read(prefix + name).replace(b"\r\n", b"\n")
            if contents != tagged_file(commit, source).replace(b"\r\n", b"\n"):
                raise ValueError(f"{name} differs from the tagged {source}.")
        for name in licenses:
            if not archive.read(prefix + name).strip():
                raise ValueError(f"Empty dependency license: {name}")
        asi = archive.read(prefix + "PirateHatHUD.asi")

    if not asi.startswith(b"MZ") or len(asi) < 64:
        raise ValueError("The ASI is missing its Windows executable header.")
    pe = struct.unpack_from("<I", asi, 0x3C)[0]
    if len(asi) < pe + 26 or asi[pe:pe + 4] != b"PE\0\0":
        raise ValueError("The ASI has an invalid PE header.")
    machine = struct.unpack_from("<H", asi, pe + 4)[0]
    flags, magic = struct.unpack_from("<HH", asi, pe + 22)
    if machine != 0x8664 or not flags & 0x2000 or magic != 0x20B:
        raise ValueError("Expected a Windows x64 DLL.")
    if version.encode("ascii") + b"\0" not in asi:
        raise ValueError("The ASI is missing the release version string.")
    for resource in ("assets/icon.png", "assets/treasure.wav"):
        if tagged_file(commit, resource) not in asi:
            raise ValueError(f"The ASI is missing the tagged resource {resource}.")


def verify_draft(tag, run_id):
    if not re.fullmatch(r"v[0-9]+\.[0-9]+\.[0-9]+", tag):
        raise ValueError("Expected a version tag in the form vX.Y.Z.")
    commit = subprocess.check_output(
        ["git", "rev-parse", "--verify", f"refs/tags/{tag}^{{commit}}"], text=True
    ).strip()
    notes = tagged_file(commit, "release_notes.md").decode("utf-8").replace("\r\n", "\n").rstrip("\n")
    filename = f"PirateHatHUD-{tag[1:]}.zip"
    draft = read_draft(tag, filename, notes)
    _, url, _, size, digest = draft
    if workflow_digest(run_id, tag, commit, filename) != digest:
        raise ValueError("Draft asset digest differs from the ZIP built by Prepare release.")
    with tempfile.TemporaryDirectory(prefix="PirateHatHUD-draft-") as directory:
        subprocess.run(
            ["gh", "release", "download", tag, "--repo", REPOSITORY, "--pattern", filename,
             "--dir", directory],
            check=True,
        )
        verify_zip(Path(directory) / filename, commit, tag[1:], size, digest)
    if read_draft(tag, filename, notes) != draft:
        raise ValueError("The draft or its asset changed during verification.")
    print(f"Verified draft: {url}\nhttps://github.com/{REPOSITORY}/actions/runs/{run_id}")
    print(f"{tag} at {commit}\n{filename} ({size} bytes)\n{digest}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tag", help="Release tag, e.g. v1.2.10")
    parser.add_argument("run_id", type=int, help="Prepare release workflow run ID")
    args = parser.parse_args()
    try:
        verify_draft(args.tag, args.run_id)
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError, zipfile.BadZipFile) as error:
        parser.exit(1, f"{error}\n")
