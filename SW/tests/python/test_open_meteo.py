"""Test the desktop HTTP adapter without contacting any public API."""
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from threading import Thread
import time

import pytest

from pumpomat_sil import Session

NOW = datetime(2025, 1, 6, 5, tzinfo=timezone.utc)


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
            if self.server.response is None:
                time.sleep(1)
                return
            body = json.dumps(self.server.response).encode()
            self.send_response(self.server.status)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        server.response, server.status = sample(), 200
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
