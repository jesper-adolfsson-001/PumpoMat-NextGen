"""Exercise the real loopback updater and signed simulator packages in Edge."""
from pathlib import Path
import shutil
import subprocess
import tempfile

from playwright.sync_api import expect


def exercise_ota(browser, exe, output):
    fixtures = exe.parent / "ota-sil"
    for mode, width in (("decline", 320), ("success", 1200), ("rollback", 375), ("unknown", 360)):
        with tempfile.TemporaryDirectory() as folder:
            for name in ("key.bin", "original.pmu"):
                shutil.copyfile(fixtures / name, Path(folder) / name)
            with subprocess.Popen([exe, "-platform", "offscreen", "--ota-fixture", "--" + mode],
                                  cwd=folder, stdout=subprocess.PIPE, text=True) as host:
                try:
                    port, password = host.stdout.readline().strip().split()
                    check(browser, "http://127.0.0.1:" + port, password, mode, width, fixtures, output)
                finally:
                    host.terminate()


def check(browser, origin, password, mode, width, fixtures, output):
    context = browser.new_context(viewport={"width": width, "height": 850})
    page = context.new_page()
    errors, writes, offsets = [], [], []
    page.on("pageerror", lambda e: errors.append(str(e)))
    lost = False

    def intercept(route):
        nonlocal lost
        request = route.request
        if not request.url.startswith(origin + "/"):
            errors.append("external request")
            return route.abort()
        if "/api/v1/ota/" in request.url:
            action = request.url.split("/")[-1]
            assert "?" not in action and request.headers.get("x-pumpomat-key")
            if request.method == "POST":
                assert request.headers["origin"] == origin
                writes.append(action)
            if action == "chunk":
                pos = int(request.headers["x-pumpomat-offset"])
                offsets.append(pos)
                if mode == "success" and pos == 4096:
                    # The server wrote the chunk but the browser lost the reply.
                    assert route.fetch().ok
                    return route.abort()
                if mode == "unknown" and pos + len(request.post_data_buffer) == size - 224:
                    lost = True
                    return route.abort()
            if lost and action == "status":
                return route.abort()
        route.continue_()

    context.route("**/*", intercept)
    package = fixtures / "next.pmu"
    size = package.stat().st_size
    card = page.locator("#otaPanel")
    message = page.locator("#otaMessage")
    choose = page.locator("#otaFile")

    def login():
        page.locator("#key").fill(password)
        page.locator("#login button[type=submit]").click()
        expect(page.locator("#dashboard")).to_be_visible()

    def capture(name):
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
        card.evaluate("(el) => el.scrollIntoView({block:'center'})")
        card.screenshot(path=output / ("ota-" + name + ".png"))

    try:
        page.goto(origin + "/app/#setup")
        login()
        card.locator("summary").click()
        expect(page.locator("#otaCurrent")).to_contain_text("seed")
        if mode == "success":
            choose.set_input_files({"name": "wrong.bin", "mimeType": "application/octet-stream",
                                    "buffer": b"\x00" * 250})
            expect(message).to_contain_text(".bin")
            assert not writes
            choose.set_input_files({"name": "invalid.pmu", "mimeType": "application/octet-stream",
                                    "buffer": b"\x00" * 250})
            expect(message).to_contain_text("Package rejected")
            choose.set_input_files(package)
            expect(page.locator("#otaInstall")).to_be_visible()
            page.locator("#otaCancel").click()
            expect(message).to_have_text("Update cancelled.")
            assert writes == ["review", "review", "cancel"]
        choose.set_input_files(package)
        expect(page.locator("#otaVersion")).to_contain_text("trial-2")
        capture(mode + "-preview")
        assert "install" not in writes and not offsets
        page.locator("#otaInstall").click()
        if mode == "decline":
            expect(message).to_contain_text("Press Approve")
            expect(message).to_contain_text("declined", timeout=6000)
            assert not offsets
        elif mode == "unknown":
            expect(message).to_contain_text("address changed", timeout=45000)
            page.reload()
            expect(page.locator("#dashboard")).to_be_visible()
            page.wait_for_timeout(500)
        else:
            expect(page.locator("#otaProgress")).to_be_visible()
            capture(mode + "-transfer")
            expect(page.locator("#error")).to_contain_text("firmware result", timeout=45000)
            login()
            expect(message).to_contain_text("Update confirmed" if mode == "success" else "rolled back",
                                            timeout=16000)
            expect(page.locator("#otaCurrent")).to_contain_text("trial-2" if mode == "success" else "seed")
            capture(mode + "-result")
            assert offsets == list(range(0, size - 224, 4096))
        assert not errors and writes.count("install") == 1 and len(offsets) == len(set(offsets)), errors
        print("OTA browser case passed:", mode, flush=True)
    finally:
        context.close()
