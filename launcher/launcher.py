#!/usr/bin/env python3
"""dc-halo launcher: find/save user paths, check toolchain, build, run.

All paths come from env vars or config/config.local (git-ignored).
Nothing in repo hardcodes a user path.

Usage:
  python launcher/launcher.py setup     # ask/detect paths, write config/config.local
  python launcher/launcher.py doctor    # report what is missing
  python launcher/launcher.py build     # make with config as env
  python launcher/launcher.py run       # start emulator on built image
"""
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CFG = ROOT / "config" / "config.local"
KEYS = {
    "KOS_BASE": "KallistiOS root (contains kernel/ and include/)",
    "KOS_CC_BASE": "sh-elf toolchain root (contains bin/sh-elf-gcc)",
    "HALO_XISO": "YOUR OWN Halo CE Xbox disc image (.iso/.xiso) or extracted folder",
    "DC_EMU": "Dreamcast emulator executable (e.g. Demul)",
    "DC_BIOS_DIR": "Dreamcast BIOS directory (optional)",
    "DC_OUT": "output directory for assets + disc image",
}
OPTIONAL = {"DC_BIOS_DIR"}


def load():
    cfg = {}
    if CFG.exists():
        for line in CFG.read_text(encoding="utf-8").splitlines():
            line = line.strip()
            if line and not line.startswith("#") and "=" in line:
                k, v = line.split("=", 1)
                cfg[k.strip()] = v.strip()
    for k in KEYS:  # env wins over file
        if os.environ.get(k):
            cfg[k] = os.environ[k]
    return cfg


def save(cfg):
    CFG.parent.mkdir(parents=True, exist_ok=True)
    lines = ["# written by launcher.py; private, git-ignored"]
    lines += [f"{k}={cfg.get(k, '')}" for k in KEYS]
    CFG.write_text("\n".join(lines) + "\n", encoding="utf-8")


def guess(cfg):
    """Cheap auto-detect from PATH and sibling dirs. User confirms in setup."""
    g = {}
    cc = shutil.which("sh-elf-gcc")
    if cc:
        g["KOS_CC_BASE"] = str(Path(cc).resolve().parent.parent)
    sib = ROOT.parent / "KallistiOS"
    if (sib / "kernel").is_dir():
        g["KOS_BASE"] = str(sib)
    for d in ROOT.parent.glob("demul*"):
        exe = d / "demul.exe"
        if exe.exists():
            g["DC_EMU"] = str(exe)
            if (d / "Bios").is_dir():
                g["DC_BIOS_DIR"] = str(d / "Bios")
    g["DC_OUT"] = str(ROOT / "out")
    return g


def cmd_setup(_):
    cfg = load()
    g = guess(cfg)
    print("dc-halo setup. Enter to keep [value]. We ship NO game files: give your own disc.")
    for k, desc in KEYS.items():
        cur = cfg.get(k) or g.get(k, "")
        ans = input(f"{k} - {desc}\n  [{cur}]: ").strip().strip('"')
        cfg[k] = ans or cur
    save(cfg)
    print(f"saved {CFG.relative_to(ROOT)}")
    return cmd_doctor(None)


def cmd_doctor(_):
    cfg = load()
    bad = 0

    def chk(ok, msg):
        nonlocal bad
        print(("[ok]   " if ok else "[FAIL] ") + msg)
        bad += 0 if ok else 1

    for k in KEYS:
        v = cfg.get(k, "")
        if not v:
            chk(k in OPTIONAL, f"{k} not set")
        else:
            chk(Path(v).exists() or k == "DC_OUT", f"{k} exists")
    kb, cc = cfg.get("KOS_BASE", ""), cfg.get("KOS_CC_BASE", "")
    if kb:
        chk((Path(kb) / "lib" / "dreamcast" / "libkallisti.a").exists(),
            "KallistiOS built (lib/dreamcast/libkallisti.a)")
    if cc:
        exe = Path(cc) / "bin" / ("sh-elf-gcc.exe" if os.name == "nt" else "sh-elf-gcc")
        chk(exe.exists(), "sh-elf-gcc found")
    chk(shutil.which("make") is not None, "make on PATH (use MSYS2/MinGW shell)")
    print("doctor: all good" if not bad else f"doctor: {bad} problem(s). See docs/BUILD.md")
    return 1 if bad else 0


def kos_env(cfg):
    env = dict(os.environ)
    env.update({k: v for k, v in cfg.items() if v})
    return env


def cmd_build(_):
    cfg = load()
    if not cfg.get("KOS_BASE"):
        sys.exit("run setup first")
    return subprocess.call(["make", "-C", str(ROOT)], env=kos_env(cfg))


def cmd_run(_):
    cfg = load()
    emu = cfg.get("DC_EMU")
    if not emu:
        sys.exit("DC_EMU not set; run setup")
    print("Start emulator and load image from DC_OUT manually (Demul CLI varies):")
    print(f"  emu: {emu}\n  out: {cfg.get('DC_OUT', '')}")
    return subprocess.call([emu])


def main():
    cmds = {"setup": cmd_setup, "doctor": cmd_doctor, "build": cmd_build, "run": cmd_run}
    if len(sys.argv) < 2 or sys.argv[1] not in cmds:
        print(__doc__)
        return 2
    return cmds[sys.argv[1]](sys.argv[2:])


if __name__ == "__main__":
    sys.exit(main())
