import gzip
import hashlib
from pathlib import Path
import tempfile
import unittest

from web_bundle import build, HEADER, install, MAGIC, NAMES


class SerialFixture:
    def __init__(self, bundle):
        self.payload = bytearray()
        self.bundle = bundle
        self.started = False

    def readline(self):
        if not self.started:
            return b"PMWEB boot\n"
        remaining = len(self.bundle) - len(self.payload)
        if not remaining:
            return b"PMWEB installed\n"
        return b"PMWEB read %d\n" % min(remaining, 512)

    def write(self, data):
        if not self.started:
            assert data == b"PMWEB1\n" + self.bundle[-32:]
            self.started = True
        else:
            self.payload.extend(data)


class WebBundleTest(unittest.TestCase):
    def test_assets_and_serial(self):
        source = Path(__file__).resolve().parents[1] / "web"
        with tempfile.TemporaryDirectory() as folder:
            out = Path(folder)
            blob = build(source, out)
            self.assertEqual(blob, build(source, out))
            self.assertEqual(blob, (out / "sprinkl.pmw").read_bytes())
            self.assertEqual(hashlib.sha256(blob[:-32]).digest(), blob[-32:])
            version, *sizes = HEADER.unpack_from(blob)
            self.assertEqual(version, MAGIC)
            start = HEADER.size
            for name, size in zip(NAMES, sizes):
                raw = (source / name).read_bytes().replace(b"\r\n", b"\n")
                self.assertEqual(gzip.decompress(blob[start:start + size]), raw)
                start += size
            self.assertEqual(start + 32, len(blob))
            fixture = SerialFixture(blob)
            install(fixture, blob)
            self.assertEqual(fixture.payload, blob)
            with self.assertRaises(ValueError):
                install(fixture, blob[:-1])
            # A changed asset must produce a different firmware pin.
            before = (out / "WebPin.h").read_bytes()
            for name in NAMES:
                (out / name).write_bytes((source / name).read_bytes())
            (out / "app.js").write_bytes(b"// changed\n")
            self.assertNotEqual(build(out, out)[-32:], blob[-32:])
            self.assertNotEqual((out / "WebPin.h").read_bytes(), before)


if __name__ == "__main__":
    unittest.main()
