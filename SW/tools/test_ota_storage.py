"""Give each native OTA test its own isolated simulator directory."""
from pathlib import Path
import subprocess
import sys
import tempfile

from prepare_ota_sim import prepare


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        prepare(root)
        subprocess.run([sys.argv[1]], cwd=root, check=True)
