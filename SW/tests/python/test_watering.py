import pytest

from pumpomat_sil import Session


# Precondition
#   The tank holds 150 L and no rain is falling.
# Execution
#   Request 2 L with Water Now. Check the pump at startup, after one second and after five
#   seconds.
# Expected result
#   The relay engages after the command and releases automatically. The pump delivers 2 L
#   within 0.01 L, the tank loses that amount and no alerts appear.
def test_water_now(sil: Session):
    # Preconditions
    sil.reset(initial_l=150, rain_lpm=0)
    sil.boot()
    sil.advance(0.1)

    sil.record(events=["pump-coil", "pump-relay"], samples=[
        "water.pumpedL", "firmware.deliveredMl", "water.outletLpm", "water.volumeL"
    ], period_us=50_000)

    # Actions
    start = sil.water(litres=2)
    running = sil.advance(1)
    end = sil.advance(4)

    # Compare firmware measurements with relay state and physical delivery.
    assert start.hardware.pump.command
    assert not start.hardware.pump.engaged
    assert running.hardware.pump.engaged
    assert running.firmware.manualBusy
    assert not end.firmware.manualBusy
    assert not end.hardware.pump.engaged
    assert end.firmware.deliveredMl >= 2000
    sil.check("water.pumpedL", 2, tolerance=0.01)
    assert end.water.volumeL == pytest.approx(150 - end.water.pumpedL)
    assert not end.firmware.activeAlerts


# Precondition
#   The controller has finished starting up.
# Execution
#   Use Water, Review and Start on the panel. Stop the job after one second.
# Expected result
#   Water flows before Stop. The job ends, the relay releases and the pumped volume stops
#   increasing.
def test_panel_start_and_stop(sil: Session):
    sil.boot()
    sil.advance(0.1)
    sil.press("left")    # Water
    sil.press("middle")  # Review
    assert sil.press("right").firmware.manualBusy  # Start
    assert sil.advance(1).water.pumpedL > 0
    sil.stop()
    stopped = sil.advance(2)
    assert not stopped.firmware.manualBusy
    assert not stopped.hardware.pump.engaged
    assert sil.advance(1).water.pumpedL == stopped.water.pumpedL


# Precondition
#   Start with 100 L in the tank.
# Execution
#   Collect rain at {rate} L/min for ten seconds, then stop the rain and wait one second.
# Expected result
#   The collected volume equals one sixth of the per-minute rate. The tank holds 100 L plus
#   exactly that amount.
@pytest.mark.parametrize("rate", [0, 3, 90])
def test_collected_rain(sil: Session, rate: float):
    sil.reset(initial_l=100)
    sil.boot()
    sil.record(samples=["water.volumeL", "water.collectedL", "water.rainLpm"])
    sil.rain(lpm=rate)
    wet = sil.advance(10)
    sil.rain(lpm=0)
    sil.advance(1)
    assert wet.water.collectedL == pytest.approx(rate / 6)
    sil.check("water.volumeL", 100 + rate / 6, tolerance=0.0001)
