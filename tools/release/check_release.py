"""Validate a release tag against the versioned files and commit subject."""
import argparse
from pathlib import Path
import re


VERSION = r"(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)"


def validate_nexus_changelog(text: str, version: str) -> None:
  if not text.startswith(version + "\n"):
    raise ValueError(f"nexus_changelog.txt must start with version {version}")
  seen = set()
  for block in text.removesuffix("\n").split("\n\n"):
    header, _, changes = block.partition("\n")
    if not re.fullmatch(VERSION, header) or not changes:
      raise ValueError("nexus_changelog.txt needs a version and changes in each block")
    if header in seen:
      raise ValueError(f"nexus_changelog.txt repeats version {header}")
    seen.add(header)
    for line in changes.splitlines():
      if re.fullmatch(VERSION, line) or re.match(r"\s|[-*+•] |\[\*\]|\d+[.)] ", line):
        raise ValueError(f"nexus_changelog.txt expects one unbulleted change per line in {header}")


def validate(root: Path, tag: str, subject: str) -> str:
  if not re.fullmatch("v" + VERSION, tag):
    raise ValueError("Tag must be vX.Y.Z without leading zeros")
  version = tag[1:]
  if subject != f"Release {version}":
    raise ValueError(f"Release commit subject must be exactly: Release {version}")
  expectations = {
    "CMakeLists.txt": rf"project\(PirateHatHUD\s+VERSION\s+{re.escape(version)}\s",
    "README.md": rf"\*\*Current version: {re.escape(version)}\*\*",
    "CHANGELOG.md": rf"^## {re.escape(version)}(?:\s|$)",
    "release_notes.md": rf"\A# Pirate Hat HUD {re.escape(version)}\s*(?:\n|$)",
  }
  for name, pattern in expectations.items():
    if not re.search(pattern, (root / name).read_text(encoding="utf-8"), re.MULTILINE):
      raise ValueError(f"{name} does not declare release version {version}")
  validate_nexus_changelog((root / "nexus_changelog.txt").read_text(encoding="utf-8"), version)
  return version


if __name__ == "__main__":
  parser = argparse.ArgumentParser(description=__doc__)
  parser.add_argument("--tag", required=True)
  parser.add_argument("--subject", required=True)
  parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
  args = parser.parse_args()
  try:
    print(f"Release metadata valid: {validate(args.root, args.tag, args.subject)}")
  except (ValueError, OSError) as error:
    parser.exit(1, f"{error}\n")
