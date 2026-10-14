#!/usr/bin/env python3
"""Halo: DCE launcher: find/save user paths, check toolchain, build, run.

All paths come from env vars or config/config.local (git-ignored).
Nothing in repo hardcodes a user path.

Usage:
  python launcher/launcher.py           # GUI with browse buttons (default)
  python launcher/launcher.py setup    # ask/detect paths, write config/config.local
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
    "HALO_DECOMP": "OpenCE decomp checkout (OpenCommunityEdition/OpenCE) used as source",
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
    if "KOS_CC_BASE" not in g:  # default dc-chain output under MSYS2
        for m in (os.environ.get("MSYS2_ROOT"), "C:\\msys64"):
            cand = Path(m or "") / "opt" / "toolchains" / "dc" / "sh-elf"
            if m and (cand / "bin").is_dir():
                g["KOS_CC_BASE"] = str(cand)
                break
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
    chk(shutil.which("make") is not None or (Path(os.environ.get("MSYS2_ROOT") or "C:/msys64") / "usr" / "bin" / "make.exe").exists(), "make available (PATH or MSYS2)")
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
    ps = ROOT / "tools" / "build-game.ps1"
    return subprocess.call(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass",
                            "-File", str(ps)], env=kos_env(cfg))


def cmd_run(_):
    cfg = load()
    emu = cfg.get("DC_EMU")
    if not emu:
        sys.exit("DC_EMU not set; run setup")
    iso = Path(cfg.get("DC_OUT") or ROOT / "out") / "halo-dce.iso"
    if not iso.exists():
        sys.exit(f"{iso} missing; build first")
    return subprocess.call([emu, "-run=dc", f"-image={iso}"], cwd=str(Path(emu).parent))


FILE_KEYS = {"HALO_XISO", "DC_EMU"}  # pick file (HALO_XISO may also be a folder)


def cmd_gui(_):
    import tkinter as tk
    from tkinter import filedialog, messagebox

    cfg = load()
    for k, v in guess(cfg).items():
        cfg.setdefault(k, v) if not cfg.get(k) else None
    root = tk.Tk()
    root.title("Halo: DCE launcher")
    vars_ = {}

    def browse(k):
        cur = vars_[k].get() or str(ROOT)
        if k == "HALO_XISO":
            p = filedialog.askopenfilename(
                title="Your Halo CE Xbox disc image (Cancel = pick folder)",
                filetypes=[("Disc image", "*.iso *.xiso"), ("All", "*.*")])
            p = p or filedialog.askdirectory(title="Extracted Halo folder", initialdir=cur)
        elif k in FILE_KEYS:
            p = filedialog.askopenfilename(initialdir=cur)
        else:
            p = filedialog.askdirectory(initialdir=cur)
        if p:
            vars_[k].set(p)

    for i, (k, desc) in enumerate(KEYS.items()):
        tk.Label(root, text=f"{k}\n{desc}", justify="left", anchor="w").grid(
            row=i, column=0, sticky="w", padx=6, pady=3)
        vars_[k] = tk.StringVar(value=cfg.get(k, ""))
        tk.Entry(root, textvariable=vars_[k], width=60).grid(row=i, column=1, padx=6)
        tk.Button(root, text="Browse", command=lambda k=k: browse(k)).grid(row=i, column=2, padx=6)

    def grab():
        c = {k: v.get().strip().strip('"') for k, v in vars_.items()}
        save(c)
        return c

    def do(fn, msg=None):
        grab()
        rc = fn(None)
        if msg:
            messagebox.showinfo("Halo: DCE", msg if not rc else "Failed; see console.")

    bar = tk.Frame(root)
    bar.grid(row=len(KEYS), column=0, columnspan=3, pady=8)
    for label, fn in (("Save", lambda: (grab(), messagebox.showinfo("Halo: DCE", "Saved (private, git-ignored)"))),
                      ("Check", lambda: do(cmd_doctor, "All good")),
                      ("Build", lambda: do(cmd_build, "Build done")),
                      ("Run emulator", lambda: do(cmd_run))):
        tk.Button(bar, text=label, command=fn, width=14).pack(side="left", padx=4)
    root.mainloop()
    return 0


def main():
    cmds = {"gui": cmd_gui, "setup": cmd_setup, "doctor": cmd_doctor, "build": cmd_build, "run": cmd_run}
    if len(sys.argv) < 2:
        return cmd_gui(None)
    if sys.argv[1] not in cmds:
        print(__doc__)
        return 2
    return cmds[sys.argv[1]](sys.argv[2:])


if __name__ == "__main__":
    sys.exit(main())
