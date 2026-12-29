"""Open-Meteo 8. Jump idle calendar gaps, run the plant through every water event."""
from datetime import datetime, time, timedelta, timezone

import pytest

from pumpomat_sil import Session, weekly

START = datetime(2025, 4, 7, 5, tzinfo=timezone.utc)
WEEK = timedelta(weeks=1)
DAY = timedelta(days=1)
PLANT = dict(capacity_l=4000, low_l=30, high_l=3600, pump_lpm=600)
PLAN = weekly(days=["Mon"], start=time(5), mm=5)


def jump(sil, when):
    sil.set_clock(when)
    return sil.advance(.1)


def start(sil, enabled=True, image=None, first=START, retention=1000):
    # One 100 L dose per week. Keep credit unscaled for the timing comparisons.
    settings = dict(**PLAN, rain_pump_l=20, usable_ml=3570000, water_area10=200,
                    collect_area10=200, forecast_enabled=enabled,
                    rain_retention_permille=retention, rain_memory_days=14)
    sil.reset(initial_l=3500, physics=PLANT, clock=first - timedelta(minutes=10),
              zone="UTC", settings=None if image else settings, nvm=image)
    sil.boot()
    sil.advance(.1)


def predict(sil, mm, offset=0):
    sil.forecast([(offset, mm, 0, 80)] if mm else [])
    return sil.advance(.1)


def storm(sil):
    # Cross the high float. Equal roof and lawn areas give 1 mm each per 20 L.
    before = sil.status().water
    sil.rain(600)
    sil.advance((3600 - before.volumeL) / 10 + .1)
    sil.rain(0)
    end = sil.advance(10)
    assert not end.firmware.draining
    assert 20 <= end.water.pumpedL - before.pumpedL < 20.1
    assert abs(end.firmware.rainCreditMl - 40000) < 60
    return end.firmware.rainCreditMl


def dose(sil, due, litres, carry, saved=0):
    pre = jump(sil, due - timedelta(seconds=10))
    assert pre.firmware.nextLitres == litres
    assert pre.firmware.nextCarryMl == carry * 1000
    assert abs(pre.firmware.nextRainMl - saved) <= 1
    assert jump(sil, due).firmware.manualBusy == bool(litres)
    end = sil.advance(24)
    assert not end.firmware.manualBusy
    nvm = sil.nvm()
    assert nvm.last.day == int(due.timestamp()) // 86400
    assert nvm.debt_ul == carry * 1_000_000
    delivered = nvm.last.delivered_ml
    assert litres * 1000 <= delivered < litres * 1000 + 60
    assert abs((end.water.pumpedL - pre.water.pumpedL) * 1000 - delivered) < 70
    day = sil.stats(demand_ml=100000, scheduled_ml=delivered, saved_ml=saved, manual_ml=0)
    assert day["deferred"] == (litres == 0)
    if day["debt_changed"]:
        assert day["debt_um"] == carry * 50
    return delivered


# Precondition
#   Forecast 2 mm after the Monday dose. A 20 L automatic discharge supplies 2 mm of credit.
# Execution
#   Move the real storm {timing} relative to the prediction and run three Mondays.
# Expected result
#   Only measured rain earns savings. Missed forecasts are repaid and late rain is spent once.
@pytest.mark.parametrize("timing", ["early", "on time", "late", "missed"])
def test_storm_timing(sil: Session, timing):
    start(sil)
    assert predict(sil, 2, 1).weather.nextForecastMl == 40000
    credit = 0
    if timing == "early":
        credit = storm(sil)
        # The pre-start update removes the storm which already arrived.
        sil.forecast([], refresh=False)
        assert jump(sil, START - timedelta(minutes=5)).weather.reason == "pre-start"
    total = dose(sil, START, 60, 0 if timing == "early" else 40, credit)
    if timing == "on time":
        jump(sil, START + timedelta(minutes=70))
        credit = storm(sil)
    jump(sil, START + WEEK - timedelta(minutes=10))
    predict(sil, 0)
    total += dose(sil, START + WEEK, 140 if timing in ("late", "missed") else 100,
                  0, credit if timing == "on time" else 0)
    if timing == "late":
        jump(sil, START + WEEK + DAY)
        credit = storm(sil)
    total += dose(sil, START + 2 * WEEK, 60 if timing == "late" else 100,
                  0, credit if timing == "late" else 0)
    year = sil.stats("year", demand_ml=300000, scheduled_ml=total, saved_ml=credit,
                     manual_ml=0, tap_fill_ml=0, debt_um=0)
    assert year["collected_ml"] == year["pump_out_ml"]
    assert abs(2 * year["pump_out_ml"] - credit) <= 2
    assert year["lawn_um"] == year["scheduled_um"] + year["pump_out_um"] + year["collected_um"]
    assert sil.nvm().rain_mm == 0


def season(sil, enabled, supply):
    start(sil, enabled)
    # Forecast mm, automatic pump-out, expected request L, closing debt L.
    cycle = [(2, False, 60, 40), (0, True, 100, 0), (5, False, 0, 100),
             (5, False, 100, 100), (0, False, 200, 0)]
    # Five cycles followed by one ordinary dry week.
    season_plan = cycle * 5 + [(0, False, 100, 0)]
    history = []
    delivered = saved = lawn = debt = 0
    for week, (prediction, wet, litres, carry) in enumerate(season_plan):
        due = START + week * WEEK
        jump(sil, due - timedelta(minutes=10))
        credit = storm(sil) if wet else 0
        if supply:
            predict(sil, prediction)
        if not enabled:
            litres, carry = (60 if credit else 100), 0
        actual = dose(sil, due, litres, carry, credit)
        # Claims use whole litres. Reconcile the meter separately from the command.
        assert abs((100 + debt - litres - carry) * 1000 - credit) < 60
        debt = carry
        totals = sil.stats("week", demand_ml=100000, saved_ml=credit, scheduled_ml=actual,
                           manual_ml=0, tap_fill_ml=0, active_days=1)
        assert abs(totals["pump_out_ml"] * 2 - credit) <= 2
        assert totals["collected_ml"] == totals["pump_out_ml"]
        lawn += (actual + 10) // 20 + 2 * ((totals["pump_out_ml"] + 10) // 20)
        delivered += actual
        saved += credit
        history.append((sil.nvm().last, totals))
    for month in range(4, 10):
        rows = [row for i, (_, row) in enumerate(history) if (START + i * WEEK).month == month]
        amounts = {key: sum(row[key] for row in rows)
                   for key in ("demand_ml", "scheduled_ml", "saved_ml", "pump_out_ml", "lawn_um")}
        sil.stats("month", on=START.replace(month=month, day=1).date(), active_days=len(rows), **amounts)
    volume = saved + delivered
    year = sil.stats("year", scheduled_ml=delivered, saved_ml=saved, demand_ml=2600000,
                     saved_permille=(1000 * saved + volume // 2) // volume, active_days=26,
                     lawn_um=lawn, debt_um=0, tap_fill_ml=0, manual_ml=0)
    assert abs(volume - 2600000) < 26 * 60
    assert bool(sil.status().weather.requests) == enabled
    return history, year, sil.nvm(), sil.status().water


# Precondition
#   A 26-week April to September season with five measured rain events.
# Execution
#   Compare the local-only baseline with the same weather inputs while forecasting is disabled.
# Expected result
#   Every claim, weekly record, YTD total, persistent balance and tank measurement agrees.
def test_disabled_season_matches_local(sil: Session):
    baseline = season(sil, enabled=False, supply=False)
    assert season(sil, enabled=False, supply=True) == baseline


# Precondition
#   Weekly targets of 100 L, recurring rain and successive false 5 mm forecasts.
# Execution
#   Run all 26 Mondays with hourly predictions enabled.
# Expected result
#   The second false alarm cannot postpone earlier debt. Each dry recovery settles the balance.
def test_season_with_repeated_false_alarms(sil: Session):
    season(sil, enabled=True, supply=True)


# Precondition
#   A wet prediction leaves 40 L unpaid, followed by a winter power-off.
# Execution
#   Restore saved settings and statistics in April of the next year without a forecast.
# Expected result
#   The debt survives, the prediction expires and only the spring claim is counted this year.
def test_forecast_winter_shutdown(sil: Session):
    autumn = START + 25 * WEEK
    start(sil, first=autumn)
    predict(sil, 2)
    first = dose(sil, autumn, 60, 40)
    sil.stats("year", scheduled_ml=first, saved_ml=0, debt_um=2000)
    sil.nvm(save_as="winter")
    spring = datetime(2026, 4, 6, 5, tzinfo=timezone.utc)
    start(sil, image="winter", first=spring)
    assert sil.nvm().settings["forecast_enabled"] and sil.nvm().debt_ul == 40000000
    assert sil.status().weather.rainUm == -1
    sil.stats("year", active_days=0, scheduled_ml=0, demand_ml=0, saved_ml=0)
    actual = dose(sil, spring, 140, 0)
    sil.stats("year", demand_ml=100000, scheduled_ml=actual, saved_ml=0, debt_um=0)


# Precondition
#   A full forecast defers a 100 L dose.
# Execution
#   Roll the clock back, retract the prediction, cross the same start and repay next week.
# Expected result
#   The claim and debt are recorded once. Only the second Monday operates the pump.
def test_forecast_clock_rollback(sil: Session):
    start(sil)
    predict(sil, 5)
    dose(sil, START, 0, 100)
    original = sil.nvm()
    day = sil.stats(deferred=True, saved_permille=-1, lawn_um=0)
    jump(sil, START - timedelta(minutes=2))
    predict(sil, 0)
    assert not jump(sil, START).firmware.manualBusy
    sil.advance(65)
    assert sil.status().water.pumpedL == 0 and sil.nvm() == original
    assert sil.stats() == day
    actual = dose(sil, START + WEEK, 200, 0)
    sil.stats("year", scheduled_ml=actual, demand_ml=200000, saved_ml=0, debt_um=0)


# Precondition
#   A 2 mm forecast postpones 40 L of a 100 L scheduled dose.
# Execution
#   Interrupt a running pump, restart within the same minute and clear the prediction.
# Expected result
#   Preserve the deliberate debt only. Flag uncertain delivery and never replay the claim.
def test_forecast_power_interruption(sil: Session):
    start(sil)
    predict(sil, 2)
    due = jump(sil, START)
    assert due.firmware.weeklyJob and due.firmware.requestedLitres == 60
    assert sil.nvm().debt_ul == 40000000
    sil.advance(2)
    sil.power_cycle(.2)
    sil.boot()
    assert not predict(sil, 0).firmware.manualBusy
    pumped = sil.status().water.pumpedL
    assert 0 < pumped < 60
    assert sil.advance(65).water.pumpedL == pumped
    assert sil.nvm().debt_ul == 40000000
    sil.stats(interrupted=True, missing_coverage=True, demand_ml=100000, saved_ml=0,
              scheduled_ml=0, debt_um=2000, saved_permille=-1)
    actual = dose(sil, START + WEEK, 140, 0)
    sil.stats("year", interrupted=True, scheduled_ml=actual, demand_ml=200000,
              saved_ml=0, debt_um=0)


# Precondition
#   A 2 mm prediction is followed by a 20 L pump-out on Sunday before the next Monday.
# Execution
#   Apply the default 85 percent daily retention to measured credit overnight.
# Expected result
#   About 34 L covers earlier debt. Deliver the remaining 6 L plus the new 100 L.
def test_late_rain_ages_before_repayment(sil: Session):
    start(sil, retention=850)
    predict(sil, 2)
    first = dose(sil, START, 60, 40)
    jump(sil, START + WEEK - DAY)
    measured = storm(sil)
    preview = jump(sil, START + WEEK - timedelta(minutes=5))
    saved = preview.firmware.nextRainMl
    assert abs(saved - measured * .85) <= 2
    second = dose(sil, START + WEEK, 106, 0, saved)
    sil.stats("year", scheduled_ml=first + second, saved_ml=saved, debt_um=0, demand_ml=200000)
