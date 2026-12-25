"""Black-box scenarios using the real controller and simulated board."""
from datetime import datetime, timedelta, timezone

import pytest

from pumpomat_sil import CommandError, Session


def start_pump(sil: Session):
    sil.reset(settings={"no_flow_s": 1})
    sil.boot()
    sil.advance(0.1)
    return sil.water(10)


# Precondition
#   The no-flow delay is one second. A 10 L job has just started.
# Execution
#   {action} Check the pump after 0.8 seconds and again one second later.
# Expected result
#   At the first check the coil is powered. Relay engaged? {engaged}. Water delivered? {flow}.
#   At the second check E03 is active and the pump command is off.
@pytest.mark.parametrize("fault,engaged,flow,action", [
    pytest.param({"pump_relay": "open"}, False, False, "Hold the pump relay open.",
                 id="fault0-False-False"),
    pytest.param({"pump_lpm": 0}, True, False, "Block the pump outlet.",
                 id="fault1-True-False"),
    pytest.param({"outlet_percent": 0}, True, True, "Suppress all outlet meter pulses.",
                 id="fault2-True-True"),
])
def test_no_flow_causes(sil: Session, fault, engaged, flow, action):
    start_pump(sil)
    sil.inject(**fault)
    running = sil.advance(0.8)
    assert running.hardware.pump.coil
    assert running.hardware.pump.engaged == engaged
    assert (running.water.pumpedL > 0) == flow
    stopped = sil.advance(1)
    assert "E03" in stopped.firmware.activeAlerts
    assert not stopped.hardware.pump.command


# Precondition
#   The pump is running and the water is above the low float.
# Execution
#   Freeze the controller, force the low float contact open and then clear the faults.
# Expected result
#   The coil loses power immediately, feedback changes after 250 microseconds and the relay
#   releases within 5 ms despite the frozen command. Clearing faults resumes the controller.
def test_float_interlock_with_frozen_firmware(sil: Session):
    start_pump(sil)
    assert sil.advance(0.6).hardware.pump.engaged
    frozen = sil.inject(frozen=True)
    sil.inject(low_float="open", at_us=frozen.time_us + 1000)
    assert sil.advance_us(999).hardware.pump.coil
    trip = sil.advance_us(1)
    assert trip.water.lowClosed and not trip.hardware.pump.contact
    assert trip.hardware.pump.sensed and not trip.hardware.pump.coil
    assert not sil.advance_us(250).hardware.pump.sensed
    stopped = sil.advance_us(5000)
    assert stopped.loops == frozen.loops
    assert stopped.hardware.pump.command and not stopped.hardware.pump.engaged
    assert sil.clear_faults().hardware.pump.contact
    assert sil.advance(0.1).loops > frozen.loops


# Precondition
#   Both float contacts start in their normal state.
# Execution
#   Force both floats open at the same instant. Set the inlet reading to 0% then 150%. Restore
#   only the high float, then clear all faults.
# Expected result
#   The controller detects conflicting floats. The 150% reading and low float fault survive
#   the first repair. Clearing all faults restores normal readings.
def test_simultaneous_faults_and_selective_recovery(sil: Session):
    start = sil.boot().time_us
    sil.inject(at_us=start + 100, high_float="open", inlet_percent=0)
    sil.inject(at_us=start + 100, low_float="open", inlet_percent=150)
    sil.inject(at_us=start + 20000, high_float="normal")
    sil.clear_faults(at_us=start + 30000)
    state = sil.advance_us(10000)
    assert state.firmware.floatConflict
    assert state.hardware.inletPercent == 150
    assert state.water.highClosed and not state.hardware.valve.contact
    partial = sil.advance_us(10000).hardware
    assert partial.lowFloat == "open" and partial.highFloat == "normal"
    assert partial.inletPercent == 150
    recovered = sil.advance_us(10000).hardware
    assert recovered.lowFloat == "normal" and recovered.inletPercent == 100


# Precondition
#   The tank holds 269 L and fills at 60 L/min.
# Execution
#   Try opening the valve before entering Test. Then enter Test, rearm, open the valve and jam
#   it open until the high float trips. Release the jam.
# Expected result
#   The first command is rejected. The high float cuts coil power but water and pulses
#   continue until the jam clears. Stop exits Test.
def test_high_float_cuts_coil_but_cannot_close_a_jammed_valve(sil: Session):
    sil.reset(initial_l=269, physics={"inlet_lpm": 60})
    sil.boot()
    sil.advance(0.1)
    with pytest.raises(CommandError, match="rejected"):
        sil.control("valve_on")
    sil.control("enter")
    sil.control("rearm")
    sil.control("valve_on")
    filling = sil.advance(0.5)
    assert filling.hardware.valve.coil and filling.water.inletLpm == 60
    sil.inject(valve="open")
    full = sil.advance(2)
    assert not full.water.highClosed and not full.hardware.valve.coil
    assert full.hardware.valve.engaged and full.water.inletLpm == 60
    assert full.hardware.inletCounter > filling.hardware.inletCounter
    sil.inject(valve="normal")
    assert sil.advance(0.3).water.inletLpm == 0
    assert not sil.stop().firmware.testing


# Precondition
#   The tank has 1 L of space left. The off-flow warning threshold is 1 L.
# Execution
#   Jam the unpowered valve open at 60 L/min for three seconds, then clear the fault.
# Expected result
#   Of the 3 L supplied, 2 L overflow. Warning W05 appears and inflow stops after the repair.
def test_jammed_valve_and_overflow(sil: Session):
    sil.reset(initial_l=299, physics={"inlet_lpm": 60}, settings={"off_flow_l": 1})
    sil.boot()
    sil.inject(valve="open")
    overflow = sil.advance(3)
    assert not overflow.hardware.valve.command and overflow.hardware.valve.engaged
    assert not overflow.water.highClosed
    assert overflow.water.overflowL == pytest.approx(2)
    assert "W05" in overflow.firmware.activeAlerts
    sil.clear_faults()
    assert sil.advance(1).water.suppliedL == 3


# Precondition
#   The tank holds 400 L. The physical outlet meter produces 100 pulses/L and the pump
#   delivers 60 L/min.
# Execution
#   Force the pump relay closed for one second with the meter reading 200%, then clear the
#   fault.
# Expected result
#   The pump runs without a command, removes 1 L and produces 200 pulses. The saved setting
#   stays at 450 pulses/L. The relay releases after repair.
def test_physical_calibration_and_welded_relay(sil: Session):
    sil.reset(initial_l=400, physics={"capacity_l": 500, "high_l": 450, "low_l": 50,
                                    "outlet_ppl": 100, "pump_lpm": 60, "startup_ms": 0})
    sil.boot()
    sil.inject(pump_relay="closed", outlet_percent=200)
    state = sil.advance(1)
    assert not state.hardware.pump.command and state.hardware.pump.engaged
    assert state.water.volumeL == 399 and state.water.pumpedL == 1
    assert state.hardware.outletCounter == 200
    assert sil.nvm().settings["outlet_ppl"] == 450
    assert not sil.clear_faults().hardware.pump.engaged


# Precondition
#   Start with 80 L, a 60 L/min pump and a 6 L/min leak.
# Execution
#   Force the pump on. After one second halve its flow, double the leak and add rain at 90
#   L/min. Clear faults after two seconds.
# Expected result
#   After three seconds the tank holds 81.1 L. Rain added 3 L, the pump removed 1.5 L and 0.4
#   L leaked. Rain continues after faults clear.
def test_leak_rain_and_restriction_preserve_water_balance(sil: Session):
    sil.reset(initial_l=80, physics={"pump_lpm": 60, "leak_lpm": 6, "startup_ms": 0})
    sil.inject(pump_relay="closed")
    sil.inject(at_us=1_000_000, pump_lpm=30, leak_lpm=12, rain_lpm=90)
    sil.clear_faults(at_us=2_000_000)
    w = sil.advance(3).water
    assert w.pumpedL == pytest.approx(1.5)
    assert w.leakedL == pytest.approx(0.4)
    assert w.collectedL == pytest.approx(3)
    assert w.volumeL == pytest.approx(81.1)
    assert w.pumpRateLpm == 60 and w.leakRateLpm == 6 and w.rainLpm == 90


# Precondition
#   Field power trips below 20 V and recovers at 22 V.
# Execution
#   Ramp from 24 V to 18 V, raise the voltage through 21 V to 22 V, then briefly dip to 18 V.
#   Disconnect and restore the field supply.
# Expected result
#   Logic stays powered at 18 V. Field power recovers at 22 V, the dip triggers E01 and
#   disconnection removes field power. Clearing faults restores 24 V.
def test_power_profile_and_hysteresis(sil: Session):
    sil.reset(thresholds={"monitor": (20000, 22000)})
    sil.boot()
    sil.inject(voltage_mv=18000, ramp_us=100000)
    assert sil.advance(0.05).hardware.millivolts == 21000
    low = sil.advance(0.05)
    assert low.hardware.logicOk and not low.hardware.fieldOk
    assert not sil.inject(voltage_mv=21000).hardware.fieldOk
    assert sil.inject(voltage_mv=22000).hardware.fieldOk
    assert not sil.inject(voltage_mv=18000, dip_us=50000).hardware.fieldOk
    assert "E01" in sil.advance(0.04).firmware.activeAlerts
    assert sil.advance(0.01).hardware.millivolts == 22000
    assert not sil.inject(field_connected=False).hardware.fieldOk
    assert sil.clear_faults().hardware.millivolts == 24000


# Precondition
#   The controller has booted with a UTC clock.
# Execution
#   Remove field power while USB supplies the board. Disconnect USB at six seconds and restore
#   normal power at seven seconds.
# Expected result
#   USB maintains 5 V. Losing both supplies stops the controller and prevents stepping. By
#   twelve seconds it has rebooted with UTC preserved.
def test_brownout_and_usb(sil: Session):
    clock = datetime(2025, 1, 1, tzinfo=timezone.utc)
    sil.reset(clock=clock, zone="UTC")
    sil.boot()
    usb = sil.inject(voltage_mv=0, usb=True)
    assert usb.hardware.railMv == 5000 and not usb.hardware.converter
    assert usb.firmware.ready
    sil.inject(at_us=6_000_000, usb=False)
    sil.clear_faults(at_us=7_000_000)
    off = sil.advance_to(clock + timedelta(seconds=6))
    assert not off.hardware.logicOk and not off.firmware.ready
    assert off.loops == 0 and not off.hardware.left
    with pytest.raises(CommandError, match="not_ready"):
        sil.step()
    on = sil.advance_to(clock + timedelta(seconds=12))
    assert on.firmware.ready and on.firmware.zone == "UTC"
    assert on.time_us == 12_000_000


# Precondition
#   The board is running with no water being pumped.
# Execution
#   Press and release the left key. Inject 30,001 inlet pulses and four outlet pulses in two
#   batches with 50% outlet sensitivity.
# Expected result
#   The key press registers. The inlet counter wraps to 1 and the outlet counts 2 pulses. No
#   physical water moves.
def test_electrical_pulses_and_key_levels(sil: Session):
    sil.boot()
    assert sil.inject(left=True).hardware.left
    sil.inject(left=False)
    h = sil.inject(inlet_pulses=29999, outlet_percent=50, outlet_pulses=3).hardware
    assert h.inletCounter == 29999 and h.outletCounter == 1
    h = sil.inject(inlet_pulses=2, outlet_pulses=1).hardware
    assert h.inletCounter == 1 and h.outletCounter == 2
    assert sil.status().water.pumpedL == 0


# Precondition
#   Start from a known running board.
# Execution
#   Try invalid faults, float levels and voltage thresholds. Queue a future freeze, then reset
#   and reboot.
# Expected result
#   Every invalid request is rejected without changing the board. The queued freeze never
#   occurs after reset.
def test_invalid_changes_are_atomic_and_reset_discards_events(sil: Session):
    before = sil.boot()
    for patch in ({"voltage_mv": 0, "outlet_percent": 201}, {"pump_relay": "bad"},
                  {"rain_lpm": -1}, {"at_us": 0, "frozen": True}, {"usb": 1},
                  {"inlet_percent": 1.5}, {"ramp_us": 100}, {}):
        with pytest.raises(CommandError, match="invalid_argument"):
            sil.inject(**patch)
    with pytest.raises(CommandError, match="invalid_argument"):
        sil.reset(physics={"high_l": 20})
    with pytest.raises(CommandError, match="invalid_argument"):
        sil.reset(thresholds={"converter": (10000, 9000)})
    assert sil.status() == before
    sil.inject(at_us=before.time_us + 100, frozen=True)
    sil.reset()
    sil.boot()
    assert not sil.advance(1).hardware.frozen
