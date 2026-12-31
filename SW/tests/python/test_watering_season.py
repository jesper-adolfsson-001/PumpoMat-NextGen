"""Watering 8. Replay calendar dates through the production scheduler and SIL plant."""
from datetime import datetime, time, timedelta, timezone

import pytest

from pumpomat_sil import Session, weekly


MON = datetime(2025, 1, 6, 5, tzinfo=timezone.utc)
WED = MON + timedelta(days=2)
FRI = MON + timedelta(days=4)
DAYS = ["Mon", "Wed", "Fri"]


def start(sil, rain=0, initial=3000, target=None, **settings):
    plan = weekly(days=DAYS, start=time(5), **(target or {"mm": 15}))
    sil.reset(initial_l=initial, physics=dict(capacity_l=4000, low_l=30, high_l=3600, pump_lpm=600),
              settings={**plan, "usable_ml": 3570000, **settings},
              clock=MON - timedelta(seconds=30), zone="UTC", rain_mm=rain)
    sil.boot()
    sil.advance(0.1)


def jump(sil, when):
    sil.set_clock(when)
    return sil.advance(0.1).firmware


def run(sil, date, litres, outcome="deliver", saved=0, carry=0, nominal=700):
    preview = jump(sil, date - timedelta(seconds=10))
    assert preview.nextOutcome == outcome
    sil.check("firmware.nextLitres", litres)
    sil.check("firmware.nextRainMl", saved, tolerance=1)
    sil.check("firmware.nextCarryMl", carry)
    assert jump(sil, date).manualBusy == bool(litres)
    sil.advance(125)
    state = sil.nvm()
    assert state.debt_ul == carry * 1000
    delivered = state.last.delivered_ml
    assert litres * 1000 <= delivered < litres * 1000 + 60  # 6 ms at the accelerated plant flow of 10 L/s
    sil.stats(scheduled_ml=delivered, demand_ml=nominal * 1000, saved_ml=saved)
    return delivered


# Precondition
#   Dry 140 m² lawn with three 5 mm starts each week.
# Execution
#   Run a week, restart and resume after a winter shutdown.
# Expected result
#   Three deliveries and no extra water, savings or debt over winter.
def test_dry_week_and_winter(sil: Session):
    start(sil)
    total = sum(run(sil, day, 700) for day in (MON, WED, FRI))
    sil.stats("week", active_days=3, scheduled_ml=total, saved_ml=0, saved_permille=0)
    sil.power_cycle(1)
    sil.boot()
    sil.advance(0.1)
    sil.stats("year", scheduled_ml=total)
    sil.nvm(save_as="winter")
    sil.reset(nvm="winter", clock=MON.replace(year=2026, month=4, minute=10), zone="UTC")
    sil.boot()
    assert not sil.advance(1).firmware.manualBusy
    sil.stats("year", active_days=0, scheduled_ml=0)


# Precondition
#   Example A starts with 2 mm of rain.
# Execution
#   Deliver the remainder, add a manual dose and open YTD.
# Expected result
#   The bar shows 40% saved. Wednesday still requests 700 L.
def test_a_does_not_offset_itself(sil: Session):
    start(sil, rain=2)
    delivered = run(sil, MON, 420, saved=280000)
    sil.water(10)
    manual = sil.advance(25).firmware.deliveredMl
    assert 10000 <= manual < 10060
    sil.stats("year", manual_ml=manual, scheduled_ml=delivered, saved_permille=400)
    for _ in range(6):
        sil.press("right")
    shot = sil.screenshot()
    assert shot.labels == ("Home", "Chart", "Lawn")
    # Rightmost 60 of 150 pixels represent 40% saved.
    assert shot.pixel(94, 92) != shot.pixel(95, 92) == shot.pixel(154, 92)
    sil.press("left")
    run(sil, WED, 700)
    assert sil.nvm().rain_mm == 0


# Precondition
#   Example B starts with 4 mm and equal collection and lawn areas.
# Execution
#   Defer Monday, reboot and fill to the high float before Wednesday.
# Expected result
#   A 140 L discharge adds 2 mm and Wednesday supplies the remaining 560 L.
def test_b_new_rain_after_deferral(sil: Session):
    start(sil, rain=4, initial=3500, collect_area10=1400, rain_pump_l=140)
    run(sil, MON, 0, "deferred", 560000, 140000)
    sil.power_cycle(1)
    sil.boot()
    sil.advance(0.1)
    jump(sil, WED - timedelta(minutes=5))
    sil.rain(600)
    sil.advance(10.1)
    sil.rain(0)
    fw = sil.advance(35).firmware
    assert fw.nextDebtMl == 140000
    assert abs(fw.nextRainMl - 280000) < 40
    sil.stats(collected_um=1000)
    delivered = run(sil, WED, 560, saved=fw.nextRainMl)
    sil.stats("week", scheduled_ml=delivered, demand_ml=1400000, saved_ml=560000 + fw.nextRainMl)


# Precondition
#   Example C starts with 12 mm.
# Execution
#   Spend only unused rain across three starts, ageing by 15% each midnight.
# Expected result
#   Two covered starts leave about 0.042 mm for Friday.
def test_c_surplus(sil: Session):
    start(sil, rain=12)
    run(sil, MON, 0, "covered", 700000)
    assert sil.nvm().rain_mm == 7
    run(sil, WED, 0, "covered", 700000)
    assert sil.nvm().rain_mm == pytest.approx(0.0575)
    delivered = run(sil, FRI, 694, saved=5816)
    sil.stats("week", scheduled_ml=delivered, saved_ml=1405816)


# Precondition
#   A 1000 L nominal dose with 860 L rain and 200 L minimum.
# Execution
#   Carry the small remainder to another full dose.
# Expected result
#   Limit the request to 1000 L and preserve 140 L exactly once.
def test_capped_debt(sil: Session):
    start(sil, rain=8.6, target={"litres": 3000}, water_area10=1000)
    run(sil, MON, 0, "deferred", 860000, 140000, 1000)
    run(sil, WED, 1000, "limited", 0, 140000, 1000)
    run(sil, FRI, 1000, "limited", 0, 140000, 1000)


# Precondition
#   Rain credit is available before a scheduled start.
# Execution
#   Lose time or reject the settings write, then restore service.
# Expected result
#   No unclaimed delivery, spent rain or late retry.
@pytest.mark.parametrize("failure", ["clock", "save"])
def test_missed_start(sil: Session, failure):
    start(sil, rain=2)
    if failure == "clock":
        jump(sil, None)
    else:
        sil.inject(settings_write_failure=True)
        assert not jump(sil, MON).manualBusy
        sil.check("hardware.settingsWriteFailure", 1)
        sil.clear_faults()
        sil.check("hardware.settingsWriteFailure", 0)
    sil.advance(121)
    assert not jump(sil, MON + timedelta(minutes=4)).manualBusy
    sil.advance(10)
    assert sil.nvm().rain_mm == 2
    sil.stats(scheduled_ml=0, saved_ml=0)
    sil.check("water.pumpedL", 0)


# Precondition
#   A scheduled start is accepted.
# Execution
#   Cut power during delivery or suppress outlet pulses, then restart in the same minute.
# Expected result
#   Protection stops the job and the claim prevents a second start.
@pytest.mark.parametrize("failure", ["power", "meter"])
def test_interrupted_claim(sil: Session, failure):
    start(sil)
    if failure == "meter":
        sil.inject(outlet_percent=0)
    assert jump(sil, MON).manualBusy
    sil.advance(8 if failure == "meter" else 2)
    if failure == "meter":
        sil.check("firmware.outletTrip", 1)
    sil.power_cycle(0.2)
    sil.boot()
    assert not sil.advance(0.1).firmware.manualBusy
    before = sil.status().water.pumpedL
    assert before > 0
    sil.advance(65)
    sil.check("water.pumpedL", before)
    sil.stats("week", saved_ml=0, scheduled_ml=0)


# Precondition
#   A 210 L weekly target over 140 square metres is 1.5 mm.
# Execution
#   Deliver 420 L manually each Tuesday. Select Lawn Water and change to Weekly.
# Expected result
#   Each week has 3 mm. The fixed marker covers just the monitored dates, including the first Monday.
def test_lawn_weekly_litre_target(sil: Session):
    start(sil, target={"litres": 210})
    for week in range(5):
        jump(sil, MON + timedelta(days=1 + week * 7))
        assert sil.water(420).firmware.manualBusy
        sil.advance(70)
        sil.stats("week", lawn_um=3000, manual_um=3000, scheduled_ml=0,
                  manual_target_um=430 if not week else 215, reference_days=2 if not week else 1)
    writes = sil.stats()["writes"]
    sil.press("right")  # Wake the display after 350 seconds of simulated time.
    assert sil.screenshot().labels[2] == "Stats."
    for key in ["right", "middle", "middle", "right", "left"]:
        sil.press(key)
    shot = sil.screenshot()
    assert shot.labels == ("Home", "Options", "Rain")
    assert shot.pixel(142, 94) == shot.pixel(84, 31)
    assert shot.pixel(148, 96) == shot.pixel(123, 31)
    sil.stats(writes=writes)
