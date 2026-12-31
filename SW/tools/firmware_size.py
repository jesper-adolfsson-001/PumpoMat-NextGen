"""Measure PumpoMat ESP32 images without exposing local paths or build flags."""
import argparse
from collections import Counter
import configparser
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
BASE = "f1f20fd671a046973dbd419dd20b32df98d36a80"
# Actual image bytes, static RAM bytes. Deltas are informational.
BASELINE = {"watercontroller": (1206736, 54512), "network_check": (1269280, 55736)}
TARGET = 64 * 1024
# Match the pinned espressif32 builder's SIZEPROGREGEXP and SIZEDATAREGEXP.
FLASH = {".iram0.text", ".iram0.vectors", ".dram0.data", ".flash.text", ".flash.rodata"}
RAM = {".dram0.data", ".dram0.bss", ".noinit"}
ENTRY = struct.Struct("<HBBII16sI")


# Independent release contract for the generated binary. A fallback to the
# board default can still fit today's firmware while moving the filesystem.
LAYOUT = (
    (1, 0x02, 0x009000, 0x005000, b"nvs"),
    (1, 0x00, 0x00E000, 0x002000, b"otadata"),
    (0, 0x10, 0x010000, 0x1A0000, b"app0"),
    (0, 0x11, 0x1B0000, 0x1A0000, b"app1"),
    (1, 0x82, 0x350000, 0x0A0000, b"spiffs"),
    (1, 0x03, 0x3F0000, 0x010000, b"coredump"),
)


def partition_sizes(table, *, check_layout=False):
    """Return validated OTA sizes in subtype order and the optional stats capacity."""
    if len(table) % ENTRY.size:
        raise ValueError("truncated partition table")
    slots, spans, layout = {}, [], []
    checksum = False
    stats_bytes = None
    for pos in range(0, len(table), ENTRY.size):
        row = table[pos:pos + ENTRY.size]
        if row == b"\xff" * ENTRY.size:
            if table[pos:].strip(b"\xff"):
                raise ValueError("unexpected records after terminator")
            break
        magic, kind, subtype, start, size, label, flags = ENTRY.unpack(row)
        if magic == 0xebeb:
            checksum = True
            if row[16:] != hashlib.md5(table[:pos], usedforsecurity=False).digest():
                raise ValueError("partition checksum mismatch")
            if table[pos + ENTRY.size:].strip(b"\xff"):
                raise ValueError("unexpected records after checksum")
            break
        if magic != 0x50aa or not size or start % 4096 or size % 4096 or start + size > 2**32:
            raise ValueError(f"invalid partition record at byte {pos}")
        if any(start < end and start + size > begin for begin, end in spans):
            raise ValueError("overlapping partitions")
        spans.append((start, start + size))
        if check_layout and flags:
            raise ValueError("unexpected PumpoMat partition flags")
        layout.append((kind, subtype, start, size, label.rstrip(b"\0")))
        if kind == 1 and subtype == 0x82 and label.rstrip(b"\0") == b"spiffs":
            if stats_bytes is not None:
                raise ValueError("duplicate statistics partition")
            stats_bytes = size
        if kind == 0:
            if subtype not in (0x10, 0x11) or subtype in slots or start % 65536:
                raise ValueError("unexpected, duplicate or misaligned app slot")
            slots[subtype] = size
    if set(slots) != {0x10, 0x11}:
        raise ValueError("expected both OTA app slots")
    if check_layout and (not checksum or tuple(layout) != LAYOUT):
        raise ValueError("expected the checksummed PumpoMat 4 MiB partition layout")
    return [slots[0x10], slots[0x11]], stats_bytes


def rank(rows):
    return [{"name": name, "bytes": size}
            for name, size in sorted(rows, key=lambda pair: (-pair[1], pair[0]))[:20]]


def analyze(dump, map_lines):
    """Use ELF sections as bounds for both the symbol table and retained map inputs."""
    sections, symbols = {}, {}
    for line in dump.splitlines():
        header = re.match(r"^\s*\d+\s+(\.\S+)\s+(\w+)\s+(\w+)\s+", line)
        if header:
            name, size, addr = header.groups()
            if name in FLASH | RAM:
                sections[name] = (int(addr, 16), int(size, 16))
            continue
        sym = re.match(r"^([0-9a-f]+) .{6}[FO] (\.\S+)\s+([0-9a-f]+) (.+)$", line)
        if not sym:
            continue
        addr, section, size, name = sym.groups()
        start, length = sections.get(section, (0, 0))
        addr, size = int(addr, 16), int(size, 16)
        if not size or addr < start or addr + size > start + length or re.search(r"[\\/]", name):
            continue
        # A weak alias at the same address is not another allocation.
        key = section, addr
        if key not in symbols or size > symbols[key][1]:
            symbols[key] = (name, size)

    if not (FLASH | RAM) <= sections.keys() or not symbols:
        raise ValueError("missing ESP32 sections or symbols in firmware.elf")
    objects = {"flash": Counter(), "ram": Counter()}
    retained = False
    section = None
    seen = set()
    for line in map_lines:
        if not retained:
            retained = line.strip() == "Linker script and memory map"
            continue
        if line.startswith("Cross Reference Table"):
            break
        if line.startswith("."):
            section = line.split()[0]
        if section not in sections:
            continue
        # GNU ld emits both single-line and wrapped input section names.
        item = re.match(r"^\s+(?:\.\S+\s+)?(0x\w+)\s+(0x\w+)\s+(.+?\.o(?:bj)?\)?)\s*$", line)
        if not item:
            continue
        addr, size, path = item.groups()
        addr, size = int(addr, 16), int(size, 16)
        start, length = sections[section]
        key = (section, addr, size)
        if not size or addr < start or addr + size > start + length or key in seen:
            continue
        seen.add(key)
        name = re.split(r"[\\/]", path)[-1]
        if section in FLASH:
            objects["flash"][name] += size
        if section in RAM:
            objects["ram"][name] += size

    sizes = {name: size for name, (_, size) in sorted(sections.items())}
    result = {"sections": sizes}
    for kind, selected in (("flash", FLASH), ("ram", RAM)):
        listed = rank(pair for (name, _), pair in symbols.items() if name in selected)
        if not listed or not objects[kind]:
            raise ValueError(f"missing retained {kind} objects or symbols")
        result[kind] = {"bytes": sum(sizes[name] for name in selected),
                        "objects": rank(objects[kind].items()), "symbols": listed}
    return result


def run(*args):
    return subprocess.check_output(args, cwd=ROOT, encoding="utf-8", errors="replace").strip()


def measure(profile, build, objdump, *, check_layout=False):
    folder = build / profile
    for name in ("firmware.bin", "partitions.bin", "firmware.map", "firmware.elf"):
        path = folder / name
        if not path.is_file() or not path.stat().st_size:
            raise ValueError(f"missing or empty {name}")
    image = (folder / "firmware.bin").stat().st_size
    slots, stats_bytes = partition_sizes((folder / "partitions.bin").read_bytes(), check_layout=check_layout)
    free = min(slots) - image
    if free < 0:
        raise ValueError(f"image exceeds smallest app slot by {-free} bytes")
    dump = run(objdump, "-h", "-t", "-C", folder / "firmware.elf")
    with (folder / "firmware.map").open(encoding="utf-8", errors="replace") as lines:
        data = analyze(dump, lines)
    base_image, base_ram = BASELINE[profile]
    data.update(image_bytes=image, slot_bytes=slots, free_bytes=free,
                image_delta=image - base_image, ram_delta=data["ram"]["bytes"] - base_ram,
                target_gap=max(0, TARGET - free),
                growth_budget_bytes=max(0, free - TARGET), stats_partition_bytes=stats_bytes)
    return data


def tools(pio):
    info = json.loads(run(pio, "system", "info", "--json-output"))
    home = Path(info["core_dir"]["value"])
    packages = Path(os.getenv("PLATFORMIO_PACKAGES_DIR", home / "packages"))
    platforms = Path(os.getenv("PLATFORMIO_PLATFORMS_DIR", home / "platforms"))
    toolchain = packages / "toolchain-xtensa-esp32"
    versions = {"platformio": info["core_version"]["value"], "python": sys.version.split()[0]}
    for name, path in (("espressif32", platforms / "espressif32/platform.json"),
                       ("arduino", packages / "framework-arduinoespressif32/package.json"),
                       ("xtensa", toolchain / "package.json")):
        versions[name] = json.loads(path.read_text(encoding="utf-8"))["version"]
    exe = "xtensa-esp32-elf-objdump" + (".exe" if os.name == "nt" else "")
    return versions, toolchain / "bin" / exe


def summary(report):
    lines = ["## ESP32 firmware size", "",
             "| Profile | Image B | Delta B | Smallest slot B | Free B | Used | Static RAM B | Delta RAM B | 64 KiB gap B |",
             "|---|---:|---:|---:|---:|---:|---:|---:|---:|"]
    for name, p in report["profiles"].items():
        slot = min(p["slot_bytes"])
        lines.append(f"| {name} | {p['image_bytes']:,} | {p['image_delta']:+,} | {slot:,} | "
                     f"{p['free_bytes']:,} | {p['image_bytes']/slot:.2%} | {p['ram']['bytes']:,} | "
                     f"{p['ram_delta']:+,} | {p['target_gap']:,} |")
    lines.extend(["", "| Profile | Growth before 64 KiB reserve (B) | Shared LittleFS capacity (B) |",
                  "|---|---:|---:|"])
    for name, p in report["profiles"].items():
        size = p["stats_partition_bytes"]
        capacity = "unknown" if size is None else f"{size:,}"
        lines.append(f"| {name} | {p['growth_budget_bytes']:,} | {capacity} |")
    lines.extend(["", "LittleFS capacity includes web bundles, history and filesystem overhead. Free space requires a mounted device.",
                  "", f"Changes relative to {BASE[:7]}. Positive deltas mean growth. "
                  "The 64 KiB reserve is advisory. Static RAM excludes runtime allocations.", ""])
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pio", default="pio")
    parser.add_argument("--out", type=Path, default=ROOT / "build/firmware-size")
    args = parser.parse_args()
    versions, objdump = tools(args.pio)
    config = configparser.ConfigParser()
    config.read(ROOT / "platformio.ini", encoding="utf-8")
    board = config["env:watercontroller"]
    revision = run("git", "rev-parse", "HEAD") if (ROOT.parent / ".git").exists() else "unversioned"
    # Track local firmware edits without including paths, credentials or compiler options.
    modified = bool(run("git", "status", "--porcelain", "--", "src", "lib", "platformio.ini", board["board_build.partitions"])) if revision != "unversioned" else None
    report = {"firmware_modified": modified, "schema": 1, "revision": revision, "baseline": BASE, "target_bytes": TARGET,
              "versions": versions, "board": board["board"], "framework": board["framework"],
              "profiles": {}}
    for profile in BASELINE:
        try:
            data = measure(profile, ROOT / ".pio/build", objdump, check_layout=True)
            data["libraries"] = {}
            for library in sorted((ROOT / ".pio/libdeps" / profile).glob("*/.piopm")):
                meta = json.loads(library.read_text(encoding="utf-8"))
                data["libraries"][meta["name"]] = meta["version"]
            report["profiles"][profile] = data
        except ValueError as error:
            raise ValueError(f"{profile}: {error}") from error
    args.out.mkdir(parents=True, exist_ok=True)
    markdown = summary(report)
    (args.out / "summary.md").write_text(markdown, encoding="utf-8")
    (args.out / "firmware-size.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(markdown)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, KeyError, subprocess.CalledProcessError) as exc:
        sys.exit(f"Firmware size report failed: {exc}")
