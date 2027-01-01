# /// script
# requires-python = ">=3.10"
# dependencies = ["playwright==1.55.0"]
# ///
"""Run uv run tests/web_shell.py after a Release build. Uses installed Microsoft Edge."""
import argparse
from datetime import datetime, timedelta, timezone
from pathlib import Path
import subprocess
import time

from playwright.sync_api import expect, sync_playwright


def auth_request(req, origin):
    if req.method != "POST" or not req.url.startswith(origin + "/api/v1/access/"):
        return False
    assert req.headers.get("origin") == origin
    assert req.url.split("/")[-1] in ("login", "logout")
    return True


def exercise(browser, origin, key, output):
    context = browser.new_context(viewport={"width": 1200, "height": 800})
    page = context.new_page()
    errors, requests, polls = [], [], []
    page.on("pageerror", lambda exc: errors.append(str(exc)))
    mode = "normal"

    def intercept(route):
        request = route.request
        requests.append(request.url)
        if auth_request(request, origin):
            return route.continue_()
        if not request.url.startswith(origin + "/") or request.method != "GET":
            errors.append("Unexpected external request or write")
            return route.abort()
        if key in request.url or ("/app/" in request.url and "x-pumpomat-key" in request.headers):
            errors.append("Credential sent outside API headers")
        if mode == "revoked" and request.url.endswith("/info"):
            return route.fulfill(status=403, json={})
        if mode == "unsupported" and request.url.endswith("/info"):
            return route.fulfill(json={"apiVersion": 2, "features": ["status"]})
        if mode == "corrupt" and "/api/v1/stats/" in request.url:
            return route.fulfill(json={"page": 0, "pages": 1, "state": "corrupt", "bars": []})
        if request.url.endswith("/status"):
            polls.append((time.monotonic(), 0.70 if mode == "running" else 1.9))
            if mode == "offline":
                return route.fulfill(status=503, json={})
            if mode in ("fault", "running", "dry", "draining", "unknown", "conflict", "unpowered"):
                # Derive exceptional UI states from an actual controller response.
                data = route.fetch().json()
                if mode == "unknown":
                    data.update(tankPercent=-1)
                elif mode == "conflict":
                    data.update(tankPercent=-1, lowClosed=0, highClosed=0, floatConflict=1)
                elif mode == "unpowered":
                    data.update(tankPercent=-1, field=0, lowClosed=0, highClosed=0)
                elif mode == "draining":
                    data.update(tankPercent=25, pump=1, outletEnabled=1)
                    data["home"].update(outletRate10=123)
                elif mode == "fault":
                    data.update(tankPercent=-1, outletTrip=1, activeAlerts="W07 E03")
                    data["home"].update(forecastState="stale", forecastUm=-1, localMinute=-1)
                elif mode == "running":
                    data.update(tankPercent=100, highClosed=0, outletEnabled=0, pump=1,
                                manualBusy=1, manualStatus="Timed watering", requestedLitres=50,
                                deliveredMl=4250, nextOutcome="deferred", nextLitres=0)
                    data["home"].update(outletRate10=356, forecastState="clock", forecastUm=-1)
                else:
                    data.update(tankPercent=0, lowClosed=0, valve=1)
                    data["home"].update(forecastState="ready", forecastUm=0, inletRate10=123)
                return route.fulfill(json=data)
        return route.continue_()

    context.route("**/*", intercept)
    page.goto(origin + "/app/")
    field = page.get_by_label("Web password", exact=True)
    state = page.locator("#state")

    def login(value):
        field.fill(value)
        page.get_by_role("button", name="Connect", exact=True).click()

    def capture(name):
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
        page.screenshot(path=output / (name + ".png"), full_page=True)

    def floats(high, low):
        expect(page.locator("#highFloat")).to_have_attribute("data-state", high)
        expect(page.locator("#lowFloat")).to_have_attribute("data-state", low)
        expect(page.locator(".tankBody svg")).to_have_accessible_name(
            f"High float {high}, low float {low}")

    expect(state).to_have_text("Disconnected")
    capture("desktop-login")
    login("invalid")
    expect(page.get_by_role("alert")).to_contain_text("rejected")
    mode = "unsupported"
    login(key)
    expect(page.get_by_role("alert")).to_contain_text("Incompatible")
    mode = "normal"
    login(key)
    expect(state).to_have_text("Connected")
    expect(page.locator("#title")).to_have_text("Home")
    expect(page.locator("#tankPercent")).to_have_text("65%")
    expect(page.locator("#volume")).to_contain_text("156 of 240 L")
    assert page.evaluate("""() => {
        const now = Date.now;
        try {
            return [1999, 2000].map(ms => {
                Date.now = () => lastRead + ms;
                updateAge();
                return document.querySelector('#age').textContent;
            });
        } finally { Date.now = now; updateAge(); }
    }""") == ["Updated just now", "Updated 2 s ago"]
    expect(page.locator("#forecast")).to_have_text("2.0 mm")
    expect(page.locator("#credit")).to_have_text("1.0 mm")
    expect(page.locator("#lastWhen")).to_contain_text("05:30")
    expect(page.locator("#lastAmount")).to_have_text("120 L · 1.5 mm")
    expect(page.locator("#lastReason")).to_have_text("Delivered")
    expect(page.locator("#when")).to_contain_text("05:00")
    expect(page.locator("#amount")).to_have_text("280 L · 2 mm")
    expect(page.locator("#alerts")).to_be_hidden()
    expect(page.locator("#level")).to_have_css("visibility", "visible")
    expect(page.locator("#uncertain")).to_have_css("visibility", "hidden")
    expect(page.locator("#level .ripple")).to_have_css("animation-name", "ripple")
    page.emulate_media(reduced_motion="reduce")
    expect(page.locator("#level .ripple")).to_have_css("animation-name", "none")
    expect(page.locator("#level")).to_have_css("transition-duration", "0s")
    page.emulate_media(reduced_motion="no-preference")
    floats("dry", "wet")
    capture("desktop-home")
    for width in [1200, 390, 320]:
        page.set_viewport_size({"width": width, "height": 780})
        for name in ["Schedule", "Stats", "Forecast", "Setup", "Home"]:
            page.get_by_role("link", name=name, exact=True).click()
            expect(page.locator("#title")).to_have_text(name)
            assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
            assert key not in page.content()
        if width == 390:
            assert page.locator(".next").last.bounding_box()["y"] + page.locator(".next").last.bounding_box()["height"] <= page.locator("nav").bounding_box()["y"]
            capture("mobile-home")
    assert page.evaluate("localStorage.length + sessionStorage.length") == 0
    assert not context.cookies()
    # Browser navigation only reads synthetic history. The fixture covers January and December.
    page.get_by_role("link", name="Stats").click()
    bars = page.locator("#barPlot button")
    expect(bars).to_have_count(7)
    expect(page.locator("#historyValue")).to_have_text("≈ 4.71 mm")
    expect(page.locator("#historyAmounts")).to_contain_text("Fixed target")
    expect(page.locator("#historyCoverage")).to_contain_text("Manual")
    expect(bars.nth(5).locator("svg line")).to_have_count(4)
    expect(bars.nth(6).locator("svg line")).to_have_count(2)
    for width in (1200, 320, 390):
        page.set_viewport_size({"width": width, "height": 830})
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
        if width != 320:
            capture(("desktop" if width == 1200 else "mobile") + "-stats")
        if width == 390:
            box = page.locator("#historyValue").bounding_box()
            assert box["y"] + box["height"] <= page.locator("nav").bounding_box()["y"]
    bars.nth(2).click()
    expect(page.locator("#historyValue")).to_have_text("No recorded activity")
    expect(page.locator("#historyAmounts")).to_contain_text("Scheduled")
    page.locator("#latest").click()
    expect(page.locator("#historyValue")).to_have_text("≈ 4.71 mm")
    for metric, value in (("rain","≈ 1 mm"), ("tap","350 L"), ("pumpOut","30 L"), ("watering","≈ 490 L")):
        page.locator("#metric").select_option(metric)
        expect(page.locator("#historyValue")).to_have_text(value)
    expect(page.locator("#historyAmounts")).to_contain_text("25.0%")
    page.locator("#statUnit").select_option("um")
    expect(page.locator("#historyValue")).to_have_text("≈ 3.5 mm")
    page.locator("#metric").select_option("lawn")
    page.locator('[data-period="week"]').click()
    expect(bars).to_have_count(8)
    expect(page.locator("#historyDate")).to_have_text("Week 2 · 2025")
    page.locator("#older").click()
    expect(page.locator("#historyDate")).to_have_text("Week 46 · 2024")
    page.locator("#newer").click()
    expect(page.locator("#historyDate")).to_have_text("Week 2 · 2025")
    page.locator('[data-period="month"]').click()
    expect(bars).to_have_count(6)
    page.locator("#older").click()
    expect(page.locator("#older")).to_be_disabled()
    expect(page.locator("#historyDate")).to_have_text("Jul 2024")
    page.locator('[data-period="year"]').click()
    expect(page.locator("#historyDate")).to_have_text("2025 year to date")
    expect(page.locator("#historyAmounts")).to_contain_text("ET₀ demand")
    expect(page.locator("#historyAmounts")).to_contain_text("5/6 days")
    expect(page.locator("#historyAmounts")).to_contain_text("6/6 days")
    expect(page.locator("#historyAmounts")).to_contain_text("25.0%")
    expect(page.locator("#historyAmounts")).to_contain_text("1,400 L")
    mode = "corrupt"
    page.locator("#reloadHistory").click()
    expect(page.locator("#historyStatus")).to_contain_text("Damaged history")
    expect(page.locator("#historyBody")).to_be_hidden()
    mode = "normal"
    page.locator("#reloadHistory").click()
    expect(page.locator("#historyBody")).to_be_visible()
    page.get_by_role("link", name="Home").click()
    mode = "unknown"
    page.set_viewport_size({"width": 760, "height": 900})
    expect(page.locator("#tankPercent")).to_have_text("Between floats")
    expect(page.locator("#unknownMark")).to_have_css("visibility", "visible")
    expect(page.locator("#uncertain")).to_have_css("visibility", "visible")
    expect(page.locator("#level")).to_have_css("visibility", "hidden")
    expect(page.locator("#volume")).to_have_text("Low wet · High dry")
    expect(page.locator("#reference")).to_contain_text("next float")
    floats("dry", "wet")
    capture("tablet-unknown")
    for mode, reason in (("conflict", "Float conflict"), ("unpowered", "Supply off")):
        expect(page.locator("#reference")).to_have_text(reason)
        expect(page.locator("#tankPercent")).to_have_text("Unknown")
        floats("unavailable", "unavailable")
        expect(page.locator("#uncertain")).to_have_css("visibility", "hidden")
        expect(page.locator("#unknownMark")).to_have_css("visibility", "visible")
    capture("tablet-supply-off")
    page.set_viewport_size({"width": 320, "height": 780})
    mode = "draining"
    expect(page.locator("#tankPercent")).to_have_text("25%")
    expect(page.locator("#outStream")).to_have_css("visibility", "visible")
    expect(page.locator("#inStream")).to_have_css("visibility", "hidden")
    mode = "running"
    expect(page.locator("#tankPercent")).to_have_text("100%")
    expect(page.locator("#outRate")).to_have_text("≈ 35.6 L/min")
    expect(page.locator("#outStream")).to_have_css("visibility", "hidden")
    expect(page.locator("#unknownMark")).to_have_css("visibility", "hidden")
    expect(page.locator("#level")).to_have_css("visibility", "visible")
    floats("wet", "wet")
    capture("mobile-full")
    expect(page.locator("#forecast")).to_have_text("No clock")
    expect(page.locator("#reason")).to_have_text("Deferred")
    expect(page.locator("#summary")).to_contain_text("4.3 of 50 L")
    mode = "dry"
    expect(page.locator("#tankPercent")).to_have_text("0%")
    expect(page.locator("#inRate")).to_have_text("12.3 L/min")
    expect(page.locator("#inStream")).to_have_css("visibility", "visible")
    expect(page.locator("#level")).to_have_css("visibility", "hidden")
    floats("dry", "dry")
    capture("mobile-empty")
    expect(page.locator("#forecast")).to_have_text("0.0 mm")
    mode = "fault"
    expect(page.locator("#alerts")).to_contain_text("E03 · No outlet flow")
    expect(page.locator("#tankPercent")).to_have_text("Between floats")
    expect(page.locator("#reference")).to_have_text("Check meters")
    expect(page.locator("#outRate")).to_have_text("No signal")
    expect(page.locator("#forecast")).to_have_text("Stale")
    expect(page.locator("#when")).to_have_text("Waiting for clock")
    capture("mobile-fault")
    assert len(polls) >= 4 and all(b - a >= minimum for (a, minimum), (b, _) in zip(polls, polls[1:]))
    mode = "normal"
    # Headless Edge keeps every tab visible. Simulate both visibility events.
    page.evaluate("""() => {
        Object.defineProperty(document, 'hidden', {configurable: true, value: true});
        document.dispatchEvent(new Event('visibilitychange'));
    }""")
    count = len(requests)
    page.wait_for_timeout(2300)
    assert len(requests) == count
    with page.expect_response("**/api/v1/status", timeout=2000):
        page.evaluate("""() => {
            delete document.hidden;
            document.dispatchEvent(new Event('visibilitychange'));
        }""")
    mode = "offline"
    expect(state).to_have_text("Reconnecting")
    expect(page.locator("#warning")).to_be_visible()
    expect(page.locator("#waterNow")).to_be_disabled()
    expect(page.locator("#tankPercent")).to_have_text("65%")
    expect(page.locator("#age")).to_contain_text("s ago")
    mode = "normal"
    expect(state).to_have_text("Connected", timeout=9000)
    expect(page.locator("#warning")).to_be_hidden()
    page.locator('nav a[href="#schedule"]').click()
    expect(page.locator("#title")).to_have_text("Schedule")
    for _ in range(2):
        page.reload()
        expect(state).to_have_text("Connected")
        expect(page.locator("#title")).to_have_text("Schedule")
        assert page.url.endswith("/app/#schedule")
        assert page.evaluate("localStorage.length + sessionStorage.length") == 0
        assert key not in page.content()
    other = context.new_page()
    other.goto(page.url)
    expect(other.locator("#login")).to_be_visible()
    other.close()
    mode = "revoked"
    page.reload()
    expect(page.get_by_role("alert")).to_contain_text("rejected")
    expect(state).to_have_text("Disconnected")
    expect(field).to_have_value("")
    mode = "normal"
    page.reload()
    expect(page.locator("#login")).to_be_visible()
    page.set_viewport_size({"width": 390, "height": 800})
    capture("mobile-login")
    login(key)
    expect(state).to_have_text("Connected")
    page.get_by_role("button", name="Disconnect", exact=True).click()
    page.reload()
    expect(page.locator("#login")).to_be_visible()
    expect(state).to_have_text("Disconnected")
    expect(field).to_have_value("")
    count = len(requests)
    page.wait_for_timeout(2300)
    assert len(requests) == count
    assert not errors, errors
    context.close()


def controller(browser, origin, key, output):
    context = browser.new_context(viewport={"width": 1200, "height": 900})
    page = context.new_page()
    page.set_default_timeout(8000)
    errors, writes = [], []
    page.on("pageerror", lambda exc: errors.append(str(exc)))

    def intercept(route):
        req = route.request
        if not req.url.startswith(origin + "/") or key in req.url:
            errors.append("Unexpected setup destination")
            return route.abort()
        if auth_request(req, origin):
            return route.continue_()
        if req.method == "POST":
            assert req.url.startswith(origin + "/api/v1/setup/")
            assert req.headers.get("origin") == origin
            assert req.headers.get("x-pumpomat-key") not in (None, key)
            writes.append(req.url.split("/")[-1])
        return route.continue_()

    context.route("**/*", intercept)
    page.goto(origin + "/app/#setup")
    page.locator("#key").fill(key)
    page.locator("button[type=submit]").click()
    expect(page.locator("#panelState")).to_have_text("Ready")
    expect(page.locator("#weatherPanel")).to_be_hidden()
    expect(page.locator(".limitHint")).to_have_text("Schedule → Weekly watering")
    page.locator(".limitHint").click()
    expect(page.locator('[name="runLimit"]')).to_be_visible()
    page.locator('nav a[href="#setup"]').click()
    page.locator("#alertList summary").click()
    expect(page.locator("#alertCount")).to_contain_text("recorded")
    page.locator("#controllerSettings summary").click()
    page.locator("#maintenance summary").click()
    for width in (1200, 320, 390):
        page.set_viewport_size({"width": width, "height": 900})
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
        if width != 320:
            name = "mobile" if width == 390 else "desktop"
            page.locator("#controllerPanel").screenshot(path=output / (name + "-setup.png"))
    level = page.locator('[name="brightness"]')
    level.fill("110")
    page.locator("#reviewSetup").click()
    assert not writes
    level.fill("71")
    page.locator("#reviewSetup").click()
    expect(page.locator("#setupReview")).to_contain_text("71")
    page.locator("#backSetup").click()
    page.locator("#reviewSetup").click()
    page.locator("#confirmSetup").click()
    expect(page.locator("#setupMessage")).to_contain_text("settings saved")
    expect(page.locator("#panelState")).to_have_text("Ready")
    level.fill("65")
    page.locator("#reloadSetup").click()
    expect(level).to_have_value("71")
    page.locator('[data-task="clear-stats"]').click()
    expect(page.locator("#confirmSetup")).to_have_text("Open on TFT")
    page.locator("#backSetup").click()
    assert writes == ["review", "review", "save"] and not errors, (writes, errors)
    context.close()


def weather(browser, origin, key, output):
    context = browser.new_context(viewport={"width": 1200, "height": 940})
    page = context.new_page()
    page.set_default_timeout(8000)
    errors, writes = [], []
    page.on("pageerror", lambda exc: errors.append(str(exc)))

    def intercept(route):
        req = route.request
        if not req.url.startswith(origin + "/") or key in req.url or "latitude" in req.url:
            errors.append("Unexpected weather destination")
            return route.abort()
        if auth_request(req, origin):
            return route.continue_()
        if req.method == "POST":
            assert req.url.startswith(origin + "/api/v1/weather/")
            assert req.headers.get("origin") == origin
            assert req.headers.get("x-pumpomat-key") not in (None, key)
            writes.append(req.url.split("/")[-1])
        return route.continue_()

    context.route("**/*", intercept)
    page.goto(origin + "/app/")
    page.locator("#key").fill(key)
    page.locator("button[type=submit]").click()
    page.locator("#weatherLink").click()
    expect(page.locator("#title")).to_have_text("Forecast")
    expect(page.locator("#controllerPanel")).to_be_hidden()
    expect(page.locator("#weatherForm")).to_be_visible()
    expect(page.locator("#weatherTotal")).to_contain_text("2.0 mm")
    expect(page.locator("#weatherWindow")).to_contain_text("2.0 mm qualifies")
    expect(page.locator(".rainRow")).to_have_count(9)
    expect(page.locator(".rainRow").nth(1)).to_contain_text("80%")
    expect(page.locator(".rainRow").nth(1)).to_contain_text("2.0 / 2.0")
    for width in (1200, 320, 390):
        page.set_viewport_size({"width": width, "height": 900})
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
        if width != 320:
            name = "mobile" if width == 390 else "desktop"
            page.screenshot(path=output / (name + "-weather.png"), full_page=True)
    page.locator("#refreshWeather").click()
    expect(page.locator("#weatherMessage")).to_have_text("Refresh requested.")
    lat = page.locator('[name="latitude"]')
    link = page.locator("#locationMap")
    base = "https://www.google.com/maps/search/?api=1&query="
    expect(link).to_have_attribute("href", base + "0%2C0")
    expect(link).to_have_attribute("rel", "noopener noreferrer")
    lat.fill("91")
    expect(link).to_be_hidden()
    lat.fill("")
    assert link.get_attribute("href") is None
    page.locator("#reviewWeather").click()
    expect(page.locator("#weatherMessage")).to_contain_text("both coordinates")
    lat.fill("-12.345678")
    expect(link).to_have_attribute("href", base + "-12.345678%2C0")
    expect(page.locator("#areaMap")).to_have_attribute("href", base + "0%2C0")
    page.locator('[name="hours"]').fill("96")
    page.locator('[name="minimumPop"]').fill("85")
    page.locator("#reviewWeather").click()
    expect(page.locator("#weatherReview")).to_contain_text("-12.345678")
    page.locator("#backWeather").click()
    assert writes == ["refresh", "review"]
    page.locator("#reviewWeather").click()
    page.locator("#saveWeather").click()
    expect(page.locator("#weatherMessage")).to_have_text("Weather settings saved.")
    expect(page.locator("#weatherWindow")).to_contain_text("0.0 mm qualifies")
    expect(page.locator(".rainRow")).to_have_count(17)
    expect(page.locator(".rainRow").nth(1)).to_contain_text("0.0 / 2.0")
    page.locator("#reloadWeather").click()
    expect(lat).to_have_value("-12.345678")
    page.locator('nav a[href="#setup"]').click()
    zone_toggle = page.locator("#controllerSettings + #zoneSettings > summary")
    expect(zone_toggle).to_have_text("Time zone")
    expect(page.locator("#locationPanel")).to_be_hidden()
    zone_toggle.click()
    expect(page.locator("#locationPanel")).to_be_visible()
    choice = page.locator('[name="zoneChoice"]')
    mode = page.locator('[name="zoneMode"]')
    expect(mode).to_have_value("manual")
    expect(lat).to_be_hidden()
    regions = ["Africa", "America", "Antarctica", "Arctic", "Asia", "Atlantic",
               "Australia", "Europe", "Indian", "Pacific"]
    assert choice.locator("optgroup").evaluate_all("groups => groups.map(g => g.label)") == regions
    names = choice.locator("option").evaluate_all("options => options.map(o => o.value)")
    assert names.count("UTC") == 1
    assert all(name == "UTC" or name.split("/")[0] in regions for name in names)
    expect(choice).to_have_value(page.locator("#zoneName").inner_text())
    choice.select_option("Asia/Kathmandu")
    page.locator("#reviewZone").click()
    expect(page.locator("#weatherReview")).to_contain_text("Asia/Kathmandu")
    page.locator("#saveWeather").click()
    expect(page.locator("#zoneName")).to_have_text("Asia/Kathmandu")
    expect(page.locator("#zoneClock")).to_contain_text("UTC+05:45")
    expect(page.locator("#zoneStatus")).to_contain_text("Daylight saving inactive")
    expect(choice).to_have_value("Asia/Kathmandu")
    page.locator('nav a[href="#home"]').click()
    page.locator('nav a[href="#setup"]').click()
    expect(mode).to_be_visible()
    expect(choice).to_have_value("Asia/Kathmandu")
    page.locator("#locationPanel").screenshot(path=output / "mobile-location.png")
    mode.select_option("location")
    expect(choice).to_be_hidden()
    page.locator("#reviewZone").click()
    expect(page.locator("#weatherReview")).to_contain_text("Location")
    page.locator("#saveWeather").click()
    expect(page.locator("#zoneStatus")).to_contain_text("Detection needs")
    page.locator('nav a[href="#weather"]').click()
    expect(mode).to_be_hidden()
    expect(page.locator('#weatherForm [name="zoneChoice"]')).to_have_count(0)
    page.locator('#weatherForm [name="enabled"]').uncheck()
    page.locator("#reviewWeather").click()
    expect(page.locator("#weatherReview")).to_contain_text("Manual and keeps Asia/Kathmandu")
    page.locator("#saveWeather").click()
    expect(page.locator("#weatherMessage")).to_have_text("Weather settings saved.")
    page.locator('nav a[href="#setup"]').click()
    expect(mode).to_have_value("manual")
    expect(mode.locator('[value="location"]')).to_have_js_property("disabled", True)
    expect(choice).to_have_value("Asia/Kathmandu")
    expect(page.locator("#zoneHint")).to_contain_text("Enable Open-Meteo")
    page.locator("#logout").click()
    expect(lat).to_have_value("")
    assert link.get_attribute("href") is None
    assert page.locator("#areaMap").get_attribute("href") is None
    assert "-12.345678" not in page.content()
    assert writes == ["refresh", "review"] + ["review", "save"] * 4
    assert not errors, errors
    context.close()


def scheduling(browser, origin, key, output, timed):
    """Check review, conflicts and persistence on an isolated controller."""
    context = browser.new_context(viewport={"width": 390, "height": 800})
    errors, writes = [], []

    def intercept(route):
        req = route.request
        if not req.url.startswith(origin + "/") or key in req.url:
            errors.append("Unexpected destination")
            return route.abort()
        if auth_request(req, origin):
            return route.continue_()
        if req.method == "POST":
            assert req.headers.get("origin") == origin
            assert req.headers.get("x-pumpomat-key") not in (None, key)
            assert req.url.startswith(origin + "/api/v1/schedule/")
            writes.append(req.url.split("/")[-1])
        return route.continue_()

    context.route("**/*", intercept)

    def editor():
        page = context.new_page()
        page.set_default_timeout(8000)
        page.on("pageerror", lambda exc: errors.append(str(exc)))
        page.goto(origin + "/app/#schedule")
        page.locator("#key").fill(key)
        page.locator("button[type=submit]").click()
        page.locator('a[href="#schedule"]').click()
        expect(page.locator("#plan")).to_be_visible()
        return page

    page = editor()
    expect(page.locator("#areaMap")).to_have_attribute("href", "https://www.google.com/maps/search/?api=1&query=0%2C0")
    help_button = page.locator("#areaHelp")
    help_button.hover()
    expect(page.locator("#areaTip")).to_be_visible()
    page.mouse.move(0, 0)
    expect(page.locator("#areaTip")).to_be_hidden()
    help_button.focus()
    expect(page.locator("#areaTip")).to_be_visible()
    help_button.blur()
    target = page.locator('[name="target"]')
    expect(target).to_have_value("15")
    expect(page.locator("#pumpUnit")).to_contain_text("seconds" if timed else "litres")
    page.locator('#plan [name="enabled"]').check()
    target.fill("3" if timed else "18")
    if not timed:
        for width in (320, 1200, 390):
            page.set_viewport_size({"width": width, "height": 800})
            assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
            if width != 320:
                name = "mobile" if width == 390 else "desktop"
                page.screenshot(path=output / (name + "-schedule.png"), full_page=True)
    pump = page.locator('[name="pumpOut"]')
    pump.fill("20")
    page.locator("#reviewPlan").click()
    expect(page.locator("#planWarnings")).to_contain_text("full tank")
    expect(page.locator("#planDetails")).to_contain_text("20 seconds" if timed else "20 L")
    expect(page.locator("#planDialog")).to_be_visible()
    if timed:
        expect(page.locator("#planWarnings")).to_contain_text("Timed watering")
    else:
        expect(page.locator("#planDose")).to_contain_text("420 L")
    page.locator("#backPlan").click()
    assert writes == ["review"]
    pump.fill("0")
    page.locator('[name="retentionPermille"]').fill("82.5")
    page.locator('[name="minimum10"]').fill("1.8")
    stale = editor()
    page.locator("#reviewPlan").click()
    page.locator("#savePlan").click()
    expect(page.locator("#planMessage")).to_have_text("Settings saved.")
    stale.locator("#reviewPlan").click()
    expect(stale.locator("#planMessage")).to_contain_text("Settings changed")
    stale.locator("#reloadPlan").click()
    expect(stale.locator('[name="target"]')).to_have_value("3" if timed else "18")
    expect(stale.locator('[name="pumpOut"]')).to_have_value("0")
    expect(stale.locator('[name="minimum10"]')).to_have_value("1.8")
    expect(stale.locator('[name="retentionPermille"]')).to_have_value("82.5")
    assert writes == ["review", "review", "save", "review"]
    if timed:
        # This controller has hourly rain but no daily observations.
        mode = page.locator('[name="et0Mode"]')
        mode.select_option("1")
        page.locator('[name="et0Maximum10"]').fill("10")
        page.locator("#reviewPlan").click()
        expect(page.locator("#planDetails")).to_contain_text("Fallback")
        page.locator("#savePlan").click()
        expect(page.locator("#planMessage")).to_have_text("Settings saved.")
        page.reload()
        expect(mode).to_have_value("1")
        expect(page.locator("#et0Saved")).to_contain_text("Fallback (no complete week) · 3.0 mm/week")
        mode.select_option("0")
        page.locator("#reviewPlan").click()
        page.locator("#savePlan").click()
        expect(page.locator("#planMessage")).to_have_text("Settings saved.")
    else:
        page.set_viewport_size({"width": 320, "height": 800})
        mode = page.locator('[name="et0Mode"]')
        maximum = page.locator('[name="et0Maximum10"]')
        factor = page.locator('[name="et0Factor"]')
        mode.select_option("1")
        expect(factor).to_have_value("80")
        expect(maximum).to_have_value("35")
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
        page.locator("#reviewPlan").click()
        expect(page.locator("#planMessage")).to_contain_text("ET0 over run limit")
        maximum.fill("17")
        page.locator("#reviewPlan").click()
        expect(page.locator("#planMessage")).to_contain_text("Fallback over ET0 max")
        maximum.fill("20")
        factor.fill("95")
        page.locator("#reviewPlan").click()
        expect(page.locator("#planDetails")).to_contain_text("20.0 mm/week (capped)")
        page.locator("#backPlan").click()
        page.locator("#reloadPlan").click()
        expect(mode).to_have_value("0")
        mode.select_option("1")
        maximum.fill("20")
        factor.fill("95")
        page.locator("#reviewPlan").click()
        page.locator("#savePlan").click()
        expect(page.locator("#planMessage")).to_have_text("Settings saved.")
        page.reload()
        expect(mode).to_have_value("1")
        expect(factor).to_have_value("95")
        expect(maximum).to_have_value("20")
        expect(page.locator("#et0Saved")).to_contain_text("22.00 mm", timeout=10000)
        page.locator("#reviewPlan").click()
        expect(page.locator("#planDetails")).to_contain_text("20.0 mm/week (capped)")
        expect(page.locator("#planDetails")).to_contain_text("Base dose 934 L")
        page.locator("#backPlan").click()
        page.locator('[name="depth"]').select_option("0")
        expect(mode).to_have_value("0")
        expect(mode.locator('option[value="1"]')).to_have_js_property("disabled", True)
        page.locator("#reloadPlan").click()
        expect(mode).to_have_value("1")
        maximum.fill("")  # A discarded automatic edit cannot block Manual.
        mode.select_option("0")
        page.locator("#reviewPlan").click()
        page.locator("#savePlan").click()
        expect(page.locator("#planMessage")).to_have_text("Settings saved.")
    assert not errors, errors
    context.close()


def watering(browser, origin, key, output, timed):
    """Send actual commands only to the private SIL controller spawned below."""
    context = browser.new_context(viewport={"width": 390 if timed else 1200, "height": 800})
    page = context.new_page()
    page.set_default_timeout(9000)
    errors, writes = [], []
    page.on("pageerror", lambda exc: errors.append(str(exc)))
    prefix = origin + "/api/v1/watering/"

    def intercept(route):
        req = route.request
        if not req.url.startswith(origin + "/") or key in req.url:
            errors.append("Unexpected destination")
            return route.abort()
        if auth_request(req, origin):
            return route.continue_()
        if req.method == "POST":
            if not req.url.startswith(prefix) or req.headers.get("origin") != origin:
                errors.append("Unexpected write or origin")
                return route.abort()
            writes.append(req.url[len(prefix):])
            if not timed and writes[-1] == "start":
                # Simulate a lost acknowledgement after the server accepted the request.
                assert route.fetch().status == 202
                return route.abort()
        return route.continue_()

    context.route("**/*", intercept)
    page.goto(origin + "/app/")

    def connect():
        page.locator("#key").fill(key)
        page.locator("button[type=submit]").click()
        expect(page.locator("#state")).to_have_text("Connected")

    connect()
    launch, dose = page.locator("#waterNow"), page.locator("#litres")
    review, start = page.locator("#review"), page.locator("#start")
    launch.click()
    expect(dose).to_have_value("10")
    for invalid in ("0", "1.5", "601" if timed else "1001"):
        dose.fill(invalid)
        expect(review).to_be_disabled()
    dose.fill("9")
    page.locator("#plus").click()
    expect(dose).to_have_value("10")
    page.locator("#minus").click()
    expect(dose).to_have_value("9")
    review.click()
    expect(start).to_be_visible()
    expect(page.locator("#reviewDose")).to_have_text("9 L")
    expect(page.locator("#waterMode")).to_have_text("Timed watering" if timed else "Metered watering")
    with page.expect_response(prefix + "cancel"):
        page.locator("#cancel").click()
    assert "start" not in writes
    launch.click()
    dose.fill("2" if timed else "50")
    review.click()
    expect(start).to_be_visible()
    if timed:
        expect(page.locator("#method")).to_contain_text("6 s")
    page.screenshot(path=output / ("timed-review.png" if timed else "metered-review.png"))
    # A second event on the old button must never send another start.
    start.evaluate("(el) => { el.click(); el.click(); }")
    expect(page.locator("#jobState")).to_have_text("Timed watering" if timed else "Watering")
    expect(page.locator("#progress")).to_be_visible()
    if timed:
        expect(page.locator("#delivery")).to_contain_text("Estimated")
        expect(page.locator("#notice")).to_contain_text("Timer finished", timeout=12000)
        expect(page.locator("#job")).to_be_hidden()
    else:
        expect(page.locator("#delivery")).not_to_have_text("0.0 of 50 L")
        page.reload()
        expect(page.locator("#state")).to_have_text("Connected")
        expect(page.locator("#jobState")).to_have_text("Watering")
        page.get_by_role("link", name="Stats").click()
        page.screenshot(path=output / "watering-progress.png")
        page.locator("#stop").click()
        expect(page.locator("#job")).to_be_hidden()
        expect(page.locator("#notice")).to_contain_text("Stopped by user")
        assert writes.count("stop") == 1
    assert writes.count("start") == 1
    assert not errors, errors
    context.close()


def compressed_dashboard(browser, origin, key):
    """Exercise the PlatformIO bundle with only the ESP32 read capabilities."""
    from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
    import struct
    import threading

    data = (Path(__file__).resolve().parents[1] /
            ".pio/build/network_check/web/sprinkl.pmw").read_bytes()
    magic, *lengths = struct.unpack_from("<8s4I", data)
    assert magic == b"PMWEB\x01\x01\x00"
    assets = {}
    pos = 24
    for name, kind, length in zip(("", "app.css", "app.js", "garden.svg"),
                                  ("text/html", "text/css", "application/javascript", "image/svg+xml"),
                                  lengths, strict=True):
        assets["/app/" + name] = (kind, data[pos:pos + length])
        pos += length
    context = browser.new_context(viewport={"width": 390, "height": 850})
    login = context.request.post(origin + "/api/v1/access/login",
                                 headers={"Origin": origin, "X-PumpoMat-Proof": key})
    assert login.ok
    snapshot = context.request.get(origin + "/api/v1/status",
                                   headers={"X-PumpoMat-Key": login.headers["x-pumpomat-session"]})
    assert snapshot.ok
    api = {"/api/v1/status": snapshot.body(),
           "/api/v1/info": b'{"apiVersion":1,"features":["status","home"],"statusMaxBytes":1983}'}
    errors, loaded = [], set()

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def do_POST(self):
            if self.path != "/api/v1/access/login" or self.headers.get("X-PumpoMat-Proof") != key:
                return self.send_error(403)
            self.send_response(200)
            self.send_header("X-PumpoMat-Session", "fixture-session")
            self.end_headers()

        def do_GET(self):
            if self.path in assets and "X-PumpoMat-Key" not in self.headers:
                kind, body = assets[self.path]
                self.send_response(200)
                self.send_header("Content-Encoding", "gzip")
                loaded.add(self.path)
            elif self.path in api and not self.headers.get("X-PumpoMat-Key"):
                return self.send_error(403)
            elif self.path in api and self.headers.get("X-PumpoMat-Key") == "fixture-session":
                kind, body = "application/json", api[self.path]
                self.send_response(200)
            else:
                errors.append("Unexpected device request")
                return self.send_error(404)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            page = context.new_page()
            page.on("pageerror", lambda exc: errors.append(str(exc)))
            # HTTP LAN pages cannot depend on secure-context randomUUID.
            page.add_init_script("Object.defineProperty(crypto, 'randomUUID', {value: undefined})")
            page.goto("http://127.0.0.1:%d/app/" % server.server_port)
            page.locator("#key").fill(key)
            page.locator("button[type=submit]").click()
            expect(page.locator("#access")).to_have_text("Read only")
            expect(page.locator("#waterNow")).to_be_hidden()
            page.locator('nav a[href="#setup"]').click()
            expect(page.locator("#controllerPanel")).to_be_hidden()
            page.locator("#otaPanel summary").click()
            expect(page.locator("#otaUnavailable")).to_contain_text("supported controller")
            expect(page.locator("#otaFile")).to_be_hidden()
            expect(page.locator("#weatherPanel")).to_be_hidden()
            page.reload()
            expect(page.locator("#title")).to_have_text("Setup")
            expect(page.locator("#access")).to_have_text("Read only")
            assert loaded == set(assets) and not errors, (loaded, errors)
        finally:
            context.close()
            server.shutdown()
            thread.join()


def diagnostics(browser, origin, key, pairing, output):
    context = browser.new_context(viewport={"width": 390, "height": 880})
    errors = []

    def open_page(url):
        page = context.new_page()
        page.on("pageerror", lambda exc: errors.append(str(exc)))
        page.set_default_timeout(7000)
        page.goto(url)
        return page

    reader = open_page(origin + "/app/#setup")
    expect(reader.locator("#access")).to_have_text("Read only")
    expect(reader.locator('nav a[href="#weather"]')).to_be_hidden()
    for selector in ["#controllerPanel", "#weatherPanel", "#waterNow", "#accessPanel"]:
        expect(reader.locator(selector)).to_be_hidden()
    assert pairing.startswith(origin + "/app/#pair=") and key not in pairing
    owner = open_page(pairing)
    expect(owner.locator("#access")).to_have_text("Operator")
    assert "#pair=" not in owner.url
    owner.locator('nav a[href="#setup"]').click()
    expect(owner.locator("#panelState")).to_have_text("TFT · Dev.Mode")
    expect(owner.locator("#readings div").filter(has_text="Dev.Mode").locator("dd")).to_have_text("On")
    expect(owner.locator("#devMode,#devBanner,[data-dev]")).to_have_count(0)
    assert owner.evaluate("document.documentElement.scrollWidth <= innerWidth")
    replay = open_page(pairing)
    expect(replay.locator("#error")).to_contain_text("already used")
    reader.locator("#logout").click()
    reader.locator("#key").fill(key)
    reader.locator("#remember").check()
    reader.locator("#login button[type=submit]").click()
    expect(reader.locator("#access")).to_have_text("Operator")
    stored = reader.evaluate("localStorage.getItem('sprinkl.session.v2')")
    assert stored and stored != key
    returning = open_page(origin + "/app/#setup")
    expect(returning.locator("#access")).to_have_text("Operator")
    owner.locator("#accessPanel summary").click()
    replacement = "Garden-Example-2345"
    owner.locator("#currentPassword").fill("wrong-password")
    for name in ("newPassword", "repeatPassword"):
        owner.locator("#" + name).fill(replacement)
    owner.locator("#changePassword").click()
    expect(owner.locator("#passwordMessage")).to_contain_text("rejected")
    owner.locator("#currentPassword").fill(key)
    owner.locator("#changePassword").click()
    expect(owner.locator("#error")).to_contain_text("Password changed")
    expect(returning.locator("#login")).to_be_visible()
    assert not returning.evaluate("localStorage.getItem('sprinkl.session.v2')")
    owner.locator("#key").fill(replacement)
    owner.locator("#login button[type=submit]").click()
    expect(owner.locator("#access")).to_have_text("Operator")
    assert not errors, errors
    context.close()


def regression(browser, origin, key):
    """Two independent operators, one real loopback controller and no external traffic."""
    errors, writes, held = [], [], []
    reads = {"info": 0, "status": 0}
    link = "online"

    def intercept(route):
        req = route.request
        if not req.url.startswith(origin + "/"):
            errors.append("External request")
            return route.abort()
        path = req.url.removeprefix(origin + "/api/v1/")
        if req.method != "GET" and not auth_request(req, origin):
            writes.append(path)
        if path in reads and req.frame.page == phone:
            reads[path] += 1
            if path == "status" and link == "slow":
                held.append(route)
                return
            if link == "offline":
                return route.abort("internetdisconnected")
        route.continue_()

    desktop = browser.new_page(viewport={"width": 1280, "height": 900})
    phone = browser.new_page(viewport={"width": 390, "height": 844}, has_touch=True, is_mobile=True)
    try:
        start = datetime.now(timezone.utc)
        phone.clock.install(time=start)
        phone.clock.pause_at(start + timedelta(seconds=1))
        for page in (phone, desktop):
            page.on("pageerror", lambda exc: errors.append(str(exc)))
            page.route("**/*", intercept)
            page.goto(origin + "/app/")
            page.locator("#key").fill(key)
            page.get_by_role("button", name="Connect", exact=True).click()
            expect(page.locator("#state")).to_have_text("Connected")

        # Advance the phone's timers only. Wait for each render before moving
        # time again so the HTTP exchange still goes through the real host.
        phone.evaluate("""() => {
            const state = document.querySelector('#state');
            new MutationObserver(() => console.debug("poll: " + state.textContent))
                .observe(state, {childList: true});
        }""")

        def rendered(label):
            return phone.expect_console_message(lambda msg: msg.text == "poll: " + label, timeout=5000)

        def tick(ms, label="Connected"):
            with rendered(label):
                phone.clock.fast_forward(ms)

        link = "slow"
        before = reads["status"]
        with phone.expect_request("**/api/v1/status"):
            phone.clock.fast_forward(2000)
        phone.clock.fast_forward(5000)
        assert len(held) == 1 and reads["status"] == before + 1
        link = "online"
        with rendered("Connected"):
            held.pop().continue_()
        for _ in range(3):
            before = reads.copy()
            link = "offline"
            tick(2000, "Reconnecting")
            expect(phone.locator("#waterNow")).to_be_disabled()
            expect(phone.locator("#tankPercent")).to_have_text("65%")
            for delay in (4000, 8000, 16000):
                tick(delay, "Reconnecting")
            link = "online"
            tick(30000)
            assert reads == {"info": before["info"] + 4, "status": before["status"] + 2}
            expect(phone.locator("#warning")).to_be_hidden()
            expect(phone.locator("#waterNow")).to_be_enabled()
        before = reads.copy()
        for _ in range(300):
            tick(2000)
        assert reads == {"info": before["info"], "status": before["status"] + 300}
        assert not writes
        phone.clock.resume()

        # Desktop has a pending edit when the phone opens a physical prompt.
        # No confirmation is sent on the TFT and the draft must not be saved.
        for page in (desktop, phone):
            page.locator('nav a[href="#setup"]').click()
            expect(page.locator("#panelState")).to_have_text("Ready")
        desktop.locator("#controllerSettings summary").click()
        brightness = desktop.locator('[name="brightness"]')
        saved = brightness.input_value()
        brightness.fill("71")
        desktop.locator("#reviewSetup").click()
        expect(desktop.locator("#setupReview")).to_be_visible()
        phone.locator("#maintenance summary").tap()
        phone.locator('[data-task="clear-stats"]').tap()
        with phone.expect_response("**/setup/clear-stats") as prompt:
            phone.locator("#confirmSetup").tap()
        assert prompt.value.status == 202
        # Wait for the host to apply the queued prompt on its own clock.
        expect(phone.locator("#panelState")).to_contain_text("Clear statistics", timeout=10000)
        with desktop.expect_response("**/setup/save") as save:
            desktop.locator("#confirmSetup").click()
        assert save.value.status == 409
        expect(desktop.locator("#panelState")).to_contain_text("Clear statistics", timeout=10000)
        expect(desktop.locator("#setupReview")).to_be_hidden()
        expect(desktop.locator("#reviewSetup")).to_be_disabled()
        desktop.locator("#reloadSetup").click()
        expect(brightness).to_have_value(saved)
        assert writes == ["setup/review", "setup/clear-stats", "setup/save"], writes
        assert not errors, errors
    finally:
        phone.close()
        desktop.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=Path(__file__).resolve().parents[1] / "build")
    parser.add_argument("--regression-only", action="store_true")
    parser.add_argument("--ota-only", action="store_true")
    args = parser.parse_args()
    output = args.build.resolve() / "web-test"
    output.mkdir(exist_ok=True)
    exe = args.build.resolve() / "Release" / "network_tests.exe"
    with sync_playwright() as playwright:
        browser = playwright.chromium.launch(channel="msedge", headless=True)
        if not args.regression_only:
            from web_ota import exercise_ota
            exercise_ota(browser, exe, output)
            if args.ota_only:
                return
        with subprocess.Popen([exe, "-platform", "offscreen", "--web-fixture"],
                              cwd=output, stdout=subprocess.PIPE, text=True) as fixture:
            try:
                port, key = fixture.stdout.readline().strip().split()
                regression(browser, "http://127.0.0.1:" + port, key)
                print("Shared-controller browser regression passed.", flush=True)
            finally:
                fixture.terminate()
        if args.regression_only:
            return
        for timed in (False, True):
            command = [exe, "-platform", "offscreen", "--web-fixture"]
            if timed:
                command.append("--timed")
            with subprocess.Popen(command, cwd=output, stdout=subprocess.PIPE, text=True) as fixture:
                try:
                    port, key = fixture.stdout.readline().strip().split()
                    origin = "http://127.0.0.1:" + port
                    if not timed:
                        compressed_dashboard(browser, origin, key)
                        exercise(browser, origin, key, output)
                    scheduling(browser, origin, key, output, timed)
                    if not timed:
                        weather(browser, origin, key, output)
                        controller(browser, origin, key, output)
                    watering(browser, origin, key, output, timed)
                finally:
                    fixture.terminate()
        command = [exe, "-platform", "offscreen", "--web-fixture", "--dev"]
        with subprocess.Popen(command, cwd=output, stdout=subprocess.PIPE, text=True) as fixture:
            try:
                pairing, port, key = fixture.stdout.readline().strip().split()
                diagnostics(browser, "http://127.0.0.1:" + port, key, pairing, output)
            finally:
                fixture.terminate()
        browser.close()
    print("Sprinkl browser checks passed. Screenshots in", output)


if __name__ == "__main__":
    main()
