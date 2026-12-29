"""Assemble a verified PumpoMat milestone on the Windows build runner."""

import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import urllib.request
import xml.etree.ElementTree as ET
import zipfile

from sil_summary import scenarios

SW = Path(__file__).resolve().parents[2] / "SW"
QT = "qtbase-everywhere-src-6.8.3"
PYTHON = "python-3.12.10-embed-amd64.zip"


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def download(url, expected):
    path = SW / "build/downloads" / url.rsplit("/", 1)[1]
    path.parent.mkdir(exist_ok=True)
    if not path.exists() or digest(path) != expected:
        urllib.request.urlretrieve(url, path)
    if digest(path) != expected:
        raise ValueError(f"Checksum mismatch for {path.name}")
    return path


def copy(source, destination):
    destination.parent.mkdir(parents=True, exist_ok=True)
    if not source.stat().st_size:
        raise ValueError(f"Empty file: {source}")
    shutil.copyfile(source, destination)


def windows(root, binaries, output):
    for name in ("PumpoMat.exe", "pumpomat_engine.exe", "pumpomat_sil.exe",
                 "Qt6Core.dll", "Qt6Gui.dll", "Qt6Network.dll", "Qt6Widgets.dll",
                 "platforms/qwindows.dll", "platforms/qoffscreen.dll", "tls/qschannelbackend.dll"):
        copy(binaries / name, root / name)
    (root / "qt.conf").write_text("[Paths]\nPrefix=.\nPlugins=.\n")
    vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    vs = subprocess.check_output([vswhere, "-latest", "-products", "*", "-version", "[17.0,18.0)",
                                  "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
                                  "-property", "installationPath"], text=True).strip()
    copy(Path(vs) / "VC/Redist/MSVC/v143/vc_redist.x64.exe", root / "vc_redist.x64.exe")
    source = download(f"https://download.qt.io/archive/qt/6.8/6.8.3/submodules/{QT}.tar.xz",
                      "56001b905601bb9023d399f3ba780d7fa940f3e4861e496a7c490331f49e0b80")
    copy(source, output / source.name)
    with tarfile.open(source, "r|xz") as archive:
        for member in archive:
            if member.name.startswith(f"{QT}/LICENSES/") and member.isfile():
                licenses = root / "licenses/Qt"
                licenses.mkdir(parents=True, exist_ok=True)
                (licenses / Path(member.name).name).write_bytes(archive.extractfile(member).read())
            if member.name.startswith(f"{QT}/cmake/"):
                break
    if not (root / "licenses/Qt/LGPL-3.0-only.txt").is_file():
        raise ValueError("Missing Qt license")

    # Use the same interpreter location that TestRunner selects in a checkout.
    python = root / ".venv/Scripts"
    runtime = download(f"https://www.python.org/ftp/python/3.12.10/{PYTHON}",
                       "4acbed6dd1c744b0376e3b1cf57ce906f9dc9e95e68824584c8099a63025a3c3")
    with zipfile.ZipFile(runtime) as archive:
        archive.extractall(python)
    (python / "python312._pth").write_text("python312.zip\n.\npackages\n../..\n")
    requirements = root / "requirements.txt"
    subprocess.run(["uv", "export", "--locked", "--no-emit-project", "--output-file", requirements],
                   cwd=SW, check=True, stdout=subprocess.DEVNULL)
    packages = root.parent / "packages"
    subprocess.run(["uv", "pip", "install", "--target", packages, "--python-version", "3.12",
                    "--only-binary", ":all:", "--require-hashes", "-r", requirements], cwd=SW, check=True)
    # Console launchers point back to the build host. The runner invokes modules directly.
    shutil.copytree(packages, python / "packages", ignore=shutil.ignore_patterns("*.exe", "__pycache__"))
    for pattern in ("pumpomat_sil/*.py", "pumpomat_sil/report.html", "tests/python/*.py", "pyproject.toml"):
        for file in SW.glob(pattern):
            copy(file, root / file.relative_to(SW))
    (root / "build").mkdir()


def firmware(root):
    if (SW / "src/NetworkConfig.h").exists():
        raise ValueError("Refusing to package a build with local network settings")
    framework = Path.home() / ".platformio/packages/framework-arduinoespressif32"
    for name in ("bootloader.bin", "partitions.bin", "firmware.bin"):
        copy(SW / ".pio/build/watercontroller" / name, root / name)
    copy(framework / "tools/partitions/boot_app0.bin", root / "boot_app0.bin")
    for name in ("cores/esp32", "variants/esp32"):
        shutil.copytree(framework / name, root / "arduino-esp32" / name)
    for library in (SW / ".pio/build/watercontroller").glob("lib*/lib*.a"):
        name = Path("libraries") / library.stem[3:]
        if (framework / name).is_dir():
            shutil.copytree(framework / name, root / "arduino-esp32" / name,
                            ignore=shutil.ignore_patterns("examples"))
    license_file = download("https://raw.githubusercontent.com/espressif/arduino-esp32/2.0.17/LICENSE.md",
                            "994ce1902a23c74519b5d118c6bbb657edabce91dd6b7cc825d86bb8f5c9780f")
    copy(license_file, root / "arduino-esp32/LICENSE.md")
    copy(framework / "package.json", root / "arduino-esp32/package.json")
    libs = SW / ".pio/libdeps/watercontroller"
    copy(libs / "Adafruit BusIO/LICENSE", root / "licenses/BusIO.txt")
    copy(libs / "Adafruit ST7735 and ST7789 Library/README.txt", root / "licenses/ST7735.txt")


def verify_zip(path, binaries, work):
    extracted = work / "Extracted simulator"
    shutil.unpack_archive(path, extracted)
    python = extracted / ".venv/Scripts/python.exe"
    engine = extracted / "pumpomat_engine.exe"
    env = dict(os.environ, PATH=os.environ["SystemRoot"] + r"\System32")
    for key in ("QT_PLUGIN_PATH", "QT_QPA_PLATFORM_PLUGIN_PATH", "PYTHONPATH", "PYTHONHOME"):
        env.pop(key, None)
    # Run only after extraction. Qt Test and the native test executable stay out of the ZIP.
    for name in ("gui_tests.exe", "Qt6Test.dll"):
        copy(binaries / name, extracted / name)
    for command in ([python, "-m", "pytest", "-q", "tests/python", f"--engine={engine}"],
                    [extracted / "pumpomat_sil.exe", "--us", "1000"],
                    [extracted / "gui_tests.exe", "-platform", "offscreen"]):
        subprocess.run(command, cwd=extracted, env=env, check=True, timeout=150)


def main(build, version):
    if not re.fullmatch(r"milestone-[A-Za-z0-9][A-Za-z0-9._-]{0,79}", version):
        raise ValueError("Expected a milestone-* version")
    suite = ET.parse(build / "results.xml").getroot()
    total, failed, skipped, _ = scenarios(build / "sil-reports/Release/suite.html")
    if (not total or failed or skipped or any(int(suite.get(k, 0)) for k in
            ("failures", "errors", "skipped", "disabled")) or
            not {"python_scenarios", "gui_test_runner", "virtual_controller", "sil_runtime"}
            <= {case.get("name") for case in suite.findall("testcase")}):
        raise ValueError("Release requires complete passing suites")
    metadata = dict(version=version, commit=os.environ["GITHUB_SHA"], run=os.environ["GITHUB_RUN_ID"],
                    ctest=int(suite.attrib["tests"]), scenarios=total, qt="6.8.3", python="3.12.10",
                    firmware="watercontroller", board="esp32dev", platform="espressif32@6.12.0")
    prefix = f"PumpoMat-{version}"
    with tempfile.TemporaryDirectory(dir=build) as tmp:
        work = Path(tmp)
        output = work / "assets"
        output.mkdir()
        for kind in ("windows-x64", "esp32", "reports"):
            root = work / kind
            root.mkdir()
            (root / "version.json").write_text(json.dumps(metadata, indent=2) + "\n")
            if kind == "reports":
                for name in ("sil-reports/Release/suite.html", "ctest.log", "results.xml",
                             "Testing/Temporary/LastTest.log"):
                    copy(build / name, root / Path(name).name)
            else:
                copy(SW.parent / "LICENSE", root / "LICENSE")
                copy(SW / "RELEASES.md", root / "README.md")
                copy(SW / ".pio/libdeps/watercontroller/Adafruit GFX Library/license.txt",
                     root / "licenses/Adafruit-GFX.txt")
                copy(SW / ".pio/libdeps/watercontroller/ArduinoJson/LICENSE.txt",
                     root / "licenses/ArduinoJson.txt")
                if kind == "windows-x64":
                    windows(root, build / "Release", output)
                else:
                    firmware(root)
            archive = shutil.make_archive(str(output / f"{prefix}-{kind}"), "zip", root)
            if kind == "windows-x64":
                verify_zip(archive, build / "Release", work)
        hashes = "".join(f"{digest(file)}  {file.name}\n" for file in sorted(output.iterdir()))
        (output / "SHA256SUMS.txt").write_bytes(hashes.encode())
        output.rename(build / "release-assets")
        print(hashes)


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve(), sys.argv[2])
