"""Build one local update from the production PlatformIO outputs. No network I/O."""
import argparse
from getpass import getpass
from hashlib import sha256
from pathlib import Path
import re
import struct

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, utils

from firmware_size import ROOT, partition_sizes
from web_bundle import HEADER, MAGIC, MAX_BYTES

MANIFEST = struct.Struct("<8s9I20s32s32s32s")
MAGIC_PMU = b"PMOTA\x01\0\0"
# ESP32 dev board, PumpoMat 4 MiB map, watercontroller, updater v1, meters22.
COMPATIBILITY = (1, 1, 1, 1, 22)
IDENTITY = b"PMBUILD1\x01\x01\x01\x16"
PRODUCTION = ROOT / ".pio/build/watercontroller"


def validate_pair(image, web, table):
    slots, _ = partition_sizes(table, check_layout=True)
    if not 288 <= len(image) <= min(slots) or len(image) % 16:
        raise ValueError("Invalid application size")
    if (image[0] != 0xe9 or image[12:14] != b"\0\0" or image[23] != 1
            or image[32:36] != b"\x32\x54\xcd\xab"
            or sha256(image[:-32]).digest() != image[-32:]):
        raise ValueError("Expected a complete ESP32 application with appended digest")
    if not HEADER.size+32 < len(web) <= MAX_BYTES:
        raise ValueError("Invalid web size")
    magic, *lengths = HEADER.unpack_from(web)
    if (magic != MAGIC or min(lengths) < 18 or sum(lengths)+HEADER.size+32 != len(web)
            or sha256(web[:-32]).digest() != web[-32:]):
        raise ValueError("Invalid Sprinkl bundle")
    if IDENTITY not in image:
        raise ValueError("Expected watercontroller identity")
    stamp = IDENTITY + struct.pack("<I", len(web)) + web[-32:]
    offset = image.find(stamp)
    if offset < 36 or offset+48 > len(image)-32 or image.count(stamp) != 1:
        raise ValueError("Firmware and web bundle do not match")
    return offset


def sign(manifest, key):
    if not isinstance(key, ec.EllipticCurvePrivateKey) or not isinstance(key.curve, ec.SECP256R1):
        raise ValueError("Expected a P-256 signing key")
    der = key.sign(manifest, ec.ECDSA(hashes.SHA256()))
    r, s = utils.decode_dss_signature(der)
    return r.to_bytes(32, "big") + s.to_bytes(32, "big")


def package(folder, version, sequence, key):
    if folder.name != "watercontroller":
        raise ValueError("Only watercontroller builds are eligible")
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._+-]{0,18}", version):
        raise ValueError("Use a version of 1-19 ASCII letters, digits or ._+- starting with a letter or digit")
    if not 1 <= sequence <= 0xffffffff:
        raise ValueError("Sequence must be a positive uint32")
    image = (folder / "firmware.bin").read_bytes()
    web = (folder / "web/sprinkl.pmw").read_bytes()
    offset = validate_pair(image, web, (folder / "partitions.bin").read_bytes())
    manifest = MANIFEST.pack(MAGIC_PMU, *COMPATIBILITY, sequence, len(image), len(web),
                             offset, version.encode("ascii"), sha256(image).digest(),
                             sha256(web).digest(), web[-32:])
    return manifest + sign(manifest, key) + image + web


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", required=True)
    parser.add_argument("--sequence", type=int, required=True)
    parser.add_argument("--key", required=True, type=Path, help="Encrypted P-256 PEM outside the repository")
    parser.add_argument("--export-public", type=Path, help="Write the 65-byte public key for independent verification")
    args = parser.parse_args()
    if args.key.resolve().is_relative_to(ROOT.parent.resolve()):
        parser.error("Keep signing keys outside the repository")
    try:
        pem = args.key.read_bytes()
        key = serialization.load_pem_private_key(pem, password=getpass("Signing key password: ").encode())
        blob = package(PRODUCTION, args.version, args.sequence, key)
        dest = PRODUCTION / f"PumpoMat-{args.version}.pmu"
        if args.export_public:
            public = key.public_key().public_bytes(serialization.Encoding.X962,
                                                    serialization.PublicFormat.UncompressedPoint)
            with args.export_public.open("xb") as out:
                out.write(public)
        with dest.open("xb") as out:
            out.write(blob)
    except (ValueError, TypeError, OSError) as exc:
        parser.error(str(exc))
    print(f"Created {dest} ({len(blob)} bytes)")
    print("Firmware SHA-256:", blob[64:96].hex())
    print("Package SHA-256:", sha256(blob).hexdigest())


if __name__ == "__main__":
    main()
