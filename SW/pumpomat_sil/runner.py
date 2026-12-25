"""Shared pytest reporting for CLI and GUI runs, with separate GUI progress events."""

import base64
from dataclasses import asdict
import inspect
import json
from pathlib import Path
import re
import sys

from .report import HtmlReport


def _parameter(value):
    if isinstance(value, bool):
        return "yes" if value else "no"
    return str(value)


def describe(item):
    """Read the comment above the function or its first decorator at discovery time."""
    func = getattr(item, "obj", None)
    if not inspect.isfunction(func) and not inspect.ismethod(func):
        return {}
    comments = inspect.getcomments(inspect.unwrap(func)) or ""
    params = getattr(getattr(item, "callspec", None), "params", {})
    headings = {"Precondition": "precondition", "Execution": "execution",
                "Expected result": "expected"}
    sections = {}
    current = None
    for line in comments.splitlines():
        text = line.removeprefix("#").strip()
        if text in headings:
            current = headings[text]
            sections[current] = []
        elif current and text:
            sections[current].append(text)

    def substitute(match):
        key = match[1]
        return _parameter(params[key]) if key in params else match[0]

    return {key: re.sub(r"\{(\w+)\}", substitute, " ".join(lines))
            for key, lines in sections.items() if lines}


def join_job(name: str) -> None:
    """Join the GUI's Windows job before collection can start any subprocesses."""
    import ctypes
    from ctypes import wintypes

    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.OpenJobObjectW.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.LPCWSTR]
    kernel.OpenJobObjectW.restype = wintypes.HANDLE
    kernel.GetCurrentProcess.restype = wintypes.HANDLE
    kernel.AssignProcessToJobObject.argtypes = [wintypes.HANDLE, wintypes.HANDLE]
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    job = kernel.OpenJobObjectW(1, False, name)  # JOB_OBJECT_ASSIGN_PROCESS
    if not job:
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        if not kernel.AssignProcessToJobObject(job, kernel.GetCurrentProcess()):
            raise ctypes.WinError(ctypes.get_last_error())
    finally:
        kernel.CloseHandle(job)


def send(event, **data):
    print("@sil " + json.dumps({"event": event, **data}), file=sys.__stdout__, flush=True)


class Reporter:
    def __init__(self, selected, path=None, *, gui=True):
        self.gui = gui
        self.path = path
        self.report = None
        self.error = ""
        self.selected = selected
        self.reports = []
        self.frame = {}

    def notify(self, event, **data):
        if self.gui:
            send(event, **data)

    def report_error(self, exc):
        self.error = f"Could not write SIL report: {exc}"
        self.report = None
        self.notify("report_error", message=self.error)
        print(self.error, file=sys.stderr)

    def pytest_collection_modifyitems(self, config, items):
        if self.selected is None:
            return
        import pytest
        wanted = set(self.selected)
        missing = wanted.difference(item.nodeid for item in items)
        if not wanted or missing:
            raise pytest.UsageError("Selection changed. Refresh the test list. " + ", ".join(sorted(missing)))
        config.hook.pytest_deselected(items=[item for item in items if item.nodeid not in wanted])
        items[:] = [item for item in items if item.nodeid in wanted]

    def pytest_collection_finish(self, session):
        ids = [item.nodeid for item in session.items]
        descriptions = {item.nodeid: info for item in session.items if (info := describe(item))}
        self.notify("collection", ids=ids, descriptions=descriptions)
        if self.path and not session.config.option.collectonly:
            try:
                self.report = HtmlReport(Path(self.path), ids, descriptions)
                if self.gui:
                    self.report.write(complete=False)
            except (OSError, ValueError) as exc:
                self.report_error(exc)

    def pytest_sessionfinish(self, session, exitstatus):
        if self.report:
            try:
                self.report.write(complete=exitstatus in (0, 1)
                                  and len(self.report.results) == len(self.report.ids))
            except (OSError, ValueError) as exc:
                self.report_error(exc)
        if self.error and not self.gui and exitstatus == 0:
            session.exitstatus = 1

    def pytest_terminal_summary(self, terminalreporter):
        if self.error:
            terminalreporter.write_line(self.error, red=True)
        elif self.report:
            terminalreporter.write_line(f"SIL report: {self.report.path}")

    def pytest_runtest_logstart(self, nodeid, location):
        self.reports = []
        self.frame = {}
        self.observations = {}
        self.notify("start", id=nodeid)

    def pytest_runtest_teardown(self, item):
        # Read the fixture before pytest disposes of its independent engine.
        session = item.funcargs.get("sil")
        if session is not None:
            try:
                shot = session.screenshot()
                state = session.status()
                fw, water = state.firmware, state.water
                summary = (
                    f"Tank        {water.volumeL:.2f} L\n"
                    f"Delivered   {fw.deliveredMl / 1000:.3f} L\n"
                    f"Pumped      {water.pumpedL:.3f} L\n"
                    f"Supplied    {water.suppliedL:.3f} L\n"
                    f"Alerts      {fw.activeAlerts or 'None'}"
                )
                self.frame = dict(png=base64.b64encode(shot.png()).decode("ascii"),
                                  timeUs=shot.time_us, summary=summary)
                if self.report:
                    trace = session.trace()
                    self.observations = dict(
                        state=asdict(state), checks=session.checks,
                        trace=dict(start=trace.start_us, end=trace.end_us, dropped=trace.dropped,
                                   points=[(p.time_us, p.signal, p.value) for p in trace.points]))
            except Exception as exc:
                self.frame["previewError"] = str(exc)

    def pytest_runtest_logreport(self, report):
        self.reports.append(report)

    def pytest_runtest_logfinish(self, nodeid, location):
        failed = [r for r in self.reports if r.failed]
        skipped = [r for r in self.reports if r.skipped]
        outcome = "Failed" if failed else "Skipped" if skipped else "Passed"
        evidence = ""
        detail = []
        for report in self.reports:
            if report.longrepr:
                detail.append(report.longreprtext)
            for title, text in report.sections:
                if title == "SIL evidence" and Path(text).is_absolute() and Path(text).is_dir():
                    evidence = text
                elif text and text not in detail:
                    detail.append(text)
        result = dict(id=nodeid, outcome=outcome, duration=sum(r.duration for r in self.reports),
                      detail="\n".join(detail)[-32000:], **self.frame)
        if self.report:
            try:
                self.report.add({**result, **self.observations})
                if self.gui:
                    self.report.write(complete=False)
            except (OSError, ValueError) as exc:
                self.report_error(exc)
        self.notify("result", evidence=evidence, **result)


def main() -> int:
    request = json.loads(sys.stdin.buffer.readline())
    if request.get("job"):
        join_job(request["job"])
    sys.stdout = sys.stderr
    import pytest

    selected = request.get("ids")
    # The engine may live outside this project. Keep evidence in the worker's project.
    args = ["-q", "--tb=short", "--color=no", "--capture=sys", "--rootdir=.",
            "tests/python", "--engine=" + request["engine"]]
    if selected is None:
        args.append("--collect-only")
    return int(pytest.main(args, plugins=[Reporter(selected, request.get("report"))]))


if __name__ == "__main__":
    sys.exit(main())
