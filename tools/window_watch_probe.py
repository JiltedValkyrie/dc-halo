"""The probe tools/window_watch.py runs as a window program (pythonw, no console): one short real build step through the launcher's own run_streaming
(the same code a Build uses), whose powershell step starts python, cmd and git grandchildren. --quiet: quiet_proc.install() first, as launcher.cmd_gui does.
Output goes to build/window_probe.log."""
import importlib.util
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("dce_launcher", ROOT / "launcher" / "launcher.py")
launcher = importlib.util.module_from_spec(spec)
spec.loader.exec_module(launcher)
if "--quiet" in sys.argv:
    q = importlib.util.spec_from_file_location("dce_quiet_proc", ROOT / "tools" / "quiet_proc.py")
    quiet = importlib.util.module_from_spec(q)
    q.loader.exec_module(quiet)
    quiet.install()
python = sys.executable.replace("pythonw.exe", "python.exe").replace("'", "''")
script = (f"& '{python}' -c \"import subprocess; subprocess.run(['cmd', '/c', 'echo hi'], capture_output=True); subprocess.run(['git', '--version'], capture_output=True)\"; "
          "git --version; cmd /c echo done; exit 0")
log = ROOT / "build" / "window_probe.log"
log.parent.mkdir(exist_ok=True)
with open(log, "w", encoding="utf-8") as out:
    code = launcher.run_streaming([("probe: powershell with python, cmd and git children", ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", script])],
                                  dict(__import__("os").environ), lambda text: out.write(text))
import subprocess   # what the window itself runs around a Build: its git checks and the build Python's import checks (launcher.git_run, build_env_ready), directly from the window process
for _ in range(3):
    launcher.git_run(["--version"], timeout=30)
    subprocess.call([sys.executable.replace("pythonw.exe", "python.exe"), "-c", "import json"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
sys.exit(1 if code else 0)
