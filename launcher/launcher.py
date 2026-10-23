#!/usr/bin/env python3
"""Halo: DCE launcher: find/save user paths, check toolchain, build, run.

All paths come from env vars or config/config.local (git-ignored).
Nothing in repo hardcodes a user path.

Usage:
  python launcher/launcher.py           # GUI with browse buttons (default)
  python launcher/launcher.py setup    # ask/detect paths, write config/config.local
  python launcher/launcher.py repos    # fetch public build/reference source repos
  python launcher/launcher.py install  # offer to fetch/build missing emulators and tools (asks first)
  python launcher/launcher.py doctor    # report what is missing
  python launcher/launcher.py build     # make with config as env
  python launcher/launcher.py run       # start emulator on built image (Flycast first, or --emu demul)
"""
import os
import re
import hashlib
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
    "HALO_DECOMP": "OpenCE decomp checkout (OpenCommunityEdition/OpenCE) used as source",
    "EMU": "emulator to launch: flycast (default) or demul",
    "FLYCAST_EXE": "Flycast executable (portable install: emu.cfg and data/ beside it)",
    "DC_EMU": "Demul executable (optional)",
    "DC_BIOS_DIR": "Dreamcast BIOS directory (optional)",
    "DC_OUT": "output directory for assets + disc image",
}
OPTIONAL = {"DC_BIOS_DIR", "HALO_DECOMP", "EMU", "FLYCAST_EXE", "DC_EMU"}
EMULATORS = ("flycast", "demul")   # Flycast first: it is the default pick
FLYCAST_API = "https://api.github.com/repos/flyinghead/flycast/releases/latest"
FLYCAST_REPO = "https://github.com/flyinghead/flycast"
DEMUL_URL = "https://demul.emulation64.com/"
FLYCAST_BIOS = ("dc_boot.bin", "dc_bios.bin")   # the names Flycast looks for in its data/ folder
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
    for d in sorted(ROOT.parent.glob("flycast*")):   # a portable release (or a build copied beside its exe)
        exe = d / ("flycast.exe" if os.name == "nt" else "flycast")
        if exe.is_file():
            g["FLYCAST_EXE"] = str(exe)
            break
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
    if cfg.get("EMU", "").lower() not in EMULATORS:
        cfg["EMU"] = ""   # unset: Flycast first, Demul when it is the only one found
    else:
        cfg["EMU"] = cfg["EMU"].lower()
    save(cfg)
    print(f"saved {CFG.relative_to(ROOT)}")
    code = cmd_doctor(None)
    if sys.stdin.isatty():
        offer_missing(load())
    return code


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
        if k == "EMU":
            chk(not v or v.lower() in EMULATORS, "EMU is flycast or demul (or empty: Flycast first)")
            continue
        if not v and k in ("FLYCAST_EXE", "DC_EMU"):
            continue   # judged together below: one emulator is enough
        if not v:
            chk(k in OPTIONAL, f"{k} not set")
        else:
            chk(Path(v).exists() or k == "DC_OUT", f"{k} exists")
    found = [e for e in EMULATORS if emulator_exe(cfg, e)]
    chk(bool(found), "an emulator is set up (" + (", ".join(found) or "none") + "); Flycast or Demul")
    if not found:
        print("       -> python launcher/launcher.py install flycast   (asks before it fetches anything)")
    fly = emulator_exe(cfg, "flycast")
    if fly:
        bios = flycast_bios(fly)
        print(f"[info] Flycast BIOS: {bios.name} in {bios.parent.name}/" if bios else
              "[info] Flycast has no dc_boot.bin in its data/ folder: it falls back to its built-in HLE BIOS (less accurate)")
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
    if bad:
        for name, why in missing_tools(cfg):
            print(f"       -> python launcher/launcher.py install {name}   ({why})")
    print("doctor: all good" if not bad else f"doctor: {bad} problem(s). See docs/BUILD.md")
    return 1 if bad else 0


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
    release = fetch_json(FLYCAST_API)
    asset = next((a for a in release.get("assets", []) if re.search(r"win64.*\.zip$", a["name"], re.I)), None)
    if not asset:
        raise ValueError("No Windows zip in the latest Flycast release. Get one from " + FLYCAST_REPO + "/releases")
    work = Path(tempfile.mkdtemp(prefix="flycast-dl-"))
    archive = work / asset["name"]
    print(f"Downloading {release.get('tag_name', '?')}: {asset['browser_download_url']}")
    download(asset["browser_download_url"], archive)
    print("sha256", hashlib.sha256(archive.read_bytes()).hexdigest(), "(not signed by the project; compare with the release page)")
    with zipfile.ZipFile(archive) as z:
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
        save({**load(), "FLYCAST_EXE": str(exe)})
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
        save({**load(), **found})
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



def cmd_repos(_):
    """Fetch public source dependencies only; game images and BIOS stay user supplied."""
    script = ROOT / "tools" / "setup-repos.ps1"
    code = subprocess.call(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass",
                            "-File", str(script)])
    if code == 0 and sys.stdin.isatty():
        print("\nThe libraries are cloned. The launcher can also build them and fetch an emulator; it asks before every step.")
        offer_missing(load())
    return code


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


def launch_image(cfg, image_path=None, emulator=None):
    """Start the image in `emulator` (flycast or demul); None = EMU from the config, Flycast first."""
    which = (emulator or pick_emulator(cfg)).lower()
    if which not in EMULATORS:
        raise ValueError(f"Unknown emulator {which!r}: choose flycast or demul.")
    emu = Path(cfg.get("FLYCAST_EXE" if which == "flycast" else "DC_EMU") or "")
    image = Path(image_path or cfg.get("DC_IMAGE") or built_image(cfg)).resolve()
    if not emu.is_file():
        if which == "flycast":
            raise ValueError("Flycast not found. Set FLYCAST_EXE in the Image tab, or run: python launcher/launcher.py install flycast")
        raise ValueError("Choose your Demul executable in the Image tab (or run: python launcher/launcher.py install demul).")
    if not image.is_file():
        raise ValueError(f"Image missing: {image}\nChoose a CDI/GDI or build the game first.")
    if image.suffix.lower() not in {".cdi", ".gdi"}:
        raise ValueError("Choose a bootable Dreamcast CDI or GDI image.")
    emu = emu.resolve()
    if which == "flycast":   # portable Flycast reads emu.cfg and data/ beside its exe; the image is its only argument
        return subprocess.Popen([str(emu), str(image)], cwd=str(emu.parent))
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
    """run [--emu flycast|demul] [image]: with both emulators found and no EMU saved, a terminal asks which."""
    args = list(args or [])
    emulator = None
    if "--emu" in args:
        i = args.index("--emu")
        if i + 1 >= len(args):
            print("--emu needs flycast or demul", file=sys.stderr)
            return 2
        emulator = args[i + 1].lower()
        del args[i:i + 2]
    try:
        cfg = load()
        if emulator is None and not cfg.get("EMU") and sys.stdin.isatty():
            emulator = choose_emulator(cfg)
        launch_image(cfg, args[0] if args else None, emulator)
        return 0
    except (OSError, ValueError) as exc:
        print(f"Launch failed: {exc}", file=sys.stderr)
        return 1


FILE_KEYS = {"HALO_XISO", "HALO2_XISO", "DC_EMU", "FLYCAST_EXE"}  # Halo images may also be folders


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
    status = tk.StringVar(value="Choose image and emulator (Flycast first), then Launch game. Close any running emulator game first.")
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
        if k != "EMU":   # a name, not a path: the Image tab has its chooser
            tk.Button(settings, text="Browse", command=lambda k=k: browse(k)).grid(row=i, column=2, padx=6)

    def grab():
        c = dict(cfg)
        c.update({k: v.get().strip().strip('"') for k, v in vars_.items()})
        c["DC_IMAGE"] = image_var.get().strip().strip('"')
        save(c)
        return c

    def gui_ask(prompt):   # the console prompts of the install actions become dialogs
        if prompt.startswith("Install Flycast"):
            return "1" if messagebox.askyesno("Install Flycast", "Download the official Flycast release zip? (No: build from source, which is long)") else "2"
        return "y" if messagebox.askyesno("Halo: DCE", prompt.replace(" [y/N] ", "")) else "n"

    def install_from_gui():
        grab()
        offer_missing(load(), gui_ask)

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
            c = grab()
            name = pick_emulator(c).capitalize()
            process = launch_image(c)
            status.set(f"Game launched in {name}.")
            launch_button.configure(state="disabled")
            def poll():
                result = process.poll()
                if result is None:
                    root.after(500, poll)
                else:
                    launch_button.configure(state="normal")
                    status.set(f"{name} closed. Ready to launch." if result == 0 else f"{name} exited ({result}). Check its BIOS/plugin settings.")
            root.after(500, poll)
        except (OSError, ValueError) as exc:
            status.set("Launch failed.")
            messagebox.showerror("Cannot launch game", str(exc))
            if "not found" in str(exc) and messagebox.askyesno("Halo: DCE", "Offer to fetch the missing emulator now? (It asks again before every download.)"):
                install_from_gui()

    ttk.Label(images, text="Dreamcast game image").grid(row=0, column=0, sticky="w", pady=8)
    ttk.Entry(images, textvariable=image_var, width=70).grid(row=0, column=1, sticky="ew", padx=8)
    ttk.Button(images, text="Browse...", command=browse_image).grid(row=0, column=2)
    ttk.Label(images, text="Emulator").grid(row=1, column=0, sticky="w", pady=8)
    if vars_["EMU"].get() not in EMULATORS:
        vars_["EMU"].set(EMULATORS[0])   # Flycast first
    ttk.Combobox(images, textvariable=vars_["EMU"], values=EMULATORS, state="readonly", width=12).grid(row=1, column=1, sticky="w", padx=8)
    for row, (key, text) in enumerate((("FLYCAST_EXE", "Flycast executable"), ("DC_EMU", "Demul executable")), start=2):
        ttk.Label(images, text=text).grid(row=row, column=0, sticky="w", pady=8)
        ttk.Entry(images, textvariable=vars_[key]).grid(row=row, column=1, sticky="ew", padx=8)
        ttk.Button(images, text="Browse...", command=lambda key=key: browse(key)).grid(row=row, column=2)
    ttk.Button(images, text="Refresh", command=use_build).grid(row=4, column=0, pady=20)
    launch_button = ttk.Button(images, text="Launch game", command=launch)
    launch_button.grid(row=4, column=1, sticky="w", padx=8, pady=20)
    ttk.Label(images, textvariable=status, wraplength=700).grid(row=5, column=0, columnspan=3, sticky="w")
    built_var = tk.StringVar()
    ttk.Label(images, textvariable=built_var).grid(row=6, column=0, columnspan=3, sticky="w", pady=(10, 0))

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
                      ("Get missing tools", install_from_gui),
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
            "install": cmd_install, "build": cmd_build, "run": cmd_run}
    if len(sys.argv) < 2:
        return cmd_gui(None)
    if sys.argv[1] not in cmds:
        print(__doc__)
        return 2
    return cmds[sys.argv[1]](sys.argv[2:])


if __name__ == "__main__":
    sys.exit(main())
