# Host C test compiler without a system gcc or PATH setup.
# Makes tools\bin\cc-venv (gitignored) holding gcc.exe / cc.exe launchers that run zig cc (pip ziglang).
# Run the tests with that venv's python and every shutil.which("gcc") finds the launcher:
#   tools\bin\cc-venv\Scripts\python.exe -m unittest discover -s tests
$root = Split-Path -Parent $PSScriptRoot
$venv = Join-Path $root "tools\bin\cc-venv"
if (-not (Test-Path $venv)) { python -m venv --system-site-packages $venv }
& "$venv\Scripts\python.exe" -m pip install "$root\tools\cc_shim"
# sitecustomize: put the venv Scripts dir on PATH for every process this python starts, keep zig's cache inside the venv
$sc = @'
import os
import sys

_scripts = os.path.join(sys.prefix, "Scripts")
if os.path.isdir(_scripts) and _scripts not in os.environ.get("PATH", "").split(os.pathsep):
    os.environ["PATH"] = _scripts + os.pathsep + os.environ.get("PATH", "")

_cache = os.path.join(sys.prefix, "zig-cache")
os.environ.setdefault("ZIG_GLOBAL_CACHE_DIR", _cache)
os.environ.setdefault("ZIG_LOCAL_CACHE_DIR", _cache)

# the gcc launcher reads config/config.local (MINGW_BIN) from this checkout
os.environ.setdefault("DC_HALO_ROOT", "__DC_HALO_ROOT__")
'@
$sc = $sc.Replace("__DC_HALO_ROOT__", $root.Replace("\", "/"))
Set-Content -Path "$venv\Lib\site-packages\sitecustomize.py" -Value $sc -Encoding utf8
