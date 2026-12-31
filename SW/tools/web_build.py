"""PlatformIO pre-build. Pin only the bundle identity in application flash."""
Import("env")
from pathlib import Path
import runpy

out = Path(env.subst("$BUILD_DIR")) / "web"
runpy.run_path(env.subst("$PROJECT_DIR/tools/web_bundle.py"))["build"](
    Path(env.subst("$PROJECT_DIR/web")), out)
env.Append(CPPPATH=[str(out)])
