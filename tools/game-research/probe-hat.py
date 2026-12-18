"""Read-only, offline hypotheses for the Pirate King Hat. Never loads or runs the EXE."""

import argparse
import json
import mmap
import re
import struct
from pathlib import Path


# Each pair brackets one signed, RIP-relative displacement. Independent sites
# from Steam 4090. A match is a research candidate, never authority to write.
SITES = {
    "game_data": ("48 89 43 38 c6 43 40 00 48 89 1d",
                  "48 3b 9f 08 01 00 00 74 ?? 48 8d 8f 08 01 00 00"),
    "gimmick_info": ("0f b7 97 ?? ?? ?? ?? 48 8b 0d",
                     "e8 ?? ?? ?? ?? 48 8b 0d ?? ?? ?? ?? 48 85 c0 48 0f 45 c8 e8 ?? ?? ?? ?? 39 58 08"),
    "manager_vtable": ("48 8d 05",
                       "48 89 01 48 81 c1 c8 00 00 00 e8 ?? ?? ?? ?? 90 48 8d 8f a0 00 00 00 ff 41 0c"),
    "loader_vtable": ("4c 89 63 20 48 c7 43 28 00 00 00 00 48 8d 05",
                      "48 89 03 eb ?? 49 8b dc 48 8b 4f 38 48 3b d9"),
    "chart_vtable": ("48 8d 05", "48 89 01 48 8b b9 a0 00 00 00 bd 0e 02 00 00 48 85 ff"),
    "finder_vtable": ("c6 43 4e 02 48 8d 05",
                      "48 89 03 33 c0 48 89 43 60 48 89 43 68 48 89 43 70 89 43 78 88 43 7c"),
}
EXECUTE = 0x20000000
WRITE = 0x80000000
PAIR = re.compile(rb"\xff\x46\x08.{41}\x83\x6e\x08\x01", re.DOTALL)


def pattern(text):
  return b"".join(b"." if x == "??" else re.escape(bytes.fromhex(x)) for x in text.split())


# The finder constructor passes the address of a local command byte to the
# base initializer, then installs the finder vtable at the matched site.
FINDER_PREFIX = re.compile(
    pattern("48 89 4c 24 08 53 48 83 ec 20 48 8b d9 c6 44 24")
    + rb"(?P<local>.)(?P<command>.)" + pattern("48 8d 54 24") + rb"(?P=local)\xe8(?P<call>.{4})"
    + pattern("90 48 8d 05 ?? ?? ?? ?? 48 89 03 c6 43 58 01 c6 43 4e 01 "
              "48 8d 05 ?? ?? ?? ?? 48 89 03"), re.DOTALL)
DISPATCH = re.compile(
    pattern("80 fa") + rb"(?P<limit>.)" + pattern("0f 87 ?? ?? ?? ?? 0f b6 c2 48 8d 15")
    + rb"(?P<base>.{4})" + pattern("8b 84 82") + rb"(?P<table>.{4})"
    + pattern("48 03 c2 ff e0"), re.DOTALL)
CREATE = re.compile(pattern("48 85 f6 74 0d 48 8b ce e8") + rb"(?P<call>.{4})"
                    + pattern("48 8b f0 eb 03 48 8b f7 e9 ?? ?? ?? ??"), re.DOTALL)


def relative(start, match, field):
  return start + match.end(field) - match.start() + struct.unpack("<i", match[field])[0]


def stores_command(code):
  # The initializer saves RDX (argument) in R15 and RCX (this) in RSI.
  # Require the known byte transfer to the field read by the observer.
  save = bytes.fromhex("4c 8b fa 48 8b f1")
  transfer = bytes.fromhex("41 0f b6 07 88 46 4c c7 46 4d ff 00 00 00")
  return (code.count(save) == code.count(transfer) == 1
          and save in code[:64] and transfer in code[-64:]
          and code.index(save) < code.index(transfer))


def saved_slot(code, enter):
  # RAX = entry RSP. The function homes R8 at [RAX+disp8] before setting
  # RBP = RAX + disp32. Require the exact known register saves and two reloads.
  prologue = bytes.fromhex("48 8b c4 48 89 58 10 4c 89 40")
  saves = bytes.fromhex("48 89 48 08 55 56 57 41 54 41 55 41 56 41 57 48 8d a8")
  if len(code) < 33 or not code.startswith(prologue) or code[11:29] != saves:
    return None
  home = struct.unpack_from("<b", code, 10)[0]
  frame = struct.unpack_from("<i", code, 29)[0]
  slot = home - frame
  if home != 0x18 or not 0 < slot < 0x1000 or slot % 8:
    return None
  reload_rbx = b"\x48\x8b\x9d" + struct.pack("<i", slot)
  if reload_rbx in code[33:enter] and reload_rbx in code[enter + 48:]:
    return slot
  return None


class Image:
  def __init__(self, data):
    self.data = data
    pe, = struct.unpack_from("<I", data, 60)
    magic, machine, count, size = struct.unpack_from("<4sHH12xH", data, pe)
    opt = pe + 24
    if (data[:2] != b"MZ" or magic != b"PE\0\0" or machine != 0x8664 or not 1 <= count <= 96
        or size < 144 or data[opt:opt+2] != b"\x0b\x02"):
      raise ValueError("Expected an AMD64 PE32+ executable")
    self.base, = struct.unpack_from("<Q", data, opt + 24)
    self.exceptions = struct.unpack_from("<II", data, opt + 136)
    self.sections = []
    for i in range(count):
      span, rva, raw_size, start, flags = struct.unpack_from(
          "<IIII12xI", data, opt + size + 40 * i + 8)
      if start + raw_size > len(data):
        raise ValueError("Truncated section")
      self.sections.append((rva, span, start, min(raw_size, span), flags))

  def locate(self, rva, length, *, virtual=False):
    sections = [(start + rva - base, flags) for base, span, start, size, flags in self.sections
                if base <= rva and rva + length <= base + (span if virtual else size)]
    return sections[0] if len(sections) == 1 else (None, 0)

  def matches(self, regex):
    for base, _, start, size, flags in self.sections:
      if flags & EXECUTE:
        # Count overlapping sites too. A second hit invalidates uniqueness.
        pos = start
        while match := regex.search(self.data, pos, start + size):
          yield base + match.start() - start, match
          pos = match.start() + 1

  def unique(self, regex):
    hits = self.matches(regex)
    first = next(hits, None)
    return first if first is not None and next(hits, None) is None else None

  def function(self, site, length=1):
    rva, size = self.exceptions
    offset, _ = self.locate(rva, size)
    if offset is None or size % 12:
      return None
    function = None
    for pos in range(offset, offset + size, 12):
      begin, end = struct.unpack_from("<II", self.data, pos)
      if begin <= site < end:
        if function is not None or site + length > end:
          return None
        function = begin, end
    if function is None:
      return None
    begin, end = function
    offset, flags = self.locate(begin, end - begin)
    if not flags & EXECUTE or end - begin > 65536:
      return None
    return begin, self.data[offset:offset + end - begin]

  def slot(self, enter):
    function = self.function(enter, 48)
    if function is None:
      return None
    begin, code = function
    return saved_slot(code, enter - begin)

  def factory_command(self, constructor):
    dispatch = self.unique(DISPATCH)
    if not dispatch:
      return None
    site, match = dispatch
    function = self.function(site, len(match[0]))
    if not function or relative(site, match, "base") != 0:
      return None
    begin, code = function
    table, = struct.unpack("<i", match["table"])
    count = match["limit"][0] + 1
    first = site + len(match[0])
    if table < first or table + 4 * count > begin + len(code):
      return None
    entries = struct.unpack_from(f"<{count}I", code, table - begin)
    if len(set(entries)) != count or min(entries) < first or max(entries) >= table:
      return None
    # Case blocks are not in command order. Reject aliases and multiple
    # cases calling the same constructor, even if one has the expected byte.
    cases = sorted(entries)
    results = []
    for start, end in zip(cases, cases[1:] + [table]):
      for call in CREATE.finditer(code, start - begin, end - begin):
        if relative(begin + call.start(), call, "call") == constructor:
          results.append(entries.index(start))
    return results[0] if len(results) == 1 else None

  def command(self, finder):
    site_size = 4 + sum(len(part.split()) for part in SITES["finder_vtable"])
    function = self.function(finder, site_size) if finder is not None else None
    if not function:
      return None
    constructor, code = function
    prefix = FINDER_PREFIX.fullmatch(code, 0, finder - constructor)
    if not prefix:
      return None
    target = relative(constructor, prefix, "call")
    initializer = self.function(target)
    if not initializer or initializer[0] != target or not stores_command(initializer[1]):
      return None
    command = prefix["command"][0]
    return command if self.factory_command(constructor) == command else None

  def plausible(self, rva, vtable):
    pos, flags = self.locate(rva, 8, virtual=not vtable)
    if pos is None or rva % 8 or flags & EXECUTE:
      return False
    if not vtable:
      return bool(flags & WRITE)
    entry, = struct.unpack_from("<Q", self.data, pos)
    return not flags & WRITE and bool(self.locate(entry - self.base, 1)[1] & EXECUTE)

  def reference(self, site):
    left, right = SITES[site]
    regex = re.compile(pattern(left) + b"(.{4})" + pattern(right), re.DOTALL)
    first = self.unique(regex)
    if first is None:
      return None, None
    start, match = first
    target = relative(start, match, 1)
    if not self.plausible(target, site.endswith("_vtable")):
      return None, None
    return start, target

  def report(self):
    pair = self.unique(PAIR)
    slot = self.slot(pair[0]) if pair else None
    sites = {name: self.reference(name) for name in SITES}
    targets = {name: target for name, (_, target) in sites.items()}
    finder, vtable = sites["finder_vtable"]
    command = self.command(finder) if list(targets.values()).count(vtable) == 1 else None
    return {
        "pair": hex(pair[0]) if pair else None,
        "saved_slot": hex(slot) if slot else None,
        "finder_command": hex(command) if command is not None else None,
        "range_candidates": {k: hex(v) if v else None for k, v in targets.items()},
        "six_distinct_targets": None not in targets.values() and len(set(targets.values())) == 6,
    }


def main():
  parser = argparse.ArgumentParser(description=__doc__)
  parser.add_argument("exe", type=Path)
  args = parser.parse_args()
  try:
    with args.exe.open("rb") as file, mmap.mmap(file.fileno(), 0, access=mmap.ACCESS_READ) as data:
      report = Image(data).report()
  except (OSError, ValueError, struct.error) as error:
    parser.error(str(error))
  print(json.dumps(report, indent=2))
  complete = report["saved_slot"] and report["finder_command"] and report["six_distinct_targets"]
  return 0 if complete else 1


if __name__ == "__main__":
  raise SystemExit(main())
