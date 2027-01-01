"""Cross-check the Python signer and native validator with temporary test keys."""
from hashlib import sha256
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import ec
import ota_package as ota

VERIFY = sys.argv.pop(1)


def public(key):
    return key.public_key().public_bytes(serialization.Encoding.X962,
                                         serialization.PublicFormat.UncompressedPoint)


class PackageTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        folder = tempfile.TemporaryDirectory()
        cls.addClassCleanup(folder.cleanup)
        cls.directory = Path(folder.name)
        cls.key = ec.generate_private_key(ec.SECP256R1())
        cls.blob = ota.package(ota.PRODUCTION, "1.2.3-test", 42, cls.key)
        cls.header = cls.blob[:160]
        cls.image = (ota.PRODUCTION / "firmware.bin").read_bytes()
        cls.web = (ota.PRODUCTION / "web/sprinkl.pmw").read_bytes()
        cls.table = (ota.PRODUCTION / "partitions.bin").read_bytes()

    def verify(self, blob, reason=None, key=None, confirmed=41):
        pmu = self.directory / "test.pmu"
        pk = self.directory / "test.bin"
        pmu.write_bytes(blob)
        pk.write_bytes(public(key or self.key))
        run = subprocess.run([VERIFY, pmu, pk, str(confirmed)], text=True, capture_output=True)
        if reason:
            self.assertEqual(run.returncode, 1, run.stdout+run.stderr)
            self.assertIn("Rejected: "+reason, run.stderr)
        else:
            self.assertEqual(run.returncode, 0, run.stderr)
            self.assertIn("Verified 1.2.3-test sequence 42", run.stdout)

    def signed(self, header, payload=None):
        return bytes(header) + ota.sign(bytes(header), self.key) + (
            self.blob[224:] if payload is None else payload)

    def test_real_pair(self):
        self.assertEqual(ota.MANIFEST.size, 160)
        self.assertEqual(self.blob[224:], self.image+self.web)
        self.assertEqual(self.header[64:96], sha256(self.image).digest())
        self.verify(self.blob)
        self.verify(self.blob, "signature", ec.generate_private_key(ec.SECP256R1()))
        for prior in (42, 43):
            self.verify(self.blob, "sequence", confirmed=prior)

    def test_transfer(self):
        for size in (0, 159, 223):
            self.verify(self.blob[:size], "read")
        for blob in (self.blob[:-1], self.blob+b"\x00", self.blob[:224]):
            self.verify(blob, "length")
        for position, error in [(0, "format"), (44, "signature"), (160, "signature"),
                                (300, "firmware"), (-100, "web"), (-1, "web")]:
            bad = bytearray(self.blob)
            bad[position] ^= 1
            self.verify(bad, error)

    def test_signed_invalid_manifest(self):
        for offset, number, error in [
            (8, 2, "compatibility"), (12, 0, "compatibility"), (16, 2, "compatibility"),
            (20, 2, "compatibility"), (24, 21, "compatibility"), (28, 0, "sequence"),
            (32, 0xffffffff, "length"), (36, 0xffffffff, "length"), (40, 0xffffffff, "length"),
            (40, 99, "firmware"), (44, 0, "format"), (60, 0xffffffff, "format")]:
            header = bytearray(self.header)
            struct.pack_into("<I", header, offset, number)
            self.verify(self.signed(header), error)
        for offset, error in [(64, "firmware"), (96, "web"), (128, "firmware")]:
            header = bytearray(self.header)
            header[offset] ^= 1
            self.verify(self.signed(header), error)

    def test_mismatched_artifacts(self):
        # Recompute inner and outer digests and sign. The firmware pin still binds the UI.
        changed = bytearray(self.web)
        changed[100] ^= 1
        changed[-32:] = sha256(changed[:-32]).digest()
        with self.assertRaisesRegex(ValueError, "do not match"):
            ota.validate_pair(self.image, changed, self.table)
        header = bytearray(self.header)
        header[96:128] = sha256(changed).digest()
        self.verify(self.signed(header, self.image+changed), "web")
        other = ota.PRODUCTION.parent / "network_check"
        with self.assertRaisesRegex(ValueError, "identity"):
            ota.validate_pair((other / "firmware.bin").read_bytes(), self.web, self.table)
        for folder in (other, other.parent / "stats_flash_check"):
            with self.assertRaisesRegex(ValueError, "watercontroller"):
                ota.package(folder, "1", 1, self.key)
        for image, web, table in [(self.image[:-1], self.web, self.table),
                                  (self.image, self.web[:-1], self.table),
                                  (self.image, self.web, self.table[:32])]:
            with self.assertRaises(ValueError):
                ota.validate_pair(image, web, table)

    def test_cli(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp) / "watercontroller"
            folder.mkdir()
            (folder / "web").mkdir()
            (folder / "firmware.bin").write_bytes(self.image)
            (folder / "web/sprinkl.pmw").write_bytes(self.web)
            (folder / "partitions.bin").write_bytes(self.table)
            pem = Path(tmp) / "test.pem"
            pem.write_bytes(self.key.private_bytes(serialization.Encoding.PEM,
                serialization.PrivateFormat.PKCS8, serialization.BestAvailableEncryption(b"fixture")))
            args = ["ota_package", "--key", str(pem), "--sequence", "42", "--version", "1.2.3-test"]
            args.extend(["--export-public", str(folder / "owner.bin")])
            with patch.object(ota, "PRODUCTION", folder), patch.object(ota, "getpass", return_value="fixture"), \
                    patch.object(sys, "argv", args):
                ota.main()
                self.assertEqual((folder / "owner.bin").read_bytes(), public(self.key))
                self.verify((folder / "PumpoMat-1.2.3-test.pmu").read_bytes())

    def test_signing_policy(self):
        with self.assertRaises(ValueError):
            ota.package(ota.PRODUCTION, "1", 1, ec.generate_private_key(ec.SECP384R1()))
        for version, seq in [("../x", 1), ("x"*20, 1), ("x", 0), ("x", 2**32)]:
            with self.assertRaises(ValueError):
                ota.package(ota.PRODUCTION, version, seq, self.key)


if __name__ == "__main__":
    unittest.main()
