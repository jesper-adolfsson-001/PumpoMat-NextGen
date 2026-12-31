"""Test preconditions and committed controller storage."""

from dataclasses import dataclass
from datetime import datetime, time
from decimal import Decimal
from typing import Literal, TypedDict

Zone = Literal["UTC", "Europe/Stockholm"]


def epoch(when: datetime | None) -> int:
    """None represents the firmware's unsynchronized clock."""
    if when is None:
        return 0
    if when.utcoffset() is None or when.microsecond:
        raise ValueError("Use a timezone-aware datetime at a whole second")
    seconds = int(when.timestamp())
    if not 1 <= seconds <= 4102444799:
        raise ValueError("Clock must be after the Unix epoch and before 2100 UTC")
    return seconds


Position = Literal["normal", "open", "closed"]


class Physics(TypedDict, total=False):
    """Tank and physical flow characteristics, independent of firmware calibration."""
    capacity_l: float
    low_l: float
    high_l: float
    hysteresis_l: float
    pump_lpm: float
    inlet_lpm: float
    leak_lpm: float
    inlet_ppl: int
    outlet_ppl: int
    startup_ms: int
    float_delay_ms: int


class Thresholds(TypedDict, total=False):
    """Minimum and restart voltages, in millivolts."""
    converter: tuple[int, int]
    monitor: tuple[int, int]
    floats: tuple[int, int]
    meters: tuple[int, int]
    relay: tuple[int, int]
    valve: tuple[int, int]


class Settings(TypedDict, total=False):
    """Omitted settings inherit factory values. Suffix 10 denotes tenths."""
    inlet: bool
    outlet: bool
    inlet_ppl: int
    outlet_ppl: int
    no_flow_s: int
    rain_pump_l: int
    rain_timeout_s: int
    usable_ml: int
    fill_ms_per_l: int
    drain_ms_per_l: int
    timeout_percent: int
    run_limit_l: int
    backlight_percent: int
    screen_minutes: int
    rain_limit_minutes: int
    off_flow_l: int
    collect_area10: int
    water_area10: int
    rain_retention_permille: int
    rain_memory_days: int
    minimum10: int
    rain_cap10: int
    forecast_enabled: bool
    forecast_hours: int
    forecast_pop: int
    et0_automatic: bool
    et0_factor_percent: int
    et0_maximum10: int
    weekly_enabled: bool
    weekly_depth: bool
    weekly_target: int
    weekly_days: int
    weekly_minute: int
    weekly_rain: bool
    approve_timed_weekly: bool


Day = Literal["Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"]


def weekly(*, days: list[Day], start: time, litres: int | None = None,
           mm: float | None = None, use_rain: bool = True) -> Settings:
    """Build an enabled weekly plan using local controller time and one dose unit."""
    if start.tzinfo is not None or start.second or start.microsecond:
        raise ValueError("Use local time with hour and minute only")
    if (litres is None) == (mm is None):
        raise ValueError("Specify exactly one weekly target in litres or mm")
    if not days or len(set(days)) != len(days):
        raise ValueError("Select one or more distinct weekdays")
    names = ("Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun")
    mask = sum(1 << names.index(day) for day in days)
    if mm is not None:
        tenths = Decimal(str(mm)) * 10
        if not tenths.is_finite() or tenths != tenths.to_integral_value():
            raise ValueError("Weekly mm must be in steps of 0.1")
        target = int(tenths)
    elif type(litres) is int:
        target = litres
    else:
        raise ValueError("Weekly litres must be an integer")
    return Settings(weekly_enabled=True, weekly_days=mask, weekly_target=target,
                    weekly_depth=mm is not None, weekly_minute=start.hour * 60 + start.minute,
                    weekly_rain=use_rain)


@dataclass(frozen=True)
class Occurrence:
    day: int
    minute: int
    nominal_l: int
    deducted_l: int
    delivered_ml: int
    outcome: str


@dataclass(frozen=True)
class Nvm:
    settings: Settings
    rain_mm: float
    rain_utc: int
    debt_ul: int
    last: Occurrence
    alert_ids: tuple[str, ...]
