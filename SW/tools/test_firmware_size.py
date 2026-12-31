"""Small, independent fixtures. No device, network or PlatformIO installation needed."""
import hashlib
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import firmware_size as fs


def partition(subtype, start, size):
    return fs.ENTRY.pack(0x50aa, 0, subtype, start, size, b"app", 0)


def table(first=1310720, second=1310720):
    data = partition(0x10, 65536, first) + partition(0x11, 0x150000, second)
    checksum = hashlib.md5(data, usedforsecurity=False).digest()
    return data + b"\xeb\xeb" + b"\xff"*14 + checksum + b"\xff"*32


DUMP = """Sections:
0 .flash.text    00000100 400d0000 400d0000 0000 2**0
1 .flash.rodata  00000020 3f400000 3f400000 0000 2**0
2 .iram0.text    00000020 40080000 40080000 0000 2**0
3 .iram0.vectors 00000010 40080100 40080100 0000 2**0
4 .dram0.data    00000020 3ffb1000 3ffb1000 0000 2**0
5 .dram0.bss     00000080 3ffb2000 3ffb2000 0000 2**0
6 .noinit        00000000 3ffb3000 3ffb3000 0000 2**0
7 .debug_info    00001000 00000000 00000000 0000 2**0
SYMBOL TABLE:
400d0000 g     F .flash.text 00000016 protect()
400d0000  w    F .flash.text 00000016 alias()
400d0040 g     F .flash.text 00000040 C:/private/symbol
3ffb2000 l     O .dram0.bss 00000020 storage
00000000 l     O .debug_info 00000100 debug
"""
MAP = r"""Discarded input sections
 .text   0x400d0000 0x44 dropped.o
Linker script and memory map
.flash.text 0x400d0000 0x100
 .text   0x400d0000 0x16 C:\private\lib.a(control.cpp.o)
 .text   0x400d0000 0x16 alias.o
 .literal.name
         0x400d0016 0x04 C:\private\lib.a(control.cpp.o)
.dram0.bss 0x3ffb2000 0x80
 .bss   0x3ffb2000 0x20 /private/ram.o
.debug_info 0x00000000 0x1000
 .debug 0x00000000 0x100 debug.o
"""


class SizeReport(unittest.TestCase):
    def measure(self, size, slots=None, profile="watercontroller", missing=None):
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp) / profile
            folder.mkdir()
            for name, data in {"firmware.bin": b"x"*size, "partitions.bin": slots or table(),
                               "firmware.map": MAP.encode(), "firmware.elf": b"fixture"}.items():
                if name != missing:
                    (folder / name).write_bytes(data)
            with patch.object(fs, "run", return_value=DUMP):
                return fs.measure(profile, Path(temp), "objdump")

    def test_baselines(self):
        for profile, size, free, gap in [("watercontroller", 1206736, 103984, 0),
                                         ("network_check", 1269280, 41440, 24096)]:
            with self.subTest(profile=profile):
                data = self.measure(size, profile=profile)
                self.assertEqual((data["free_bytes"], data["target_gap"], data["image_delta"]),
                                 (free, gap, 0))

    def test_web_budget(self):
        stats = fs.ENTRY.pack(0x50aa, 1, 0x82, 0x290000, 0x160000, b"spiffs", 0)
        layout = table()[:64] + stats + b"\xff"*32
        data = self.measure(1201616, layout)
        self.assertEqual(data["growth_budget_bytes"], 43568)
        self.assertEqual(data["stats_partition_bytes"], 1441792)
        self.assertIn("1,441,792", fs.summary({"profiles": {"watercontroller": data}}))
        full = self.measure(1310720)
        self.assertEqual(full["growth_budget_bytes"], 0)
        self.assertIsNone(full["stats_partition_bytes"])

    def test_sections_and_rankings(self):
        data = self.measure(4096)
        self.assertEqual(data["flash"]["bytes"], 368)
        self.assertEqual(data["ram"]["bytes"], 160)
        self.assertEqual(data["flash"]["objects"], [{"name": "lib.a(control.cpp.o)", "bytes": 26}])
        self.assertEqual(data["flash"]["symbols"], [{"name": "protect()", "bytes": 22}])
        self.assertEqual(data["ram"]["objects"], [{"name": "ram.o", "bytes": 32}])
        self.assertNotRegex(json.dumps(data), "private|dropped|alias|debug")

    def test_missing_artifact(self):
        for name in ("firmware.bin", "partitions.bin", "firmware.elf", "firmware.map"):
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, name):
                self.measure(10, missing=name)

    def test_unequal_slots_and_exact_fit(self):
        for sizes in [(65536, 131072), (131072, 65536)]:
            self.assertEqual(self.measure(65536, table(*sizes))["free_bytes"], 0)
            with self.assertRaisesRegex(ValueError, "exceeds"):
                self.measure(65537, table(*sizes))

    def test_corrupt_layouts(self):
        first = partition(0x10, 65536, 65536)
        for invalid in (first, first + first, table()[:-1], table()[1:] + b"x",
                        first + partition(0x11, 65536, 65536), table(second=0),
                        table()[:90] + b"bad!!!" + b"\xff"*32):
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                fs.partition_sizes(invalid)

    def test_missing_linker_data(self):
        with self.assertRaisesRegex(ValueError, "symbols"):
            fs.analyze("", MAP.splitlines())
        with self.assertRaisesRegex(ValueError, "retained"):
            fs.analyze(DUMP, ["Discarded input sections"])


if __name__ == "__main__":
    unittest.main()
