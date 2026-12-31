"""Replay completed local days of grass reference evapotranspiration."""
from datetime import date, datetime, timedelta, timezone

import pytest

from pumpomat_sil import CommandError, Session

NOW = datetime(2024, 3, 1, 12, tzinfo=timezone.utc)
AUTO = dict(forecast_enabled=True, et0_automatic=True, water_area10=1000,
            run_limit_l=1500, et0_factor_percent=80, et0_maximum10=350)


def week(today, values=(2.1, 2.7, 3.2, 4.1, 3.8, 3.5, 2.6)):
    return [(today - timedelta(days=7-i), mm) for i, mm in enumerate(values)]


# Precondition
#   Seven complete days ending on leap day, a wet forecast and a dry tank inlet.
# Execution
#   Compare the target, then replace only ET0 with a gap and a zero week.
# Expected result
#   The target changes independently of rain, credit and the saved fallback.
def test_et0_week(sil: Session):
    sil.reset(clock=NOW, zone="UTC", settings=AUTO)
    rows = week(NOW.date())
    assert rows[-1][0] == date(2024, 2, 29)
    sil.forecast([(0, 3, 2, 70)])
    sil.et0(rows + [(NOW.date(), 50)])
    sil.boot()
    state = sil.advance(.2)
    w = state.weather
    assert (w.et0Source, w.et0Total100, w.et0Target10) == ("calculated", 2200, 176)
    assert not w.et0Capped and w.rainUm == 5000
    assert state.water.collectedL == state.firmware.rainCreditMl == 0
    sil.et0(rows[:3] + rows[4:])
    missing = sil.advance(.2).weather
    assert (missing.et0Source, missing.et0Target10, missing.et0Total100) == ("fallback", 150, -1)
    sil.et0(week(NOW.date(), [0]*7))
    zero = sil.advance(.2).weather
    assert zero.et0Source == "calculated" and zero.et0Target10 == zero.et0Total100 == 0
    assert zero.rainUm == 5000 and zero.requests == w.requests
    assert sil.nvm().settings["weekly_target"] == 150


# Precondition
#   A Stockholm timeline spans a 23-hour or 25-hour local day.
# Execution
#   Cross local midnight, then change the controller zone to UTC.
# Expected result
#   Roll by one date and reject samples labelled for the other zone.
@pytest.mark.parametrize("midnight", [datetime(2025, 3, 30, 22, tzinfo=timezone.utc),
                                      datetime(2025, 10, 26, 23, tzinfo=timezone.utc)])
def test_et0_local_midnight(sil: Session, midnight):
    sil.reset(clock=midnight-timedelta(minutes=2), settings=AUTO)
    sil.et0(week(midnight.date()) + [(midnight.date(), 4.1)])
    sil.boot()
    assert sil.advance(.2).weather.et0Total100 == 2200
    sil.set_clock(midnight)
    after = sil.advance(.2).weather
    assert after.et0Total100 == 2400 and after.et0Requests == 2
    sil.set_clock(midnight, zone="UTC")
    assert sil.advance(.2).weather.et0Source == "fallback"
    sil.et0(week(midnight.date()), zone="UTC")
    assert sil.advance(.2).weather.et0Total100 == 2200


# Precondition
#   A complete week has been accepted before losing connectivity.
# Execution
#   Go offline, cross midnight, reconnect and restart offline.
# Expected result
#   Only today's cache survives the outage. Restart retains policy and fixture.
def test_et0_offline_restart(sil: Session):
    sil.reset(clock=NOW, settings=AUTO)
    sil.et0(week(NOW.date()) + [(NOW.date(), 4.1)])
    sil.boot()
    assert sil.advance(.2).weather.et0Total100 == 2200
    sil.forecast(online=False)
    assert sil.advance(.2).weather.et0Total100 == 2200
    sil.set_clock(NOW + timedelta(days=1))
    assert sil.advance(.2).weather.et0Source == "fallback"
    sil.forecast(online=True)
    assert sil.advance(.2).weather.et0Total100 == 2400
    sil.forecast(online=False)
    sil.power_cycle()
    sil.boot()
    assert sil.advance(.2).weather.et0Source == "fallback"
    assert sil.nvm().settings["et0_automatic"]
    sil.forecast(online=True)
    assert sil.advance(.2).weather.et0Total100 == 2400


# Precondition
#   Two delayed responses contain different weeks.
# Execution
#   Replace the source mid-request, then correct the clock backwards.
# Expected result
#   The old deadline cannot publish stale data and the new target is capped.
def test_et0_revisions(sil: Session):
    sil.reset(clock=NOW, settings=AUTO)
    sil.et0(week(NOW.date()), latency_ms=2000)
    sil.boot()
    assert sil.advance(.2).weather.et0Busy
    sil.et0(week(NOW.date(), [8]*7), latency_ms=3000)
    pending = sil.advance(2.2).weather
    assert pending.et0Revision == 2 and pending.et0Busy and pending.et0Source == "fallback"
    ready = sil.advance(1).weather
    assert ready.et0Capped and ready.et0Target10 == 350 and ready.et0Total100 == 5600
    sil.set_clock(NOW - timedelta(hours=1))
    assert sil.advance(.2).weather.et0Busy
    sil.set_clock(None)
    assert sil.advance(4).weather.et0Source == "fallback"


# Precondition
#   An automatic target uses a complete valid replay.
# Execution
#   Submit invalid settings, duplicates, reversed dates and bad depths.
# Expected result
#   No rejected request changes the active timeline or the saved configuration.
def test_et0_validation(sil: Session):
    sil.reset(clock=NOW, settings=AUTO)
    rows = week(NOW.date())
    sil.et0(rows)
    sil.boot()
    for bad in (rows + rows[-1:], rows[::-1], [(NOW.date(), -1)], [(NOW.date(), 655.36)]):
        with pytest.raises(CommandError):
            sil.et0(bad)
    for patch in (dict(et0_factor_percent=81), dict(et0_maximum10=149),
                  dict(weekly_depth=False), dict(forecast_enabled=False)):
        with pytest.raises(CommandError):
            sil.reset(clock=NOW, settings={**AUTO, **patch})
    w = sil.advance(.2).weather
    assert w.et0Revision == 1 and w.et0Target10 == 176
    sil.reset(clock=NOW, settings={**AUTO, "et0_automatic": False})
    sil.et0(rows)
    sil.boot()
    manual = sil.advance(.2).weather
    assert manual.et0Source == "manual" and manual.et0Requests == 1


# Precondition
#   Open-Meteo monitors a fixed weekly plan across New Year.
# Execution
#   Cross midnight with missing, zero and positive daily ET0 and restart.
# Expected result
#   History counts completed observations once and never creates delivery.
def test_et0_history(sil: Session):
    start = datetime(2024, 12, 31, 12, tzinfo=timezone.utc)
    sil.reset(clock=start, zone="UTC", settings={**AUTO, "weekly_enabled": True,
              "weekly_days": 64, "et0_automatic": False, "weekly_target": 105})
    rows = [(start.date()+timedelta(days=i), mm) for i, mm in [(0, 9), (1, 0), (3, 4)]]
    sil.et0(rows)
    sil.boot()
    for i in range(5):
        jump(sil, start+timedelta(days=i))
    sil.stats("year", et0_days=2, et0_um=3200, manual_target_um=6000,
              reference_days=4, target_modes=1, active_days=0, lawn_um=0)
    sil.stats("month", et0_days=2, et0_um=3200)
    sil.stats("week", et0_days=3, et0_um=10400)
    sil.stats(on=date(2025, 1, 1), et0_days=1, et0_um=0)
    sil.stats(on=date(2025, 1, 2), et0_days=0)
    sil.power_cycle(.2)
    sil.boot()
    sil.advance(.2)
    sil.stats("year", et0_days=2, et0_um=3200, reference_days=4, lawn_um=0)


MON = datetime(2025, 1, 6, 5, tzinfo=timezone.utc)
WED = MON + timedelta(days=2)


def scheduled(sil, rows, *, credit=0, rain=0, delay=0, **settings):
    sil.reset(clock=MON-timedelta(seconds=30), zone="UTC", rain_mm=credit,
              initial_l=3000, physics=dict(capacity_l=4000, low_l=30, high_l=3600, pump_lpm=600),
              settings={**AUTO, "weekly_enabled": True, "usable_ml": 3570000, **settings})
    sil.et0(rows, latency_ms=delay)
    sil.forecast([(0, rain, 0, 90)] if rain else [])
    sil.boot()
    return sil.advance(.2).firmware


def jump(sil, when):
    sil.set_clock(when)
    return sil.advance(.2).firmware


# Precondition
#   The saved weekly dose is 15 mm, the calculated target is 17.6 mm.
# Execution
#   Replay three starts across a week of repeating daily losses.
# Expected result
#   Preview, claim, actual delivery and demand statistics use the same split.
def test_et0_schedule(sil: Session):
    rows = week(MON.date())
    scheduled(sil, rows + [(day + timedelta(days=7), mm) for day, mm in rows])
    for offset, litres in [(0, 587), (2, 587), (4, 586)]:
        due = MON + timedelta(days=offset)
        preview = jump(sil, due-timedelta(seconds=10))
        assert preview.nextNominalLitres == preview.nextLitres == litres
        assert jump(sil, due).requestedLitres == litres
        sil.advance(65)
        claim = sil.nvm().last
        assert claim.outcome == "done" and claim.nominal_l == litres
        assert litres*1000 <= claim.delivered_ml < litres*1000+60
        sil.stats(demand_ml=litres*1000, scheduled_ml=claim.delivered_ml, saved_ml=0)
    sil.stats("week", demand_ml=1760000)
    assert sil.nvm().settings["weekly_target"] == 150


# Precondition
#   Real credit and a pending storm reduce the ET0 dose.
# Execution
#   Start Monday, then predict another storm with zero new demand Wednesday.
# Expected result
#   Only actual credit is saved. Old debt is delivered despite the forecast.
def test_et0_credit_and_debt(sil: Session):
    preview = scheduled(sil, week(MON.date()), credit=2, rain=3)
    assert preview.nextNominalLitres == 587 and preview.nextRainMl == 200000
    assert preview.nextOutcome == "deferred" and preview.nextCarryMl == 387000
    assert not jump(sil, MON).manualBusy
    assert sil.nvm().debt_ul == 387000000
    sil.stats(demand_ml=587000, saved_ml=200000, scheduled_ml=0)
    jump(sil, WED-timedelta(seconds=30))
    sil.et0(week(WED.date(), [0]*7))
    sil.forecast([(0, 10, 0, 90)])
    preview = sil.advance(.2).firmware
    assert preview.nextNominalLitres == 0 and preview.nextLitres == 387
    assert jump(sil, WED).requestedLitres == 387
    sil.advance(45)
    assert sil.nvm().debt_ul == 0
    sil.stats(demand_ml=0, saved_ml=0, scheduled_ml=sil.nvm().last.delivered_ml)


# Precondition
#   A valid zero target with unused credit and no debt.
# Execution
#   Cross the scheduled minute, reboot and replace the week with a hot one.
# Expected result
#   No rain saving, artificial minimum dose or duplicate start.
def test_et0_no_demand(sil: Session):
    fw = scheduled(sil, week(MON.date(), [0]*7), credit=2)
    assert fw.nextOutcome == "no-demand" and fw.nextLitres == 0
    assert not jump(sil, MON).manualBusy
    assert sil.nvm().last.outcome == "no-demand" and sil.nvm().rain_mm == 2
    sil.stats(saved_ml=0, scheduled_ml=0, demand_ml=0)
    sil.power_cycle()
    sil.et0(week(MON.date()))
    sil.boot()
    assert not sil.advance(2).firmware.manualBusy
    assert sil.nvm().last.outcome == "no-demand"
    sil.water(2)
    assert sil.advance(2).water.pumpedL >= 2
    assert sil.nvm().rain_mm == 2


# Precondition
#   A 0.1 mm target over 10 m² splits into 1, 0 and 0 L, below the 20 L minimum.
# Execution
#   Visit the first two watering days and restart during the second minute.
# Expected result
#   Only one litre is owed. A zero share cannot force a minimum dose.
def test_et0_small_split(sil: Session):
    rows = week(MON.date(), [0, 0, 0, 0, 0, 0, .1, 0, 0])
    fw = scheduled(sil, rows, water_area10=100)
    assert fw.nextNominalLitres == 1 and fw.nextOutcome == "deferred"
    assert not jump(sil, MON).manualBusy
    preview = jump(sil, WED - timedelta(seconds=10))
    assert preview.nextNominalLitres == 0 and preview.nextCarryMl == 1000
    assert not jump(sil, WED).manualBusy
    sil.power_cycle()
    sil.boot()
    assert sil.advance(2).water.pumpedL == 0
    assert sil.nvm().debt_ul == 1000000 and sil.nvm().last.outcome == "deferred"


# Precondition
#   Manual mode, a missing observation, a late reply or a failed weather link.
# Execution
#   Let the saved target start and supply a new ET0 snapshot during delivery.
# Expected result
#   Refresh cannot change an active job or replay it after a power cut.
@pytest.mark.parametrize("case", ["manual", "gap", "late", "offline"])
def test_et0_fallback_dispatch(sil: Session, case):
    rows = week(MON.date())
    scheduled(sil, rows[:-1] if case == "gap" else rows, et0_automatic=case != "manual",
              delay=3000 if case in ("late", "offline") else 0)
    if case == "offline":
        sil.forecast(online=False)
    assert sil.advance(.2).firmware.nextLitres == 500
    assert jump(sil, MON).requestedLitres == 500
    if case != "late":
        sil.et0(rows)
        sil.forecast(online=True)
    assert sil.advance(4).firmware.requestedLitres == 500
    assert sil.nvm().last.nominal_l == 500
    sil.power_cycle()
    sil.boot()
    assert not sil.advance(2).firmware.manualBusy


# Precondition
#   A capped hot week and a first dose entirely deferred by forecast rain.
# Execution
#   Recalculate a dry Wednesday with the meter enabled or timed delivery.
# Expected result
#   Run and 30-minute limits bound the request and retain unpaid demand once.
@pytest.mark.parametrize("timed", [False, True])
def test_et0_limits(sil: Session, timed):
    limit = 900 if timed else 1000
    fw = scheduled(sil, week(MON.date(), [8]*9), rain=12, outlet=not timed,
                   approve_timed_weekly=timed, drain_ms_per_l=2000, run_limit_l=1000,
                   et0_maximum10=270 if timed else 300)
    assert fw.nextNominalLitres == limit and fw.nextLitres == 0
    assert not jump(sil, MON).manualBusy
    jump(sil, WED-timedelta(seconds=30))
    sil.forecast([])
    preview = sil.advance(.2).firmware
    assert preview.nextOutcome == "limited" and preview.nextLitres == limit
    assert preview.nextCarryMl == limit*1000
    job = jump(sil, WED)
    assert job.weeklyJob and job.requestedLitres == limit and bool(job.jobTimed) == timed
    assert sil.nvm().debt_ul == limit*1000000


# Precondition
#   A calculated dose has rain credit available.
# Execution
#   Miss the due minute or fail the claim write and recover afterwards.
# Expected result
#   No late run, credit spending or new debt.
@pytest.mark.parametrize("failure", ["miss", "save"])
def test_et0_missed_start(sil: Session, failure):
    scheduled(sil, week(MON.date()), credit=1)
    if failure == "save":
        sil.inject(settings_write_failure=True)
        assert not jump(sil, MON).manualBusy
        sil.clear_faults()
    jump(sil, MON + timedelta(minutes=2))
    assert sil.advance(2).water.pumpedL == 0
    assert sil.nvm().rain_mm == 1 and sil.nvm().debt_ul == 0
    sil.stats(scheduled_ml=0, saved_ml=0)
