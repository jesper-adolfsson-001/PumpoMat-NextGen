import json
from pathlib import Path
from tempfile import TemporaryDirectory

import pytest

from pumpomat_sil import Session
from pumpomat_sil.report import HtmlReport


# Precondition
#   The tank holds 80 L and collects rain at 60 L/min.
# Execution
#   After one second compare the volume to 81.01 L with 0.02 L tolerance. Check the pump coil
#   and time zone.
# Expected result
#   The actual 81 L passes and the comparison records both values, time and tolerance. The
#   coil is off, Stockholm is selected and the checks leave the simulation unchanged.
def test_marked_measurements(sil: Session):
    sil.reset(initial_l=80, rain_lpm=60)
    sil.record(events=[], samples=["water.volumeL"], period_us=100_000)
    after = sil.advance(1)
    assert sil.check("water.volumeL", 81.01, tolerance=0.02) == 81
    assert sil.check("hardware.pump.coil", False) is False
    assert sil.check("firmware.zone", "Europe/Stockholm") == "Europe/Stockholm"
    assert sil.checks[0] == dict(kind="value", signal="water.volumeL", at=after.time_us,
                                 expected=81.01, actual=81, tolerance=0.02, matched=True)
    assert sil.status() == after


# Precondition
#   The tank holds 150 L.
# Execution
#   Compare against 90 L, try invalid measurements, restart recording and reset the board.
# Expected result
#   The mismatch records expected and actual volumes. Invalid checks add no entries.
#   Restarting recording and resetting each clear the comparisons.
def test_comparison_failure_and_reset(sil: Session):
    with pytest.raises(AssertionError, match="expected 90.*observed 150"):
        sil.check("water.volumeL", 90)
    assert not sil.checks[0]["matched"]
    for key, target in [("water", 90), ("unknown", 0), ("water.volumeL", float("nan"))]:
        with pytest.raises(ValueError):
            sil.check(key, target)
    assert len(sil.checks) == 1
    old = sil.trace()
    sil.record(events=["low-ok"])
    assert sil.checks == ()
    assert old.points == ()
    sil.check("water.volumeL", 150)
    sil.reset()
    assert not sil.checks


# Precondition
#   Record the low float contact and feedback with a 300 microsecond response limit.
# Execution
#   Open the contact and check feedback after 250 microseconds.
# Expected result
#   The report data records the trigger at zero, the response at 250 microseconds and the
#   deadline at 300 microseconds.
def test_deadline_annotations(sil: Session):
    sil.record(events=["low-ok", "pump-contact"])
    sil.inject(low_float="open")
    sil.advance_us(250)
    trace = sil.trace()
    trace.assert_response(("pump-contact", 0), ("low-ok", 0), within_us=300)
    assert sil.checks == (dict(kind="deadline", signal="low-ok", expected=0,
                               trigger=("pump-contact", 0), start=0, at=300, observed=250),)


# Precondition
#   A report has two scenarios and text containing script tags and a Unicode symbol.
# Execution
#   Save an incomplete report after a failure, add a skipped case and save again. Also try a
#   Python file as the output path.
# Expected result
#   The report safely preserves the original text, marks completion only after both results
#   and rejects the Python file path.
def test_standalone_report_preserves_untrusted_text():
    payload = '</script><script>alert("test")</script> \u2602'
    with TemporaryDirectory(dir=Path(__file__).parents[2] / "build") as tmp:
        path = Path(tmp) / "reports" / "result.html"
        report = HtmlReport(path, ["one", "two"], {"two": {"execution": payload}})
        report.add(dict(id="one", outcome="Failed", duration=1.2, detail=payload))
        report.write(complete=False)

        def read():
            html = path.read_text(encoding="utf-8")
            assert payload not in html and "<!--SIL_DATA-->" not in html
            return json.loads(html.split('id="data" type="application/json">')[1].split("</script>")[0])

        partial = read()
        assert not partial["complete"] and len(partial["results"]) == 1
        assert partial["descriptions"]["two"]["execution"] == payload
        assert partial["results"][0]["detail"] == payload
        report.add(dict(id="two", outcome="Skipped", duration=0))
        report.write(complete=True)
        final = read()
        assert final["complete"] and [r["id"] for r in final["results"]] == final["ids"]
        with pytest.raises(ValueError):
            HtmlReport(path.with_suffix(".py"), [])
