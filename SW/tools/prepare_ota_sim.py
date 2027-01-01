"""Prepare isolated simulator fixtures with an ephemeral test key and two distinct signed pairs."""
from hashlib import sha256
from pathlib import Path
import struct
import sys

from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import ec

import ota_package as ota
import web_bundle


def seed(key):
    # Small inert boot fixture with its own bundle and embedded build identity.
    assets = [web_bundle.compress(name.encode()) for name in web_bundle.NAMES]
    payload = web_bundle.HEADER.pack(web_bundle.MAGIC, *map(len, assets)) + b"".join(assets)
    pin = sha256(payload).digest()
    web = payload + pin
    fw = bytearray(256)
    fw[0], fw[23] = 0xe9, 1
    struct.pack_into("<I", fw, 32, 0xabcd5432)
    fw[48:96] = ota.IDENTITY + struct.pack("<I", len(web)) + pin
    fw += sha256(fw).digest()
    manifest = ota.MANIFEST.pack(ota.MAGIC_PMU, *ota.COMPATIBILITY, 1, len(fw), len(web),
                                 48, b"seed", sha256(fw).digest(), sha256(web).digest(), pin)
    return manifest + ota.sign(manifest, key) + fw + web


def prepare(root):
    key = ec.generate_private_key(ec.SECP256R1())
    (root / "key.bin").write_bytes(key.public_key().public_bytes(
        serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint))
    (root / "original.pmu").write_bytes(seed(key))
    (root / "next.pmu").write_bytes(ota.package(ota.PRODUCTION, "trial-2", 2, key))
    (root / "third.pmu").write_bytes(ota.package(ota.PRODUCTION, "trial-3", 3, key))


if __name__ == "__main__":
    target = Path(sys.argv[1])
    # Never overwrite a provisioned simulator or distribute its signing key.
    if not target.exists():
        target.mkdir()
        prepare(target)
