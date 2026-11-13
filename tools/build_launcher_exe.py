"""Build the small .exe launchers (launcher/exe/stub.c) with the host MinGW gcc + windres: dc-halo.exe, dc-halo-cli.exe, dce-map-editor.exe, setup-repos.exe.
#317 (Lead 2026-11-12): with no gcc / windres yet (a fresh PC, before SETUP installs MSYS2) the same four come from launcher/exe/Stub.cs, the C# twin, built
by Windows' own C# compiler (csc.exe of .NET Framework 4.x, part of Windows 10 / 11): dc-halo.bat makes dc-halo.exe on its first start that way.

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


def csc_tool(windir=None):
    """Windows' own C# compiler (.NET Framework 4.x: 64-bit folder first), else None."""
    base = Path(windir or os.environ.get("WINDIR") or "C:/Windows") / "Microsoft.NET"
    for folder in ("Framework64", "Framework"):
        exe = base / folder / "v4.0.30319" / "csc.exe"
        if exe.is_file():
            return exe
    return None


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


def build_csc(out_dir, csc):
    """Every target from Stub.cs into out_dir (the same names, kinds, icon, manifest and version strings as build()). Raises RuntimeError naming the log."""
    out_dir.mkdir(parents=True, exist_ok=True)
    log = out_dir / "build.log"
    made = {}
    for exe, defines, kind, desc in TARGETS:
        info = out_dir / f"{exe[:-4]}_info.cs"   # the version resource csc writes from these, as stub.rc's VERSIONINFO
        info.write_text("using System.Reflection;\n"
                        f'[assembly: AssemblyTitle("{desc}")] [assembly: AssemblyProduct("Halo: Dreamcast Evolved")] [assembly: AssemblyVersion("1.0.0.0")]\n'
                        '[assembly: AssemblyFileVersion("1.0.0")]\n', encoding="ascii")
        cc = [csc, "/nologo", "/optimize+", f"/target:{'winexe' if kind == 'windows' else 'exe'}", f"/define:{';'.join(defines)}",
              # normpath: csc reads "/out:D:/x/dc-halo.exe" (forward slashes, an MSYS python's paths) as an option of its own
              f"/win32icon:{os.path.normpath(ICON_DIR / 'halo_h.ico')}", f"/win32manifest:{os.path.normpath(SRC / 'stub.manifest')}",
              f"/out:{os.path.normpath(out_dir / exe)}", os.path.normpath(SRC / "Stub.cs"), os.path.normpath(info)]
        if hidden(cc, log):
            raise RuntimeError(f"csc failed for {exe}: see {log}")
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
    gcc, windres, csc = tool("gcc"), tool("windres"), csc_tool()
    if not (gcc and windres) and not csc:
        print("Neither gcc + windres (MSYS2 MinGW) nor Windows' C# compiler (.NET Framework 4) was found; the .bat files work meanwhile.")
        return 1
    try:
        made = build(args.out, gcc, windres) if gcc and windres else build_csc(args.out, csc)
    except RuntimeError as e:
        print(e)
        return 1
    if not args.no_copy:
        place(made, ROOT, args.replace)
    return 0


if __name__ == "__main__":
    sys.exit(main())
