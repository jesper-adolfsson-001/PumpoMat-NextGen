"""Self-contained report writer. All user and test data lives in inert JSON."""

from datetime import datetime, timezone
import json
from pathlib import Path
from tempfile import NamedTemporaryFile


def _encode(data) -> str:
    # A script element is terminated by HTML parsing even for application/json.
    return json.dumps(data, allow_nan=False, separators=(",", ":")).replace("<", "\\u003c")


class HtmlReport:
    def __init__(self, path: Path, ids: list[str], descriptions=None):
        if path.suffix.lower() != ".html":
            raise ValueError("Choose an .html file for the SIL report")
        self.path = path
        self.created = datetime.now(timezone.utc).isoformat(timespec="seconds")
        self.ids = ids
        self.descriptions = descriptions or {}
        self.results: list[str] = []
        self.template = Path(__file__).with_name("report.html").read_text(encoding="utf-8")
        path.parent.mkdir(parents=True, exist_ok=True)

    def add(self, result: dict) -> None:
        self.results.append(_encode(result))

    def write(self, complete: bool) -> None:
        # GUI cancellation terminates the process tree. Keep the previous
        # complete file readable until its replacement is ready.
        header = _encode(dict(created=self.created, complete=complete, ids=self.ids,
                              descriptions=self.descriptions))
        data = header[:-1] + ',"results":[' + ",".join(self.results) + "]}"
        stream = NamedTemporaryFile(mode="w", encoding="utf-8", dir=self.path.parent,
                                    suffix=".tmp", delete=False)
        temp = Path(stream.name)
        try:
            with stream:
                stream.write(self.template.replace("<!--SIL_DATA-->", data))
            temp.replace(self.path)
        finally:
            temp.unlink(missing_ok=True)
