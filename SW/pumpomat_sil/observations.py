"""Timestamped observations, client-side assertions and native TFT PNG capture."""

import base64
import csv
from collections import deque
from collections.abc import Callable
from dataclasses import dataclass, field
from pathlib import Path
import struct
import zlib

Value = int | float | str | bool
Match = tuple[str, Value]


@dataclass(frozen=True)
class Point:
    time_us: int
    signal: str
    value: Value

    def matches(self, expected: Match) -> bool:
        return (self.signal, self.value) == expected


@dataclass(frozen=True)
class Trace:
    start_us: int
    end_us: int
    active: bool
    dropped: int
    points: tuple[Point, ...] = field(repr=False)
    _observe: Callable[[dict], None] | None = field(default=None, repr=False, compare=False)

    def select(self, signal: str) -> tuple[Point, ...]:
        return tuple(p for p in self.points if p.signal == signal)

    def _complete(self) -> None:
        if self.dropped:
            raise AssertionError(f"Trace lost {self.dropped} points. Increase capacity or narrow the selection")

    def assert_sequence(self, *expected: Match) -> tuple[Point, ...]:
        """Find an ordered subsequence. Preserve emission order within a timestamp."""
        self._complete()
        if not expected:
            raise ValueError("Specify at least one expected point")
        remaining = iter(self.points)
        found = []
        for item in expected:
            point = next((p for p in remaining if p.matches(item)), None)
            if point is None:
                after = found[-1].time_us if found else self.start_us
                raise AssertionError(f"Missing {item!r} between {after} and {self.end_us} us. "
                                     f"Recent values: {self.select(item[0])[-5:]}")
            found.append(point)
        return tuple(found)

    def assert_response(self, trigger: Match, response: Match, *, within_us: int) -> tuple[int, ...]:
        """Require a distinct response for every trigger, including the final trigger."""
        self._complete()
        if within_us < 0:
            raise ValueError("within_us must be nonnegative")
        def measure(start, observed):
            if self._observe:
                self._observe(dict(kind="deadline", signal=response[0], expected=response[1],
                                   trigger=trigger, start=start, at=start + within_us,
                                   observed=observed))

        pending = deque()
        delays = []
        for point in self.points:
            if pending and point.matches(response):
                start = pending.popleft()
                measure(start, point.time_us)
                elapsed = point.time_us - start
                if elapsed > within_us:
                    raise AssertionError(f"{trigger!r} at {start} us to {response!r} took "
                                         f"{elapsed} us, limit {within_us} us")
                delays.append(elapsed)
            if point.matches(trigger):
                pending.append(point.time_us)
        if pending:
            measure(pending[0], None)
            raise AssertionError(f"No {response!r} for {trigger!r} at {pending[0]} us. "
                                 f"Deadline {pending[0] + within_us} us, trace ends at {self.end_us} us")
        if not delays:
            raise AssertionError(f"No trigger {trigger!r} in {self.start_us}..{self.end_us} us")
        return tuple(delays)

    def save_csv(self, path: str | Path) -> None:
        path = Path(path)
        path.parent.mkdir(parents=True, exist_ok=True)
        with path.open("w", newline="", encoding="utf-8") as out:
            writer = csv.writer(out)
            writer.writerow(("time_us", "signal", "value"))
            writer.writerows((p.time_us, p.signal, p.value) for p in self.points)


def _chunk(kind: bytes, data: bytes) -> bytes:
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))


@dataclass(frozen=True)
class Screenshot:
    time_us: int
    revision: int
    labels: tuple[str, ...]
    rgb: bytes = field(repr=False)
    width = 160
    height = 128

    @classmethod
    def decode(cls, time_us: int, result: dict) -> "Screenshot":
        raw = base64.b64decode(result["pixels"], validate=True)
        if (result["format"] != "rgb565le" or len(raw) != cls.width * cls.height * 2
                or result["width"] != cls.width or result["height"] != cls.height):
            raise ValueError("Expected a 160 by 128 RGB565 frame")
        rgb = bytearray()
        for (pixel,) in struct.iter_unpack("<H", raw):
            r, g, b = pixel >> 11, (pixel >> 5) & 63, pixel & 31
            rgb.extend(((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)))
        return cls(time_us, result["revision"], tuple(result["labels"]), bytes(rgb))

    def pixel(self, x: int, y: int) -> tuple[int, int, int]:
        if not (0 <= x < self.width and 0 <= y < self.height):
            raise IndexError((x, y))
        i = 3 * (y * self.width + x)
        return self.rgb[i], self.rgb[i + 1], self.rgb[i + 2]

    def png(self) -> bytes:
        """Encode a lossless 8-bit RGB PNG using the standard library."""
        header = struct.pack(">IIBBBBB", self.width, self.height, 8, 2, 0, 0, 0)
        stride = self.width * 3
        rows = b"".join(b"\0" + self.rgb[i:i + stride] for i in range(0, len(self.rgb), stride))
        return (b"\x89PNG\r\n\x1a\n" + _chunk(b"IHDR", header)
                + _chunk(b"IDAT", zlib.compress(rows)) + _chunk(b"IEND", b""))

    def save(self, path: str | Path) -> None:
        target = Path(path)
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(self.png())
