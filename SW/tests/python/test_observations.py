import csv
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import zlib

import pytest

from pumpomat_sil import CommandError, Session


# Precondition
#   Record the low float contact, coil, feedback and relay during a 10 L job.
# Execution
#   Freeze the controller and open the low float contact while pumping. Check signal order and
#   response deadlines, then stop recording.
# Expected result
#   The coil drops instantly, feedback changes after 250 microseconds and the relay releases
#   after exactly 5 ms. Stricter or missing responses fail and the stopped trace stays fixed.
def test_exact_interlock_timing(sil: Session):
    sil.boot()
    sil.advance(0.1)
    sil.record(events=["pump-coil", "pump-contact", "pump-relay", "low-ok"])
    sil.water(10)
    now = sil.advance(0.7).time_us
    sil.inject(at_us=now + 137, low_float="open", frozen=True)
    sil.advance(0.1)
    trace = sil.trace(stop=True)
    trip, coil, sensed, relay = trace.assert_sequence(
        ("pump-contact", 0), ("pump-coil", 0), ("low-ok", 0), ("pump-relay", 0))
    assert trip.time_us == coil.time_us == now + 137
    assert sensed.time_us - trip.time_us == 250
    assert relay.time_us - trip.time_us == 5000
    assert trace.assert_response(("pump-contact", 0), ("pump-relay", 0),
                                 within_us=5000) == (5000,)
    with pytest.raises(AssertionError, match="took 5000 us"):
        trace.assert_response(("pump-contact", 0), ("pump-relay", 0), within_us=4999)
    with pytest.raises(AssertionError, match="No trigger"):
        trace.assert_response(("pump-contact", 1), ("pump-relay", 1), within_us=1)
    with pytest.raises(AssertionError, match="Missing"):
        trace.assert_sequence(("pump-contact", 0), ("pump-relay", 1))
    sil.clear_faults()
    sil.advance(1)
    assert sil.trace() == trace


# Precondition
#   Record the low float contact and its feedback.
# Execution
#   Open the contact twice with a recovery between trips. Check the second response
#   immediately and again after 250 microseconds.
# Expected result
#   The first response cannot satisfy both trips. Once feedback arrives, each trip has its own
#   250 microsecond response.
def test_every_trigger_requires_its_own_response(sil: Session):
    sil.record(events=["pump-contact", "low-ok"])
    sil.inject(low_float="open")
    sil.advance_us(500)
    sil.inject(low_float="normal")
    sil.advance_us(500)
    sil.inject(low_float="open")
    with pytest.raises(AssertionError, match="Deadline 1250"):
        sil.trace().assert_response(("pump-contact", 0), ("low-ok", 0), within_us=250)
    sil.advance_us(250)
    assert sil.trace().assert_response(("pump-contact", 0), ("low-ok", 0),
                                       within_us=250) == (250, 250)


# Precondition
#   Start with 150 L and rain at 60 L/min. Sample every half second.
# Execution
#   Remove power from 0.5 to 1.5 seconds. Read the recording at two seconds and reset.
# Expected result
#   Five samples show the power changes at the correct instants and a steady rise to 152 L.
#   Reset clears time and recorded samples.
def test_sample_order_and_clock_across_outage(sil: Session):
    sil.reset(rain_lpm=60)
    sil.record(events=[], samples=["hardware.logicOk", "water.volumeL", "firmware.ready"],
               period_us=500_000)
    sil.inject(at_us=500_000, voltage_mv=0)
    sil.clear_faults(at_us=1_500_000)
    sil.advance(2)
    trace = sil.trace()
    assert [p.time_us for p in trace.select("water.volumeL")] == list(range(0, 2_000_001, 500_000))
    assert [p.value for p in trace.select("water.volumeL")] == [150, 150.5, 151, 151.5, 152]
    assert [p.value for p in trace.select("hardware.logicOk")] == [True, False, False, True, True]
    assert all(p.value == 0 for p in trace.select("firmware.ready"))
    assert sil.reset().time_us == 0
    assert sil.trace().points == ()


# Precondition
#   Use identical starting conditions for two 2 L jobs.
# Execution
#   Run once without recording and once sampling pumped water and coil power every 23,007
#   microseconds.
# Expected result
#   Both runs finish in exactly the same state. The recording shows at least 2 L pumped.
def test_recording_does_not_change_results(sil: Session):
    def scenario(record):
        sil.reset()
        if record:
            sil.record(samples=["water.pumpedL", "hardware.pump.coil"], period_us=23_007)
        sil.boot()
        sil.advance(0.1)
        sil.water(2)
        return sil.advance(5)

    assert scenario(False) == scenario(True)
    assert sil.trace().select("water.pumpedL")[-1].value >= 2


# Precondition
#   A recording holds only two tank readings sampled every millisecond.
# Execution
#   Collect four readings, check the incomplete trace, try invalid recording options and start
#   a new LED recording.
# Expected result
#   Only the newest two readings remain. Checks report two lost samples. Invalid requests
#   preserve the trace and the new recording contains only LED changes.
def test_capacity_and_invalid_recording(sil: Session):
    sil.record(events=[], samples=["water.volumeL"], period_us=1000, capacity=2)
    sil.advance_us(3000)
    trace = sil.trace()
    assert trace.dropped == 2
    assert [p.time_us for p in trace.points] == [2000, 3000]
    with pytest.raises(AssertionError, match="lost 2"):
        trace.assert_sequence(("water.volumeL", 150))
    for args in ({"capacity": 0}, {"samples": ["hardware.missing"]},
                 {"period_us": 1}, {"events": []}, {"events": ["led", "led"]}):
        with pytest.raises(CommandError, match="invalid_argument"):
            sil.record(**args)
    assert sil.trace() == trace
    sil.record(events=["led"])
    sil.boot()
    sil.advance(3)
    assert sil.trace().points and all(p.signal == "led" for p in sil.trace().points)


# Precondition
#   The valve will jam open at 12,345 microseconds.
# Execution
#   Wait for opening exactly until the scheduled instant, then allow ten more microseconds for
#   closing.
# Expected result
#   Opening at the deadline succeeds. Waiting for closure fails at 12,355 microseconds without
#   overshooting.
def test_virtual_wait_includes_deadline(sil: Session):
    sil.inject(at_us=12345, valve="open")
    state = sil.wait_until(lambda s: s.hardware.valve.engaged, timeout_us=12345, step_us=1000)
    assert state.time_us == 12345
    with pytest.raises(AssertionError, match="valve closes not met by 12355"):
        sil.wait_until(lambda s: not s.hardware.valve.engaged, timeout_us=10,
                       description="valve closes")
    assert sil.status().time_us == 12355


# Precondition
#   The display starts black.
# Execution
#   Capture the splash and home screens, start a 10 L job and export the running display,
#   controller state and signal trace.
# Expected result
#   The screens differ and Home shows Water, Setup and Stats. The saved image, labels and time
#   match the live display. The trace includes the pump relay and export leaves the simulation
#   unchanged.
def test_screens_and_evidence(sil: Session):
    assert not any(sil.screenshot().rgb)
    sil.advance(2)
    splash = sil.screenshot()
    assert any(splash.rgb)
    sil.boot()
    home = sil.screenshot()
    assert home.labels == ("Water", "Setup", "Stats.")
    assert home.rgb != splash.rgb
    assert home.pixel(5, 68) == (0, 255, 0)
    sil.advance(0.1)
    sil.water(10)
    before = sil.advance(0.7)
    frame = sil.screenshot()
    assert frame.rgb != home.rgb and frame.revision > home.revision
    with TemporaryDirectory(dir=Path(__file__).parents[2] / "build") as directory:
        sil.save_evidence(directory)
        root = Path(directory)
        png = (root / "tft.png").read_bytes()
        assert png.startswith(b"\x89PNG\r\n\x1a\n")
        rows = zlib.decompress(png[png.index(b"IDAT") + 4:])
        assert rows == b"".join(b"\0" + frame.rgb[i:i + 480] for i in range(0, len(frame.rgb), 480))
        metadata = json.loads((root / "state.json").read_text(encoding="utf-8"))
        assert metadata["state"]["time_us"] == before.time_us
        assert metadata["labels"] == list(frame.labels)
        with (root / "trace.csv").open(encoding="utf-8", newline="") as stream:
            assert any(row["signal"] == "pump-relay" for row in csv.DictReader(stream))
    assert sil.status() == before and sil.screenshot() == frame
