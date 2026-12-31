"""Test the desktop HTTP adapter without contacting any public API."""
from datetime import datetime, timedelta, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from threading import Thread
import time
from urllib.parse import parse_qs, urlsplit

import pytest

from pumpomat_sil import Session

NOW = datetime(2025, 1, 6, 5, tzinfo=timezone.utc)
ET0 = "et0_fao_evapotranspiration"


def sample():
    return dict(
        latitude=0, longitude=0, utc_offset_seconds=0,
        hourly_units=dict(time="unixtime", rain="mm", showers="mm", precipitation_probability="%"),
        hourly=dict(time=[int(NOW.timestamp()) + 3600 * i for i in range(104)],
                    rain=[0, 1.25] + [0] * 102, showers=[0, 0.75] + [0] * 102,
                    precipitation_probability=[80] * 104,
                    precipitation=[9] * 104, snowfall=[7] * 104))


@pytest.fixture
def weather_server(sil):
    if "forecast_fixture" not in sil.commands:
        pytest.skip("Desktop network adapter unavailable")

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def do_GET(self):
            query = parse_qs(urlsplit(self.path).query)
            self.server.queries.append(query)
            daily = query.get("hourly") == [ET0]
            response = self.server.et0 if daily else self.server.response
            if response is None:
                time.sleep(1)
                return
            body = json.dumps(response).encode()
            self.send_response(self.server.et0_status if daily else self.server.status)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        server.response, server.status = sample(), 200
        server.queries, server.et0, server.et0_status = [], None, 200
        thread = Thread(target=server.serve_forever, args=(.02,), daemon=True)
        thread.start()
        try:
            sil.reset(clock=NOW, zone="UTC", settings={"forecast_enabled": True})
            sil.boot()
            sil.forecast_fixture(server.server_port, timeout_ms=500)
            yield server
        finally:
            server.shutdown()
            thread.join()


def result(sil):
    deadline = time.monotonic() + 4
    while time.monotonic() < deadline:
        state = sil.advance(.05).weather
        if not state.busy:
            return state
        time.sleep(.01)
    pytest.fail("Weather request did not complete")


# Precondition
#   An hourly service includes snow and total precipitation alongside liquid rain.
# Execution
#   Fetch, corrupt a response, then restore the service with dry hours.
# Expected result
#   Only rain plus showers qualify. Invalid responses preserve the last usable forecast.
@pytest.mark.parametrize("fault", ["missing", "length", "null", "units", "gap", "probability",
                                   "negative", "location", "offset", "oversize", "timeout", "429", "503"])
def test_live_weather_cache(sil: Session, weather_server, fault):
    server = weather_server
    first = result(sil)
    assert first.successes == 1 and 1990 <= first.rainUm <= 2000
    data = server.response["hourly"]
    error = "Invalid data"
    if fault == "missing":
        del data["showers"]
    elif fault == "length":
        data["rain"].pop()
    elif fault == "null":
        data["showers"][-1] = None
    elif fault == "units":
        server.response["hourly_units"]["rain"] = "inch"
    elif fault == "gap":
        data["time"][90] += 3600
    elif fault == "probability":
        data["precipitation_probability"][3] = 30.5
    elif fault == "negative":
        data["rain"][10] = -1
    elif fault == "location":
        server.response["latitude"] = 100
    elif fault == "offset":
        server.response["utc_offset_seconds"] = 15 * 3600
    elif fault == "oversize":
        error, server.response = "Too large", "x" * 40000
    elif fault == "timeout":
        error, server.response = "Timeout", None
    else:
        server.status = int(fault)
        error = "Rate limited" if fault == "429" else "HTTP error"
    sil.forecast()
    failed = result(sil)
    assert failed.state == error and failed.failures == 1
    assert failed.updatedUtc == first.updatedUtc and failed.rainUm > 1900
    server.status, server.response = 200, sample()
    server.response["hourly"]["precipitation_probability"] = [0] * 104
    sil.forecast()
    recovered = result(sil)
    assert recovered.successes == 2 and recovered.rainUm == 0


def losses(end=NOW.replace(hour=0), hours=168):
    return dict(latitude=0, longitude=0, utc_offset_seconds=0,
                hourly_units={"time": "unixtime", ET0: "mm"},
                hourly={"time": [int(end.timestamp()) - i*3600 for i in reversed(range(hours))],
                        ET0: [0.1]*hours})


def start_et0(sil, server, now=NOW, zone="UTC", automatic=True):
    sil.reset(clock=now, zone=zone, settings=dict(forecast_enabled=True, et0_automatic=automatic,
              weekly_enabled=True, weekly_minute=360, water_area10=1000, run_limit_l=1500))
    sil.boot()
    sil.forecast_fixture(server.server_port, timeout_ms=500)


def et0_result(sil, count=1):
    deadline = time.monotonic() + 4
    while time.monotonic() < deadline:
        state = sil.advance(.05)
        if state.weather.et0Requests >= count and not state.weather.et0Busy:
            return state
        time.sleep(.01)
    pytest.fail("ET0 fetch did not complete")


# Precondition
#   A manual schedule and an enabled forecast share one loopback service.
# Execution
#   Load hourly ET0 and cross midnight to close a monitored date.
# Expected result
#   The fixed dose is unchanged and the completed day contributes 1.92 mm.
def test_live_et0_manual_history(sil: Session, weather_server):
    server = weather_server
    server.et0 = losses()
    start_et0(sil, server, automatic=False)
    state = et0_result(sil)
    assert state.firmware.nextNominalLitres == 500 and state.weather.et0Source == "manual"
    tomorrow = NOW.replace(hour=0) + timedelta(days=1)
    server.et0 = losses(tomorrow)
    sil.set_clock(tomorrow)
    et0_result(sil, 2)
    sil.advance(.2)
    sil.stats("year", et0_days=1, et0_um=1920, target_modes=1)


# Precondition
#   The loopback client can fetch a complete dry-loss grid and a wet forecast.
# Execution
#   Enable the automatic schedule, retrieve ET0 and refresh rain again.
# Expected result
#   One UTC request supplies the preview. Rain refresh does not refetch ET0.
def test_live_et0_preview(sil: Session, weather_server):
    server = weather_server
    server.et0 = losses()
    start_et0(sil, server)
    state = et0_result(sil)
    w = state.weather
    assert w.et0Source == "calculated" and w.et0Total100 == 1680 and w.et0Target10 == 134
    assert state.firmware.nextNominalLitres == 447 and 1990 <= w.rainUm <= 2000
    assert len(server.queries) == 2
    request = server.queries[-1]
    assert request["timezone"] == ["GMT"] and request["hourly"] == [ET0]
    assert request["start_hour"] == ["2024-12-30T01:00"]
    assert request["end_hour"] == ["2025-01-06T00:00"]
    assert request["timeformat"] == ["unixtime"]
    sil.forecast()
    assert result(sil).successes == 2
    assert sil.advance(.2).weather.et0Requests == 1
    assert len(server.queries) == 3


# Precondition
#   The Stockholm calendar includes a short spring day or long autumn day.
# Execution
#   Return exactly the hourly intervals ending at local midnight.
# Expected result
#   Every hour is counted once, even though UTC midnight differs from local midnight.
@pytest.mark.parametrize("end,hours", [(datetime(2025, 3, 30, 22, tzinfo=timezone.utc), 167),
                                       (datetime(2025, 10, 26, 23, tzinfo=timezone.utc), 169)])
def test_live_et0_midnights(sil: Session, weather_server, end, hours):
    server = weather_server
    server.et0 = losses(end, hours)
    server.status = 503  # Rain failure must leave the ET0 path available.
    start_et0(sil, server, end+timedelta(hours=2), "Europe/Stockholm")
    w = et0_result(sil).weather
    assert w.failures == 1 and w.et0Total100 == hours*10
    assert server.queries[-1]["end_hour"] == [end.strftime("%Y-%m-%dT%H:00")]


# Precondition
#   The rain service succeeds but the ET0 response is unusable.
# Execution
#   Check the fallback, then let the independent five-minute retry succeed.
# Expected result
#   Rain stays valid. The saved weekly target remains intact throughout.
@pytest.mark.parametrize("fault", ["missing", "gap", "shift", "negative", "units", "null",
                                   "overflow", "timezone", "too-large", "timeout", "429"])
def test_live_et0_fault(sil: Session, weather_server, fault):
    server = weather_server
    server.et0 = losses()
    hourly = server.et0["hourly"]
    if fault == "missing":
        hourly[ET0].pop()
    elif fault == "gap":
        hourly["time"][2] = hourly["time"][1]
    elif fault == "shift":
        hourly["time"] = [t-3600 for t in hourly["time"]]
    elif fault == "negative":
        hourly[ET0][0] = -0.1
    elif fault == "units":
        server.et0["hourly_units"][ET0] = "inch"
    elif fault == "null":
        hourly[ET0][1] = None
    elif fault == "overflow":
        hourly[ET0] = [100]*168
    elif fault == "timezone":
        server.et0["utc_offset_seconds"] = 3600
    elif fault == "too-large":
        server.et0["padding"] = "x"*8192
    elif fault == "timeout":
        server.et0 = None
    else:
        server.et0_status = 429
    start_et0(sil, server)
    state = et0_result(sil)
    assert state.weather.et0Source == "fallback" and state.firmware.nextNominalLitres == 500
    assert state.weather.successes == 1 and state.weather.failures == 0 and state.weather.rainUm > 1900
    server.et0, server.et0_status = losses(), 200
    sil.set_clock(NOW+timedelta(minutes=6))
    assert et0_result(sil, 2).weather.et0Total100 == 1680
    assert sil.nvm().settings["weekly_target"] == 150
