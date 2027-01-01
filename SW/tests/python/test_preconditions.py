from datetime import datetime, time, timedelta, timezone

import pytest

from pumpomat_sil import CommandError, Session, Settings, weekly

MONDAY = datetime(2025, 1, 6, 5, tzinfo=timezone.utc)
WEEK = weekly(days=["Mon", "Wed", "Fri"], start=time(5, 0), litres=6)
WEEK["minimum10"] = 0


# Precondition
#   Schedule 0.3 mm per week over 140 square metres on Monday and Friday at 06:00 local time.
#   Ignore the 1 mm rain credit.
# Execution
#   Advance past Monday's start time. Also try entering 1.25 mm and specifying both litres and
#   depth.
# Expected result
#   Monday receives a 21 L target with no deduction. Both invalid plans are rejected.
def test_depth_target_and_local_time(sil: Session):
    plan = weekly(days=["Mon", "Fri"], start=time(6), mm=0.3, use_rain=False)
    sil.reset(clock=MONDAY - timedelta(seconds=10), settings={**plan, "minimum10": 0}, rain_mm=1)
    sil.boot()
    sil.advance_to(MONDAY + timedelta(seconds=1))
    last = sil.nvm().last
    assert last.nominal_l == 21  # 0.3 mm over 140 m2, divided between two days
    assert last.deducted_l == 0
    with pytest.raises(ValueError, match="0.1"):
        weekly(days=["Mon"], start=time(6), mm=1.25)
    with pytest.raises(ValueError, match="exactly one"):
        weekly(days=["Mon"], start=time(6), mm=1, litres=140)


def scheduled(sil: Session):
    sil.reset(settings=WEEK, clock=MONDAY - timedelta(seconds=10), zone="UTC")
    sil.boot()
    sil.advance_to(MONDAY)
    assert sil.advance(0.1).firmware.manualBusy


# Precondition
#   The weekly plan splits 6 L across Monday, Wednesday and Friday.
# Execution
#   Complete Monday's job, save memory, reboot and turn the clock back across the start time.
#   Reset, then restore the saved memory.
# Expected result
#   The completed 2 L job and its measured delivery are saved. Reset clears the plan. Neither
#   replaying the time nor restoring memory waters twice.
def test_completed_job_survives_reboot_and_clock_correction(sil: Session):
    scheduled(sil)
    end = sil.advance(5)
    saved = sil.nvm(save_as="after")
    assert saved.last.outcome == "done"
    assert saved.last.nominal_l == 2
    assert saved.last.delivered_ml == end.firmware.deliveredMl
    sil.power_cycle()
    sil.boot()
    sil.set_clock(MONDAY - timedelta(seconds=1))
    assert sil.advance(6).water.pumpedL == end.water.pumpedL
    sil.reset()
    assert sil.nvm().last.outcome == "none"
    assert not sil.boot().firmware.weeklyEnabled
    sil.reset(nvm="after", clock=MONDAY, zone="UTC")
    assert sil.nvm() == saved
    assert sil.boot().firmware.weeklyEnabled
    assert sil.advance(5).water.pumpedL == 0


# Precondition
#   Monday's scheduled 2 L job is pumping.
# Execution
#   Cut power for 1.25 seconds partway through the dose and reboot.
# Expected result
#   The pump stops with a partial dose. Both clocks advance through the outage. Memory shows
#   the job was claimed and the controller does not repeat it.
def test_power_loss_during_job_preserves_claim(sil: Session):
    scheduled(sil)
    before = sil.advance(1)
    assert before.hardware.pump.engaged
    restored = sil.power_cycle(off_seconds=1.25)
    assert restored.time_us == before.time_us + 1_250_000
    assert restored.utc_us == before.utc_us + 1_250_000
    assert not restored.firmware.ready and not restored.hardware.pump.engaged
    assert 0 < restored.water.pumpedL < 2
    assert sil.nvm().last.outcome == "claimed"
    sil.boot()
    after = sil.advance(5)
    assert after.water.pumpedL == restored.water.pumpedL
    assert not after.firmware.manualBusy


# Precondition
#   Start with 100 L, rain at 60 L/min and a UTC clock.
# Execution
#   After startup, remove power for 1.99 seconds and restart.
# Expected result
#   The tank gains 1.99 L during the outage. The clock advances by exactly 1.99 seconds and
#   the controller retains UTC.
def test_power_loss_runs_physics_and_preserves_clock_phase(sil: Session):
    sil.reset(clock=MONDAY, rain_lpm=60, initial_l=100, zone="UTC")
    before = sil.boot()
    after = sil.power_cycle(1.99)
    assert after.water.volumeL == pytest.approx(before.water.volumeL + 1.99)
    assert after.utc_us == before.utc_us + 1_990_000
    assert after.firmware.utc == int(MONDAY.timestamp()) + 6
    assert sil.boot().firmware.zone == "UTC"


# Precondition
#   The outlet meter is enabled.
# Execution
#   Disable it in Setup and cut power before saving. Repeat the edit, save it and cut power
#   again.
# Expected result
#   After the first restart the meter is enabled. After the second restart it stays disabled.
def test_only_saved_panel_edits_survive_a_power_cut(sil: Session):
    def toggle_outlet():
        sil.boot()
        sil.advance(0.1)
        sil.press("middle")  # Setup
        for _ in range(3):
            sil.press("middle")
        sil.press("right")  # Tank & flow meters
        for _ in range(3):  # Outlet meter
            sil.press("middle")
        sil.press("right")

    toggle_outlet()
    sil.power_cycle()
    assert sil.boot().firmware.outletEnabled
    toggle_outlet()
    for _ in range(6):
        sil.press("middle")
    sil.press("right")  # Save
    assert not sil.nvm().settings["outlet"]
    sil.power_cycle()
    assert not sil.boot().firmware.outletEnabled


# Precondition
#   Monday's dose is 2 L. Rain credit is 1 mm over 140 square metres with decay disabled.
# Execution
#   Save memory, cross the watering time, then restore the saved memory with 42 L in the tank.
# Expected result
#   Rain covers the whole dose without pumping and leaves 138 L of credit. Restoring memory
#   brings back 1 mm while the tank holds 42 L.
def test_seed_and_restore_rain(sil: Session):
    sil.reset(settings={**WEEK, "rain_retention_permille": 1000}, rain_mm=1, zone="UTC",
              clock=MONDAY - timedelta(seconds=10))
    sil.nvm(save_as="wet")
    sil.boot()
    sil.advance_to(MONDAY + timedelta(seconds=1))
    record = sil.nvm()
    assert record.last.outcome == "rain" and record.last.deducted_l == 2
    assert record.rain_mm == pytest.approx(138 / 140, abs=0.000001)
    assert sil.status().water.pumpedL == 0
    sil.reset(nvm="wet", initial_l=42)
    assert sil.nvm().rain_mm == 1
    assert sil.boot().water.volumeL == 42


# Precondition
#   The weekly plan uses a 240 L usable tank with the outlet meter disabled.
# Execution
#   Load the plan first without approval for timed watering and then with explicit approval.
# Expected result
#   The first attempt is refused. The approved plan runs in timing mode with the outlet meter
#   disabled.
def test_timed_weekly_requires_explicit_approval(sil: Session):
    cfg: Settings = {**WEEK, "outlet": False, "usable_ml": 240000}
    with pytest.raises(CommandError, match="approve_timed_weekly"):
        sil.reset(settings=cfg)
    cfg["approve_timed_weekly"] = True
    sil.reset(settings=cfg)
    fw = sil.boot().firmware
    assert fw.weeklyEnabled and not fw.outletEnabled


# Precondition
#   The inlet meter is disabled and the limit per run is 42 L.
# Execution
#   Try to reset with {invalid_input}. Then request a missing memory snapshot.
# Expected result
#   Both requests fail. The running controller and its settings remain unchanged.
@pytest.mark.parametrize("settings,invalid_input", [
    pytest.param({"unknown": 1}, "an unknown setting", id="settings0"),
    pytest.param({"outlet": 1}, "a number instead of an outlet on/off switch", id="settings1"),
    pytest.param({"timeout_percent": 111}, "an unsupported timeout factor of 111%", id="settings2"),
    pytest.param({"no_flow_s": 0}, "a zero-second no-flow delay", id="settings3"),
    pytest.param({"inlet_ppl": 1.5}, "a fractional inlet setting of 1.5 pulses/L", id="settings4"),
    pytest.param({**WEEK, "run_limit_l": 1}, "a 2 L dose above the 1 L run limit", id="settings5"),
    pytest.param({"weekly_days": 0}, "no watering days selected", id="settings6"),
])
def test_invalid_seed_is_atomic(sil: Session, settings, invalid_input):
    sil.reset(settings={"inlet": False, "run_limit_l": 42})
    before = sil.boot()
    assert not before.firmware.inletEnabled and before.firmware.runLimit == 42
    with pytest.raises(CommandError, match="invalid_argument"):
        sil.reset(settings=settings)
    with pytest.raises(CommandError, match="unknown_nvm"):
        sil.reset(nvm="missing")
    assert sil.status() == before


# Precondition
#   Monday's scheduled start is a few seconds away.
# Execution
#   Move the calendar clock to two minutes past the start. Check warning history immediately,
#   after six seconds and after a reboot.
# Expected result
#   Simulation time stays fixed during the jump. W08 appears immediately, reaches saved
#   history after a delay and survives reboot.
def test_clock_jump_and_persisted_warning(sil: Session):
    sil.reset(settings=WEEK, clock=MONDAY - timedelta(seconds=10), zone="UTC")
    before = sil.boot()
    assert sil.set_clock(MONDAY + timedelta(minutes=2)).time_us == before.time_us
    assert "W08" in sil.advance(0.1).firmware.activeAlerts
    assert not sil.nvm().alert_ids  # Pending flash writes are invisible.
    sil.advance(6)
    assert "W08" in sil.nvm().alert_ids
    sil.power_cycle()
    sil.boot()
    assert "W08" in sil.nvm().alert_ids


# Precondition
#   Use Stockholm time with the calendar initially unset.
# Execution
#   Try an unspecified time zone and an unset clock. Cross the spring clock change on 30 March
#   2025, try advancing backwards and clear the clock.
# Expected result
#   Invalid time requests fail. The local offset changes from UTC+1 to UTC+2 and clearing the
#   clock sets the reading to zero.
def test_stockholm_dst_and_unavailable_clock(sil: Session):
    with pytest.raises(ValueError, match="timezone-aware"):
        sil.set_clock(datetime(2025, 1, 1))
    with pytest.raises(ValueError, match="clock"):
        sil.advance_to(MONDAY)
    sil.boot()
    transition = datetime(2025, 3, 30, 1, tzinfo=timezone.utc)
    assert sil.set_clock(transition - timedelta(seconds=1)).firmware.offsetMinutes == 60
    assert sil.advance_to(transition).firmware.offsetMinutes == 120
    with pytest.raises(ValueError, match="target"):
        sil.advance_to(MONDAY)
    assert sil.set_clock(None).firmware.utc == 0
