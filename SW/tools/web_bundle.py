"""Build Sprinkl assets or install an already built bundle over local USB."""
import argparse
import gzip
import hashlib
import io
from pathlib import Path
import struct
import time

NAMES = ("index.html", "app.css", "app.js", "garden.svg")
HEADER = struct.Struct("<8s4I")
MAGIC = b"PMWEB\x01\x01\x00"  # format 1, API 1, reserved
MAX_BYTES = 96 * 1024


def compress(data):
    buf = io.BytesIO()
    with gzip.GzipFile(fileobj=buf, mode="wb", mtime=0, compresslevel=9) as stream:
        stream.write(data)
    return buf.getvalue()


def build(source, out):
    raw = [source.joinpath(name).read_bytes().replace(b"\r\n", b"\n") for name in NAMES]
    if not all(raw):
        raise ValueError("Empty web asset")
    assets = [compress(data) for data in raw]
    payload = HEADER.pack(MAGIC, *map(len, assets)) + b"".join(assets)
    digest = hashlib.sha256(payload).digest()
    bundle = payload + digest
    if len(bundle) > MAX_BYTES:
        raise ValueError("Web bundle exceeds staging limit")
    out.mkdir(parents=True, exist_ok=True)
    # Referencing the pin through this record keeps the profile identity in
    # the linked ESP32 image, even with section garbage collection enabled.
    header = ("""#pragma once
static constexpr unsigned webBytesOnDisk = %d;
#ifdef PM_NETWORK_CHECK
static constexpr unsigned webProfile = 2;
#else
static constexpr unsigned webProfile = 1;
#endif
static const struct {
  unsigned char identity[12];
  unsigned size;
  unsigned char pin[32];
} webBuild = {{'P','M','B','U','I','L','D','1',1,1,webProfile,22},webBytesOnDisk,{%s}};
static_assert(sizeof(webBuild)==48,"Unexpected web identity layout");
static const auto& webPin = webBuild.pin;
""" % (len(bundle), ",".join(map(str, digest)))).encode()
    for name, data in (("sprinkl.pmw", bundle), ("WebPin.h", header)):
        dest = out / name
        if not dest.exists() or dest.read_bytes() != data:
            dest.write_bytes(data)
    return bundle


def install(port, bundle):
    if not 56 < len(bundle) <= MAX_BYTES or bundle[:8] != MAGIC or \
            hashlib.sha256(bundle[:-32]).digest() != bundle[-32:]:
        raise ValueError("Invalid bundle")
    print("Reset the controller now. Waiting for a USB boot message.", flush=True)
    deadline = time.monotonic() + 45
    offset = 0
    while time.monotonic() < deadline:
        line = port.readline().strip()
        if line == b"PMWEB boot" and not offset:
            port.write(b"PMWEB1\n" + bundle[-32:])
        elif line.startswith(b"PMWEB read "):
            count = int(line.split()[-1])
            if not 0 < count <= 512 or offset + count > len(bundle):
                raise ValueError("Unexpected block size")
            port.write(bundle[offset:offset + count])
            offset += count
        elif line == b"PMWEB installed" and offset == len(bundle):
            return
        elif line == b"PMWEB current" and not offset:
            return
        elif line.startswith(b"PMWEB failed"):
            raise RuntimeError(line.decode("ascii", errors="replace"))
    raise TimeoutError("Installation unconfirmed. Check USB and the matching firmware build.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", help="USB serial port. Without this option only build assets.")
    parser.add_argument("--out", type=Path, default=Path("build/web"))
    parser.add_argument("--bundle", type=Path)
    args = parser.parse_args()
    if args.port:
        if not args.bundle:
            parser.error("Use --bundle with the exact .pmw produced by the firmware build")
        import serial
        with serial.Serial(args.port, 115200, timeout=1, write_timeout=2) as device:
            install(device, args.bundle.read_bytes())
        print("Matching web bundle verified.")
    else:
        print(len(build(Path(__file__).resolve().parents[1] / "web", args.out)), "bytes")
