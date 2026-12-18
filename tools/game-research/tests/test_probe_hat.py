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


def command_fixture(command=0xbf):
  data = fixture()
  # Synthetic finder, base initializer and dispatch function. RVAs in the
  # executable section equal file offsets + 0xc00.
  struct.pack_into("<I", data, 0x98 + 140, 48)
  for i, (start, end) in enumerate([(0x6a7, 0x710), (0x710, 0x790), (0x790, 0xc00)]):
    struct.pack_into("<III", data, 0xc0c + 12*i, start + 0xc00, end + 0xc00, 0)
  prefix = bytes.fromhex("48 89 4c 24 08 53 48 83 ec 20 48 8b d9 c6 44 24 38")
  prefix += bytes([command]) + bytes.fromhex("48 8d 54 24 38 e8")
  prefix += struct.pack("<i", 0x710 - (0x6a7 + len(prefix) + 4))
  prefix += bytes.fromhex("90 48 8d 05 00 00 00 00 48 89 03 c6 43 58 01 c6 43 4e 01 "
                          "48 8d 05 00 00 00 00 48 89 03")
  data[0x6a7:0x6e0] = prefix
  data[0x710:0x716] = bytes.fromhex("4c 8b fa 48 8b f1")
  data[0x760:0x76e] = bytes.fromhex("41 0f b6 07 88 46 4c c7 46 4d ff 00 00 00")
  dispatch = bytes.fromhex("80 fa c3 0f 87 00 00 00 00 0f b6 c2 48 8d 15")
  dispatch += struct.pack("<i", -(0x1390 + 19)) + bytes.fromhex("8b 84 82")
  dispatch += struct.pack("<I", 0x14b0) + bytes.fromhex("48 03 c2 ff e0")
  data[0x790:0x790+len(dispatch)] = dispatch
  create = bytes.fromhex("48 85 f6 74 0d 48 8b ce e8")
  create += struct.pack("<i", 0x6a7 - (0x7b0 + 13))
  create += bytes.fromhex("48 8b f0 eb 03 48 8b f7 e9 00 00 00 00")
  data[0x7b0:0x7b0 + len(create)] = create
  entries = list(range(0x13ec, 0x14b0))
  entries[command] = 0x13b0
  struct.pack_into("<196I", data, 0x8b0, *entries)
  return data


class HatProbeTests(unittest.TestCase):
  def test_command_follows_constructor_and_unsorted_table(self):
    for command in (0, 0x42, 0xbf, 0xc0, 0xc1):
      with self.subTest(command=command):
        data = command_fixture(command)
        struct.pack_into("<I", data, 0x88, 123)
        self.assertEqual(probe.Image(data).report()["finder_command"], hex(command))

  def test_command_is_independent_of_radius_roots(self):
    data = command_fixture()
    data[0x500] = data[0x560] = 0
    result = probe.Image(data).report()
    self.assertFalse(result["six_distinct_targets"])
    self.assertEqual(result["finder_command"], "0xbf")

  def test_command_requires_matching_constructor_initializer_and_dispatch(self):
    for pos in (0x6a7+17, 0x6a7+22, 0x6a7+24, 0x710, 0x766, 0x790+15, 0x790+22, 0x7b0+9):
      with self.subTest(pos=hex(pos)):
        data = command_fixture()
        data[pos] ^= 1
        self.assertIsNone(probe.Image(data).report()["finder_command"])

  def test_ambiguous_dispatch_or_finder_is_inconclusive(self):
    data = command_fixture()
    struct.pack_into("<I", data, 0x8b0, 0x13b0)
    self.assertIsNone(probe.Image(data).report()["finder_command"])
    data = command_fixture()
    data[0x810:0x82f] = data[0x790:0x7af]
    self.assertIsNone(probe.Image(data).report()["finder_command"])
    data = command_fixture()
    add_site(data, "finder_vtable", 0x810, 0x2228)
    self.assertIsNone(probe.Image(data).report()["finder_command"])
    data = command_fixture()
    add_site(data, "finder_vtable", 0x6e0, 0x2210)
    self.assertIsNone(probe.Image(data).report()["finder_command"])

  def test_two_commands_calling_same_constructor_are_inconclusive(self):
    data = command_fixture()
    data[0x7d0:0x7d0 + 25] = data[0x7b0:0x7b0 + 25]
    struct.pack_into("<i", data, 0x7d0 + 9, 0x6a7 - (0x7d0 + 13))
    struct.pack_into("<I", data, 0x8b0, 0x13d0)
    self.assertTrue(probe.Image(data).report()["six_distinct_targets"])
    self.assertIsNone(probe.Image(data).report()["finder_command"])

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
    self.assertIsNone(probe.Image(data).report()["range_candidates"]["game_data"])
    data = fixture()
    add_site(data, "game_data", 0x500, 0x3008)
    self.assertFalse(probe.Image(data).report()["six_distinct_targets"])

  def test_rejects_bad_targets_and_non_code_tables(self):
    for target in (0x2000, 0x3001, 0x3800):
      data = fixture()
      add_site(data, "game_data", 0x500, target)
      self.assertIsNone(probe.Image(data).report()["range_candidates"]["game_data"])
    data = fixture()
    struct.pack_into("<Q", data, 0xe10, 0x140003000)
    self.assertIsNone(probe.Image(data).report()["range_candidates"]["manager_vtable"])

  def test_rejects_truncated_file(self):
    with self.assertRaises(ValueError):
      probe.Image(fixture()[:-1])


if __name__ == "__main__":
  unittest.main()
