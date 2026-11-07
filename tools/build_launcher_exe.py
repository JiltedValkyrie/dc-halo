"""Build the small .exe launchers (launcher/exe/stub.c) with the host MinGW gcc + windres: dc-halo.exe, dc-halo-cli.exe, dce-map-editor.exe, setup-repos.exe.

Her ask 2026-11-06 (Lead's plan): real .exe files with the Halo H icon beside the .bat files (which stay as fallbacks). The exe files are built here, never
committed (git-ignored): an unsigned new exe can meet SmartScreen ("unknown publisher") or an antivirus warning, a locally built one is the player's own.
Every compile is a hidden worker (no console window), its output in build/launcher-exe/build.log. The exe files are made in build/launcher-exe/ and copied
next to the .bat files in the repo folder; an exe already there that differs is left alone unless --replace (then the old one goes to the Recycle Bin).

    python tools/build_launcher_exe.py            # build, copy the new or unchanged ones
    python tools/build_launcher_exe.py --replace  # also replace exe files that differ (the old ones to the Recycle Bin)
    python tools/build_launcher_exe.py --out DIR --no-copy   # tests: build into DIR only
"""
from __future__ import annotations

import argparse
import filecmp
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "launcher" / "exe"
ICON_DIR = ROOT / "launcher" / "assets"
CREATE_NO_WINDOW = 0x08000000
# (exe, -D defines, window program or console program, what Windows shows as its description)
TARGETS = (
    ("dc-halo.exe", ("TARGET_LAUNCHER",), "windows", "Halo: DCE launcher"),
    ("dc-halo-cli.exe", ("TARGET_LAUNCHER", "STUB_CONSOLE"), "console", "Halo: DCE launcher (terminal)"),
    ("dce-map-editor.exe", ("TARGET_EDITOR",), "windows", "Halo: DCE map editor"),
    ("setup-repos.exe", ("TARGET_REPOS", "STUB_CONSOLE"), "console", "Halo: DCE source repos"),
)


def tool(name):
    """gcc / windres: on PATH (MSYS2 mingw64, the host gcc the bake already needs), else None."""
    found = shutil.which(name)
    return Path(found) if found else None


def hidden(cmd, log):
    """Run one compile with no window; its output appended to the log. Returns the exit code."""
    with open(log, "a", encoding="utf-8", errors="replace") as out:
        out.write("\n$ " + " ".join(str(c) for c in cmd) + "\n")
        out.flush()
        flags = CREATE_NO_WINDOW if os.name == "nt" else 0
        return subprocess.run([str(c) for c in cmd], stdout=out, stderr=subprocess.STDOUT, creationflags=flags, cwd=SRC).returncode


def build(out_dir, gcc, windres):
    """Every target into out_dir. Returns {exe name: path}; raises RuntimeError naming the log on a failed step."""
    out_dir.mkdir(parents=True, exist_ok=True)
    log = out_dir / "build.log"
    made = {}
    for exe, defines, kind, desc in TARGETS:
        stem = exe[:-4]
        res = out_dir / f"{stem}.res"
        # the strings go in a tiny .rc of their own: windres hands -D values to the preprocessor through a shell, where spaces and quotes break
        top = out_dir / f"{stem}.rc"
        top.write_text(f'#define DESC "{desc}"\n#define FILE "{exe}"\n#include "stub.rc"\n', encoding="ascii")
        rc = [windres, "--include-dir", ICON_DIR, "--include-dir", SRC, "-O", "coff", "-i", top, "-o", res]
        if hidden(rc, log):
            raise RuntimeError(f"windres failed for {exe}: see {log}")
        cc = [gcc, "-Os", "-s", "-municode", "-Wall", "-Wextra", f"-m{kind}", *[f"-D{d}" for d in defines],
              SRC / "stub.c", res, "-o", out_dir / exe, "-lshell32"]
        if hidden(cc, log):
            raise RuntimeError(f"gcc failed for {exe}: see {log}")
        made[exe] = out_dir / exe
    return made


RECYCLE_VAR = "DCE_RECYCLE_PATH"
# the path reaches PowerShell through the environment, never inside the script text: an apostrophe (or any quote) in a folder name cannot end a string there
RECYCLE_SCRIPT = ("Add-Type -AssemblyName Microsoft.VisualBasic; [Microsoft.VisualBasic.FileIO.FileSystem]::DeleteFile("
                  f"$env:{RECYCLE_VAR}, 'OnlyErrorDialogs', 'SendToRecycleBin')")


def recycle(path, run=subprocess.run):
    """To the Recycle Bin (never a delete); False when Windows cannot."""
    env = {**os.environ, RECYCLE_VAR: str(path)}
    r = run(["powershell", "-NoProfile", "-Command", RECYCLE_SCRIPT], capture_output=True, env=env, creationflags=CREATE_NO_WINDOW if os.name == "nt" else 0)
    return r.returncode == 0 and not Path(path).exists()


def place(made, dest, replace=False, say=print):
    """Copy each exe next to the .bat files: new or identical -> copied; different -> left (say so) unless replace."""
    for name, src in made.items():
        target = dest / name
        if target.exists() and filecmp.cmp(src, target, shallow=False):
            say(f"{name}: unchanged")
            continue
        if target.exists():
            if not replace:
                say(f"{name}: a different {name} is there, left as it is (--replace sends it to the Recycle Bin and puts the new one)")
                continue
            if not recycle(target):
                say(f"{name}: could not move the old one to the Recycle Bin, left as it is")
                continue
        shutil.copy2(src, target)
        say(f"{name}: {target.stat().st_size // 1024} KB")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", type=Path, default=ROOT / "build" / "launcher-exe")
    ap.add_argument("--no-copy", action="store_true", help="build only, copy nothing next to the .bat files")
    ap.add_argument("--replace", action="store_true", help="replace exe files that differ (the old ones to the Recycle Bin)")
    args = ap.parse_args(argv)
    if os.name != "nt":
        print("The exe launchers are Windows programs: on this system use the .bat or python launcher/launcher.py.")
        return 0
    gcc, windres = tool("gcc"), tool("windres")
    if not gcc or not windres:
        print("gcc and windres were not found on PATH. Install the host gcc (MSYS2: pacman -S --needed mingw-w64-x86_64-gcc) and put its bin folder on PATH;"
              " the .bat files work meanwhile.")
        return 1
    try:
        made = build(args.out, gcc, windres)
    except RuntimeError as e:
        print(e)
        return 1
    if not args.no_copy:
        place(made, ROOT, args.replace)
    return 0


if __name__ == "__main__":
    sys.exit(main())
