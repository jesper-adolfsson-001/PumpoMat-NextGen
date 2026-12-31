"""Exercise both actual ESP32 build outputs without accessing a board."""
import hashlib
import unittest

import firmware_size as fs
from web_bundle import MAX_BYTES


def signed(entries):
    rows = b"".join(fs.ENTRY.pack(0x50aa, *item, 0) for item in entries)
    checksum = hashlib.md5(rows, usedforsecurity=False).digest()
    return rows + b"\xeb\xeb" + b"\xff" * 14 + checksum + b"\xff" * 32


class PartitionLayout(unittest.TestCase):
    def test_generated_profiles(self):
        for profile in ("watercontroller", "network_check"):
            with self.subTest(profile=profile):
                folder = fs.ROOT / ".pio/build" / profile
                table = (folder / "partitions.bin").read_bytes()
                slots, capacity = fs.partition_sizes(table, check_layout=True)
                self.assertEqual(slots, [1664 * 1024] * 2)
                self.assertEqual(capacity, 640 * 1024)
                image = (folder / "firmware.bin").stat().st_size
                self.assertGreater(image, 0)
                self.assertLessEqual(image, min(slots))
                bundle = (folder / "web/sprinkl.pmw").stat().st_size
                self.assertTrue(0 < bundle <= MAX_BYTES)

    def test_boundaries_and_storage_budget(self):
        cursor = 0x9000
        for kind, _, offset, size, _ in fs.LAYOUT:
            self.assertEqual(offset, cursor)
            self.assertEqual(offset % (65536 if kind == 0 else 4096), 0)
            cursor += size
        self.assertEqual(cursor, 4 * 1024 * 1024)
        _, capacity = fs.partition_sizes(signed(fs.LAYOUT), check_layout=True)
        # Budget one block per weekly record and its temporary replacement.
        # This is planning headroom, not a measurement of LittleFS allocation.
        history = (54 + 1) * 4096
        # Keep room for two previous releases at the package size limit
        # while staging the actual build with the installer's safety margins.
        for profile in fs.BASELINE:
            bundle = (fs.ROOT / ".pio/build" / profile / "web/sprinkl.pmw").stat().st_size
            staged = (bundle + 4095) & ~4095
            self.assertLessEqual(2 * MAX_BYTES + staged + history + 128 * 1024 + 8192, capacity)

    def test_reject_wrong_but_checksummed_map(self):
        for index, column, value in ((4, 4, b"littlefs"), (5, 3, 0x20000),
                                     (3, 3, 0x190000), (1, 1, 2), (2, 2, 0x20000)):
            rows = [list(row) for row in fs.LAYOUT]
            rows[index][column] = value
            with self.subTest(index=index), self.assertRaises(ValueError):
                fs.partition_sizes(signed(rows), check_layout=True)
        old = list(fs.LAYOUT)
        old[2:5] = [(0, 16, 0x10000, 0x140000, b"app0"),
                    (0, 17, 0x150000, 0x140000, b"app1"),
                    (1, 130, 0x290000, 0x160000, b"spiffs")]
        with self.assertRaisesRegex(ValueError, "PumpoMat"):
            fs.partition_sizes(signed(old), check_layout=True)
        with self.assertRaisesRegex(ValueError, "PumpoMat"):
            fs.partition_sizes(signed(fs.LAYOUT)[:-64], check_layout=True)


if __name__ == "__main__":
    unittest.main()
