"""Boot the last build on a real Dreamcast over the Broadband Adapter (tracker F-BBA-BOOT). The game reads its disc from this PC, no CD-R or GDemu needed.

The console first runs the dcload-ip loader disc and shows its IP on screen. Then:
  python tools/bba_boot.py --image <last .cdi> --log <file>     (the launcher's Play page, "Boot on Dreamcast (BBA)")
  1. links the BBA ELFs of the last build's content (mk/bba.mk), with that image's switches: make compiles only what changed since that build (often nothing);
  2. writes their exec images (HALO.BIN, MP.BIN) into build/bba_exec (tools/mp_exec_image.py), for the hop between campaign and MULTIPLAYER;
  3. runs dc-tool-ip hidden: it uploads the ELF, serves the game's /cd reads from the staged disc folder (src/bba/bba_fs.c), and writes everything the
     console prints to the log file. It runs until the game ends or the launcher stops it.
Settings, in config/config.local: DC_IP (the console's IP, the launcher's Settings page), DC_TOOL_IP (optional: dc-tool-ip.exe; default the one --setup builds).
  python tools/bba_boot.py --setup    fetches dcload-ip (tools/setup-repos.ps1 -Only dcload-ip) and builds dc-tool-ip.exe and the loader disc <DC_OUT>/dcload-ip.cdi.
Every child runs hidden; its output goes to build/bba/*.log."""
import argparse
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CFG = ROOT / "config" / "config.local"
DCLOAD = ROOT / "third_party" / "dcload-ip"
TOOL = DCLOAD / "host-src" / "tool" / "dc-tool-ip.exe"
LOGS = ROOT / "build" / "bba"
EXEC = ROOT / "build" / "bba_exec"
NO_WINDOW = 0x08000000 if os.name == "nt" else 0
DISC = {"campaign": ROOT / "assets_build" / "disc", "both": ROOT / "assets_build" / "disc", "multiplayer": ROOT / "assets_build" / "disc_mp"}   # build-game.ps1's staged single image


def config():
    cfg = {}
    if CFG.exists():
        for line in CFG.read_text(encoding="utf-8").splitlines():
            line = line.strip()
            if line and not line.startswith("#") and "=" in line:
                k, v = line.split("=", 1)
                cfg[k.strip()] = v.strip()
    return cfg


def msys():
    return Path(os.environ.get("MSYS2_ROOT") or "C:/msys64")


def run(argv, log, cwd=ROOT, env=None):
    """argv hidden, its output in build/bba/<log>.log; SystemExit naming that file when it fails."""
    LOGS.mkdir(parents=True, exist_ok=True)
    with open(LOGS / f"{log}.log", "w", encoding="utf-8", errors="replace") as out:
        rc = subprocess.call(argv, cwd=cwd, env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=NO_WINDOW)
    if rc:
        raise SystemExit(f"bba_boot: {log} failed (exit {rc}), see {LOGS / f'{log}.log'}")


def bash(cmd, log, env):
    env = dict(env, MSYSTEM="MINGW64", CHERE_INVOKING="1", LANG="C")
    run([str(msys() / "usr" / "bin" / "bash.exe"), "-lc", cmd], log, env=env)


def roots(disc):
    """The folders bba_fs.c reads, in order, as dc-tool-ip on Windows sees them: one drive, no letter. SystemExit when they span drives."""
    folders = [EXEC, disc] + [ROOT / "build" / d for d in ("crossplay", "directory") if (ROOT / "build" / d).is_dir()]
    drives = {f.resolve().drive.upper() for f in folders}
    if len(drives) != 1:
        raise SystemExit(f"bba_boot: the folders are on different drives ({', '.join(sorted(drives))}); dc-tool-ip serves one drive")
    return drives.pop() + "\\", [f.resolve().as_posix().split(":", 1)[-1] for f in folders]


def link(cfg, content, image, root_list):
    """make bba-campaign / bba-mp through tools/build-game.sh (the KOS environment), with the last image's name so its switches, and objects, are reused."""
    tmp = Path(cfg.get("BUILD_TMP") or ROOT / "build" / "tmp")   # build-game.ps1's temp folder: never the system drive
    tmp = tmp if tmp.is_absolute() else ROOT / tmp
    tmp.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, PYTHON=sys.executable, CDI_OUT=str(image), TEMP=str(tmp), TMP=str(tmp), TMPDIR=str(tmp))
    for k in ("KOS_BASE", "KOS_CC_BASE", "DC_OUT", "MSYS2_ROOT", "OPENCE_SOURCE", "HALO2_XISO"):   # what build-game.ps1 hands its make
        if cfg.get(k) and not os.environ.get(k):
            env[k] = cfg[k]
    targets = (["bba-campaign"] if content != "multiplayer" else []) + (["bba-mp"] if content != "campaign" else [])
    extra = ["MP_CHUPATHINGY=1", "DIRECTORY_CONSOLE_SETUP=1"] if content != "campaign" else []   # build-game.ps1 adds these for a MULTIPLAYER build
    script = (ROOT / "tools" / "build-game.sh").as_posix()
    bash(f"bash \"$(cygpath -u '{script}')\" {' '.join(targets + extra)} 'BBA_ROOTS={';'.join(root_list)}' </dev/null", "link", env)


def setup(cfg):
    """dcload-ip's source, dc-tool-ip.exe and the loader disc (never overwritten)."""
    if not DCLOAD.is_dir():
        run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(ROOT / "tools" / "setup-repos.ps1"), "-Only", "dcload-ip"], "fetch")
    cc = Path(cfg.get("KOS_CC_BASE") or "C:/msys64/opt/toolchains/dc/sh-elf")
    src = DCLOAD.as_posix()
    bash(f"cd \"$(cygpath -u '{src}')/host-src/tool\" && make KOS_CC_BASE=\"$(cygpath -u '{cc.as_posix()}')\" STANDALONE_BINARY=1", "tool", dict(os.environ))
    bash(f"export PATH=\"$(cygpath -u '{cc.as_posix()}')/bin:$PATH\" && cd \"$(cygpath -u '{src}')/target-src\" && make KOS_CC_BASE=\"$(cygpath -u '{cc.as_posix()}')\" "
         f"|| test -f 1st_read/loader.bin", "loader", dict(os.environ))   # the last step (scramble) needs KOS's utils; mkdcdisc scrambles loader.bin itself
    out = Path(cfg.get("DC_OUT") or ROOT / "out") / "dcload-ip.cdi"
    if not out.exists():
        out.parent.mkdir(parents=True, exist_ok=True)   # mkdcdisc writes the image but does not make its folder
        mk = ROOT / "third_party" / "mkdcdisc" / "build" / "mkdcdisc.exe"
        run([str(mk), "-b", str(DCLOAD / "target-src" / "1st_read" / "loader.bin"), "-n", "DCLOAD-IP", "-o", str(out), "-v", "1"], "loader_disc")
    print(f"bba_boot: dc-tool-ip {TOOL}; loader disc {out} (put it on the GDemu or burn it, boot it, and note the IP it shows)")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    ap.add_argument("--setup", action="store_true", help="fetch and build dc-tool-ip and the dcload-ip loader disc")
    ap.add_argument("--image", help="the last built .cdi: its name sets the build switches the link reuses")
    ap.add_argument("--log", help="the file the console's output goes to")
    ap.add_argument("--ip", help="the console's IP (default DC_IP in config.local)")
    ap.add_argument("--content", choices=sorted(DISC), help="default: the image's name (-full- both, -mp multiplayer), else BUILD_CONTENT in config.local")
    a = ap.parse_args(argv)
    cfg = config()
    if a.setup:
        setup(cfg)
        return 0
    ip = a.ip or cfg.get("DC_IP")
    if not ip:
        raise SystemExit("bba_boot: no console IP: set it on the launcher's Settings page (DC_IP)")
    if not a.image or not a.log:
        raise SystemExit("bba_boot: --image and --log are needed")
    tool = Path(cfg.get("DC_TOOL_IP") or TOOL)
    if not tool.is_file():
        raise SystemExit(f"bba_boot: no dc-tool-ip at {tool}: run python tools/bba_boot.py --setup (the launcher's Fetch Tools)")
    name = Path(a.image).name
    content = a.content or ("both" if "-full-" in name else "multiplayer" if "-mp" in name else "campaign" if name.startswith("halo-dce-v") else cfg.get("BUILD_CONTENT") or "both")   # the image's own name first
    disc = DISC[content]
    if not (disc / "image.bin").is_file():
        raise SystemExit(f"bba_boot: {disc} holds no staged image: build first")
    drive, root_list = roots(disc)
    link(cfg, content, a.image, root_list)
    out = Path(cfg.get("DC_OUT") or ROOT / "out")
    camp, mp = out / "halo-dce-bba.elf", out / "halo-dce-mp-bba.elf"
    EXEC.mkdir(parents=True, exist_ok=True)
    run([sys.executable, str(ROOT / "tools" / "mp_exec_image.py"), "--disc", str(disc), str(EXEC)] + (["--campaign-elf", str(camp)] if camp.is_file() else [])
        + (["--mp-elf", str(mp)] if mp.is_file() else []), "exec")
    elf = camp if content != "multiplayer" else mp
    Path(a.log).parent.mkdir(parents=True, exist_ok=True)
    with open(a.log, "w", encoding="utf-8", errors="replace") as log:
        log.write(f"BBA boot: {elf.name} to {ip}; /cd from {disc}\n")
        log.flush()
        return subprocess.call([str(tool), "-q", "-t", ip, "-x", str(elf)], cwd=drive, stdout=log, stderr=subprocess.STDOUT, creationflags=NO_WINDOW)


if __name__ == "__main__":
    sys.exit(main())
