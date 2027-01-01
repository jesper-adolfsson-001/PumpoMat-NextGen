"""End-to-end release checks against the real controller and closed water loop."""
from datetime import datetime, time, timedelta, timezone

import pytest

from pumpomat_sil import Session, weekly


SMALL_TANK = dict(capacity_l=15, high_l=12, low_l=2, hysteresis_l=0.5, pump_lpm=60)


def start(sil, **conditions):
    sil.reset(**conditions)
    sil.boot()
    sil.advance(0.1)
    sil.record(events=["pump-coil", "valve-coil"],
               samples=["water.volumeL", "water.pumpedL", "water.suppliedL",
                        "firmware.deliveredMl", "firmware.rainCreditMl"],
               period_us=500_000)


def assert_idle(state):
    for circuit in (state.hardware.valve, state.hardware.pump):
        assert not (circuit.command or circuit.coil or circuit.engaged)
    assert not (state.firmware.manualBusy or state.firmware.calibrating or state.firmware.draining)


# Precondition
#   Only 1 L is available above the low float. Each full refill adds about 10 L.
# Execution
#   Request 24 L and follow the pump and valve through every refill.
# Expected result
#   Three fills alternate with four pumping periods. The coils never overlap.
#   The pump delivers 24 L within 0.02 L and the water balance closes without overflow.
def test_multiple_refills(sil: Session):
    start(sil, initial_l=3, settings={"usable_ml": 10000}, physics=SMALL_TANK)
    sil.water(24)
    end = sil.advance(100)
    assert_idle(end)
    assert not end.firmware.activeAlerts
    trace = sil.trace()
    assert not trace.dropped
    transitions = [(p.signal, p.value) for p in trace.points if p.signal.endswith("-coil")]
    pump = [("pump-coil", 1), ("pump-coil", 0)]
    fill = [("valve-coil", 1), ("valve-coil", 0)]
    assert transitions == pump + (fill + pump) * 3
    sil.check("water.pumpedL", 24, tolerance=0.02)
    sil.check("water.volumeL", 3 + end.water.suppliedL - end.water.pumpedL, tolerance=0.001)
    assert not end.water.overflowL


# Precondition
#   The tank holds 150 L. The outlet sends 450 pulses per litre and wraps at 30,000.
# Execution
#   Request 75 L in one uninterrupted dose, enough to cross the counter boundary.
# Expected result
#   Firmware counts the full 33,750 pulses within meter resolution even though the board
#   counter wraps. Watering stops within 0.02 L of the target without an alert.
def test_dose_across_counter_wrap(sil: Session):
    start(sil, initial_l=150)
    sil.water(75)
    end = sil.advance(100)
    assert_idle(end)
    assert end.firmware.outletPulses == 30000 + end.hardware.outletCounter
    assert 33750 <= end.firmware.outletPulses <= 33759
    sil.check("water.pumpedL", 75, tolerance=0.02)
    assert not end.firmware.activeAlerts


# Precondition
#   Split 60 L across three mornings. Monday starts with 1 L usable and 7 L of rain
#   credit. Both meters are {mode}.
# Execution
#   Cross the Monday start time, let the controller refill and finish, then reboot.
# Expected result
#   The controller uses the rain credit once, records a 13 L dose as {outcome} and
#   keeps that result after reboot. Timed delivery is an estimate of physical flow.
@pytest.mark.parametrize("metered,mode,outcome", [
    pytest.param(True, "enabled", "done", id="metered"),
    pytest.param(False, "disabled", "estimated", id="timed"),
])
def test_weekly_rain_adjusted_refill(sil: Session, metered, mode, outcome):
    due = datetime(2025, 1, 6, 5, tzinfo=timezone.utc)
    plan = weekly(days=["Mon", "Wed", "Fri"], start=time(5), litres=60)
    start(sil, initial_l=31, clock=due - timedelta(seconds=10), zone="UTC", rain_mm=0.05,
          settings={**plan, "minimum10": 0, "rain_retention_permille": 1000, "usable_ml": 240000, "inlet": metered,
                    "outlet": metered, "approve_timed_weekly": not metered})
    running = sil.advance_to(due + timedelta(seconds=1))
    assert running.firmware.weeklyJob and bool(running.firmware.jobTimed) == (not metered)
    end = sil.advance(80)
    assert_idle(end)
    assert not end.firmware.activeAlerts and end.water.suppliedL > 0
    sil.trace().assert_sequence(("pump-coil", 1), ("pump-coil", 0), ("valve-coil", 1),
                                ("valve-coil", 0), ("pump-coil", 1), ("pump-coil", 0))
    saved = sil.nvm()
    assert saved.rain_mm == 0 and saved.last.outcome == outcome
    assert (saved.last.nominal_l, saved.last.deducted_l) == (20, 7)
    assert 13000 <= saved.last.delivered_ml < 13020
    # Two pump starts cost about one second of physical delivery in timed mode.
    sil.check("water.pumpedL", 13, tolerance=0.02 if metered else 1)
    sil.power_cycle()
    sil.boot()
    assert sil.nvm().last == saved.last and sil.nvm().rain_mm == 0
    assert sil.advance(5).water.pumpedL == end.water.pumpedL


# Precondition
#   The high float is wet. The roof covers 30 square metres and the lawn covers 140.
# Execution
#   Pump out 4 L, then collect rain twice as fast as the pump can drain.
#   Keep the high float wet for several seconds, then stop the rain.
# Expected result
#   Overflow raises W02 while pumping. Credit stays zero until pump-out ends.
#   The warning clears and the actual discharge earns one combined rain credit.
def test_heavy_rain_recovery(sil: Session):
    start(sil, initial_l=12, physics=SMALL_TANK, clock=datetime(2025, 1, 6, tzinfo=timezone.utc),
          settings={"usable_ml": 10000, "rain_pump_l": 2, "rain_retention_permille": 1000})
    sil.advance(1)
    sil.water(4)
    assert sil.advance(22).firmware.tankPercent == 60
    sil.rain(lpm=120)
    wet = sil.advance(3)
    assert wet.firmware.draining and not wet.hardware.valve.command
    sil.check("firmware.rainCreditMl", 0)
    full = sil.advance(5)
    assert full.water.overflowL > 0 and full.hardware.pump.engaged
    assert "W02" in full.firmware.activeAlerts
    sil.rain(lpm=0)
    end = sil.advance(8)
    assert_idle(end)
    assert not end.firmware.activeAlerts and end.water.highClosed
    assert full.firmware.rainCreditMl == wet.firmware.rainCreditMl == 0
    pumped_ml = (end.water.pumpedL - 4) * 1000
    sil.check("firmware.rainCreditMl", pumped_ml * (1 + 140 / 30), tolerance=100)


def begin_calibration(sil, **settings):
    start(sil, initial_l=5, settings={"usable_ml": 200000, **settings},
          physics={"inlet_lpm": 180, "pump_lpm": 240, "outlet_ppl": 90})
    before = sil.nvm().settings
    for _ in range(4):  # Setup, then Tank & flow meters.
        sil.press("middle")
    sil.press("right")
    sil.press("middle")  # Calibration
    sil.press("right")
    assert sil.screenshot().labels[2] == "Start"
    assert sil.press("right").firmware.calibrating
    return before


# Precondition
#   The real float span is 240 L, the saved span is 200 L and the bypass meter sends
#   90 pulses/L. Inlet metering is {in_mode} and outlet metering is {out_mode}.
# Execution
#   Start calibration below the low float. Wait for the fill and drain cycle,
#   check memory before saving, then save on the panel and reboot.
# Expected result
#   Only Save commits the result. The controller uses {span} L, stores {pulses} outlet
#   pulses/L and calculates both times per litre from the selected span.
@pytest.mark.parametrize("in_mode,out_mode,span,pulses", [
    ("on", "on", 240, 90),
    ("on", "off", 240, 450),
    ("off", "on", 200, 108),
    ("off", "off", 200, 450),
])
def test_calibration_saved_on_panel(sil: Session, in_mode, out_mode, span, pulses):
    before = begin_calibration(sil, inlet=in_mode == "on", outlet=out_mode == "on")
    assert_idle(sil.advance(200))
    assert sil.screenshot().labels == ("Discard", "", "Save")
    assert sil.nvm().settings == before
    sil.press("right")
    saved = sil.nvm().settings
    assert span * 1000 <= saved["usable_ml"] < span * 1000 + 1000
    assert saved["outlet_ppl"] == pulses and saved["inlet_ppl"] == 660
    # 240 L at 180 and 240 L/min takes 80 and 60 seconds, plus float and relay delays.
    assert saved["fill_ms_per_l"] == pytest.approx(80000 / span, abs=5)
    assert saved["drain_ms_per_l"] == pytest.approx(60000 / span, abs=5)
    sil.power_cycle()
    sil.boot()
    assert sil.nvm().settings == saved


# Precondition
#   Calibration has started below the low float with a saved 200 L tank span.
# Execution
#   Press STOP during filling, then power cycle the controller.
# Expected result
#   Filling stops, the pump stays off and the original settings survive the restart.
def test_cancel_calibration(sil: Session):
    before = begin_calibration(sil)
    assert sil.advance(2).hardware.valve.engaged
    sil.press("middle")
    assert_idle(sil.advance(1))
    sil.power_cycle()
    sil.boot()
    assert_idle(sil.advance(1))
    assert sil.nvm().settings == before


# Precondition
#   Water Now is pumping a 10 L dose with the normal 24 V supply.
# Execution
#   Drop the supply to 18 V while the relay is engaged, then restore 24 V.
# Expected result
#   The controller stays powered and signals E01. Field power cuts the pump coil.
#   Restoring power clears the alarm without restarting the interrupted dose.
def test_supply_interlock_recovery(sil: Session):
    start(sil)
    sil.water(10)
    assert sil.advance(1).hardware.pump.engaged
    low = sil.inject(voltage_mv=18000)
    assert low.hardware.logicOk and not low.hardware.fieldOk and not low.hardware.pump.coil
    trip = sil.advance(0.1)
    assert trip.firmware.ready and "E01" in trip.firmware.activeAlerts
    assert not trip.hardware.pump.engaged
    sil.clear_faults()
    end = sil.advance(8)
    assert_idle(end)
    assert end.hardware.fieldOk and not end.firmware.activeAlerts
    assert 0 < end.water.pumpedL == trip.water.pumpedL < 10


# Precondition
#   The tank is below the low float. The inlet meter is disabled, the float span is
#   10 L and filling takes 1 second per litre with a 150% timeout factor.
# Execution
#   Jam the valve closed and request 10 L. Watch the valve command across 15 seconds.
# Expected result
#   E11 stops the refill at the calculated timeout. The dry pump never starts.
def test_stuck_valve_timed_refill(sil: Session):
    start(sil, initial_l=1, physics=SMALL_TANK,
          settings={"inlet": False, "usable_ml": 10000, "fill_ms_per_l": 1000,
                    "timeout_percent": 150})
    sil.inject(valve="closed")
    sil.water(10)
    assert sil.advance(14.9).hardware.valve.command
    end = sil.advance(2)
    assert_idle(end)
    assert "E11" in end.firmware.activeAlerts and end.firmware.fillTimeout
    assert not end.water.suppliedL and not end.water.pumpedL
    trace = sil.trace()
    assert not trace.dropped and not trace.select("pump-coil")
    opened, closed = trace.assert_sequence(("valve-coil", 1), ("valve-coil", 0))
    assert 15_000_000 <= closed.time_us - opened.time_us <= 15_010_000


# Precondition
#   A 10 L job starts with a one-second no-flow delay.
# Execution
#   Block the pump, wait for shutdown, remove the blockage and acknowledge E03 in
#   Setup. Request a new 2 L job and check the saved alert history.
# Expected result
#   Repair alone leaves the error latched. Acknowledgement clears the active error,
#   the new dose succeeds and exactly one E03 remains in history.
def test_blockage_acknowledge_and_retry(sil: Session):
    start(sil, settings={"no_flow_s": 1})
    sil.water(10)
    sil.inject(pump_lpm=0)
    trip = sil.advance(2)
    assert_idle(trip)
    assert not trip.water.pumpedL and "E03" in trip.firmware.activeAlerts
    sil.clear_faults()
    assert "E03" in sil.advance(1).firmware.activeAlerts
    sil.press("middle")  # Home
    sil.press("middle")  # Setup
    sil.press("right")   # Alerts
    assert sil.screenshot().labels[1] == "Ack"
    assert not sil.press("middle").firmware.activeAlerts
    sil.press("left")
    sil.press("left")
    sil.water(2)
    end = sil.advance(6)
    assert_idle(end)
    assert not end.firmware.activeAlerts
    sil.check("water.pumpedL", 2, tolerance=0.01)
    assert sil.nvm().alert_ids.count("E03") == 1


# Precondition
#   The controller expects a 10 L float span with a 150% protection factor.
#   The physical floats are far from tripping and the {meter} meter reads double.
# Execution
#   In Test, rearm the outputs and start the {device}. Watch the measured volume
#   reach the limit while the physical tank is still between the floats.
# Expected result
#   The volume guard stops the {device} with {alert} after about 7.5 L of real
#   flow, before either the time limit or the float interlock can trip.
@pytest.mark.parametrize("meter,device,alert", [
    ("inlet", "valve", "E13"),
    ("outlet", "pump", "E14"),
])
def test_meter_overreads_volume_limit(sil: Session, meter, device, alert):
    start(sil, initial_l=150, settings={"usable_ml": 10000, "timeout_percent": 150,
                                       "fill_ms_per_l": 2000, "drain_ms_per_l": 1200})
    sil.control("enter")
    sil.control("rearm")
    sil.inject(**{f"{meter}_percent": 200})
    sil.control(f"{device}_on")
    filling = device == "valve"
    assert getattr(sil.advance(2).hardware, device).engaged
    end = sil.advance(15)
    assert_idle(end)
    assert end.water.lowClosed and end.water.highClosed
    fw = end.firmware
    assert alert in fw.activeAlerts and not (fw.fillTimeout or fw.drainTimeout)
    assert (fw.fillVolumeTrip, fw.drainVolumeTrip) == (filling, not filling)
    sil.check("water.suppliedL" if filling else "water.pumpedL", 7.5, tolerance=0.15)
