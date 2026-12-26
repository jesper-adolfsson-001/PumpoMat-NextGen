"""Write the CTest and nested pytest results to the GitHub Actions summary."""

from collections import Counter
import json
import os
from pathlib import Path
import sys
import xml.etree.ElementTree as ET


def ctest(path):
    suite = ET.parse(path).getroot()
    total = int(suite.attrib["tests"])
    failed = int(suite.attrib["failures"]) + int(suite.get("errors", 0))
    skipped = int(suite.attrib["skipped"]) + int(suite.get("disabled", 0))
    return total, failed, skipped, float(suite.attrib["time"])


def scenarios(path, *, module=None):
    # HtmlReport stores the results as inert JSON, including on an interrupted run.
    html = path.read_text(encoding="utf-8")
    data = html.partition('<script id="data" type="application/json">')[2].partition("</script>")[0]
    report = json.loads(data)
    results = report["results"]
    if module:
        results = [case for case in results if case["id"].partition("::")[0].split("/")[-1] == module]
        if not results:
            raise ValueError(f"No scenarios found in {module}")
    counts = Counter(case["outcome"] for case in results)
    if not report["complete"] or counts.keys() - {"Passed", "Failed", "Skipped"}:
        raise ValueError("Incomplete scenario results")
    seconds = sum(case["duration"] for case in results)
    return len(results), counts["Failed"], counts["Skipped"], seconds


def summary(build, outcome, url):
    lines = [f"## SIL tests ({outcome.capitalize()})", "",
             "| Suite | Passed | Failed | Skipped | Total | Time |",
             "| :--- | ---: | ---: | ---: | ---: | ---: |"]
    for name, read, path in [
        ("CTest", ctest, build / "results.xml"),
        ("Python scenarios", scenarios, build / "sil-reports/Release/suite.html"),
        ("Stats scenarios", lambda path: scenarios(path, module="test_stats.py"),
         build / "sil-reports/Release/suite.html"),
    ]:
        try:
            total, failed, skipped, seconds = read(path)
            passed = total - failed - skipped
            lines.append(f"| {name} | {passed} | {failed} | {skipped} | {total} | {seconds:.2f} s |")
        except (OSError, ET.ParseError, ValueError, TypeError, KeyError):
            lines.append(f"| {name} (unavailable) | - | - | - | - | - |")
    lines.extend(["", "CTest counts the Python suite as one test. The Python total includes the Stats scenarios."])
    if outcome != "success":
        lines.extend(["", "See **Run native SIL and Python regressions** for failure details."])
    if url:
        lines.extend(["", f"[Download the SIL report and logs]({url})"])
    return "\n".join(lines)


if __name__ == "__main__":
    markdown = summary(Path(sys.argv[1]), os.environ["TEST_OUTCOME"], os.getenv("RESULTS_URL"))
    print(markdown)
    with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as stream:
        print(markdown, file=stream)
