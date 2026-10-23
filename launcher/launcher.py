#!/usr/bin/env python3
"""Halo: DCE launcher: find/save user paths, check toolchain, build, run.

All paths come from env vars or config/config.local (git-ignored).
Nothing in repo hardcodes a user path.

Usage:
  python launcher/launcher.py           # GUI with browse buttons (default)
  python launcher/launcher.py setup    # ask/detect paths, write config/config.local
  python launcher/launcher.py repos    # fetch public build/reference source repos
  python launcher/launcher.py doctor    # report what is missing
  python launcher/launcher.py build     # make with config as env
  python launcher/launcher.py run       # start emulator on built image
"""
import os
import re
import shutil
import subprocess
import sys
import time
import webbrowser
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CFG = ROOT / "config" / "config.local"
KEYS = {
    "KOS_BASE": "KallistiOS root (contains kernel/ and include/)",
    "KOS_CC_BASE": "sh-elf toolchain root (contains bin/sh-elf-gcc)",
    "HALO_XISO": "YOUR OWN Halo CE Xbox disc image (.iso/.xiso) or extracted folder",
    "HALO2_XISO": "YOUR OWN Halo 2 Xbox disc image (.iso/.xiso) or extracted folder",
    "HALO_DECOMP": "OpenCE decomp checkout (OpenCommunityEdition/OpenCE) used as source",
    "DC_EMU": "Dreamcast emulator executable (e.g. Demul)",
    "DC_BIOS_DIR": "Dreamcast BIOS directory (optional)",
    "DC_OUT": "output directory for assets + disc image",
}
OPTIONAL = {"DC_BIOS_DIR", "HALO_DECOMP"}
HALO_MCC_URL = "https://www.halowaypoint.com/halo-the-master-chief-collection"
HALO2_REQUIRED = ("HALO2_XISO is required: set it to your own Halo 2 Xbox XISO or extracted disc folder; "
                  "DCE needs maps/01b_spacestation.map for Cortana.")


def load():
    cfg = {}
    if CFG.exists():
        for line in CFG.read_text(encoding="utf-8").splitlines():
            line = line.strip()
            if line and not line.startswith("#") and "=" in line:
                k, v = line.split("=", 1)
                cfg[k.strip()] = v.strip()
    for k in (*KEYS, "DC_IMAGE"):  # env wins over file
        if os.environ.get(k):
            cfg[k] = os.environ[k]
    return cfg


def save(cfg):
    CFG.parent.mkdir(parents=True, exist_ok=True)
    lines = ["# written by launcher.py; private, git-ignored"]
    lines += [f"{k}={v}" for k, v in cfg.items()]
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
    sib = ROOT / "third_party" / "KallistiOS"
    if (sib / "kernel").is_dir():
        g["KOS_BASE"] = str(sib)
    decomp = ROOT / "third_party" / "OpenCE"
    if (decomp / "source").is_dir():
        g["HALO_DECOMP"] = str(decomp)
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
        if k == "HALO_DECOMP":
            print(f"[info] {k} not required for menu build")
            continue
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
    bundled_packer = ROOT / "third_party" / "mkdcdisc" / "build" / "mkdcdisc.exe"
    legacy_packer = ROOT / "tools" / "bin" / "mkdcdisc.exe"
    packer = os.environ.get("MKDCDISC") or str(bundled_packer if bundled_packer.is_file() else legacy_packer)
    chk(Path(packer).is_file() or shutil.which("mkdcdisc") is not None,
        "mkdcdisc available (third_party build/, legacy tools/bin/, MKDCDISC or PATH)")
    chk(shutil.which("ffmpeg") is not None, "FFmpeg available for Xbox menu audio decoding")
    invader = ROOT / "third_party" / "invader" / "src" / "tag" / "hek" / "definition"
    chk(invader.is_dir(), "Invader tag definitions available (run 'repos' if missing)")
    print("doctor: all good" if not bad else f"doctor: {bad} problem(s). See docs/BUILD.md")
    return 1 if bad else 0


def cmd_repos(_):
    """Fetch public source dependencies only; game images and BIOS stay user supplied."""
    script = ROOT / "tools" / "setup-repos.ps1"
    return subprocess.call(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass",
                            "-File", str(script)])


def kos_env(cfg):
    env = dict(os.environ)
    env.update({k: v for k, v in cfg.items() if v})
    return env


def cmd_build(_):
    cfg = load()
    if not cfg.get("HALO2_XISO"):
        sys.exit(HALO2_REQUIRED)
    if not cfg.get("HALO_XISO"):
        sys.exit("HALO_XISO is required; run setup and choose your original Halo CE Xbox game image")
    if not cfg.get("KOS_BASE"):
        sys.exit("run setup first")
    result = subprocess.call([sys.executable, str(ROOT / "tools" / "assets" / "h2_cortana.py"), "--prepare-map"],
                             env=kos_env(cfg))
    if result:
        return result
    result = subprocess.call([sys.executable, str(ROOT / "tools" / "extract-menu-audio.py")],
                             env=kos_env(cfg))
    if result:
        return result
    result = subprocess.call([sys.executable, str(ROOT / "tools" / "extract-menu-graphics.py")],
                             env=kos_env(cfg))
    if result:
        return result
    ps = ROOT / "tools" / "build-game.ps1"
    return subprocess.call(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass",
                            "-File", str(ps)], env=kos_env(cfg))


def built_image(cfg):
    """The newer of the dev image (what the build writes) and the promoted image."""
    out = Path(cfg.get("DC_OUT") or ROOT / "out")
    promoted, dev = out / "halo-dce.cdi", out / "halo-dce-dev.cdi"
    if dev.is_file() and (not promoted.is_file() or dev.stat().st_mtime > promoted.stat().st_mtime):
        return dev
    return promoted


def image_built(path, now=None):
    """'built 2026-10-14 17:44:49 (3 min ago)' for the image file, or why there is none."""
    path = Path(path)
    if not path.is_file():
        return "no image at this path yet"
    stamp = path.stat().st_mtime
    secs = max(0, int((now if now is not None else time.time()) - stamp))
    if secs < 60:
        ago = f"{secs} s ago"
    elif secs < 3600:
        ago = f"{secs // 60} min ago"
    elif secs < 86400:
        ago = f"{secs // 3600} h {secs % 3600 // 60} min ago"
    else:
        ago = f"{secs // 86400} d {secs % 86400 // 3600} h ago"
    return f"built {time.strftime('%Y-%m-%d %H:%M:%S', time.localtime(stamp))} ({ago})"


def launch_image(cfg, image_path=None):
    emu = Path(cfg.get("DC_EMU") or "")
    image = Path(image_path or cfg.get("DC_IMAGE") or built_image(cfg)).resolve()
    if not emu.is_file():
        raise ValueError("Choose your Demul executable in the Image tab.")
    if not image.is_file():
        raise ValueError(f"Image missing: {image}\nChoose a CDI/GDI or build the game first.")
    if image.suffix.lower() not in {".cdi", ".gdi"}:
        raise ValueError("Choose a bootable Dreamcast CDI or GDI image.")
    emu = emu.resolve()
    # Demul retains its last GD-ROM plugin; gdrCHD cannot load our CDI.
    # Preserve the original INI verbatim except for this one plugin setting.
    plugin = emu.parent / "plugins" / "gdrImage.dll"
    ini = emu.parent / "Demul.ini"
    if not plugin.is_file() or not ini.is_file():
        raise ValueError("Demul needs Demul.ini and plugins/gdrImage.dll. Configure Demul once first.")
    raw = ini.read_bytes()
    content = raw.decode("latin1")
    section = re.search(r"(?ims)^\[plugins\][^\r\n]*\r?\n.*?(?=^\[|\Z)", content)
    if not section:
        raise ValueError("Demul.ini has no plugins section. Configure Demul once first.")
    block = section.group()
    replacement, count = re.subn(r"(?im)^(gdr\s*=\s*)[^\r\n]*", r"\g<1>gdrImage.dll", block)
    if count != 1:
        raise ValueError("Demul.ini has no unique GD-ROM plugin setting.")
    updated = content[:section.start()] + replacement + content[section.end():]
    if updated != content:
        backup = ini.with_suffix(".ini.launcher-backup")
        if not backup.exists():
            backup.write_bytes(raw)
        ini.write_bytes(updated.encode("latin1"))
    return subprocess.Popen([str(emu), "-run=dc", f"-image={image}"], cwd=str(emu.parent))


def cmd_run(args):
    try:
        launch_image(load(), args[0] if args else None)
        return 0
    except (OSError, ValueError) as exc:
        print(f"Launch failed: {exc}", file=sys.stderr)
        return 1


FILE_KEYS = {"HALO_XISO", "HALO2_XISO", "DC_EMU"}  # Halo images may also be folders


def cmd_gui(_):
    import tkinter as tk
    from tkinter import filedialog, messagebox, ttk

    cfg = load()
    for k, v in guess(cfg).items():
        cfg.setdefault(k, v) if not cfg.get(k) else None
    root = tk.Tk()
    root.title("Halo: DCE launcher")
    tabs = ttk.Notebook(root)
    tabs.pack(fill="both", expand=True, padx=10, pady=10)
    images = ttk.Frame(tabs, padding=12)
    settings = ttk.Frame(tabs, padding=12)
    tabs.add(images, text="Image")
    tabs.add(settings, text="Build / Setup")
    images.columnconfigure(1, weight=1)
    image_var = tk.StringVar(value=cfg.get("DC_IMAGE") or str(built_image(cfg)))
    status = tk.StringVar(value="Choose image, then Launch game. Close any running Demul game first.")
    vars_ = {}

    def browse(k):
        cur = vars_[k].get() or str(ROOT)
        if k in {"HALO_XISO", "HALO2_XISO"}:
            p = filedialog.askopenfilename(
                title=f"Your {'Halo CE' if k == 'HALO_XISO' else 'Halo 2'} Xbox disc image (Cancel = pick folder)",
                filetypes=[("Disc image", "*.iso *.xiso"), ("All", "*.*")])
            p = p or filedialog.askdirectory(title="Extracted Halo folder", initialdir=cur)
        elif k in FILE_KEYS:
            p = filedialog.askopenfilename(initialdir=cur)
        else:
            p = filedialog.askdirectory(initialdir=cur)
        if p:
            vars_[k].set(p)

    for i, (k, desc) in enumerate(KEYS.items()):
        tk.Label(settings, text=f"{k}\n{desc}", justify="left", anchor="w").grid(
            row=i, column=0, sticky="w", padx=6, pady=3)
        vars_[k] = tk.StringVar(value=cfg.get(k, ""))
        tk.Entry(settings, textvariable=vars_[k], width=60).grid(row=i, column=1, padx=6)
        tk.Button(settings, text="Browse", command=lambda k=k: browse(k)).grid(row=i, column=2, padx=6)

    def grab():
        c = dict(cfg)
        c.update({k: v.get().strip().strip('"') for k, v in vars_.items()})
        c["DC_IMAGE"] = image_var.get().strip().strip('"')
        save(c)
        return c

    def do(fn, msg=None):
        try:
            grab()
            rc = fn(None)
            if msg:
                messagebox.showinfo("Halo: DCE", msg if not rc else "Failed; see console.")
        except (OSError, ValueError, SystemExit) as exc:
            messagebox.showerror("Halo: DCE", str(exc))

    def browse_image():
        current = Path(image_var.get())
        selected = filedialog.askopenfilename(title="Bootable Dreamcast image",
            initialdir=str(current.parent if current.parent.is_dir() else ROOT / "out"),
            filetypes=[("Dreamcast images", "*.cdi *.gdi"), ("All files", "*.*")])
        if selected:
            image_var.set(selected)
            status.set("Image selected. Ready to launch.")

    def use_build():
        latest = built_image({k: v.get() for k, v in vars_.items()})
        if Path(latest).is_file():
            image_var.set(str(latest))
            status.set("Refreshed: latest build selected.")
        else:
            status.set("No built CDI found; image unchanged. Use Build / Setup.")
        update_built()

    def launch():
        try:
            process = launch_image(grab())
            status.set("Game launched in Demul.")
            launch_button.configure(state="disabled")
            def poll():
                result = process.poll()
                if result is None:
                    root.after(500, poll)
                else:
                    launch_button.configure(state="normal")
                    status.set("Demul closed. Ready to launch." if result == 0 else f"Demul exited ({result}). Check its BIOS/plugin settings.")
            root.after(500, poll)
        except (OSError, ValueError) as exc:
            status.set("Launch failed.")
            messagebox.showerror("Cannot launch game", str(exc))

    ttk.Label(images, text="Dreamcast game image").grid(row=0, column=0, sticky="w", pady=8)
    ttk.Entry(images, textvariable=image_var, width=70).grid(row=0, column=1, sticky="ew", padx=8)
    ttk.Button(images, text="Browse...", command=browse_image).grid(row=0, column=2)
    ttk.Label(images, text="Demul executable").grid(row=1, column=0, sticky="w", pady=8)
    ttk.Entry(images, textvariable=vars_["DC_EMU"]).grid(row=1, column=1, sticky="ew", padx=8)
    ttk.Button(images, text="Browse...", command=lambda: browse("DC_EMU")).grid(row=1, column=2)
    ttk.Button(images, text="Refresh", command=use_build).grid(row=2, column=0, pady=20)
    launch_button = ttk.Button(images, text="Launch game", command=launch)
    launch_button.grid(row=2, column=1, sticky="w", padx=8, pady=20)
    ttk.Label(images, textvariable=status, wraplength=700).grid(row=3, column=0, columnspan=3, sticky="w")
    built_var = tk.StringVar()
    ttk.Label(images, textvariable=built_var).grid(row=4, column=0, columnspan=3, sticky="w", pady=(10, 0))

    def update_built():   # the file is the truth: a build finishing, or Demul holding the old image, shows here
        built_var.set("Image " + image_built(image_var.get().strip().strip('"')))

    def refresh_built():
        update_built()
        root.after(2000, refresh_built)
    refresh_built()

    bar = tk.Frame(settings)
    bar.grid(row=len(KEYS), column=0, columnspan=3, pady=8)
    for label, fn in (("Save", lambda: (grab(), messagebox.showinfo("Halo: DCE", "Saved (private, git-ignored)"))),
                      ("Check", lambda: do(cmd_doctor, "All good")),
                      ("Fetch source repos", lambda: do(cmd_repos, "Source repo fetch done")),
                      ("Build", lambda: do(cmd_build, "Build done")),
                      ("Image tab", lambda: tabs.select(images))):
        tk.Button(bar, text=label, command=fn, width=14).pack(side="left", padx=4)
    links = tk.Frame(settings)
    links.grid(row=len(KEYS) + 1, column=0, columnspan=3, pady=(0, 8))
    tk.Label(links, text="DCE needs original Xbox XISO/cache files; it never downloads or ships game images.").pack(side="left", padx=4)
    tk.Button(links, text="Halo CE official info (not build input)", command=lambda: webbrowser.open(HALO_MCC_URL)).pack(side="left", padx=4)
    tk.Button(links, text="Halo 2 official info (not build input)", command=lambda: webbrowser.open(HALO_MCC_URL)).pack(side="left", padx=4)
    root.mainloop()
    return 0


def main():
    cmds = {"gui": cmd_gui, "setup": cmd_setup, "doctor": cmd_doctor, "repos": cmd_repos,
            "build": cmd_build, "run": cmd_run}
    if len(sys.argv) < 2:
        return cmd_gui(None)
    if sys.argv[1] not in cmds:
        print(__doc__)
        return 2
    return cmds[sys.argv[1]](sys.argv[2:])


if __name__ == "__main__":
    sys.exit(main())
