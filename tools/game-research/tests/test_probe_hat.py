import importlib.util
import struct
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "probe-hat.py"
SPEC = importlib.util.spec_from_file_location("probe_hat", SCRIPT)
probe = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(probe)


def fixture(slot=0x200):
  # Three sections. The two roots live in zero-filled data past the raw bytes.
  data = bytearray(0x1400)
  data[:2] = b"MZ"
  struct.pack_into("<I", data, 60, 0x80)
  struct.pack_into("<4sHH12xH", data, 0x80, b"PE\0\0", 0x8664, 3, 240)
  struct.pack_into("<H", data, 0x98, 0x20b)
  struct.pack_into("<Q", data, 0x98 + 24, 0x140000000)
  struct.pack_into("<II", data, 0x98 + 136, 0x2000, 12)
  for i, (start, size, flags) in enumerate([(0x400, 0x800, probe.EXECUTE),
                                            (0xc00, 0x800, 0), (0, 0, probe.WRITE)]):
    struct.pack_into("<IIII12xI", data, 0x190 + 40*i, 0x800, 0x1000*(i+1), size, start, flags)
  struct.pack_into("<III", data, 0xc00, 0x1000, 0x1100, 0)
  prologue = bytes.fromhex("48 8b c4 48 89 58 10 4c 89 40 18 48 89 48 08 55 56 57 "
                           "41 54 41 55 41 56 41 57 48 8d a8")
  data[0x400:0x421] = prologue + struct.pack("<i", 0x18 - slot)
  reload_rbx = b"\x48\x8b\x9d" + struct.pack("<i", slot)
  data[0x430:0x437] = data[0x4c0:0x4c7] = reload_rbx
  data[0x440:0x443] = bytes.fromhex("ff 46 08")
  data[0x46c:0x470] = bytes.fromhex("83 6e 08 01")
  for i, site in enumerate(probe.SITES):
    target = 0x2200 + i*8 if site.endswith("_vtable") else 0x3000 + i*8
    add_site(data, site, 0x500 + i*0x60, target)
    if site.endswith("_vtable"):
      struct.pack_into("<Q", data, target - 0x2000 + 0xc00, 0x140001030)
  return data


def add_site(data, site, start, target):
  left, right = [bytes.fromhex(x.replace("??", "0a")) for x in probe.SITES[site]]
  delta = target - (start - 0x400 + 0x1000 + len(left) + 4)
  block = left + struct.pack("<i", delta) + right
  data[start:start+len(block)] = block


class HatProbeTests(unittest.TestCase):
  def test_infers_slot_without_build_id(self):
    for slot in (0x1f0, 0x200):
      data = fixture(slot)
      struct.pack_into("<I", data, 0x88, 123)
      result = probe.Image(data).report()
      self.assertEqual(result["saved_slot"], hex(slot))
      self.assertTrue(result["six_distinct_targets"])
      self.assertEqual(result["range_candidates"]["gimmick_info"], "0x3008")

  def test_requires_both_reloads_and_a_single_function(self):
    for pos in (0x430, 0x4c0, 0x400, 0x440):
      data = fixture()
      data[pos] = 0
      self.assertIsNone(probe.Image(data).report()["saved_slot"])
    data = fixture()
    struct.pack_into("<I", data, 0x98 + 140, 24)
    data[0xc0c:0xc18] = data[0xc00:0xc0c]
    self.assertIsNone(probe.Image(data).report()["saved_slot"])

  def test_duplicate_pair_does_not_affect_radius(self):
    data = fixture()
    data[0x840:0x870] = data[0x440:0x470]
    result = probe.Image(data).report()
    self.assertIsNone(result["saved_slot"])
    self.assertTrue(result["six_distinct_targets"])

  def test_duplicate_site_or_alias_is_inconclusive(self):
    data = fixture()
    add_site(data, "game_data", 0x800, 0x3000)
    self.assertIsNone(probe.Image(data).candidate("game_data"))
    data = fixture()
    add_site(data, "game_data", 0x500, 0x3008)
    self.assertFalse(probe.Image(data).report()["six_distinct_targets"])

  def test_rejects_bad_targets_and_non_code_tables(self):
    for target in (0x2000, 0x3001, 0x3800):
      data = fixture()
      add_site(data, "game_data", 0x500, target)
      self.assertIsNone(probe.Image(data).candidate("game_data"))
    data = fixture()
    struct.pack_into("<Q", data, 0xe10, 0x140003000)
    self.assertIsNone(probe.Image(data).candidate("manager_vtable"))

  def test_rejects_truncated_file(self):
    with self.assertRaises(ValueError):
      probe.Image(fixture()[:-1])


if __name__ == "__main__":
  unittest.main()
