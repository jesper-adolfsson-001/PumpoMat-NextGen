"""Exercise the live controller, persistent history and displayed charts."""
from datetime import date, datetime, time, timedelta, timezone

import pytest

from pumpomat_sil import CommandError, Session, weekly


DUE = datetime(2025, 1, 6, 5, tzinfo=timezone.utc)
DAY = timedelta(days=1)
WEEK = 7 * DAY
PLAN = weekly(days=["Mon", "Wed", "Fri"], start=time(5), litres=60)
PLAN["minimum10"] = 0


def start(sil, clock=DUE, **options):
    sil.reset(clock=clock, zone=options.pop("zone", "UTC"), **options)
    sil.boot()
    sil.advance(0.1)
    sil.record(events=["pump-coil", "valve-coil"],
               samples=["water.pumpedL", "water.volumeL", "firmware.deliveredMl",
                        "firmware.rainCreditMl"], period_us=500_000)


def jump(sil, when):
    sil.set_clock(when)
    return sil.advance(0.1)


def reboot(sil):
    sil.power_cycle(0.2)
    sil.boot()
    assert not sil.advance(0.1).firmware.manualBusy


def dose(sil, litres):
    assert sil.water(litres).firmware.manualBusy
    end = sil.advance(20 + 2 * litres)
    assert end.firmware.manualAllowed
    assert litres * 1000 <= end.firmware.deliveredMl < litres * 1000 + 20
    return end.firmware.deliveredMl


def keys(sil, sequence):
    for key in sequence:
        sil.press({"V": "left", "R": "middle", "P": "right"}[key])
    return sil.screenshot()


def chart(sil, screen="watering"):
    assert sil.screenshot().labels[2] == "Stats."
    sequence, label = {"lawn": ("P", "Rain"), "rain": ("PP", "Water"),
                       "watering": ("PPP", "Tap fill"), "tap": ("PPPP", "Pump-out"),
                       "pump": ("PPPPP", "YTD"), "year": ("PPPPPP", "Lawn")}[screen]
    shot = keys(sil, sequence)
    assert shot.labels == ("Home", "Chart" if screen == "year" else "Options", label)
    return shot


# Precondition
#   A calibrated outlet and a 100 square metre lawn start with no history.
# Execution
#   Deliver 10 L, inspect the counter while watering, then open the daily chart.
# Expected result
#   Only the finished job writes history. It adds 0.1 mm and a single manual delivery bar.
def test_stats_manual_write_budget(sil: Session):
    start(sil, settings={"water_area10": 1000})
    sil.water(10)
    assert sil.advance(5).water.pumpedL > 0
    sil.stats(writes=0, slots=0)
    end = sil.advance(30)
    sil.check("water.pumpedL", 10, tolerance=0.02)
    sil.stats(manual_ml=end.firmware.deliveredMl, manual_um=100, scheduled_ml=0,
              manual_estimated=False, writes=1, bytes_written=24)
    shot = chart(sil)
    assert shot.pixel(144, 50) == shot.pixel(57, 31)
    sil.stats("week", active_days=1, saved_permille=-1, writes=1)


# Precondition
#   A 10 L manual job is in progress.
# Execution
#   Stop after two seconds and allow the outlet to settle. Restart the board.
# Expected result
#   The partial measured quantity survives exactly once, without the undelivered balance.
def test_stats_partial_manual(sil: Session):
    start(sil)
    sil.water(10)
    sil.advance(2)
    sil.stop()
    delivered = sil.advance(2).firmware.deliveredMl
    assert 0 < delivered < 10000
    reboot(sil)
    sil.stats(manual_ml=delivered, saved_ml=0, writes=1)
    chart(sil)


# Precondition
#   The clock is unavailable during a manual job.
# Execution
#   Deliver 2 L and restore the clock only after completion.
# Expected result
#   An undated query is rejected. No activity is backdated to the synchronized day.
def test_stats_missing_clock(sil: Session):
    start(sil, clock=None)
    dose(sil, 2)
    with pytest.raises(CommandError, match="not_ready"):
        sil.stats()
    jump(sil, DUE)
    sil.stats(active_days=0, writes=1, missing_coverage=True, watered_ml=0, saved_permille=-1)
    chart(sil, "year")


# Precondition
#   The operator has entered supervised hardware Test.
# Execution
#   Rearm and pump for two seconds before stopping.
# Expected result
#   Water physically leaves the tank without creating irrigation or automatic discharge.
def test_stats_excludes_hardware_test(sil: Session):
    start(sil)
    for action in ("enter", "rearm", "pump_on"):
        sil.control(action)
    assert sil.advance(2).water.pumpedL > 0
    sil.stop()
    sil.advance(1)
    sil.stats(watered_ml=0, pump_out_ml=0, writes=0)
    chart(sil)


# Precondition
#   The empty tank has a 240 L float span.
# Execution
#   Run the panel calibration through its fill and drain stages.
# Expected result
#   The measured calibration flow leaves all five recorded quantities empty.
def test_stats_excludes_calibration(sil: Session):
    start(sil, initial_l=5, settings={"usable_ml": 200000},
          physics={"inlet_lpm": 180, "pump_lpm": 240, "outlet_ppl": 90})
    assert keys(sil, "RRRRPRPP").labels[1] == "STOP"
    end = sil.advance(200)
    assert end.water.suppliedL > 200 and end.water.pumpedL > 200
    assert sil.screenshot().labels[2] == "Save"
    sil.stats(active_days=0, writes=0, collected_ml=0, watered_ml=0, pump_out_ml=0)


# Precondition
#   Monday's 20 L dose has 7 L of available credit, an almost empty tank and {mode} flow.
# Execution
#   Run the schedule through a refill, reboot and inspect the weekly totals.
# Expected result
#   The chart stacks 13 L delivered and 7 L saved. Filling adds no irrigation.
@pytest.mark.parametrize("mode", ["metered", "timed"])
def test_stats_refill_and_credit(sil: Session, mode):
    timed = mode == "timed"
    start(sil, DUE - timedelta(seconds=10), initial_l=31, rain_mm=0.05,
          settings={**PLAN, "rain_retention_permille": 1000, "usable_ml": 240000, "inlet": not timed,
                    "outlet": not timed, "approve_timed_weekly": timed})
    sil.advance_to(DUE + timedelta(seconds=80))
    assert sil.status().water.suppliedL > 0
    delivered = sil.nvm().last.delivered_ml
    assert 13000 <= delivered < 13020
    reboot(sil)
    totals = sil.stats("week", demand_ml=20000, tap_fill_estimated=timed, scheduled_ml=delivered, scheduled_estimated=timed, manual_ml=0,
              saved_ml=7000, saved_permille=350, collected_ml=0, writes=3, reference_days=1)
    assert totals["tap_fill_ml"] > 0 and totals["completed"]
    shot = chart(sil)
    assert shot.pixel(144, 50) == shot.pixel(108, 31)
    assert shot.pixel(144, 94) == shot.pixel(6, 31)


# Precondition
#   Credit exceeds the 20 L dose. The clock is just before Monday's start.
# Execution
#   Cross the start twice with a backwards clock correction and power cycle.
# Expected result
#   One green bar records 20 L saved and 100 percent savings. No pump runs.
def test_stats_full_credit_once(sil: Session):
    start(sil, DUE - timedelta(minutes=1), rain_mm=1, settings={**PLAN, "rain_retention_permille": 1000})
    jump(sil, DUE)
    reboot(sil)
    jump(sil, DUE - timedelta(minutes=1))
    jump(sil, DUE)
    sil.check("water.pumpedL", 0)
    sil.stats(saved_ml=20000, watered_ml=0, saved_permille=1000, writes=2, reference_days=1)
    shot = chart(sil)
    assert shot.pixel(144, 94) == shot.pixel(108, 31)


# Precondition
#   A weekly dose has spent 7 L credit and begun pumping.
# Execution
#   Cut power before the job finishes, then reboot twice in the same minute.
# Expected result
#   The claim survives. No finished delivery is invented or automatically resumed.
def test_stats_active_power_cut(sil: Session):
    start(sil, DUE - timedelta(minutes=1), rain_mm=0.05, settings={**PLAN, "rain_retention_permille": 1000})
    jump(sil, DUE)
    assert sil.advance(2).water.pumpedL > 0
    sil.stats(writes=1, reference_days=1, active_days=0)
    reboot(sil)
    reboot(sil)
    sil.stats(saved_ml=7000, scheduled_ml=0, writes=2, reference_days=1)
    chart(sil, "year")


# Precondition
#   A Monday watering job is still running after applying 7 L of rain credit.
# Execution
#   Jump to the Wednesday start minute, stop the first job and restart.
# Expected result
#   Monday retains the deduction and pre-jump delivery. Wednesday records the remaining flow.
def test_stats_jump_during_job(sil: Session):
    start(sil, DUE - timedelta(minutes=1), rain_mm=0.05, settings={**PLAN, "rain_retention_permille": 1000})
    jump(sil, DUE)
    sil.advance(2)
    jump(sil, DUE + 2 * DAY)
    sil.stop()
    delivered = sil.advance(2).firmware.deliveredMl
    assert 0 < delivered < 13000
    reboot(sil)
    first = sil.stats(on=DUE.date(), saved_ml=7000, demand_ml=20000)["scheduled_ml"]
    assert 0 < first <= delivered
    sil.stats(saved_ml=0, demand_ml=0, scheduled_ml=delivered-first, interrupted=True)
    sil.stats("week", active_days=2, saved_ml=7000, scheduled_ml=delivered)
    chart(sil)


# Precondition
#   A full tank has a 10 L usable span and a zero rain cap.
# Execution
#   Deliver 4 L and start a heavy storm. Open the {screen} chart after automatic discharge.
# Expected result
#   Collection follows actual automatic discharge, which exceeds 5 L even with credit disabled.
@pytest.mark.parametrize("screen", ["rain", "pump", "lawn"])
def test_stats_storm(sil: Session, screen):
    start(sil, initial_l=12, physics=dict(capacity_l=15, high_l=12, low_l=2,
          hysteresis_l=0.5, pump_lpm=60), settings={"usable_ml": 10000, "rain_pump_l": 2,
          "rain_cap10": 0, "collect_area10": 100})
    sil.advance(1)
    manual = dose(sil, 4)
    sil.rain(120)
    assert sil.advance(8).firmware.draining
    sil.rain(0)
    assert not sil.advance(8).firmware.draining
    sil.check("firmware.rainCreditMl", 0)
    t = sil.stats(manual_ml=manual, saved_ml=0, collected_estimated=True, pump_out_estimated=False)
    assert t["collected_ml"] == t["pump_out_ml"] > 5000
    rain = (t["collected_ml"] + 5) // 10
    applied = (t["pump_out_ml"] + 70) // 140
    sil.stats(collected_um=rain, pump_out_um=applied, lawn_um=rain + applied + (manual + 70) // 140)
    shot = chart(sil, screen)
    if screen == "lawn":
        assert shot.pixel(144, 95) == shot.pixel(6, 31)
        assert shot.pixel(144, 40) == shot.pixel(123, 31)
    else:
        assert shot.pixel(144, 95) == shot.pixel(6, 31)


# Precondition
#   The board stores a 2 L manual job in a named memory image.
# Execution
#   Water again, start a fresh controller and restore the saved image.
# Expected result
#   Fresh storage is empty. Only the original job and its write count return.
def test_stats_named_memory(sil: Session):
    start(sil)
    first = dose(sil, 2)
    sil.nvm(save_as="first")
    second = dose(sil, 3)
    sil.stats(manual_ml=first + second, writes=2)
    start(sil)
    sil.stats(writes=0, slots=0)
    start(sil, nvm="first")
    sil.stats(manual_ml=first, writes=1, bytes_written=24)
    chart(sil)


# Precondition
#   History begins on a Monday and the system is idle through the following seasons.
# Execution
#   Jump ahead 51 weeks, then one more. Water again in the new week.
# Expected result
#   Inactivity adds no writes. The old week expires and its volume never reappears.
def test_stats_retention_boundary(sil: Session):
    start(sil)
    first = dose(sil, 2)
    jump(sil, DUE + 51 * WEEK)
    sil.stats("week", on=DUE.date(), manual_ml=first, writes=1)
    jump(sil, DUE + 52 * WEEK)
    with pytest.raises(CommandError, match="outside retained"):
        sil.stats("week", on=DUE.date())
    sil.stats("week", active_days=0, slots=1, writes=1)
    second = dose(sil, 5)
    sil.stats("week", manual_ml=second, slots=2, writes=2)
    chart(sil)


# Precondition
#   Leap day and March 1 fall in the same ISO week in 2024.
# Execution
#   Water on both dates, select monthly bars and browse back to February.
# Expected result
#   The weekly sum includes both jobs. Each month contains only its own delivery.
def test_stats_leap_month(sil: Session):
    leap = datetime(2024, 2, 29, 12, tzinfo=timezone.utc)
    start(sil, leap)
    feb = dose(sil, 3)
    jump(sil, leap + DAY)
    march = dose(sil, 5)
    sil.stats("month", on=leap.date(), manual_ml=feb, active_days=1)
    sil.stats("month", manual_ml=march, active_days=1)
    sil.stats("week", manual_ml=feb + march, active_days=2)
    chart(sil)
    shot = keys(sil, "RRPPVRPV")
    assert shot.labels == ("Older", "Done", "Newer")
    assert shot.pixel(108, 110) == (255, 255, 255)


def test_stats_daily_window(sil: Session):
    start(sil)
    first = dose(sil, 3)
    jump(sil, DUE + 6 * DAY)
    sil.stats(on=DUE.date(), manual_ml=first, partial=False)
    jump(sil, DUE + WEEK)
    with pytest.raises(CommandError, match="outside retained"):
        sil.stats(on=DUE.date())
    sil.stats("week", on=DUE.date(), manual_ml=first, writes=1)
    sil.stats("month", manual_ml=first, writes=1)


def test_stats_month_window_mm(sil: Session):
    leap = datetime(2024, 2, 29, 12, tzinfo=timezone.utc)
    start(sil, leap, settings={"water_area10": 100})
    prior = dose(sil, 4)
    jump(sil, datetime(2025, 1, 15, 12, tzinfo=timezone.utc))
    sil.stats("month", on=leap.date(), manual_um=(prior + 5) // 10)
    sil.stats("year", active_days=0, manual_ml=0)
    jump(sil, datetime(2025, 2, 15, 12, tzinfo=timezone.utc))
    with pytest.raises(CommandError, match="outside retained"):
        sil.stats("month", on=leap.date())
    current = dose(sil, 8)
    sil.stats("month", manual_um=(current + 5) // 10)


# Precondition
#   Monday has enough rain credit for the entire 20 L schedule.
# Execution
#   Deliver 10 L manually, cross the scheduled minute, reboot and open YTD.
# Expected result
#   Rain covered all scheduled demand. Manual watering leaves that percentage unchanged.
def test_stats_ytd_recovery(sil: Session):
    start(sil, DUE - timedelta(minutes=2), rain_mm=1, settings={**PLAN, "rain_retention_permille": 1000})
    actual = dose(sil, 10)
    jump(sil, DUE)
    reboot(sil)
    sil.stats("year", manual_ml=actual, scheduled_ml=0, saved_ml=20000, saved_permille=1000)
    shot = chart(sil, "year")
    assert shot.pixel(6, 92) == shot.pixel(6, 59)
    assert shot.pixel(154, 92) == shot.pixel(6, 59)


# Precondition
#   Stockholm is two hours ahead of UTC at the end of June.
# Execution
#   Begin a job just before local midnight and finish while UTC still reads June 30.
# Expected result
#   Both local months contain their share of the same delivery.
def test_stats_stockholm_midnight(sil: Session):
    start(sil, datetime(2025, 6, 30, 21, 59, 54, tzinfo=timezone.utc), zone="Europe/Stockholm")
    sil.check("firmware.offsetMinutes", 120)
    actual = dose(sil, 5)
    june = sil.stats("month", on=date(2025, 6, 30), active_days=1)["manual_ml"]
    assert 0 < june < actual
    sil.stats(on=date(2025, 7, 1), manual_ml=actual-june)
    sil.stats("month", manual_ml=actual-june)
    sil.stats("year", manual_ml=actual)
    chart(sil)
    keys(sil, "RRPPV")


# Precondition
#   A single job is stored and the controller is idle.
# Execution
#   Query all four calendar periods, then request an invalid period and a future date.
# Expected result
#   Queries leave time, screen, committed counters and controller state unchanged.
def test_stats_read_only(sil: Session):
    start(sil)
    ml = dose(sil, 2)
    shot = chart(sil)
    before = sil.status()
    for period in ("day", "week", "month", "year"):
        sil.stats(period, manual_ml=ml, writes=1, slots=1)
    with pytest.raises(CommandError, match="invalid_argument"):
        sil.stats("season")
    with pytest.raises(CommandError, match="invalid_argument"):
        sil.stats(on=(DUE + DAY).date())
    assert before == sil.status() and shot == sil.screenshot()
