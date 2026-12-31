"""Immutable protocol v1 observations. Field names and units match the dashboard."""

from dataclasses import dataclass


@dataclass(frozen=True)
class Circuit:
    command: bool
    armed: bool
    coil: bool
    engaged: bool
    contact: bool
    sensed: bool
    driver: bool
    rearm: bool


@dataclass(frozen=True)
class Hardware:
    pump: Circuit
    valve: Circuit
    fieldOk: bool
    millivolts: int
    inletCounter: int
    outletCounter: int
    fieldConnected: bool
    settingsWriteFailure: bool
    logicOk: bool
    logicEnabled: bool
    frozen: bool
    usb: bool
    converter: bool
    railMv: int
    floatsPowered: bool
    metersPowered: bool
    left: bool
    middle: bool
    right: bool
    led: bool
    backlightHighTicks: int
    lowFloat: str
    highFloat: str
    pumpRelay: str
    valveFault: str
    inletPercent: int
    outletPercent: int


@dataclass(frozen=True)
class Water:
    volumeL: float
    capacityL: float
    lowL: float
    highL: float
    pumpRateLpm: float
    inletRateLpm: float
    leakRateLpm: float
    leakLpm: float
    leakedL: float
    spillLpm: float
    starting: bool
    inletLpm: float
    outletLpm: float
    rainLpm: float
    suppliedL: float
    pumpedL: float
    collectedL: float
    overflowL: float
    dry: bool
    lowClosed: bool
    highClosed: bool


@dataclass(frozen=True)
class Firmware:
    ready: int
    utc: int
    offsetMinutes: int
    zone: str
    field: int
    lowClosed: int
    highClosed: int
    supplyAlarm: int
    floatConflict: int
    inletEnabled: int
    outletEnabled: int
    fillVolumeTrip: int
    drainVolumeTrip: int
    fillTimeout: int
    drainTimeout: int
    rainLimitTrip: int
    inletOffFlow: int
    outletOffFlow: int
    rainTimeout: int
    stillFull: int
    draining: int
    testing: int
    inletWarning: int
    outletTrip: int
    calibrating: int
    manualAllowed: int
    manualBusy: int
    manualStatus: str
    weeklyEnabled: int
    weeklyJob: int
    requestedLitres: int
    deliveredMl: int
    runLimit: int
    pump: int
    valve: int
    pumpRearmed: int
    valveRearmed: int
    jobTimed: int
    drainMsPerL: int
    tankPercent: int
    rainCreditMl: int
    nextDay: int
    nextMinute: int
    nextOutcome: str
    nextNominalLitres: int
    nextDebtMl: int
    nextRainMl: int
    nextLitres: int
    nextCarryMl: int
    inletPulses: int
    outletPulses: int
    inletMl: int
    outletMl: int
    activeAlerts: str
    latestAlert: str


@dataclass(frozen=True)
class Weather:
    et0Source: str
    et0Target10: int
    et0Total100: int
    et0Capped: bool
    et0Revision: int
    et0Requests: int
    et0Busy: bool
    state: str
    reason: str
    connected: bool
    busy: bool
    requests: int
    successes: int
    failures: int
    updatedUtc: int
    nextRefreshUtc: int
    rainUm: int
    nextForecastMl: int


@dataclass(frozen=True)
class Snapshot:
    time_us: int
    utc_us: int
    loops: int
    firmware: Firmware
    hardware: Hardware
    water: Water
    weather: Weather

    @classmethod
    def from_result(cls, time_us: int, result: dict) -> "Snapshot":
        board = dict(result["hardware"])
        for channel in ("pump", "valve"):
            board[channel] = Circuit(**board[channel])
        return cls(time_us, result["utcUs"], result["loops"], Firmware(**result["firmware"]),
                   Hardware(**board), Water(**result["water"]), Weather(**result["weather"]))
