"""Synchronous Python client for the PumpoMat SIL test engine."""

from collections.abc import Callable, Sequence
from dataclasses import asdict
from datetime import date, datetime
import json
import math
import os
from pathlib import Path
from queue import Empty, Queue
import subprocess
from threading import Thread
from typing import Literal

from .preconditions import (Nvm, Occurrence, Physics, Position, Settings, Thresholds,
                            Zone, epoch, weekly)
from .observations import Point, Screenshot, Trace, Value
from .state import Snapshot

DEFAULT_ENGINE = Path(__file__).resolve().parents[1] / "build/Release/pumpomat_engine.exe"


class EngineError(RuntimeError):
    """The engine could not start or complete an exchange."""


class CommandError(EngineError):
    """The engine returned a structured failure. The session remains available."""

    def __init__(self, command: str, time_us: int, code: str, message: str):
        self.command, self.time_us, self.code = command, time_us, code
        super().__init__(f"{command} at {time_us} us [{code}]: {message}")


class Session:
    """One caller, one isolated engine. Use as a context manager."""

    def __init__(self, engine: str | Path | None = None, *, timeout: float = 30):
        if not math.isfinite(timeout) or timeout <= 0:
            raise ValueError("timeout must be positive and finite")
        path = Path(engine or os.getenv("PUMPOMAT_ENGINE") or DEFAULT_ENGINE).resolve()
        self._timeout = timeout
        self._id = 0
        self._closed = False
        self._checks: list[dict] = []
        self._lines: Queue[bytes] = Queue()
        try:
            self._process = subprocess.Popen(
                [str(path)], stdin=subprocess.PIPE, stdout=subprocess.PIPE
            )
        except OSError as exc:
            raise EngineError(
                f"Cannot start {path}. Build with .\\build.ps1 -Release -Test "
                f"or set PUMPOMAT_ENGINE. {exc}"
            ) from exc
        self._reader = Thread(target=self._read, daemon=True)
        self._reader.start()
        try:
            hello = self._request("hello")[1]
            commands = hello.get("commands") if isinstance(hello, dict) else None
            if not isinstance(commands, list) or not all(isinstance(c, str) for c in commands):
                raise EngineError("hello: expected a list of supported commands")
            if not {"record", "trace", "screenshot", "control"}.issubset(commands):
                raise EngineError("Rebuild pumpomat_engine for phase 8.5 recording and TFT support")
            self.commands = tuple(commands)
        except BaseException:
            self.close()
            raise

    def _read(self):
        try:
            for line in self._process.stdout:
                self._lines.put(line)
        finally:
            self._lines.put(b"")

    def __enter__(self) -> "Session":
        return self

    def __exit__(self, *exc):
        self.close()

    def close(self) -> None:
        """EOF ends the engine cleanly. Reap an unresponsive process too."""
        if self._closed:
            return
        self._closed = True
        try:
            self._process.stdin.close()
        except OSError:
            pass
        try:
            self._process.wait(timeout=2)
        except subprocess.TimeoutExpired:
            self._process.kill()
            self._process.wait()
        self._reader.join()
        self._process.stdout.close()

    def _request(self, cmd: str, **args) -> tuple[int, dict]:
        if self._closed:
            raise EngineError(f"{cmd}: session closed")
        self._id += 1
        data = json.dumps(dict(version=1, id=self._id, cmd=cmd, args=args), allow_nan=False)
        try:
            self._process.stdin.write(data.encode() + b"\n")
            self._process.stdin.flush()
            line = self._lines.get(timeout=self._timeout)
            if not line:
                raise ValueError(f"unexpected EOF (exit code {self._process.poll()})")
            reply = json.loads(line)
            if (reply["id"] != self._id or reply["version"] != 1
                    or type(reply["ok"]) is not bool or type(reply["timeUs"]) is not int):
                raise ValueError("invalid version, request ID or response envelope")
            time = reply["timeUs"]
            if not reply["ok"]:
                raise CommandError(cmd, time, **reply["error"])
            return time, reply["result"]
        except Empty as exc:
            self.close()
            raise EngineError(f"{cmd} #{self._id}: timed out after {self._timeout}s") from exc
        except (OSError, ValueError, TypeError, KeyError) as exc:
            self.close()
            raise EngineError(f"{cmd} #{self._id}: engine communication failed: {exc}") from exc

    def _snapshot(self, cmd: str, **args) -> Snapshot:
        time, result = self._request(cmd, **args)
        try:
            state = Snapshot.from_result(time, result)
            if cmd in ("record", "reset"):
                self._checks = []
            return state
        except (KeyError, TypeError, ValueError) as exc:
            self.close()
            raise EngineError(f"{cmd} at {time} us: invalid snapshot: {exc}") from exc

    def reset(self, *, initial_l: float = 150, rain_lpm: float = 0,
              settings: Settings | None = None, rain_mm: float | None = None,
              clock: datetime | None = None, zone: Zone = "Europe/Stockholm",
              nvm: str | None = None, physics: Physics | None = None,
              thresholds: Thresholds | None = None) -> Snapshot:
        """Create a new, unbooted board with fresh or previously saved storage."""
        options = {"settings": settings, "rainMm": rain_mm, "nvm": nvm,
                   "physics": physics, "thresholds": thresholds}
        return self._snapshot("reset", initialL=initial_l, rainLpm=rain_lpm,
                              utc=epoch(clock), zone=zone,
                              **{k: v for k, v in options.items() if v is not None})

    def nvm(self, *, save_as: str | None = None) -> Nvm:
        """Read committed records, optionally retaining a copy until session close."""
        args = {} if save_as is None else {"nvm": save_as}
        _, data = self._request("nvm", **args)
        return Nvm(data["settings"], data["rain_mm"], data["rain_utc"], data["debt_ul"],
                   Occurrence(**data["last"]), tuple(data["alert_ids"]))

    def stats(self, period: Literal["day", "week", "month", "year"] = "day", *,
              on: date | None = None, **expected: int | bool) -> dict[str, int | bool]:
        """Read committed local-period totals and log exact expectations in the SIL report."""
        if on is not None and type(on) is not date:
            raise ValueError("Use a local date for on")
        args = {} if on is None else {"day": (on - date(1970, 1, 1)).days}
        at, values = self._request("stats", period=period, **args)
        label = f"stats.{period}" + (f"[{on}]" if on else "")
        for key, target in expected.items():
            if key not in values:
                raise ValueError(f"Unknown statistics field: {key}")
            actual = values[key]
            matched = type(actual) is type(target) and actual == target
            self._checks.append(dict(kind="value", signal=f"{label}.{key}", at=at,
                                     expected=target, actual=actual, tolerance=0, matched=matched))
            if not matched:
                raise AssertionError(f"{label}.{key} expected {target!r}, observed {actual!r}")
        return values

    def power_cycle(self, off_seconds: float = 1) -> Snapshot:
        """Cut board power and restore it. Call boot() to complete startup."""
        if isinstance(off_seconds, bool) or not math.isfinite(off_seconds):
            raise ValueError("off_seconds must be a finite number")
        return self._snapshot("power_cycle", offUs=round(off_seconds * 1_000_000))

    def set_clock(self, when: datetime | None, *, zone: Zone | None = None) -> Snapshot:
        """Correct calendar time instantly without advancing physics or clearing history."""
        args = {} if zone is None else {"zone": zone}
        return self._snapshot("clock", utc=epoch(when), **args)

    def advance_to(self, when: datetime) -> Snapshot:
        """Run firmware and physics to a calendar instant in at most one-hour chunks."""
        target = epoch(when) * 1_000_000
        state = self.status()
        if not state.utc_us or target < state.utc_us:
            raise ValueError("Set the clock first and choose a target at or after current time")
        while state.utc_us < target:
            state = self.advance_us(min(target - state.utc_us, 3_600_000_000))
        return state

    def boot(self) -> Snapshot:
        return self._snapshot("boot")

    def status(self) -> Snapshot:
        return self._snapshot("status")

    def step(self) -> Snapshot:
        return self._snapshot("step")

    def advance_us(self, us: int) -> Snapshot:
        return self._snapshot("advance", us=us)

    def advance(self, seconds: float) -> Snapshot:
        """Advance simulated seconds, rounded to the nearest microsecond."""
        if isinstance(seconds, bool) or not math.isfinite(seconds):
            raise ValueError("seconds must be a finite number")
        return self.advance_us(round(seconds * 1_000_000))

    def record(self, *, events: Sequence[str] | None = None, samples: Sequence[str] = (),
               period_us: int = 100_000, capacity: int = 4096) -> Snapshot:
        """Replace the rolling trace. An empty events list selects samples only."""
        options = {} if events is None else {"events": events}
        return self._snapshot("record", samples=samples, periodUs=period_us,
                              capacity=capacity, **options)

    def trace(self, *, stop: bool = False) -> Trace:
        """Read a copy of the trace without advancing the simulation."""
        _, data = self._request("trace", stop=stop)
        return Trace(data["startUs"], data["endUs"], data["active"], data["dropped"],
                     tuple(Point(*row) for row in data["points"]), self._checks.append)

    @property
    def checks(self) -> tuple[dict, ...]:
        """Expectations on this recording, including attempted deadline checks."""
        return tuple(check.copy() for check in self._checks)

    def check(self, signal: str, expected: Value, *, tolerance: float = 0) -> Value:
        """Assert a current snapshot value and mark the comparison on the report."""
        if not isinstance(expected, (str, bool, int, float)) or (
                isinstance(expected, float) and not math.isfinite(expected)):
            raise ValueError("Expected a finite number, boolean or string")
        state = self.status()
        actual = asdict(state)
        for key in signal.split("."):
            if not isinstance(actual, dict) or key not in actual:
                raise ValueError(f"Unknown signal: {signal}")
            actual = actual[key]
        if isinstance(actual, dict):
            raise ValueError(f"Choose a scalar field of {signal}")
        numeric = type(actual) in (float, int) and type(expected) in (float, int)
        if not math.isfinite(tolerance) or tolerance < 0 or (tolerance and not numeric):
            raise ValueError("Use a nonnegative tolerance for numeric comparisons only")
        matched = abs(actual - expected) <= tolerance if numeric else actual == expected
        self._checks.append(dict(kind="value", signal=signal, at=state.time_us,
                                 expected=expected, actual=actual, tolerance=tolerance, matched=matched))
        if not matched:
            raise AssertionError(f"{signal} at {state.time_us} us expected {expected!r} "
                                 f"within {tolerance}, observed {actual!r}")
        return actual

    def screenshot(self, path: str | Path | None = None) -> Screenshot:
        """Read the last presented TFT frame and optionally save it as a PNG."""
        shot = Screenshot.decode(*self._request("screenshot"))
        if path is not None:
            shot.save(path)
        return shot

    def wait_until(self, predicate: Callable[[Snapshot], bool], *, timeout_us: int,
                   step_us: int = 10_000, description: str = "condition") -> Snapshot:
        """Check now and at virtual time steps, including the exact deadline."""
        if (type(timeout_us) is not int or timeout_us < 0
                or type(step_us) is not int or not 1 <= step_us <= 3_600_000_000):
            raise ValueError("Use nonnegative integer timeout_us and positive step_us up to one hour")
        state = self.status()
        deadline = state.time_us + timeout_us
        while not predicate(state):
            if state.time_us >= deadline:
                raise AssertionError(f"{description} not met by {deadline} us (timeout {timeout_us} us). "
                                     f"Last state: {state}")
            state = self.advance_us(min(step_us, deadline - state.time_us))
        return state

    def save_evidence(self, directory: str | Path) -> None:
        """Save observations without stepping the controller or flushing NVM."""
        target = Path(directory)
        target.mkdir(parents=True, exist_ok=True)
        state = self.status()
        shot = self.screenshot(target / "tft.png")
        trace = self.trace()
        trace.save_csv(target / "trace.csv")
        metadata = {"checks": self.checks, "state": asdict(state), "nvm": asdict(self.nvm()),
                    "labels": shot.labels, "revision": shot.revision,
                    "trace": {"start_us": trace.start_us, "end_us": trace.end_us,
                              "dropped": trace.dropped, "active": trace.active}}
        (target / "state.json").write_text(json.dumps(metadata, indent=2), encoding="utf-8")

    def inject(
        self, *, at_us: int | None = None,
        low_float: Position | None = None,
        high_float: Position | None = None,
        pump_relay: Position | None = None,
        valve: Position | None = None,
        inlet_percent: int | None = None,
        outlet_percent: int | None = None,
        inlet_pulses: int | None = None,
        outlet_pulses: int | None = None,
        inlet_lpm: float | None = None,
        pump_lpm: float | None = None,
        rain_lpm: float | None = None,
        leak_lpm: float | None = None,
        voltage_mv: int | None = None,
        ramp_us: int | None = None,
        dip_us: int | None = None,
        usb: bool | None = None,
        field_connected: bool | None = None,
        logic_enabled: bool | None = None,
        settings_write_failure: bool | None = None,
        frozen: bool | None = None,
        left: bool | None = None,
        middle: bool | None = None,
        right: bool | None = None,
    ) -> Snapshot:
        """Apply a partial change now or at an absolute simulation timestamp."""
        changes = {
            "atUs": at_us,
            "low_float": low_float,
            "high_float": high_float,
            "pump_relay": pump_relay,
            "valve": valve,
            "inlet_percent": inlet_percent,
            "outlet_percent": outlet_percent,
            "inlet_pulses": inlet_pulses,
            "outlet_pulses": outlet_pulses,
            "inlet_lpm": inlet_lpm,
            "pump_lpm": pump_lpm,
            "rain_lpm": rain_lpm,
            "leak_lpm": leak_lpm,
            "voltage_mv": voltage_mv,
            "ramp_us": ramp_us,
            "dip_us": dip_us,
            "usb": usb,
            "field_connected": field_connected,
            "logic_enabled": logic_enabled,
            "settings_write_failure": settings_write_failure,
            "frozen": frozen,
            "left": left,
            "middle": middle,
            "right": right,
        }
        return self._snapshot("inject", **{k: v for k, v in changes.items() if v is not None})

    def clear_faults(self, *, at_us: int | None = None) -> Snapshot:
        """Restore normal hardware and tank rates. Keep rain and future events."""
        return self._snapshot("clear_faults", **({} if at_us is None else {"atUs": at_us}))

    def forecast_fixture(self, port: int, timeout_ms: int = 2000) -> Snapshot:
        """Connect the desktop weather client only to a synthetic localhost service."""
        return self._snapshot("forecast_fixture", port=port, timeoutMs=timeout_ms)

    def et0(self, days: Sequence[tuple[date, float]], *, zone: Zone | None = None,
            latency_ms: int = 0) -> Snapshot:
        """Replace the daily replay with ascending (local date, ET₀ mm) rows."""
        rows = [(day.isoformat(), mm) for day, mm in days]
        return self._snapshot("et0", days=rows, latencyMs=latency_ms,
                              **({} if zone is None else {"zone": zone}))

    def forecast(self, hours=None, *, online=None, fail=None, latency_ms=None, refresh=True) -> Snapshot:
        """Replay (hour offset from next UTC hour, rain mm, showers mm, PoP %) rows."""
        args = dict(hours=hours, online=online, fail=fail, latencyMs=latency_ms, refresh=refresh)
        return self._snapshot("forecast", **{k: v for k, v in args.items() if v is not None})

    def rain(self, lpm: float) -> Snapshot:
        return self._snapshot("rain", lpm=lpm)

    def press(self, key: Literal["left", "middle", "right"]) -> Snapshot:
        return self._snapshot("press", key=key)

    def water(self, litres: int) -> Snapshot:
        return self._snapshot("water", litres=litres)

    def control(self, action: Literal["enter", "rearm", "pump_on", "pump_off",
                                      "valve_on", "valve_off"]) -> Snapshot:
        """Submit a controller Test action through the firmware interlocks."""
        return self._snapshot("control", action=action)

    def stop(self) -> Snapshot:
        return self._snapshot("stop")
