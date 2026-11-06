#!/usr/bin/env python3
"""Halo: DCE launcher: find/save user paths, check toolchain, build, run.

All paths come from env vars or config/config.local (git-ignored).
Nothing in repo hardcodes a user path.

Usage:
  python launcher/launcher.py           # window: Start here (checklist), Play, Settings
  python launcher/launcher.py status    # the checklist in the terminal: what is done, what is next
  python launcher/launcher.py setup     # choose your discs; detect the rest; write config/config.local
  python launcher/launcher.py repos     # fetch public build/reference source repos
  python launcher/launcher.py install   # offer to fetch/build missing emulators and tools (asks first)
  python launcher/launcher.py doctor    # every check, with a fix for each failure
  python launcher/launcher.py build     # menu assets, then compile and write the disc image
  python launcher/launcher.py run       # start emulator on built image (Flycast first, or --emu demul; --console: Flycast's serial console to a log file)
"""
import os
import re
import hashlib
import importlib.util
import json
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request
import webbrowser
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CFG = ROOT / "config" / "config.local"
KEYS = {
    "KOS_BASE": "KallistiOS root (contains kernel/ and include/)",
    "KOS_CC_BASE": "sh-elf toolchain root (contains bin/sh-elf-gcc)",
    "HALO_XISO": "YOUR OWN Halo CE Xbox disc image (.iso/.xiso) or extracted folder",
    "HALO2_XISO": "YOUR OWN Halo 2 Xbox disc image (.iso/.xiso) or extracted folder",
    "HALO_DECOMP": "OpenCE decomp checkout (OpenCommunityEdition/OpenCE), reference only: read for behaviour, not compiled in",
    "PLAY_MODE": "how you play: emulator, gdemu or gdrom (see the 'How to play' step)",
    "BUILD_CONTENT": "what to build: campaign, multiplayer or both (see the 'What to build' step)",
    "EMU": "emulator Play starts: flycast (default), demul, or ask (asks each time)",
    "FLYCAST_EXE": "Flycast executable (portable install: emu.cfg and data/ beside it)",
    "DC_EMU": "Demul executable (optional)",
    "DC_BIOS_DIR": "Dreamcast BIOS directory (optional)",
    "DC_OUT": "output directory for assets + disc image",
}
OPTIONAL = {"DC_BIOS_DIR", "HALO_DECOMP", "EMU", "FLYCAST_EXE", "DC_EMU", "PLAY_MODE", "BUILD_CONTENT"}
# Plain-language names for the settings screen and setup; the KEY stays visible in small print for config.local readers.
LABELS = {
    "HALO_XISO": "Halo CE disc",
    "HALO2_XISO": "Halo 2 disc",
    "KOS_BASE": "KallistiOS folder",
    "KOS_CC_BASE": "sh-elf compiler folder",
    "HALO_DECOMP": "OpenCE source folder",
    "PLAY_MODE": "How to play",
    "BUILD_CONTENT": "What to build",
    "EMU": "Emulator",
    "FLYCAST_EXE": "Flycast program",
    "DC_EMU": "Demul program",
    "DC_BIOS_DIR": "Dreamcast BIOS folder",
    "DC_OUT": "Output folder",
}
L = "python launcher/launcher.py"   # how the steps are typed in the terminal (dc-halo.bat <step> does the same)
BAKE_EFFORTS = ("Max (Sequential)", "Hunks (3 at a time, sequentially)")


def bake_effort(cfg):
    value = cfg.get("BAKE_EFFORT", "")
    return value if value in BAKE_EFFORTS else BAKE_EFFORTS[0]

# What to do about each failed doctor line: the same words in the terminal and in the window.
FIX = {
    "HALO_XISO": f"run '{L} setup' and pick your own Halo CE Xbox disc image (.iso/.xiso) or its extracted folder",
    "HALO2_XISO": f"run '{L} setup' and pick your own Halo 2 Xbox disc image (.iso/.xiso) or its extracted folder (both discs are required)",
    "KOS_BASE": f"run '{L} install kos' (clones and builds KallistiOS), or '{L} setup' if you already have it",
    "KOS_CC_BASE": f"run '{L} install kos' (builds the sh-elf compiler), or '{L} setup' if you already have it",
    "libkallisti": f"KallistiOS is not built yet: run '{L} install kos'",
    "sh-elf-gcc": f"the compiler is not built yet: run '{L} install kos'",
    "make": "install MSYS2 (https://www.msys2.org), then 'pacman -S make git' in an MSYS2 shell",
    "mkdcdisc": f"run '{L} install mkdcdisc'",
    "ffmpeg": "install FFmpeg and put it on PATH (for example: winget install Gyan.FFmpeg)",
    "invader": f"run '{L} repos' (public source repos only, no game files)",
    "emulator": f"run '{L} install flycast' (asks before it downloads anything)",
    "path": f"the saved path does not exist: run '{L} setup' and pick it again",
    "python-package": "python -m pip install {pkg}   (the launcher offers this when a build step needs it)",
    "mingw-gcc": "in an MSYS2 MINGW64 shell: pacman -S --needed mingw-w64-x86_64-gcc   (the launcher offers this before a build)",
}
# The Python packages the asset tools import: the one list the doctor, the build recovery and an update read.
PY_REQUIREMENTS = (("numpy", "numpy"), ("PIL", "Pillow"))
# The build Python (tools/setup_build_venv.py): a venv inside the checkout that holds the asset tools' packages, so a fresh clone builds
# without touching the system Python. build_python() is that venv's python once it exists, else the launcher's own.
BUILD_VENV_SETUP = ROOT / "tools" / "setup_build_venv.py"


def build_venv_python():
    return ROOT / "tools" / "bin" / "build-venv" / ("Scripts/python.exe" if os.name == "nt" else "bin/python")


def build_python():
    venv = build_venv_python()
    return str(venv) if venv.is_file() else sys.executable
# Updates (the user, 2026-10-26): opt-in, a plain `git fetch` of main only, a badge, and an Update that never discards anything.
UPDATE_URL = "https://github.com/JiltedValkyrie/dc-halo.git"
UPDATE_BRANCH = "main"
UPDATE_EVERY = 24 * 60 * 60   # seconds between two automatic checks (a launcher start always checks once)
UPDATE_KEYS = ("UPDATE_CHECK", "UPDATE_LAST")   # in config.local, not in KEYS: not paths, no settings row, no doctor line
EMULATORS = ("flycast", "demul")   # Flycast first: it is the default pick
EMU_CHOICES = (*EMULATORS, "ask")   # EMU in config.local; "ask" asks which one at every Play
# How the player runs the game: what the build makes for each (the words are the user's own).
MODES = ("emulator", "gdemu", "gdrom")
MODE_NAMES = {"emulator": "Emulator", "gdemu": "GDemu", "gdrom": "GD-ROM (CD-R)"}
MODE_TEXT = {"emulator": "creates a single image, no disc swap",
             "gdemu": "creates a single image, no disc swap",
             "gdrom": "creates two disc images, the game is split between them, disc swapping"}
# What the build holds (F15.content, Lead 2026-11-03; docs/archive/multiplayer/MP_PORT_PLAN.md sec 14): a person who wants one half stores or burns only it.
# The game's menu keeps every row: a half that is not on the image says so (single image) or asks for its disc (GD-ROM). Sizes from the 2026-11-03 stage.
CONTENTS = ("campaign", "multiplayer", "both")
CONTENT_NAMES = {"campaign": "Campaign + Outpost", "multiplayer": "Multiplayer", "both": "Both"}
CONTENT_TEXT = {"campaign": "the campaign, OUTPOST and FIREFIGHT: about 1,250 MB, or 2 CD-Rs",
                "multiplayer": "multiplayer only: about 300 MB, or 1 CD-R",
                "both": "both halves: about 1,550 MB, or 3 CD-Rs"}
# Images with the MULTIPLAYER half are Parity test images until she approves MULTIPLAYER (tools/build_number.py MP_APPROVED, mk/mp.mk mp-disc).
MP_APPROVED = False
# BOTH as ONE single image (tracker F15.exec): the campaign ELF boots, MULTIPLAYER hops to the MP ELF on the same image (build-game.ps1 -Content both).
FULL_IMAGE_READY = True
FLYCAST_API = "https://api.github.com/repos/flyinghead/flycast/releases/latest"
FLYCAST_REPO = "https://github.com/flyinghead/flycast"
DEMUL_URL = "https://demul.emulation64.com/"
FLYCAST_BIOS = ("dc_boot.bin", "dc_bios.bin")   # the names Flycast looks for in its data/ folder
# "With the console" for Flycast (checked on the Play tab, or run --console): Flycast's own serial console, on Windows an
# AllocConsole() window that prints the game's serial/printf lines (flycast core/hw/sh4/modules/serial.cpp PTYPipe::init).
# It is the transient -config value of that one run (core/cfg/cl.cpp parseConfigOption): emu.cfg is never read for it,
# never written, nothing to back up. Demul has no such switch: the checkbox is greyed out when Play starts Demul.
FLYCAST_CONSOLE_CONFIG = "config:Debug.SerialConsoleEnabled=yes"
# The tick no longer opens that window: the serial text goes to a file in the log folder, as if typed `flycast.exe ... > log.txt`.
# A plain `>` does not work with the stock exe: the AllocConsole() above swaps the inherited stdout for the new console, so the file
# stays empty (tested 2026-11-01 with a stand-in that runs the same AllocConsole / _dup2 steps). When the process already has a
# console, AllocConsole() fails and the lines go out through the inherited stdout (serial.cpp: tty stays 1). A GUI exe never gets a
# console, so the launcher runs a COPY of the exe with the PE subsystem set to console (3), hidden (CREATE_NO_WINDOW).
# The copy sits beside the exe (portable emu.cfg and data/ are found there), named from the source size and time; the original is untouched.
PE_SUBSYSTEM_CONSOLE = 3
CREATE_NO_WINDOW = 0x08000000
# config.local flags that are not paths: no settings row, no doctor line (the same idea as UPDATE_KEYS)
OPTION_KEYS = ("FLYCAST_CONSOLE",)
HALO_MCC_URL = "https://www.halowaypoint.com/halo-the-master-chief-collection"
STEAM_MCC_URL = "https://store.steampowered.com/app/976730/Halo_The_Master_Chief_Collection/"
HALO2_REQUIRED = ("HALO2_XISO is required: set it to your own Halo 2 Xbox XISO or extracted disc folder; "
                  "DCE needs maps/01b_spacestation.map for Cortana.")


def load_file():
    """Only what config/config.local says: what setup and the window save back (an env var is never written to the file)."""
    cfg = {}
    if CFG.exists():
        for line in CFG.read_text(encoding="utf-8").splitlines():
            line = line.strip()
            if line and not line.startswith("#") and "=" in line:
                k, v = line.split("=", 1)
                cfg[k.strip()] = v.strip()
    return cfg


def env_overrides(file_cfg=None):
    """{key: value} for every setting an environment variable currently overrides."""
    return {k: os.environ[k] for k in (*KEYS, "DC_IMAGE") if os.environ.get(k)
            and (file_cfg is None or file_cfg.get(k) != os.environ[k])}


def load():
    cfg = load_file()
    cfg.update(env_overrides())  # env wins over file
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
    for d in sorted(ROOT.parent.glob("flycast*")):   # a portable release (or a build copied beside its exe)
        exe = d / ("flycast.exe" if os.name == "nt" else "flycast")
        if exe.is_file():
            g["FLYCAST_EXE"] = str(exe)
            break
    g["DC_OUT"] = str(ROOT / "out")
    return g


def _ask(prompt):
    """input() that turns a closed stdin (a double-click, a pipe) into a plain message instead of a traceback."""
    try:
        return input(prompt)
    except EOFError:
        raise SystemExit("\nNo keyboard to ask: run this step in a terminal, or use the window (dc-halo.bat).")


def play_mode(cfg):
    """PLAY_MODE from the settings; anything else (not chosen yet, a typo) is the emulator."""
    value = (cfg.get("PLAY_MODE") or "").strip().lower()
    return value if value in MODES else "emulator"


def build_content(cfg):
    """BUILD_CONTENT from the settings; anything else (not chosen yet, a typo) is the campaign: the build as it always was."""
    value = (cfg.get("BUILD_CONTENT") or "").strip().lower()
    return value if value in CONTENTS else "campaign"


def content_menu():
    return "\n".join(f"  {i}) {CONTENT_NAMES[c]}: {CONTENT_TEXT[c]}" for i, c in enumerate(CONTENTS, 1))


def choose_content(cfg, ask=input):
    """The 'What do you want to build?' question; Enter keeps the saved choice (Campaign + Outpost the first time)."""
    default = build_content(cfg)
    answer = ask(f"What do you want to build?\n{content_menu()}\n  [{CONTENTS.index(default) + 1}]: ").strip().lower()
    if answer in CONTENTS:
        return answer
    if answer.isdigit() and 1 <= int(answer) <= len(CONTENTS):
        return CONTENTS[int(answer) - 1]
    return default


def mode_menu():
    return "\n".join(f"  {i}) {MODE_NAMES[m]}: {MODE_TEXT[m]}" for i, m in enumerate(MODES, 1))


def choose_mode(cfg, ask=input):
    """The 'How do you want to play?' question; Enter keeps the saved choice (Emulator the first time)."""
    default = play_mode(cfg)
    answer = ask(f"How do you want to play?\n{mode_menu()}\n  [{MODES.index(default) + 1}]: ").strip().lower()
    if answer in MODES:
        return answer
    if answer.isdigit() and 1 <= int(answer) <= len(MODES):
        return MODES[int(answer) - 1]
    return default


def choose_emu_setting(cfg, ask=input):
    """Both emulators found: which one Play starts (1 Flycast, 2 Demul, 3 ask each time). Enter keeps the saved choice."""
    saved = (cfg.get("EMU") or "").lower()
    default = saved if saved in EMU_CHOICES else EMULATORS[0]
    names = ("Flycast", "Demul", "Ask me each time")
    answer = ask("Both emulators are set up. Which one should Play start?  "
                 + "  ".join(f"{i}) {n}" for i, n in enumerate(names, 1)) + f"  [{EMU_CHOICES.index(default) + 1}]: ").strip().lower()
    if answer in EMU_CHOICES:
        return answer
    if answer.isdigit() and 1 <= int(answer) <= len(EMU_CHOICES):
        return EMU_CHOICES[int(answer) - 1]
    return default


def cmd_setup(_):
    """Ask only what is needed: the two discs, then anything not detected. Advanced settings stay behind one question."""
    file_cfg = load_file()
    cfg = dict(file_cfg)
    g = guess(cfg)
    print("Halo: DCE setup. Press Enter to keep the value in [brackets]. Nothing is downloaded or changed here;\n"
          "answers go to config/config.local (private, git-ignored). We ship NO game files: give your own discs.\n")
    for k in env_overrides(file_cfg):
        print(f"Note: the environment variable {k} is set and overrides the saved value; it is not written to the file.")

    def ask_key(k):
        cur = cfg.get(k) or g.get(k, "")
        ans = _ask(f"{LABELS[k]}  ({k})\n  {KEYS[k]}\n  [{cur}]: ").strip().strip('"')
        cfg[k] = ans or cur
    for k in ("HALO_XISO", "HALO2_XISO"):
        ask_key(k)
    for k in ("KOS_BASE", "KOS_CC_BASE"):
        if k in env_overrides(file_cfg) or (cfg.get(k) and Path(cfg[k]).exists()):
            continue   # set by the environment, or saved already and still there: no question
        if g.get(k):
            cfg[k] = g[k]   # found automatically: shown in the status below, changeable under the advanced question
            continue
        ask_key(k)
    cfg["DC_OUT"] = cfg.get("DC_OUT") or g["DC_OUT"]
    for k in ("FLYCAST_EXE", "DC_EMU"):
        cfg[k] = cfg.get(k) or g.get(k, "")
    if "PLAY_MODE" in env_overrides(file_cfg):
        print("Note: the environment variable PLAY_MODE is set and overrides the saved value; it is not written to the file.")
    else:
        cfg["PLAY_MODE"] = choose_mode(cfg, _ask)
    if "BUILD_CONTENT" in env_overrides(file_cfg):
        print("Note: the environment variable BUILD_CONTENT is set and overrides the saved value; it is not written to the file.")
    else:
        cfg["BUILD_CONTENT"] = choose_content(cfg, _ask)
    if play_mode(cfg) == "emulator" and all(emulator_exe(cfg, e) for e in EMULATORS) and "EMU" not in env_overrides(file_cfg):
        cfg["EMU"] = choose_emu_setting(cfg, _ask)
    if _ask("\nChange emulator, BIOS, OpenCE, compiler or output folder settings? [y/N] ").strip().lower() in ("y", "yes"):
        for k in ("EMU", "FLYCAST_EXE", "DC_EMU", "DC_BIOS_DIR", "HALO_DECOMP", "KOS_BASE", "KOS_CC_BASE", "DC_OUT"):
            ask_key(k)
    if cfg.get("EMU", "").lower() not in EMU_CHOICES:
        cfg["EMU"] = ""   # unset: Flycast first, Demul when it is the only one found
    else:
        cfg["EMU"] = cfg["EMU"].lower()
    save(cfg)
    print(f"\nSaved {CFG}.\n")
    code = cmd_status(None)
    if sys.stdin.isatty():
        offer_missing(load())
    return code


def mkdcdisc_found():
    bundled_packer = ROOT / "third_party" / "mkdcdisc" / "build" / "mkdcdisc.exe"
    legacy_packer = ROOT / "tools" / "bin" / "mkdcdisc.exe"
    packer = os.environ.get("MKDCDISC") or str(bundled_packer if bundled_packer.is_file() else legacy_packer)
    return Path(packer).is_file() or shutil.which("mkdcdisc") is not None


def run_checks(cfg):
    """[(level, message, fix, group)] for every doctor line; level is ok, FAIL or info, fix is set on a FAIL."""
    out = []

    def add(level, msg, fix=None, group="tools"):
        out.append((level, msg, fix, group))

    def chk(ok, msg, fix, group="tools"):
        add("ok" if ok else "FAIL", msg, None if ok else fix, group)

    groups = {"HALO_XISO": "disc_ce", "HALO2_XISO": "disc_h2", "EMU": "emulator", "FLYCAST_EXE": "emulator",
              "DC_EMU": "emulator", "DC_BIOS_DIR": "emulator", "PLAY_MODE": "mode", "BUILD_CONTENT": "content"}
    for k in KEYS:
        v = cfg.get(k, "")
        group = groups.get(k, "tools")
        name = f"{LABELS[k]} ({k})"
        if k == "HALO_DECOMP":
            add("info", f"{name} is not required for the menu build")
            continue
        if k == "PLAY_MODE":
            chk(not v or v.lower() in MODES, f"{name} is emulator, gdemu or gdrom (or empty: emulator)",
                f"run '{L} setup' and answer the 'How do you want to play?' question", group)
            continue
        if k == "BUILD_CONTENT":
            chk(not v or v.lower() in CONTENTS, f"{name} is campaign, multiplayer or both (or empty: campaign)",
                f"run '{L} setup' and answer the 'What do you want to build?' question", group)
            continue
        if k == "EMU":
            chk(not v or v.lower() in EMU_CHOICES, "EMU is flycast, demul or ask (or empty: Flycast first)",
                f"run '{L} setup' and choose which emulator Play starts, or leave it empty", group)
            continue
        if not v and k in ("FLYCAST_EXE", "DC_EMU"):
            continue   # judged together below: one emulator is enough
        if not v:
            if k == "DC_OUT":
                add("ok", f"{name} not set: defaults to the out/ folder of this repo", group=group)
            elif k in OPTIONAL:
                add("ok", f"{name} not set (optional)", group=group)
            else:
                chk(False, f"{name} not set", FIX.get(k, f"run '{L} setup'"), group)
        else:
            chk(Path(v).exists() or k == "DC_OUT", f"{name} found: {v}", FIX["path"], group)
    found = [e for e in EMULATORS if emulator_exe(cfg, e)]
    if play_mode(cfg) == "emulator":
        chk(bool(found), "an emulator is set up (" + (", ".join(found) or "none") + "); Flycast or Demul", FIX["emulator"], "emulator")
        want = (cfg.get("EMU") or "").lower()
        if want in EMULATORS and not emulator_exe(cfg, want):
            chk(False, f"Play is set to {want.capitalize()} but its program was not found",
                f"run '{L} setup' and pick the {want.capitalize()} program (Settings tab), or choose the other emulator", "emulator")
    else:
        add("info", f"no emulator needed: you chose {MODE_NAMES[play_mode(cfg)]} in 'How to play'", group="emulator")
    fly = emulator_exe(cfg, "flycast")
    if fly and play_mode(cfg) == "emulator":
        bios = flycast_bios(fly)
        add("info", f"Flycast BIOS: {bios.name} in {bios.parent.name}/" if bios else
            "Flycast has no dc_boot.bin in its data/ folder: it falls back to its built-in HLE BIOS (less accurate). "
            "Your own BIOS file goes in that folder; the launcher never downloads one.", group="emulator")
    kb, cc = cfg.get("KOS_BASE", ""), cfg.get("KOS_CC_BASE", "")
    if kb:
        chk((Path(kb) / "lib" / "dreamcast" / "libkallisti.a").exists(),
            "KallistiOS built (lib/dreamcast/libkallisti.a)", FIX["libkallisti"])
    if cc:
        exe = Path(cc) / "bin" / ("sh-elf-gcc.exe" if os.name == "nt" else "sh-elf-gcc")
        chk(exe.exists(), "sh-elf-gcc found", FIX["sh-elf-gcc"])
    chk(shutil.which("make") is not None or (Path(os.environ.get("MSYS2_ROOT") or "C:/msys64") / "usr" / "bin" / "make.exe").exists(),
        "make available (PATH or MSYS2)", FIX["make"])
    chk(mkdcdisc_found(), "mkdcdisc available (third_party build/, legacy tools/bin/, MKDCDISC or PATH)", FIX["mkdcdisc"])
    for module, package in PY_REQUIREMENTS:
        chk(importlib.util.find_spec(module) is not None, f"Python package {package} available (asset tools)",
            FIX["python-package"].format(pkg=package))
    chk(shutil.which("ffmpeg") is not None, "FFmpeg available for Xbox menu audio decoding", FIX["ffmpeg"])
    invader = ROOT / "third_party" / "invader" / "src" / "tag" / "hek" / "definition"
    chk(invader.is_dir(), "Invader tag definitions available", FIX["invader"])
    return out


def cmd_doctor(_):
    cfg = load()
    bad = 0
    for k in env_overrides(load_file()):
        print(f"[info] {k} comes from the environment and overrides config.local")
    for level, msg, fix, _group in run_checks(cfg):
        print(f"[{level}]".ljust(7) + msg)
        if fix:
            print(f"       -> {fix}")
        bad += level == "FAIL"
    print("doctor: all good" if not bad else f"doctor: {bad} problem(s). Each '->' line says what to do; more in docs/BUILD.md")
    return 1 if bad else 0


def checklist(cfg):
    """The steps in the order a new player does them: [{id, title, ok, detail, fix, command}]."""
    checks = run_checks(cfg)

    def failed(name):
        return [c for c in checks if c[3] == name and c[0] == "FAIL"]

    steps = []
    for sid, title, key in (("disc_ce", "Halo CE disc", "HALO_XISO"), ("disc_h2", "Halo 2 disc", "HALO2_XISO")):
        bad = failed(sid)
        steps.append({"id": sid, "title": title, "ok": not bad, "detail": cfg.get(key) or "not chosen yet",
                      "fix": bad[0][2] if bad else None, "command": "setup"})
    bad = failed("tools")
    steps.append({"id": "tools", "title": "Build tools", "ok": not bad,
                  "detail": bad[0][1] if bad else "KallistiOS, compiler, make, mkdcdisc, FFmpeg, Invader found",
                  "fix": bad[0][2] if bad else None, "command": "install"})
    mode = play_mode(cfg)
    chosen = (cfg.get("PLAY_MODE") or "").strip().lower() in MODES
    steps.append({"id": "mode", "title": "How to play", "ok": chosen,
                  "detail": f"{MODE_NAMES[mode]}: {MODE_TEXT[mode]}" if chosen else "\n".join(f"{MODE_NAMES[m]}: {MODE_TEXT[m]}" for m in MODES),
                  "fix": None if chosen else f"run '{L} setup' and answer 'How do you want to play?'", "command": "setup"})
    content = build_content(cfg)
    steps.append({"id": "content", "title": "What to build", "ok": True, "detail": f"{CONTENT_NAMES[content]}: {CONTENT_TEXT[content]}",
                  "fix": None, "command": "setup"})   # never blocks: unset is the campaign build, as before
    if mode == "emulator":   # GDemu and GD-ROM need no emulator
        bad = failed("emulator")
        which = [e for e in EMULATORS if emulator_exe(cfg, e)]
        pick = (cfg.get("EMU") or "").lower()
        starts = {"ask": "Play asks which", "demul": "Play starts Demul", "flycast": "Play starts Flycast"}.get(pick, "Play starts the first found")
        steps.append({"id": "emulator", "title": "Emulator", "ok": not bad and bool(which),
                      "detail": (", ".join(e.capitalize() for e in which) + f" found; {starts}") if which else "none found",
                      "fix": bad[0][2] if bad else None, "command": "install flycast"})
    images = built_images(cfg)
    have = all(i.is_file() for i in images)
    if have:
        detail = ", ".join(i.name for i in images) + ": " + image_built(images[0])
    elif mode == "gdrom":
        detail = f"no disc images yet ({len(images)} images; the build takes a while)"
    else:
        detail = "no game image yet (the build takes a while)"
    steps.append({"id": "build", "title": "Build the game", "ok": have, "detail": detail, "fix": None, "command": "build"})
    ready = have and all(s["ok"] for s in steps)
    final = {"emulator": ("Play", "ready: start it in the emulator"),
             "gdemu": ("Copy to GDemu", f"ready: copy {images[0].name} to your GDemu"),
             "gdrom": ("Burn the discs", f"ready: burn the {len(images)} images to CD-R; swap discs when the game asks" if len(images) != 2 else
                       "ready: burn both images to CD-R; swap discs when the game asks")}[mode]
    steps.append({"id": "play", "title": final[0], "ok": False, "ready": ready, "fix": None, "command": "run",
                  "detail": final[1] if ready else "needs the steps above"})
    return steps


def next_step(steps):
    """The first step still open (Play counts only when everything before it is done), else None."""
    return next((s for s in steps if not s["ok"] and (s["id"] != "play" or s["ready"])), None)


def cmd_status(_):
    """Where am I: the checklist, and the one next command."""
    steps = checklist(load())
    print("Halo: DCE - where you are\n")
    for n, s in enumerate(steps, 1):
        mark = "[x]" if s["ok"] else ("[>]" if s["id"] == "play" and s["ready"] else "[ ]")
        print(f" {mark} {n}. {s['title']:<15} " + s["detail"].replace("\n", "\n" + " " * 24))
        if s["fix"] and not s["ok"]:
            print(f"        -> {s['fix']}")
    nxt = next_step(steps)
    print()
    print(f"Next: {nxt['title']}:  {L} {nxt['command']}" if nxt else "Everything is ready.")
    return 0


def emulator_exe(cfg, which):
    """The configured executable of one emulator when it is a file, else None."""
    value = cfg.get("FLYCAST_EXE" if which == "flycast" else "DC_EMU") or ""
    return Path(value) if value and Path(value).is_file() else None


def pick_emulator(cfg):
    """EMU when set; otherwise the first emulator found, Flycast before Demul (Flycast when none is)."""
    want = (cfg.get("EMU") or "").strip().lower()
    if want in EMULATORS:
        return want
    return next((e for e in EMULATORS if emulator_exe(cfg, e)), EMULATORS[0])


def flycast_console_on(cfg):
    """FLYCAST_CONSOLE=1 in config.local (the Play tab checkbox, or `run --console`): Flycast opens its serial console."""
    return (cfg.get("FLYCAST_CONSOLE") or "").strip().lower() in ("1", "yes", "on", "true")


def console_allowed(cfg):
    """The checkbox is live when Play starts Flycast: EMU is flycast, nothing is chosen and Flycast is the one found, or EMU asks."""
    return (cfg.get("EMU") or "").strip().lower() == "ask" or pick_emulator(cfg) == "flycast"


def flycast_argv(exe, image, console=False):
    """The Flycast command line: exe, [-config FLYCAST_CONSOLE_CONFIG], image. Unchecked it is exactly exe and image."""
    return [str(exe), *(["-config", FLYCAST_CONSOLE_CONFIG] if console else []), str(image)]


def serial_log_dir(cfg):
    """FLYCAST_LOG_DIR in config.local, else a dc-halo-logs folder beside this repo folder."""
    return Path(cfg.get("FLYCAST_LOG_DIR") or ROOT.parent / "dc-halo-logs")


def serial_log_path(cfg, image, now=None):
    """A new, unused file in the log folder named like the existing logs: <date>-v<version>b<N>-<HHMM>.txt (-2, -3 if that minute is taken)."""
    now = now or time.localtime()
    m = re.search(r"halo-dce-v(\d+\.\d+(?:\.\d+)?)-b(\d+)", Path(image).name)
    tag = f"v{m.group(1)}b{m.group(2)}" if m else re.sub(r"[^A-Za-z0-9._-]+", "_", Path(image).stem)
    base = f"{time.strftime('%Y%m%d', now)}-{tag}-{time.strftime('%H%M', now)}"
    folder = serial_log_dir(cfg)
    folder.mkdir(parents=True, exist_ok=True)
    path, n = folder / f"{base}.txt", 1
    while path.exists():
        n += 1
        path = folder / f"{base}-{n}.txt"
    return path


def console_copy(exe):
    """On Windows: a copy of the Flycast exe whose PE subsystem is console, so it can write the serial lines to a redirected stdout
    (see PE_SUBSYSTEM_CONSOLE). Made once per exe version, never overwritten; anything that is not a Windows PE is returned as it is."""
    exe = Path(exe)
    if os.name != "nt":
        return exe   # no AllocConsole there: the serial lines already go to the inherited stdout
    head = exe.read_bytes()[:4096]
    pe = int.from_bytes(head[0x3C:0x40], "little") if len(head) >= 0x40 else 0
    off = pe + 24 + 68   # optional header: Subsystem is 68 bytes in (the same for PE32 and PE32+)
    if pe < 0x40 or off + 2 > len(head) or head[pe:pe + 4] != b"PE\0\0":
        return exe
    if int.from_bytes(head[off:off + 2], "little") == PE_SUBSYSTEM_CONSOLE:
        return exe
    st = exe.stat()
    copy = exe.with_name(f"{exe.stem}-serial-{st.st_size:x}-{st.st_mtime_ns // 10**9:x}{exe.suffix}")
    if not copy.exists():
        data = bytearray(exe.read_bytes())
        data[off:off + 2] = PE_SUBSYSTEM_CONSOLE.to_bytes(2, "little")
        tmp = copy.with_name(copy.name + ".part")
        tmp.write_bytes(data)
        tmp.replace(copy)
    return copy


def choose_emulator(cfg, ask=input):
    """The Launch step's choice: Flycast first (the default, Enter), Demul second. One found emulator needs no question."""
    found = [e for e in EMULATORS if emulator_exe(cfg, e)]
    if len(found) < 2:
        return pick_emulator(cfg)
    default = pick_emulator(cfg)
    names = "  ".join(f"{i + 1}) {e.capitalize()}{' (default)' if e == default else ''}" for i, e in enumerate(EMULATORS))
    answer = ask(f"Emulator: {names} [{EMULATORS.index(default) + 1}]: ").strip().lower()
    if answer in EMULATORS:
        return answer
    if answer.isdigit() and 1 <= int(answer) <= len(EMULATORS):
        return EMULATORS[int(answer) - 1]
    return default


def flycast_bios(exe):
    """The BIOS file in Flycast's data/ folder beside its exe, or None (Flycast then uses its HLE BIOS)."""
    data = Path(exe).parent / "data"
    return next((data / n for n in FLYCAST_BIOS if (data / n).is_file()), None)


def confirm(question, ask=input):
    return ask(f"{question} [y/N] ").strip().lower() in ("y", "yes")


def missing_tools(cfg):
    """(install name, why) for every emulator or library the launcher can offer to fetch."""
    out = []
    if not any(emulator_exe(cfg, e) for e in EMULATORS):
        out.append(("flycast", "no emulator found"))
    kb = cfg.get("KOS_BASE", "")
    if not kb or not (Path(kb) / "lib" / "dreamcast" / "libkallisti.a").exists():
        out.append(("kos", "KallistiOS and the sh-elf toolchain"))
    if not (ROOT / "third_party" / "sh4zam" / "build" / "libsh4zam.a").is_file():
        out.append(("sh4zam", "SH4ZAM static library"))
    if not (ROOT / "third_party" / "mkdcdisc" / "build" / "mkdcdisc.exe").is_file() and not shutil.which("mkdcdisc"):
        out.append(("mkdcdisc", "disc image builder"))
    return out


def _fetch_json(url):
    request = urllib.request.Request(url, headers={"User-Agent": "dc-halo-launcher"})
    with urllib.request.urlopen(request, timeout=30) as response:
        return json.load(response)


def _download(url, dest):
    request = urllib.request.Request(url, headers={"User-Agent": "dc-halo-launcher"})
    with urllib.request.urlopen(request, timeout=120) as response, open(dest, "wb") as out:
        shutil.copyfileobj(response, out)


def safe_members(names):
    """Zip members that stay inside the destination: no absolute paths, no '..' parts."""
    bad = [n for n in names if Path(n).is_absolute() or ".." in Path(n.replace("\\", "/")).parts or n.startswith(("/", "\\"))]
    if bad:
        raise ValueError("The archive has unsafe paths, not extracting: " + ", ".join(bad[:3]))
    return list(names)


def install_flycast_release(dest, ask=input, fetch_json=_fetch_json, download=_download):
    """Download the official Windows release zip of Flycast into `dest` (a portable install). Returns flycast.exe.

    The zip is fetched into a new temp folder, listed and hashed, and only extracted after a yes; a file that already
    exists in `dest` stops the extraction (nothing is overwritten)."""
    try:
        release = fetch_json(FLYCAST_API)
    except (urllib.error.URLError, OSError, json.JSONDecodeError) as exc:
        raise ValueError(f"Could not read the Flycast release list ({exc}). Check your internet connection, "
                         f"or download Flycast yourself from {FLYCAST_REPO}/releases and pick it in Settings.") from exc
    asset = next((a for a in release.get("assets", []) if re.search(r"win64.*\.zip$", a["name"], re.I)), None)
    if not asset:
        raise ValueError("No Windows zip in the latest Flycast release. Get one from " + FLYCAST_REPO + "/releases")
    work = Path(tempfile.mkdtemp(prefix="flycast-dl-"))
    try:
        archive = work / asset["name"]
        print(f"Downloading {release.get('tag_name', '?')}: {asset['browser_download_url']}")
        try:
            download(asset["browser_download_url"], archive)
        except (urllib.error.URLError, OSError) as exc:
            raise ValueError(f"The Flycast download failed ({exc}). Check your internet connection and try again.") from exc
        print("sha256", hashlib.sha256(archive.read_bytes()).hexdigest(), "(not signed by the project; compare with the release page)")
        try:
            archive_file = zipfile.ZipFile(archive)
        except zipfile.BadZipFile as exc:
            raise ValueError("The downloaded file is not a valid zip (an incomplete download?). Try again.") from exc
        with archive_file as z:
            names = safe_members([i.filename for i in z.infolist() if not i.is_dir()])
            exe_name = next((n for n in names if Path(n).name.lower() == "flycast.exe"), None)
            if not exe_name:
                raise ValueError("The archive has no flycast.exe.")
            dest = Path(dest)
            clash = [n for n in names if (dest / n).exists()]
            if clash:
                raise ValueError(f"{dest} already has {', '.join(clash[:3])}: not overwriting. Choose another folder.")
            print("Contents:", ", ".join(names))
            if not confirm(f"Extract into {dest}?", ask):
                raise ValueError("Cancelled; nothing installed.")
            dest.mkdir(parents=True, exist_ok=True)
            for n in names:
                z.extract(n, dest)
        print(f"Archive kept in {work} (recycle it by hand when you like).")
        return dest / exe_name
    except ValueError:
        print(f"The download is kept in {work} (recycle it by hand when you like).")
        raise


def install_flycast_build(dest, ask=input, run=subprocess.call):
    """Clone Flycast with its submodules and build it with CMake (long; needs a C++ compiler). Returns the exe or None."""
    dest = Path(dest)
    if not shutil.which("git") or not shutil.which("cmake"):
        raise ValueError("A source build needs git and cmake on PATH (and Visual Studio 2022 or MinGW). Use the release download instead.")
    if not confirm(f"Build Flycast from source in {dest}? Fetches many submodules (hundreds of MB) and takes a long time.", ask):
        return None
    if (dest / ".git").is_dir():   # an existing checkout: only the missing submodules are fetched, nothing is replaced
        if run(["git", "-C", str(dest), "submodule", "update", "--init", "--recursive"]):
            raise ValueError("git submodule update failed.")
    elif dest.exists() and any(dest.iterdir()):
        raise ValueError(f"{dest} exists and is not a git checkout: not touching it. Choose another folder.")
    elif run(["git", "clone", "--recursive", FLYCAST_REPO, str(dest)]):
        raise ValueError("git clone failed.")
    build = dest / "build"
    if run(["cmake", "-S", str(dest), "-B", str(build), "-DCMAKE_BUILD_TYPE=Release"]) or \
            run(["cmake", "--build", str(build), "--config", "Release", "--parallel"]):
        raise ValueError("The Flycast build failed. Use the release download instead.")
    return next(build.rglob("flycast.exe"), None) or next(build.rglob("flycast"), None)


def offer_flycast_bios(exe, cfg, ask=input):
    """Offer to COPY the user's own Dreamcast boot ROM into Flycast's data/ (never moves, never overwrites)."""
    exe = Path(exe)
    if flycast_bios(exe):
        return None
    src_dir = cfg.get("DC_BIOS_DIR") or ""
    src = next((Path(src_dir) / n for n in FLYCAST_BIOS if src_dir and (Path(src_dir) / n).is_file()), None)
    if not src:
        print(f"Flycast: put YOUR OWN Dreamcast boot ROM named dc_boot.bin in {exe.parent / 'data'} (the launcher never downloads a BIOS).")
        return None
    target = exe.parent / "data" / "dc_boot.bin"
    if confirm(f"Copy {src} to {target}?", ask):
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, target)
        return target
    return None


def explain_demul():
    print("Demul is closed source and cannot be fetched automatically by this launcher.\n"
          f"  Download it yourself from {DEMUL_URL}\n"
          f"  and unpack it beside this repository (e.g. {ROOT.parent / 'demul'}), then set DC_EMU to demul.exe in setup.")


def msys_bash(command, env=None):
    """Run a shell command in MSYS2 MINGW64 (the build scripts need it); returns the exit code."""
    root = Path((env or {}).get("MSYS2_ROOT") or os.environ.get("MSYS2_ROOT") or "C:/msys64")
    bash = root / "usr" / "bin" / "bash.exe"
    if not bash.is_file():
        raise ValueError(f"MSYS2 not found at {root}. Install it or set MSYS2_ROOT.")
    full = dict(os.environ)
    full.update(env or {})
    full.update({"MSYSTEM": "MINGW64", "CHERE_INVOKING": "1", "LANG": "C"})
    return subprocess.call([str(bash), "-lc", command], env=full)


def clone_repo(name):
    """Clone one public source repo with tools/setup-repos.ps1 (it keeps existing folders and never overwrites)."""
    script = ROOT / "tools" / "setup-repos.ps1"
    return subprocess.call(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(script), "-Only", name])


def _ps(script, cfg):
    return subprocess.call(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(ROOT / "tools" / script)], env=kos_env(cfg))


def install_kos(cfg, ask=input):
    kos = ROOT / "third_party" / "KallistiOS"
    if not (kos / "kernel").is_dir() and confirm("Clone KallistiOS into third_party/?", ask):
        clone_repo("KallistiOS")
    if not (kos / "kernel").is_dir():
        return None
    cfg = dict(cfg, KOS_BASE=str(kos))
    if not guess(cfg).get("KOS_CC_BASE") and confirm(
            "Build the sh-elf toolchain (dc-chain, MSYS2)? It downloads and compiles GCC: a very long run (an hour or more).", ask):
        _ps("build-toolchain.ps1", cfg)
    cfg.update({k: v for k, v in guess(cfg).items() if k == "KOS_CC_BASE"})
    if cfg.get("KOS_CC_BASE") and not (kos / "lib" / "dreamcast" / "libkallisti.a").exists() and confirm(
            "Build KallistiOS (tools/build-kos.ps1)?", ask):
        _ps("build-kos.ps1", cfg)
    return cfg


def install_sh4zam(cfg, ask=input):
    if not (ROOT / "third_party" / "sh4zam" / "CMakeLists.txt").is_file() and confirm("Clone SH4ZAM into third_party/?", ask):
        clone_repo("SH4ZAM")
    if not cfg.get("KOS_BASE"):
        raise ValueError("SH4ZAM builds with KallistiOS: run 'install kos' first (KOS_BASE is not set).")
    if confirm("Build SH4ZAM (tools/build-sh4zam.sh, MSYS2)?", ask):
        script = (ROOT / "tools" / "build-sh4zam.sh").as_posix()
        msys_bash(f"bash \"$(cygpath -u '{script}')\"", {k: v for k, v in cfg.items() if v})
    return None


def install_mkdcdisc(cfg, ask=input):
    src = ROOT / "third_party" / "mkdcdisc"
    if not (src / "meson.build").is_file() and confirm("Clone mkdcdisc into third_party/?", ask):
        clone_repo("mkdcdisc")
    if not (src / "meson.build").is_file():
        return None
    if (src / "build").exists():
        print(f"mkdcdisc: {src / 'build'} exists; not touching it.")
        return None
    if confirm("Build mkdcdisc with meson and ninja (MSYS2 MINGW64; needs meson and libisofs, see its BUILDING.md)?", ask):
        msys_bash(f"cd \"$(cygpath -u '{src.as_posix()}')\" && meson setup build && ninja -C build")
    return None


def install_flycast(cfg, ask=input):
    """Offer the release download (default) or a source build; records FLYCAST_EXE in config/config.local."""
    dest = ROOT.parent / "flycast"
    print("Flycast is the default emulator (open source, GPL-2.0).")
    choice = ask("Install Flycast: 1) official release zip (small, recommended)  2) build from source (long)  3) cancel [1]: ").strip() or "1"
    exe = None
    if choice == "1":
        if dest.exists() and any(dest.iterdir()):
            print(f"{dest} exists; the release is extracted into it only if no file clashes.")
        exe = install_flycast_release(dest, ask)
    elif choice == "2":
        exe = install_flycast_build(dest, ask)
    if exe:
        cfg["FLYCAST_EXE"] = str(exe)
        save({**load_file(), "FLYCAST_EXE": str(exe)})
        offer_flycast_bios(exe, cfg, ask)
    return exe


INSTALLERS = {"flycast": install_flycast, "kos": install_kos, "sh4zam": install_sh4zam, "mkdcdisc": install_mkdcdisc}


def run_installer(name, cfg, ask=input):
    try:
        result = INSTALLERS[name](cfg, ask)
    except (OSError, ValueError, urllib.error.URLError) as exc:
        print(f"install {name} failed: {exc}", file=sys.stderr)
        return 1
    if isinstance(result, dict):   # KOS: remember the paths it found
        found = {k: v for k, v in result.items() if k in ("KOS_BASE", "KOS_CC_BASE")}
        cfg.update(found)
        save({**load_file(), **found})
    return 0


def offer_missing(cfg, ask=input):
    """Walk the missing tools and ask about each one; never silent."""
    todo = missing_tools(cfg)
    if not todo:
        print("Nothing missing that the launcher can fetch.")
    for name, why in todo:
        if confirm(f"Missing: {why}. Set up {name} now?", ask):
            run_installer(name, cfg, ask)
    if not any(emulator_exe(cfg, e) for e in EMULATORS):
        explain_demul()


def cmd_install(args):
    """install [flycast|demul|kos|sh4zam|mkdcdisc ...]: offer to fetch and build, asking before every step."""
    cfg = load()
    for k, v in guess(cfg).items():
        if not cfg.get(k):
            cfg[k] = v
    names = [a.lower() for a in args or []]
    if not names:
        offer_missing(cfg)
        return 0
    code = 0
    for n in names:
        if n == "demul":
            explain_demul()
        elif n in INSTALLERS:
            code |= run_installer(n, cfg)
        else:
            print(f"Unknown tool {n!r}. Choose from: flycast, demul, kos, sh4zam, mkdcdisc", file=sys.stderr)
            code = 2
    return code



def cmd_repos(_, ask=None):
    """Fetch public source dependencies only; game images and BIOS stay user supplied. `ask` replaces input() (the window passes its dialogs)."""
    script = ROOT / "tools" / "setup-repos.ps1"
    code = subprocess.call(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass",
                            "-File", str(script)])
    if code == 0 and (ask or sys.stdin.isatty()):
        print("\nThe libraries are cloned. The launcher can also build them and fetch an emulator; it asks before every step.")
        offer_missing(load(), ask or input)
    return code


def missing_build_deps(cfg):
    """[(install name, why)] of what a build step needs and this machine lacks: Python packages, FFmpeg, mkdcdisc.
    The names are `pip:<package>`, `ffmpeg` or an INSTALLERS key."""
    out = [(f"pip:{package}", f"Python package {package}") for module, package in PY_REQUIREMENTS
           if importlib.util.find_spec(module) is None]
    if not shutil.which("ffmpeg"):
        out.append(("ffmpeg", "FFmpeg"))
    if not mkdcdisc_found():
        out.append(("mkdcdisc", "mkdcdisc (disc image builder)"))
    if os.name == "nt" and not mingw_gcc_found():
        out.append(("mingw-gcc", "the host gcc (MinGW, used by the asset bake)"))
    return out


def mingw_bin(cfg=None):
    """The MinGW bin folder the bake puts first on PATH: MINGW_BIN from the config, else MSYS2's mingw64/bin."""
    configured = (cfg or {}).get("MINGW_BIN") or load().get("MINGW_BIN")
    if configured:
        return Path(configured)
    return Path(os.environ.get("MSYS2_ROOT") or "C:/msys64") / "mingw64" / "bin"


def mingw_gcc_found(cfg=None):
    return (mingw_bin(cfg) / "gcc.exe").is_file()


def build_dep_fix(name):
    if name.startswith("pip:"):
        return FIX["python-package"].format(pkg=name[4:])
    return FIX[name]


def install_build_dep(name, cfg, ask=input, say=print):
    """Offer to install one missing build dependency with the existing install paths; True when it is there now, "restart"
    when it is installed but needs a new launcher process to be seen, False when declined or failed.
    Always a visible question first, never a silent download."""
    if name.startswith("pip:"):
        package = name[4:]
        if not confirm(f"A build step needs the Python package {package}. Install it with pip now?", ask):
            return False
        say(f"Installing {package} ...\n")
        return subprocess.call([sys.executable, "-m", "pip", "install", package]) == 0
    if name == "mingw-gcc":
        if not confirm("The asset bake needs the host gcc (MinGW). Install it with MSYS2's pacman (pacman -S --needed mingw-w64-x86_64-gcc)?", ask):
            return False
        try:
            code = msys_bash("pacman -S --needed --noconfirm mingw-w64-x86_64-gcc", kos_env(cfg))
        except ValueError as exc:
            say(f"{exc}\n")
            return False
        return code == 0 and mingw_gcc_found(cfg)
    if name == "mkdcdisc":
        if not confirm("A build step needs mkdcdisc. Set it up now (clone and build)?", ask):
            return False
        return run_installer("mkdcdisc", cfg, ask) == 0 and mkdcdisc_found()
    if name == "ffmpeg" and shutil.which("winget"):
        if not confirm("A build step needs FFmpeg. Install it with winget (winget install Gyan.FFmpeg)?", ask):
            return False
        code = subprocess.call(["winget", "install", "Gyan.FFmpeg"])
        if code != 0:
            say(f"winget stopped with exit code {code}: FFmpeg was not installed.\n")
            return False
        say("FFmpeg is installed. Close and reopen the launcher so it is on PATH, then build again.\n")
        return "restart"   # installed, but this process cannot see it yet: no retry, and no "not installed" line either
    return False


def make_recover(cfg, ask=input, say=print):
    """The `recover(label)` hook of run_streaming: after a failed step, offer what is missing; True when something was installed."""
    def recover(_label):
        missing = missing_build_deps(cfg)
        if not missing:
            return False
        say("\nThe step failed and something the build needs is missing: " + ", ".join(why for _, why in missing) + ".\n")
        fixed = False
        for name, why in missing:
            done = install_build_dep(name, cfg, ask, say)
            if done is True:
                fixed = True
            elif done is False:
                say(f"Not installed: {why}. Fix by hand: {build_dep_fix(name)}\n")
        return fixed
    return recover


def git_run(args, run=subprocess.run, timeout=90):
    """git in this checkout; never prompts for a password. Raises OSError / TimeoutExpired like subprocess does."""
    return run(["git", "-C", str(ROOT), *args], capture_output=True, text=True, timeout=timeout,
               env=dict(os.environ, GIT_TERMINAL_PROMPT="0"))


def update_choice(file_cfg):
    """True / False once she answered the first-run question, None while it was never asked (nothing is checked then)."""
    return {"yes": True, "no": False}.get((file_cfg.get("UPDATE_CHECK") or "").strip().lower())


def update_check_due(file_cfg, now, boot=False):
    """An automatic check runs only after a yes, at a launcher start, or once a day after the last one."""
    if update_choice(file_cfg) is not True:
        return False
    try:
        last = float(file_cfg.get("UPDATE_LAST") or 0)
    except ValueError:
        last = 0
    return boot or now - last >= UPDATE_EVERY or last > now


def remember_update_values(**values):
    """Write UPDATE_CHECK / UPDATE_LAST into config.local without touching any other line."""
    save({**load_file(), **{k: str(v) for k, v in values.items() if k in UPDATE_KEYS}})


def check_for_update(url=UPDATE_URL, run=git_run):
    """How many commits the main branch on GitHub has that this checkout lacks, or None when anything is odd (no network,
    not a git checkout, a timeout, not on main, history that is not a fast-forward of GitHub's main): the badge stays off and nothing is said. The only network call is a fetch of main."""
    try:
        if run(["rev-parse", "--is-inside-work-tree"]).returncode != 0:
            return None
        if run(["fetch", "--quiet", "--no-tags", url, UPDATE_BRANCH]).returncode != 0:
            return None
        branch = run(["rev-parse", "--abbrev-ref", "HEAD"])
        if branch.returncode != 0 or branch.stdout.strip() != UPDATE_BRANCH:
            return None   # Update only works on main
        if run(["merge-base", "--is-ancestor", "HEAD", "FETCH_HEAD"]).returncode != 0:
            return None   # not a fast-forward: Update would refuse, so no badge
        counted = run(["rev-list", "--count", "HEAD..FETCH_HEAD"])
        return int(counted.stdout.strip()) if counted.returncode == 0 else None
    except (OSError, ValueError, subprocess.SubprocessError):
        return None


def apply_update(url=UPDATE_URL, run=git_run):
    """Pull main by fast-forward only. Returns (ok, plain message). A changed file, another branch or a history that does not
    line up is refused with what to do; nothing is ever discarded, overwritten or reset."""
    try:
        branch = run(["rev-parse", "--abbrev-ref", "HEAD"])
        if branch.returncode != 0:
            return False, "This folder is not a git checkout (a downloaded zip?), so it cannot update itself. Clone the project to get updates."
        if branch.stdout.strip() != UPDATE_BRANCH:
            return False, (f"You are on the branch '{branch.stdout.strip()}'. The launcher only updates '{UPDATE_BRANCH}'. "
                           f"Switch with: git switch {UPDATE_BRANCH}   Nothing was changed.")
        state = run(["status", "--porcelain", "--untracked-files=no"])
        if state.returncode != 0:
            return False, "git could not tell whether you have changes that are not committed, so nothing was changed. Run 'git status' to see why."
        dirty = state.stdout.strip()
        if dirty:
            return False, ("You have changes that are not committed (" + dirty.splitlines()[0].strip() + (", ..." if len(dirty.splitlines()) > 1 else "")
                           + "). The launcher never overwrites them. Commit them, or move them aside, then press Update again. Nothing was changed.")
        if run(["fetch", "--quiet", "--no-tags", url, UPDATE_BRANCH]).returncode != 0:
            return False, "Could not reach GitHub. Nothing was changed; try again when you are online."
        old = run(["rev-parse", "HEAD"]).stdout.strip()
        if run(["merge-base", "--is-ancestor", "FETCH_HEAD", "HEAD"]).returncode == 0:
            return True, "Already up to date."
        if run(["merge-base", "--is-ancestor", "HEAD", "FETCH_HEAD"]).returncode != 0:
            return False, ("Your main has commits that GitHub's main does not, so it cannot be brought up to date by a plain pull "
                           "(it is not a fast-forward). Nothing was changed. Merge or rebase by hand with git.")
        merged = run(["merge", "--ff-only", "--quiet", "FETCH_HEAD"])
        if merged.returncode != 0:
            return False, "git could not update: " + (merged.stderr.strip().splitlines() or ["unknown reason"])[0] + " Nothing was changed."
        new = run(["rev-parse", "HEAD"]).stdout.strip()
        count = run(["rev-list", "--count", f"{old}..{new}"]).stdout.strip()
        return True, f"Updated: {count} new commit(s) ({old[:7]} to {new[:7]})."
    except (OSError, subprocess.SubprocessError) as exc:
        return False, f"git could not run: {exc}. Nothing was changed."


def run_update(before, apply=None, ask_new=None):
    """The whole Update, with no Tk in it (the window runs it on a worker thread): {ok, message, added}."""
    try:
        ok, message = (apply or apply_update)()
        out = {"ok": ok, "message": message}
        if ok and not message.startswith("Already"):
            out["added"] = (ask_new or new_requirements)(before)
        return out
    except Exception as exc:   # never leave the window waiting
        return {"ok": False, "message": f"The update failed: {exc}. Nothing was changed by the launcher."}


def failing_requirements(cfg):
    """[{message, fix}] for every doctor FAIL: the one list an update compares before and after."""
    return [{"message": m, "fix": f} for level, m, f, _g in run_checks(cfg) if level == "FAIL"]


def cmd_requirements(_):
    """Print the failing doctor checks as JSON (the launcher runs this in the NEW code after an update)."""
    print(json.dumps(failing_requirements(load())))
    return 0


def new_requirements(before, run=subprocess.run):
    """What the updated code needs that was not already a problem: asks the new launcher.py on disk (this process still holds
    the old code). Returns [{message, fix}], or None when the new code cannot be asked."""
    try:
        done = run([sys.executable, str(ROOT / "launcher" / "launcher.py"), "requirements"], capture_output=True, text=True, timeout=120)
        after = json.loads(done.stdout.strip().splitlines()[-1])
    except (OSError, ValueError, IndexError, subprocess.SubprocessError):
        return None
    known = {b["message"] for b in before}
    return [a for a in after if a["message"] not in known]


def kos_env(cfg):
    env = dict(os.environ)
    env.update({k: v for k, v in cfg.items() if v})
    if not cfg.get("PYTHON") and build_venv_python().is_file():
        env["PYTHON"] = str(build_venv_python())   # build-game.ps1 (Find-WindowsPython) and its child steps use the build Python too
    return env


def build_env_ready():
    """True when the build Python exists and imports every package the asset tools need."""
    py = build_venv_python()
    if not py.is_file():
        return False
    return all(subprocess.call([str(py), "-c", f"import {module}"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) == 0
               for module, _package in PY_REQUIREMENTS)


def prepare_build_env(cfg, ask=input, say=print, run_step=None):
    """Before any long step, so a fresh checkout does not fail halfway: the build Python (tools/setup_build_venv.py: a venv in the checkout
    with numpy, Pillow, numba) and the other tools a build needs (host gcc, FFmpeg, mkdcdisc), each one a visible question first.
    Declining only means that step may fail later; nothing here blocks the build and nothing existing is changed."""
    if not build_env_ready():
        if confirm("The build needs Python packages (numpy, Pillow, numba). Set up a private build Python in tools/bin/build-venv for them "
                   "(downloads with pip, leaves your system Python alone)?", ask):
            say("Setting up the build Python ...\n")
            argv = [sys.executable, str(BUILD_VENV_SETUP)]
            if (run_step(argv) if run_step else subprocess.call(argv)) != 0:   # run_step: the window streams the output into its log
                say("The build Python could not be set up (see above); the build will use the launcher's Python.\n")
        else:
            say("Not set up: the build uses the launcher's Python and may stop on a missing package.\n")
    use_venv = build_env_ready()
    for name, why in missing_build_deps(cfg):
        if name.startswith("pip:") and use_venv:
            continue   # the build Python has them; the launcher's own Python is not what builds
        if install_build_dep(name, cfg, ask, say) is False:
            say(f"Not installed: {why}. Fix by hand: {build_dep_fix(name)}\n")


def build_problem(cfg):
    """Why a build cannot start (plain words and the fix), or None. Checked before any long step runs."""
    if not cfg.get("HALO2_XISO"):
        return HALO2_REQUIRED
    if not cfg.get("HALO_XISO"):
        return f"HALO_XISO is required: choose your own original Halo CE Xbox disc image. Run: {L} setup"
    for k in ("HALO_XISO", "HALO2_XISO"):
        if not Path(cfg[k]).exists():
            return f"{LABELS[k]} not found at {cfg[k]}. Run: {L} setup"
    if not cfg.get("KOS_BASE"):
        return f"KallistiOS is not set up yet. Run: {L} setup (or {L} install kos), then {L} doctor"
    if not (Path(cfg["KOS_BASE"]) / "lib" / "dreamcast" / "libkallisti.a").exists():
        return f"KallistiOS at {cfg['KOS_BASE']} is not built yet. Run: {L} install kos"
    content = build_content(cfg)
    campaign, multiplayer = content in ("campaign", "both"), content in ("multiplayer", "both")
    discs = ROOT / "assets_build" / "discs"
    if play_mode(cfg) == "gdrom":
        if campaign and not (ROOT / "assets_build" / "disc" / "a10" / "map.bin").is_file():
            return ("GD-ROM splits the staged campaign maps between two discs, and assets_build/disc/a10/map.bin is not there: "
                    "python tools/assets/build_map.py --all, then python tools/assets/build_map.py --map a10 (docs/BUILD.md, step 7).")
        old = [d for d in (discs / "disc1", discs / "disc2") if campaign and d.exists()] + [d for d in (discs / "disc3",) if multiplayer and d.exists()]
        if old:
            return (f"{', '.join(str(d) for d in old)} already exist from an earlier disc build, and the launcher never deletes or overwrites. "
                    "Move that folder away (Recycle Bin), then build again.")
        images = built_images(cfg)
        have = [i for i in images if i.exists()]
        if have:
            return (f"{', '.join(str(i) for i in have)} already exist, and the launcher never overwrites an image. "
                    "Rename or move them (for example add -old to the name), then build again.")
        spaced = [str(x) for x in (discs, *images) if " " in str(x)]
        if spaced:   # these paths go into make's command line, which build-game.ps1 does not quote
            return (f"The disc build cannot use a path with a space in it ({spaced[0]}). "
                    "Choose an output folder without spaces in Settings (Output folder); a repo folder with spaces has to move.")
    elif multiplayer and not (campaign and FULL_IMAGE_READY):   # the MULTIPLAYER-only single image's stage (tools/stage_discs.py --mp-stage) is made new each build
        stage = ROOT / "assets_build" / "disc_mp"
        if stage.exists():
            return (f"{stage} already exists from an earlier multiplayer build, and the launcher never deletes or overwrites. "
                    "Move that folder away (Recycle Bin), then build again.")
        if " " in str(stage):
            return (f"The multiplayer build cannot use a path with a space in it ({stage}): a repo folder with spaces has to move.")
    return None


def build_steps(cfg):
    """[(label, argv)] of one build, in order. Emulator and GDemu write one image; GD-ROM then splits it into two discs.
    The GDemu image is byte for byte the Emulator image (same steps, same arguments, every map on it), so the game's single-image rule
    (src/disc_prompt.c disc_single_image) holds on it and it never asks for a disc.
    BUILD_CONTENT (F15.content): campaign is exactly that build; multiplayer bakes and stages the MULTIPLAYER half instead (build-game.ps1 -Content
    multiplayer: one single image, or disc 3 for GD-ROM); both is ONE single image of both halves (build-game.ps1 -Content both, F15.exec), or for GD-ROM
    discs 1 and 2 then disc 3."""
    py = build_python()
    script = ROOT / "tools" / "build-game.ps1"
    content = build_content(cfg)
    effort = str((1, 3)[BAKE_EFFORTS.index(bake_effort(cfg))])
    steps = [("Prepare the Halo 2 map for Cortana", [py, str(ROOT / "tools" / "assets" / "h2_cortana.py"), "--prepare-map"]),
             ("Extract and convert the Halo 2 maps", [py, str(ROOT / "tools" / "assets" / "h2_maps.py")]),
             ("Extract menu audio", [py, str(ROOT / "tools" / "extract-menu-audio.py")]),
             ("Extract menu graphics", [py, str(ROOT / "tools" / "extract-menu-graphics.py")])]
    quote = lambda text: "'" + text.replace("'", "''") + "'"
    if content == "both" and FULL_IMAGE_READY and play_mode(cfg) != "gdrom":   # F15.exec: one image, the campaign ELF boots and MULTIPLAYER hops on it
        steps.append(("Bake both halves, compile the game and write the disc image",
                      ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(script), "-Content", "both", "-BakeEffort", effort]))
        return steps
    if content in ("campaign", "both"):
        steps.append(("Compile the game and write the disc image",
                      ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(script), "-BakeEffort", effort]))
        if play_mode(cfg) == "gdrom":
            # -File cannot pass a list to -MakeArgs, so the disc builds go through -Command (docs/BUILD.md "The two release discs").
            discs = ROOT / "assets_build" / "discs"
            steps.append(("Split the game into disc 1 and disc 2", [py, str(ROOT / "tools" / "stage_discs.py")]))
            for n, image in enumerate(built_images(cfg)[:2], 1):
                make_args = ",".join(quote(a) for a in ("disc", f"DISC_ASSETS={(discs / f'disc{n}').as_posix()}", f"CDI_OUT={image.as_posix()}"))
                command = f"& {quote(str(script))} -SkipProfileBake -MakeArgs @({make_args}); exit $LASTEXITCODE"
                steps.append((f"Write the disc {n} image", ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", command]))
    if content in ("multiplayer", "both"):
        if play_mode(cfg) == "gdrom":
            image = built_images(cfg)[-1]
            make_args = ",".join(quote(a) for a in ("mp-disc", f"MP_CDI_OUT={image.as_posix()}"))
            command = f"& {quote(str(script))} -Content multiplayer -MpRelease -BakeEffort {effort} -MakeArgs @({make_args}); exit $LASTEXITCODE"
            steps.append(("Bake multiplayer and write the disc 3 image", ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", command]))
        else:
            steps.append(("Bake multiplayer and write its image",
                          ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(script), "-Content", "multiplayer", "-BakeEffort", effort]))
    return steps


def cmd_build(_):
    cfg = load()
    problem = build_problem(cfg)
    if problem:
        print(f"Cannot build yet. '{L} status' shows what is left; '{L} setup' sets the paths.", file=sys.stderr)
        sys.exit(problem)
    if sys.stdin.isatty():
        prepare_build_env(cfg, input, print)
    steps = build_steps(cfg)
    for n, (label, argv) in enumerate(steps, 1):
        print(f"\n== Build step {n} of {len(steps)}: {label} ==", flush=True)
        result = subprocess.call(argv, env=kos_env(cfg))
        if result and sys.stdin.isatty() and make_recover(cfg, input, print)(label):
            print(f"\n== Build step {n} of {len(steps)}: {label} (second try) ==", flush=True)
            result = subprocess.call(argv, env=kos_env(cfg))
        if result:
            print(f"\nBuild stopped in step {n} ({label}), exit code {result}. Read the lines above for the reason; "
                  f"'{L} doctor' checks your setup.", file=sys.stderr)
            return result
    shown = ", ".join(str(i) for i in built_images(cfg))
    print(f"\nBuild finished. Image: {shown}\n" + (f"Start it with: {L} run" if play_mode(cfg) == "emulator" else f"Next: {L} status"))
    return 0


IMAGE_NAMES = {   # docs/VERSIONING.md "CDI file names": one build counter, the suffix names the content (F15.content)
    "campaign": re.compile(r"^halo-dce-v\d+\.\d+(?:\.\d+)?-b\d+\.cdi$"),   # v0.55 (percent) and the old v0.5.5 triple both stay launchable
    "multiplayer": re.compile(r"^halo-dce-v\d+\.\d+(?:\.\d+)?-b\d+-mp(?:\d+\.\d+(?:\.\d+)?)?(-PARITYTEST)?\.cdi$"),   # -mp0.15: the MP version, a label and not a counter
    "both": re.compile(r"^halo-dce-v\d+\.\d+(?:\.\d+)?-b\d+-full-mp(?:\d+\.\d+(?:\.\d+)?)?(-PARITYTEST)?\.cdi$"),
}
IMAGE_SUFFIX = {"campaign": "", "multiplayer": "-mp*", "both": "-full-mp*"}   # the glob shown while there is no image yet


FALLBACK_ORDER = ("both", "multiplayer", "campaign")   # no image of the chosen content: the newest of the first of these that has one


def newest_of(out, content):
    """The newest image of `content` in `out` (newest by file time), or None."""
    images = [p for p in Path(out).glob("halo-dce-v*-b*.cdi") if p.is_file() and IMAGE_NAMES[content].match(p.name)]
    return max(images, key=lambda p: p.stat().st_mtime) if images else None


def built_image(cfg, content=None):
    """The newest numbered image of `content` in the output folder (halo-dce-v<NN>-b<N>[-mp<NN>|-full-mp<NN>].cdi, newest by file time); None = what this
    build makes first (the multiplayer image for BUILD_CONTENT multiplayer, else the campaign one). With none of that content and `content` not named
    (Use newest build, Play with an empty image field), the newest numbered image of any content is taken: both first, then multiplayer, then campaign
    (BUILD_CONTENT empty means campaign, while out/ may hold only -full-mp images). With no image at all, the pattern itself is returned, so the screens
    say there is no image yet."""
    named = content is not None
    content = content or ("multiplayer" if build_content(cfg) == "multiplayer" else "both" if build_content(cfg) == "both" and FULL_IMAGE_READY else "campaign")
    out = Path(cfg.get("DC_OUT") or ROOT / "out")
    image = newest_of(out, content)
    if image:
        return image
    if not named:
        for other in FALLBACK_ORDER:
            image = newest_of(out, other)
            if image:
                return image
    return out / f"halo-dce-v*-b*{IMAGE_SUFFIX[content]}{'' if MP_APPROVED or content == 'campaign' else '-PARITYTEST'}.cdi"


def newest_build(cfg):
    """The Use newest build button: (image path or None, the status line). The chosen content's newest image when there is one, else the newest of any
    content (built_image); the status names the file."""
    latest = Path(built_image(cfg))
    if latest.is_file():
        return latest, f"Newest build selected: {latest.name}"
    return None, "No built image found; image unchanged. Use Start here, step \"Build the game\"."


def built_images(cfg):
    """The image file(s) the chosen way of playing and the chosen content need: Emulator and GDemu one single image per half (BOTH: one image once
    F15.exec lands), GD-ROM disc 1 and disc 2 for the campaign half and disc 3 for the multiplayer half."""
    content = build_content(cfg)
    campaign, multiplayer = content in ("campaign", "both"), content in ("multiplayer", "both")
    if play_mode(cfg) == "gdrom":
        out = Path(cfg.get("DC_OUT") or ROOT / "out")
        return ([out / "halo-dce-disc1.cdi", out / "halo-dce-disc2.cdi"] if campaign else []) + \
               ([out / ("halo-dce-disc3.cdi" if MP_APPROVED else "halo-dce-disc3-PARITYTEST.cdi")] if multiplayer else [])
    if content == "both" and FULL_IMAGE_READY:
        return [built_image(cfg, "both")]
    return ([built_image(cfg, "campaign")] if campaign else []) + ([built_image(cfg, "multiplayer")] if multiplayer else [])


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


def launch_image(cfg, image_path=None, emulator=None):
    """Start the image in `emulator` (flycast or demul); None = EMU from the config, Flycast first."""
    which = (emulator or pick_emulator(cfg)).lower()
    if which not in EMULATORS:
        raise ValueError(f"Unknown emulator {which!r}: choose flycast or demul.")
    emu = Path(cfg.get("FLYCAST_EXE" if which == "flycast" else "DC_EMU") or "")
    image = Path(image_path or cfg.get("DC_IMAGE") or built_image(cfg)).resolve()
    if not emu.is_file():
        if which == "flycast":
            raise ValueError("Flycast not found. Pick it on the Play tab, or run: python launcher/launcher.py install flycast")
        raise ValueError("Choose your Demul executable on the Play tab (Demul cannot be downloaded for you: python launcher/launcher.py install demul says where to get it).")
    if not image.is_file():
        raise ValueError(f"Image missing: {image}\nChoose a CDI/GDI image, or build the game first: {L} build")
    if image.suffix.lower() not in {".cdi", ".gdi"}:
        raise ValueError("Choose a bootable Dreamcast CDI or GDI image.")
    emu = emu.resolve()
    if which == "flycast":   # portable Flycast reads emu.cfg and data/ beside its exe; the image is its only argument (plus -config with the console)
        if not flycast_console_on(cfg):
            return subprocess.Popen(flycast_argv(emu, image), cwd=str(emu.parent))
        log = serial_log_path(cfg, image)
        run_exe = console_copy(emu)
        flags = {"creationflags": CREATE_NO_WINDOW} if os.name == "nt" else {}
        with open(log, "xb") as out:   # the child inherits its own duplicate: closing ours here does not stop the log
            proc = subprocess.Popen(flycast_argv(run_exe, image, True), cwd=str(emu.parent), stdout=out, stderr=subprocess.STDOUT, **flags)
        print(f"Flycast serial console is written to {log}")
        return proc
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
        print(f"Demul: set its GD-ROM plugin to gdrImage.dll in {ini} (the original is kept as {backup.name}).")
    return subprocess.Popen([str(emu), "-run=dc", f"-image={image}"], cwd=str(emu.parent))


def cmd_run(args):
    """run [--emu flycast|demul] [--console] [image]: with both emulators found and no EMU saved, a terminal asks which.
    --console starts Flycast with its serial console written to a log file (same as the Play tab checkbox, for this run only)."""
    args = list(args or [])
    emulator = None
    if "--emu" in args:
        i = args.index("--emu")
        if i + 1 >= len(args):
            print("--emu needs flycast or demul", file=sys.stderr)
            return 2
        emulator = args[i + 1].lower()
        del args[i:i + 2]
    console = "--console" in args
    args = [a for a in args if a != "--console"]
    try:
        cfg = load()
        if play_mode(cfg) != "emulator" and emulator is None and not args:
            print(f"You chose {MODE_NAMES[play_mode(cfg)]}, which needs no emulator. Your image(s): "
                  + ", ".join(str(i) for i in built_images(cfg)) + f"\nTo try one in an emulator anyway: {L} run --emu flycast <image>")
            return 0
        if emulator is None and cfg.get("EMU", "") in ("", "ask") and sys.stdin.isatty():
            emulator = choose_emulator(cfg)
        if console:
            cfg = {**cfg, "FLYCAST_CONSOLE": "1"}   # this run only: config.local is not written
            if (emulator or pick_emulator(cfg)) != "flycast":
                print("--console saves Flycast's serial console; Demul has no such console, so it starts as usual.")
        launch_image(cfg, args[0] if args else None, emulator)
        return 0
    except (OSError, ValueError) as exc:
        print(f"Launch failed: {exc}", file=sys.stderr)
        return 1


STOPPED = 130


def stop_tree(proc):
    """End a running build step and everything it started (make, python, mkdcdisc): taskkill /T on Windows."""
    if proc is None or proc.poll() is not None:
        return
    if os.name == "nt":
        subprocess.run(["taskkill", "/F", "/T", "/PID", str(proc.pid)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    else:
        proc.terminate()


def stop_build_now(state, wait=3.0):
    """Stop flag, end the running step's tree, give the worker a moment, and end a step it started in the meantime."""
    state["on"] = True
    stop_tree(state.get("proc"))
    worker = state.get("thread")
    if worker is not None:
        worker.join(wait)
    stop_tree(state.get("proc"))


def _run_step(argv, env, emit, popen, on_proc, stopped):
    """One build step: its lines go to emit; returns the exit code."""
    proc = popen(argv, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace")
    if on_proc:
        on_proc(proc)
    if stopped():   # Stop landed between two steps: the new process was not registered yet
        stop_tree(proc)
    for line in proc.stdout:
        emit(line)
    return proc.wait()


def run_streaming(steps, env, emit, popen=subprocess.Popen, on_proc=None, stopped=lambda: False, recover=None):
    """Run [(label, argv)] one after another, sending every output line to emit(text). Returns 0, the first failing exit
    code, or STOPPED when `stopped()` turned true (on_proc(proc) hands the running process to whoever may stop it).
    A failing step asks recover(label) once; when that fixed something (an installed package) the step runs again, once."""
    for n, (label, argv) in enumerate(steps, 1):
        if stopped():
            break
        emit(f"\n== Build step {n} of {len(steps)}: {label} ==\n")
        code = _run_step(argv, env, emit, popen, on_proc, stopped)
        if code and not stopped() and recover is not None and recover(label):
            emit(f"\n== Build step {n} of {len(steps)}: {label} (second try) ==\n")
            code = _run_step(argv, env, emit, popen, on_proc, stopped)
        if stopped():
            break
        if code:
            emit(f"\nBuild stopped in step {n} ({label}), exit code {code}. Read the lines above for the reason.\n")
            return code
    else:
        emit("\nBuild finished.\n")
        return 0
    emit("\nBuild stopped by you. Files it was writing may be incomplete: build again before you play.\n")
    return STOPPED


FILE_KEYS = {"DC_EMU", "FLYCAST_EXE"}


def installed_values(old_file, new_file, fields):
    """The saved values the window's fields should now show: an installer wrote config.local behind the window, so a field
    that is empty, or that still shows what the file held before and the file has changed since, takes the new value."""
    return {k: v for k, v in new_file.items() if k in KEYS and v and fields.get(k, "").strip() != v
            and (not fields.get(k, "").strip() or old_file.get(k) != v)}


def gui_config_to_save(file_cfg, fields, image_text, newest, edited=None):
    """What the window writes to config.local: the file's values plus the edited fields.

    `edited` names the fields the user changed since they were shown: only those may be emptied to clear a saved value.
    An environment variable the user did not change is not copied into the file, and DC_IMAGE is kept only when it is a
    different image from the newest build (otherwise every later build would be ignored in favour of a stale path)."""
    cfg = dict(file_cfg)
    env = env_overrides()
    for k, v in fields.items():
        v = v.strip().strip('"')
        if k in env and v == env[k]:
            continue
        if not v and cfg.get(k) and (edited is None or k not in edited):
            continue   # a field the user did not empty (an installer wrote the file after the window filled it) never erases a saved value
        cfg[k] = v
    image = image_text.strip().strip('"')
    if image and Path(image) != Path(newest):
        cfg["DC_IMAGE"] = image
    else:
        cfg.pop("DC_IMAGE", None)
    return cfg


def cmd_gui(_):
    import contextlib
    import io
    import queue
    import threading
    import tkinter as tk
    from tkinter import filedialog, messagebox, ttk

    file_cfg = load_file()
    cfg = load()
    for k, v in guess(cfg).items():
        if not cfg.get(k):
            cfg[k] = v
    root = tk.Tk()
    root.title("Halo: DCE launcher")
    if os.name == "nt":   # the default font of a Japanese Windows draws a backslash as a yen sign in paths
        import tkinter.font
        for name in ("TkDefaultFont", "TkTextFont", "TkHeadingFont"):
            tkinter.font.nametofont(name).configure(family="Segoe UI")
    root.minsize(1000, 600)
    tabs = ttk.Notebook(root)
    tabs.pack(fill="both", expand=True, padx=10, pady=10)
    start = ttk.Frame(tabs, padding=12)
    play = ttk.Frame(tabs, padding=12)
    settings = ttk.Frame(tabs, padding=12)
    tabs.add(start, text="Start here")
    tabs.add(play, text="Play")
    tabs.add(settings, text="Settings")
    vars_ = {k: tk.StringVar(value=cfg.get(k, "")) for k in KEYS}
    effort_var = tk.StringVar(value=bake_effort(cfg))
    if vars_["EMU"].get() not in EMU_CHOICES:
        vars_["EMU"].set("")   # empty = the first emulator found (Flycast first); only a click on a choice saves one
    console_var = tk.BooleanVar(value=flycast_console_on(file_cfg))   # Play tab checkbox: FLYCAST_CONSOLE in config.local
    image_var = tk.StringVar(value=file_cfg.get("DC_IMAGE") or str(built_image(cfg)))
    status = tk.StringVar(value="Pick your image and emulator, then Play. Close any running emulator game first.")
    building = {"on": False}
    stop = {"on": False, "proc": None}   # the Stop button / closing the window ends the running build step and its children
    emulator = {"proc": None}            # the emulator this window started: one at a time

    def playing():
        return emulator["proc"] is not None and emulator["proc"].poll() is None

    def fields():
        return {k: v.get() for k, v in vars_.items()}

    def current():   # what the fields say right now, without writing anything
        return {**load(), **{k: v for k, v in fields().items() if v.strip()}, "BAKE_EFFORT": effort_var.get()}

    shown = fields()   # what each field showed when it was last filled or saved: a field that differs was edited by the user

    def grab():
        nonlocal file_cfg
        now = fields()
        c = gui_config_to_save(file_cfg, now, image_var.get(), built_image({**cfg, **{k: v for k, v in now.items() if v.strip()}}),
                               edited={k for k, v in now.items() if v != shown.get(k)})
        c.update({k: v for k, v in load_file().items() if k in UPDATE_KEYS})   # the update check writes these behind the window
        c["BAKE_EFFORT"] = effort_var.get()
        c["FLYCAST_CONSOLE"] = "1" if console_var.get() else "0"
        save(c)
        file_cfg = load_file()
        shown.update(now)
        return load()

    # ---- Start here: the checklist, one button per step -------------------------------------------------------------
    ttk.Label(start, text="Get Halo: DCE running, one step at a time", font=("TkDefaultFont", 13, "bold")).grid(row=0, column=0, columnspan=3, sticky="w")
    ttk.Label(start, text="You need your own Xbox Halo CE and Halo 2 discs. Nothing is downloaded without asking first.",
              wraplength=560).grid(row=1, column=0, columnspan=2, sticky="w", pady=(0, 8))
    ttk.Button(start, text="Purchase Master Chief Collection (Steam)", command=lambda: webbrowser.open(STEAM_MCC_URL)).grid(row=1, column=2, sticky="e", pady=(0, 8))
    start.columnconfigure(1, weight=1)
    rows = ttk.Frame(start)
    rows.grid(row=2, column=0, columnspan=3, sticky="ew")
    rows.columnconfigure(1, weight=1)
    next_var = tk.StringVar()
    ttk.Label(start, textvariable=next_var, font=("TkDefaultFont", 10, "bold")).grid(row=3, column=0, columnspan=3, sticky="w", pady=8)
    log = tk.Text(start, height=8, wrap="word", state="disabled")
    log.grid(row=4, column=0, columnspan=3, sticky="nsew")
    start.rowconfigure(4, weight=1)

    def say(text):   # (the log starts with the hint below)
        log.configure(state="normal")
        log.insert("end", text)
        log.see("end")
        log.configure(state="disabled")

    def hint():
        say("Build and check output shows here. The black console window shows the progress of downloads.\n")

    def clear_log():
        log.configure(state="normal")
        log.delete("1.0", "end")
        log.configure(state="disabled")

    def choose(k, folder=False):
        cur = vars_[k].get() or str(ROOT)
        name = "Halo CE" if k == "HALO_XISO" else "Halo 2"
        if folder:
            p = filedialog.askdirectory(title=f"Extracted {name} disc folder", initialdir=cur if Path(cur).is_dir() else str(ROOT))
        else:
            p = filedialog.askopenfilename(title=f"Your {name} Xbox disc image", filetypes=[("Disc image", "*.iso *.xiso"), ("All files", "*.*")])
        if p:
            vars_[k].set(p)
            refresh()

    def gui_ask(prompt):   # the console prompts of the install actions become dialogs
        if prompt.startswith("Install Flycast"):
            return "1" if messagebox.askyesno("Install Flycast", "Download the official Flycast release zip? (No: build from source, which is long)") else "2"
        return "y" if messagebox.askyesno("Halo: DCE", prompt.replace(" [y/N] ", "")) else "n"

    def reload_after_install():
        """Installers write config.local themselves: take their values into the window before anything saves again."""
        nonlocal file_cfg
        old, file_cfg = file_cfg, load_file()
        for k, v in installed_values(old, file_cfg, fields()).items():
            vars_[k].set(v)
        shown.update(fields())
        refresh()

    def get_tools():
        try:
            offer_missing(grab(), gui_ask)
        finally:
            reload_after_install()

    def get_flycast():
        c = grab()
        try:
            if run_installer("flycast", c, gui_ask):
                messagebox.showerror("Halo: DCE", "Flycast was not installed; the reason is in the black console window.")
        finally:
            reload_after_install()

    def build():
        c = grab()
        problem = build_problem(c)
        if problem:
            messagebox.showerror("Cannot build yet", problem)
            return
        if building["on"]:
            return
        if updating["on"]:
            messagebox.showinfo("Halo: DCE", "An update is running. Build after it finishes.")
            return
        building["on"] = True
        stop.update(on=False, proc=None, thread=None)
        tabs.select(start)
        clear_log()
        lines = queue.Queue()

        def ask_from_worker(prompt):   # a dialog must open on the window thread: the pump below shows it and wakes the worker
            box = {"answer": "n", "done": threading.Event()}
            lines.put(("ask", prompt, box))
            while not box["done"].wait(0.2):
                if stop["on"]:
                    return "n"
            return box["answer"]

        def work():
            code = 1
            try:
                say = lambda t: lines.put(("text", t))
                prepare_build_env(c, ask_from_worker, say,
                                  lambda argv: run_streaming([("Set up the build Python", argv)], kos_env(c), say,
                                                             on_proc=lambda p: stop.update(proc=p), stopped=lambda: stop["on"]))
                code = run_streaming(build_steps(c), kos_env(c), lambda t: lines.put(("text", t)),
                                     on_proc=lambda p: stop.update(proc=p), stopped=lambda: stop["on"],
                                     recover=make_recover(c, ask_from_worker, lambda t: lines.put(("text", t))))
            except Exception as exc:   # a missing powershell or a bad path must not leave the window stuck in "building"
                lines.put(("text", f"\nThe build could not run: {exc}\n"))
            finally:
                lines.put(("done", code))
        stop["thread"] = threading.Thread(target=work, daemon=True)
        stop["thread"].start()
        refresh()

        def pump():
            try:
                while True:
                    kind, value, *extra = lines.get_nowait()
                    if kind == "ask":
                        extra[0]["answer"] = gui_ask(value)
                        extra[0]["done"].set()
                    elif kind == "text":
                        say(value)
                    else:
                        building["on"] = False
                        status.set("Build finished." if value == 0 else "Build stopped." if value == STOPPED
                                   else f"Build failed (exit {value}); see the log on Start here.")
                        if value == 0:
                            use_build()
                        refresh()
                        return
            except queue.Empty:
                pass
            root.after(200, pump)
        pump()

    def stop_build():
        if building["on"] and messagebox.askyesno("Stop the build?", "Stop now? Files it is writing may be incomplete: build again before you play."):
            stop_build_now(stop, 0.5)

    def on_close():
        if updating["on"]:
            messagebox.showinfo("Halo: DCE", "An update is running: wait for it to finish, then close the window.")
            return
        if building["on"]:
            if not messagebox.askyesno("A build is running", "A build is still running. Stop it and close the window?\nFiles it is writing may be incomplete: build again before you play."):
                return
            stop_build_now(stop)
        root.destroy()
    root.protocol("WM_DELETE_WINDOW", on_close)

    def set_setting(key, value):
        vars_[key].set(value)
        grab()
        refresh()

    def run_check(fn):
        grab()
        clear_log()
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            try:
                fn(None)
            except SystemExit as exc:
                print(exc)
        say(out.getvalue())
        tabs.select(start)
        refresh()

    def fetch_repos():
        grab()
        if messagebox.askyesno("Halo: DCE", "Clone the public source repos (KallistiOS, SH4ZAM, Invader, OpenCE, mkdcdisc) into third_party/?\nNo BIOS or game files are involved."):
            try:
                cmd_repos(None, gui_ask)
            finally:
                reload_after_install()

    def open_output():
        folder = Path(vars_["DC_OUT"].get().strip() or ROOT / "out")
        if folder.is_dir() and hasattr(os, "startfile"):
            os.startfile(folder)
        else:
            messagebox.showinfo("Halo: DCE", f"Your images are in {folder}")

    def actions_for(step, mode):
        sid = step["id"]
        if sid in ("disc_ce", "disc_h2"):
            key = "HALO_XISO" if sid == "disc_ce" else "HALO2_XISO"
            # Xbox discs are the only input. MCC (PC) installs are not build input (docs/BUILD.md): shown, never wired in.
            return (("Xbox ISO...", lambda: choose(key)), ("Xbox folder...", lambda: choose(key, True)),
                    ("MCC (PC): not supported yet", None))
        if sid == "tools":
            return (("Get missing tools", get_tools),)
        if sid == "mode":
            return tuple((MODE_NAMES[m] + (" *" if step["ok"] and m == mode else ""), lambda m=m: set_setting("PLAY_MODE", m)) for m in MODES)
        if sid == "content":
            chosen = build_content(current())
            return tuple((CONTENT_NAMES[c] + (" *" if c == chosen else ""), lambda c=c: set_setting("BUILD_CONTENT", c)) for c in CONTENTS)
        if sid == "emulator":
            return (("Get Flycast", get_flycast),) + tuple(
                (name + (" *" if vars_["EMU"].get() == key else ""), lambda key=key: set_setting("EMU", key))
                for name, key in (("Flycast", "flycast"), ("Demul", "demul"), ("Ask me", "ask")))
        if sid == "build":
            return (("Stop build", stop_build),) if building["on"] else (("Build game", build),)
        return (("Play", lambda: launch()),) if mode == "emulator" else (("Open output folder", open_output),)

    def refresh():
        c = current()
        steps = checklist(c)
        mode = play_mode(c)
        for w in rows.winfo_children():
            w.destroy()
        nxt = next_step(steps)
        for n, s in enumerate(steps):
            mark = "OK" if s["ok"] else (">>" if s is nxt else "..")
            ttk.Label(rows, text=f"{mark}  {n + 1}. {s['title']}", width=24).grid(row=n, column=0, sticky="nw", pady=3)
            ttk.Label(rows, text=s["detail"], wraplength=300, justify="left").grid(row=n, column=1, sticky="w", padx=6)
            bar = ttk.Frame(rows)
            bar.grid(row=n, column=2, sticky="ne")
            if s["id"] == "build":
                effort = ttk.Combobox(bar, textvariable=effort_var, values=BAKE_EFFORTS,
                                      state="disabled" if building["on"] else "readonly", width=32)
                effort.pack(side="left", padx=2)
            for label, fn in actions_for(s, mode):
                b = ttk.Button(bar, text=label, command=fn)
                if fn is None:
                    b.state(["disabled"])
                if (building["on"] and s["id"] == "play") or (playing() and s["id"] == "play" and mode == "emulator"):
                    b.state(["disabled"])
                b.pack(side="left", padx=2)
        play_button.configure(state="disabled" if building["on"] or playing() else "normal")
        next_var.set(f"Next: {nxt['title']}" if nxt else "Everything is ready.")
        update_built()
        sync_console()

    ttk.Button(start, text="Check everything", command=lambda: run_check(cmd_doctor)).grid(row=5, column=0, sticky="w", pady=(8, 0))

    # ---- Updates: opt-in check of the main branch on GitHub, a badge, and an Update that never discards anything ------
    badge = tk.StringVar()
    update_bar = ttk.Frame(start)
    update_bar.grid(row=5, column=1, columnspan=2, sticky="e", pady=(8, 0))
    badge_label = ttk.Label(update_bar, textvariable=badge, foreground="#b45309", font=("TkDefaultFont", 10, "bold"))
    badge_label.pack(side="left", padx=8)
    update_button = ttk.Button(update_bar, text="Update now", command=lambda: update_now())
    update_button.pack(side="left")
    checking = {"on": False}
    auto_var = tk.BooleanVar(value=update_choice(file_cfg) is True)

    def show_badge(behind):
        badge.set(f"Update available: {behind} new change{'s' if behind != 1 else ''}" if behind else "")
        root.title("Halo: DCE launcher" + (" - update available" if behind else ""))

    def check_now(boot=False):
        """Fetch main in the background and set the badge; nothing is shown when it cannot reach GitHub."""
        if checking["on"] or not update_check_due(load_file(), time.time(), boot):
            return
        checking["on"] = True
        remember_update_values(UPDATE_LAST=int(time.time()))
        result = {}

        def work():
            result["behind"] = check_for_update()
            result["done"] = True
        threading.Thread(target=work, daemon=True).start()

        def poll():
            if not result.get("done"):
                root.after(300, poll)
                return
            checking["on"] = False
            if result["behind"] is not None:
                show_badge(result["behind"])
        poll()

    def set_auto_update():
        nonlocal file_cfg
        remember_update_values(UPDATE_CHECK="yes" if auto_var.get() else "no")
        file_cfg = load_file()
        shown.update(fields())
        if auto_var.get():
            check_now(True)
        else:
            show_badge(0)

    def ask_auto_update_once():
        nonlocal file_cfg
        if update_choice(file_cfg) is not None:
            return
        yes = messagebox.askyesno("Halo: DCE", "Check for Halo: Dreamcast Evolved updates automatically?\n\n"
                                  "Once a day, and when the launcher starts, it asks GitHub whether a newer version exists "
                                  "(it only looks at the main branch). It never changes anything unless you press Update now.\n"
                                  "You can change this in Settings. Update now always works.")
        auto_var.set(yes)
        set_auto_update()

    updating = {"on": False}

    def update_now():
        """git and the requirement question run on a worker thread; only this (window) thread touches Tk."""
        if updating["on"]:
            return
        if building["on"]:
            messagebox.showinfo("Halo: DCE", "A build is running. Update after it finishes.")
            return
        if not messagebox.askyesno("Update now", "Bring this folder up to date with the main branch on GitHub?\n"
                                   "Only a clean fast-forward is done; your changes are never touched."):
            return
        before = failing_requirements(current())
        updating["on"] = True
        update_button.state(["disabled"])   # an update cannot be stopped half way: the button and Build wait until it ends
        status.set("Updating ... (this can take a minute; the window stays open)")
        refresh()
        result = {}

        def work():
            result.update(run_update(before))
            result["done"] = True
        threading.Thread(target=work, daemon=True).start()

        def poll():
            if not result.get("done"):
                root.after(300, poll)
                return
            updating["on"] = False
            update_button.state(["!disabled"])
            refresh()
            finish_update(result)
        poll()

    def finish_update(result):
        message = result["message"]
        status.set(message)
        if not result["ok"]:
            messagebox.showwarning("Update", message)
            return
        show_badge(0)
        if message.startswith("Already"):
            messagebox.showinfo("Update", message)
            return
        added = result.get("added")
        text = message + "\n\n"
        if added is None:
            text += "The new version could not be asked what it needs; Check everything after the restart."
        elif added:
            text += "The new version also needs:\n" + "\n".join(f"- {a['message']}\n    {a['fix']}" for a in added)
        else:
            text += "The new version needs nothing you do not already have."
        if messagebox.askyesno("Update", text + "\n\nRestart the launcher now?"):
            subprocess.Popen([sys.executable, str(Path(__file__).resolve())])
            root.destroy()

    def update_tick():
        check_now()
        root.after(3600 * 1000, update_tick)

    # ---- Play ------------------------------------------------------------------------------------------------------
    play.columnconfigure(1, weight=1)

    def browse_image():
        current = Path(image_var.get())
        selected = filedialog.askopenfilename(title="Bootable Dreamcast image",
            initialdir=str(current.parent if current.parent.is_dir() else ROOT / "out"),
            filetypes=[("Dreamcast images", "*.cdi *.gdi"), ("All files", "*.*")])
        if selected:
            image_var.set(selected)
            status.set("Image selected. Ready to play.")
            update_built()

    def browse_exe(k):
        p = filedialog.askopenfilename(title="Emulator program", initialdir=str(Path(vars_[k].get()).parent) if vars_[k].get() else str(ROOT.parent))
        if p:
            vars_[k].set(p)
            refresh()

    def use_build():
        latest, message = newest_build({**cfg, "DC_OUT": vars_["DC_OUT"].get() or cfg.get("DC_OUT", "")})
        if latest:
            image_var.set(str(latest))
        status.set(message)
        update_built()

    def launch():
        if playing() or building["on"]:
            return   # one emulator at a time (Demul.ini is rewritten at every start); not while a build writes the image
        try:
            c = grab()
            which = None
            if c.get("EMU") == "ask" and all(emulator_exe(c, e) for e in EMULATORS):
                answer = messagebox.askyesnocancel("Which emulator?", "Yes: Flycast\nNo: Demul\n\n(Settings, Emulator step: choose one to stop being asked.)")
                if answer is None:
                    return
                which = EMULATORS[0] if answer else EMULATORS[1]
            name = (which or pick_emulator(c)).capitalize()
            process = launch_image(c, None, which)
            emulator["proc"] = process
            status.set(f"Game started in {name}.")
            refresh()

            def poll():
                result = process.poll()
                if result is None:
                    root.after(500, poll)
                else:
                    refresh()
                    status.set(f"{name} closed. Ready to play." if result == 0 else f"{name} exited ({result}). Check its BIOS/plugin settings.")
            root.after(500, poll)
        except (OSError, ValueError) as exc:
            status.set("Could not start the game.")
            messagebox.showerror("Cannot start the game", str(exc))
            if "not found" in str(exc) and messagebox.askyesno("Halo: DCE", "Get the missing emulator now? (It asks again before every download.)"):
                get_tools()

    ttk.Label(play, text="Game image").grid(row=0, column=0, sticky="w", pady=8)
    ttk.Entry(play, textvariable=image_var, width=70).grid(row=0, column=1, sticky="ew", padx=8)
    ttk.Button(play, text="Browse...", command=browse_image).grid(row=0, column=2)
    ttk.Label(play, text="Emulator").grid(row=1, column=0, sticky="w", pady=8)
    ttk.Combobox(play, textvariable=vars_["EMU"], values=EMU_CHOICES, state="readonly", width=12).grid(row=1, column=1, sticky="w", padx=8)
    console_box = ttk.Checkbutton(play, text="Save Flycast's serial console to a log file (Flycast only)", variable=console_var)
    console_box.grid(row=1, column=2, sticky="w", padx=8)

    def sync_console():   # greyed out whenever Play would start Demul, which has no such window
        console_box.state(["!disabled"] if console_allowed(current()) else ["disabled"])

    for k in ("EMU", "FLYCAST_EXE", "DC_EMU"):   # the choice, or a path typed by hand, decides whether the box is live
        vars_[k].trace_add("write", lambda *_: sync_console())
    for row, (key, text) in enumerate((("FLYCAST_EXE", "Flycast program"), ("DC_EMU", "Demul program (optional)")), start=2):
        ttk.Label(play, text=text).grid(row=row, column=0, sticky="w", pady=8)
        ttk.Entry(play, textvariable=vars_[key]).grid(row=row, column=1, sticky="ew", padx=8)
        ttk.Button(play, text="Browse...", command=lambda key=key: browse_exe(key)).grid(row=row, column=2)
    ttk.Button(play, text="Use newest build", command=use_build).grid(row=4, column=0, pady=20)
    play_button = ttk.Button(play, text="Play", command=launch)
    play_button.grid(row=4, column=1, sticky="w", padx=8, pady=20)
    ttk.Label(play, textvariable=status, wraplength=700).grid(row=5, column=0, columnspan=3, sticky="w")
    built_var = tk.StringVar()
    ttk.Label(play, textvariable=built_var).grid(row=6, column=0, columnspan=3, sticky="w", pady=(10, 0))

    def update_built():   # the file is the truth: a build finishing, or the emulator holding the old image, shows here
        built_var.set("Image " + image_built(image_var.get().strip().strip('"')))

    def tick():
        update_built()
        root.after(2000, tick)

    # ---- Settings: every path, in plain words (the config.local key in small print) ----------------------------------
    def browse(k):
        cur = vars_[k].get() or str(ROOT)
        if k in {"HALO_XISO", "HALO2_XISO"}:
            p = filedialog.askopenfilename(title=f"Your {LABELS[k]}", filetypes=[("Disc image", "*.iso *.xiso"), ("All files", "*.*")])
        elif k in FILE_KEYS:
            p = filedialog.askopenfilename(initialdir=cur)
        else:
            p = filedialog.askdirectory(initialdir=cur)
        if p:
            vars_[k].set(p)

    for i, (k, desc) in enumerate(KEYS.items()):
        label = ttk.Frame(settings)
        label.grid(row=i, column=0, sticky="w", padx=6, pady=3)
        ttk.Label(label, text=LABELS[k]).pack(anchor="w")
        ttk.Label(label, text=f"{k}: {desc}", foreground="#777777", font=("TkDefaultFont", 8), wraplength=330, justify="left").pack(anchor="w")
        if k in ("EMU", "PLAY_MODE", "BUILD_CONTENT"):
            ttk.Combobox(settings, textvariable=vars_[k], values={"EMU": EMU_CHOICES, "PLAY_MODE": MODES, "BUILD_CONTENT": CONTENTS}[k], state="readonly", width=12).grid(row=i, column=1, sticky="w", padx=6)
            continue
        ttk.Entry(settings, textvariable=vars_[k], width=56).grid(row=i, column=1, padx=6)
        ttk.Button(settings, text="Browse...", command=lambda k=k: browse(k)).grid(row=i, column=2, padx=6)
    bar = ttk.Frame(settings)
    bar.grid(row=len(KEYS), column=0, columnspan=3, pady=8)
    for label, fn in (("Save", lambda: (grab(), refresh(), messagebox.showinfo("Halo: DCE", "Saved to config/config.local (private, git-ignored)"))),
                      ("Check everything", lambda: run_check(cmd_doctor)),
                      ("Fetch source repos", fetch_repos),
                      ("Get missing tools", get_tools)):
        ttk.Button(bar, text=label, command=fn).pack(side="left", padx=4)
    links = ttk.Frame(settings)
    links.grid(row=len(KEYS) + 1, column=0, columnspan=3, pady=(0, 8))
    ttk.Label(links, text="DCE needs your own Xbox disc images; it never downloads or ships game files.").pack(side="left", padx=4)
    ttk.Button(links, text="Halo official info (not build input)", command=lambda: webbrowser.open(HALO_MCC_URL)).pack(side="left", padx=4)

    ttk.Checkbutton(links, text="Check for updates automatically (daily and at start)", variable=auto_var, command=set_auto_update).pack(side="left", padx=12)

    hint()
    refresh()
    tick()
    root.after(200, lambda: (ask_auto_update_once(), check_now(True), root.after(3600 * 1000, update_tick)))
    nxt = next_step(checklist(current()))
    if not nxt or nxt["id"] == "play":
        tabs.select(play)   # everything is set up: open on the Play tab
    root.mainloop()
    return 0


HELP = f"""Halo: DCE launcher. First time? Run 'setup', then follow the line that says Next.

  {L}             open the window (Start here / Play / Settings)
  {L} status      the checklist: what is done, what is next
  {L} setup       choose your Halo CE and Halo 2 discs (asks; saves to config/config.local)
  {L} install     fetch Flycast and the build tools, one question at a time
  {L} repos       clone the public source repos (no BIOS, no game files)
  {L} doctor      every check, with a fix for each failure
  {L} build       build the game image
  {L} run         start the game in the emulator ([--emu flycast|demul] [--console] [image]; --console: Flycast's serial console to a log file)
"""


def main():
    cmds = {"gui": cmd_gui, "setup": cmd_setup, "doctor": cmd_doctor, "status": cmd_status, "repos": cmd_repos,
            "install": cmd_install, "build": cmd_build, "run": cmd_run, "requirements": cmd_requirements}
    if len(sys.argv) < 2:
        try:
            import tkinter  # noqa: F401
        except ImportError:
            print("This Python has no tkinter, so there is no window. The terminal steps work the same:\n")
            print(HELP)
            return cmd_status(None)
        return cmd_gui(None)
    if sys.argv[1] not in cmds:
        print(HELP, file=sys.stderr if sys.argv[1] not in ("help", "-h", "--help") else sys.stdout)
        return 0 if sys.argv[1] in ("help", "-h", "--help") else 2
    return cmds[sys.argv[1]](sys.argv[2:])


if __name__ == "__main__":
    sys.exit(main())
