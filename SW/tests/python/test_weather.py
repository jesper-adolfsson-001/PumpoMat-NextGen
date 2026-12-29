from datetime import datetime, time, timedelta, timezone

import pytest

from pumpomat_sil import CommandError, Session, weekly

START = datetime(2025, 1, 6, 5, tzinfo=timezone.utc)
PLAN = weekly(days=["Mon", "Wed", "Fri"], start=time(5), mm=15)
STORM = [(0, 3, 2, 30), (1, 9, 0, 29)]


def prepare(sil, hours, seconds=600, **options):
    sil.reset(clock=START - timedelta(seconds=seconds), zone="UTC",
              settings={**PLAN, "forecast_enabled": True})
    sil.forecast(hours, **options)
    sil.boot()
    return sil.advance(.2)


def at(sil, seconds):
    sil.set_clock(START + timedelta(seconds=seconds))
    return sil.advance(.2)


# Precondition
#   A dry tank inlet and two predicted hours straddling the PoP threshold.
# Execution
#   Refresh five minutes before watering and reach the scheduled start.
# Expected result
#   Only the qualifying hour defers the dose. No measured credit or savings.
def test_forecast_deferral(sil: Session):
    state = prepare(sil, STORM)
    assert state.weather.rainUm == 5000
    assert state.weather.nextForecastMl == 700000
    assert at(sil, -301).weather.requests == 1
    pre = at(sil, -300).weather
    assert pre.reason == "pre-start" and pre.requests == 2
    assert pre.nextRefreshUtc == int(START.timestamp()) - 300 + 10800
    due = at(sil, 0)
    assert not due.firmware.manualBusy and due.weather.requests == 2
    assert due.water.collectedL == 0 and due.firmware.rainCreditMl == 0
    saved = sil.nvm()
    assert saved.debt_ul == 700000000 and saved.last.deducted_l == 0
    sil.forecast([])
    assert not sil.advance(2).firmware.manualBusy
    assert sil.nvm().last == saved.last


# Precondition
#   Boot inside the lead window with a dry forecast.
# Execution
#   Introduce rain to the physical tank only.
# Expected result
#   One request covers boot and prefetch. The full dose starts.
def test_dry_prediction_and_real_rain(sil: Session):
    state = prepare(sil, [], 120)
    assert state.weather.reason == "pre-start"
    sil.rain(6)
    assert sil.advance(2).water.collectedL > 0
    due = at(sil, 0)
    assert due.weather.requests == 1 and due.weather.rainUm == 0
    assert due.firmware.weeklyJob and due.firmware.requestedLitres == 700


# Precondition
#   A delayed fetch spans the prefetch boundary.
# Execution
#   Request again while busy and let the result arrive after dispatch.
# Expected result
#   Only one request runs and the accepted dose stays fixed.
def test_late_forecast(sil: Session):
    assert prepare(sil, STORM, latency_ms=30000).weather.busy
    sil.forecast()
    assert at(sil, -300).weather.requests == 1
    assert at(sil, 0).firmware.requestedLitres == 700
    state = sil.advance(31)
    assert state.weather.successes == 1 and state.firmware.requestedLitres == 700


# Precondition
#   A wet forecast is cached before the first regular refresh.
# Execution
#   Fail the periodic fetch and every retry, disconnect and later recover.
# Expected result
#   Bounded retries preserve usable data until expiry and recover on reconnect.
def test_forecast_retries(sil: Session):
    initial = prepare(sil, STORM).weather
    sil.forecast(fail=True, refresh=False)
    t = initial.nextRefreshUtc - int(START.timestamp())
    assert at(sil, t - 1).weather.requests == 1
    for count, delay in enumerate((60, 300, 900, 10800), 1):
        failed = at(sil, t).weather
        assert failed.reason == ("periodic" if count == 1 else "retry")
        assert failed.failures == count and failed.updatedUtc == initial.updatedUtc
        assert failed.rainUm == 0  # Both fixed events are now in the past.
        assert failed.nextRefreshUtc == int(START.timestamp()) + t + delay
        t += delay
    sil.forecast(online=False, fail=False, refresh=False)
    expired = at(sil, t).weather
    assert expired.rainUm == -1 and expired.requests == 5
    sil.forecast(online=True, refresh=False)
    assert sil.advance(.2).weather.successes == 2


# Precondition
#   Forecasting is enabled with the connection offline.
# Execution
#   Reject an unordered replacement and reconnect during the lead window.
# Expected result
#   The original timeline applies once. Invalid time prevents use.
def test_forecast_recovery(sil: Session):
    assert prepare(sil, STORM, online=False).weather.requests == 0
    with pytest.raises(CommandError):
        sil.forecast([(1, 1, 0, 80), (0, 2, 0, 90)], online=True)
    assert at(sil, -120).weather.requests == 0
    sil.forecast(online=True)
    state = sil.advance(.2).weather
    assert state.reason == "pre-start" and state.successes == 1 and state.rainUm == 5000
    sil.set_clock(None)
    assert sil.advance(.2).weather.rainUm == -1
