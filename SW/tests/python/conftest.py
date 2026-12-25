"""Fixtures for scenarios against a real headless SIL process."""

from collections.abc import Iterator
from pathlib import Path
import re
from tempfile import mkdtemp

import pytest

from pumpomat_sil import Session


def pytest_addoption(parser):
    parser.addoption("--sil-report", help="Write an offline HTML report to this .html path")
    parser.addoption("--engine", help="Path to the pumpomat_engine executable")
    parser.addoption("--sil-artifacts", default="build/sil-failures",
                     help="Directory for failed scenario traces, snapshots and TFT screenshots")


def pytest_configure(config):
    path = config.getoption("--sil-report")
    if path and not config.option.collectonly:
        from pumpomat_sil.runner import Reporter
        config.pluginmanager.register(Reporter(None, Path(path).resolve(), gui=False))


@pytest.hookimpl(hookwrapper=True)
def pytest_runtest_makereport(item, call):
    outcome = yield
    report = outcome.get_result()
    session = item.funcargs.get("sil")
    if not report.failed or session is None or report.when == "teardown":
        return
    # Capture before the fixture closes. Keep the original failure even if
    # the engine itself crashed or the evidence directory cannot be written.
    try:
        root = Path(item.config.getoption("--sil-artifacts"))
        if not root.is_absolute():
            root = item.config.rootpath / root
        root.mkdir(parents=True, exist_ok=True)
        name = re.sub(r"[^a-zA-Z0-9_-]", "_", item.name)[:64]
        directory = mkdtemp(prefix=name + "-", dir=root)
        session.save_evidence(directory)
        message = directory
    except Exception as exc:
        message = f"Capture failed: {exc}"
    report.sections.append(("SIL evidence", message))


@pytest.fixture
def sil(pytestconfig) -> Iterator[Session]:
    """Fresh, unbooted simulator for each test, including parametrized cases."""
    with Session(pytestconfig.getoption("--engine")) as session:
        yield session
