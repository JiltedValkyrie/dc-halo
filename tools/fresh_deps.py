#!/usr/bin/env python3
"""What a fresh clone needs from outside the repository before a build, and the fix for each (#313, #309; docs/BUILD.md "Fresh clone").

The launcher (prepare_build_env) and tools/build-game.ps1 run `--ensure` before any long step: a missing public source repo is cloned at its pin, and the
OpenCE checkout gets the pinned commit the multiplayer directory TLS / crypto is taken from (a fetch of that one commit: no checkout, no branch moved).
What cannot be fetched stops here with one line that says what and how, never after the compile. Standard library only.

Fresh-clone dependency audit (who provides each, what happens when it is missing):
  in the repo           sh4der-core, sh4dow-dc, kcp, JBrooksBSI, saira-semi-condensed, exo2 (third_party/, tracked): nothing to fetch
  REPOS below           SH4ZAM v0.10.0 (cloned at the tag; an existing folder is checked: shz_version.h says 0.10.0 and every tools/sh4zam_lib.mk source is there),
                        OpenCE + pinned commit (MP directory), Invader definitions (tag schema; existence only): --ensure clones / fetches
  launcher install      KallistiOS + sh-elf toolchain (install kos; build_problem stops first), mkdcdisc (install mkdcdisc; prepare_build_env asks)
  launcher automatic    build Python packages (tools/setup_build_venv.py; numpy, Pillow, pymeshlab), numba (build-game.ps1: speed only)
  launcher asks         FFmpeg (winget), host gcc (MSYS2 pacman), make (MSYS2): prepare_build_env / doctor
  the player's own      Halo CE and Halo 2 discs, BIOS: never fetched (setup)

usage: fresh_deps.py --check [--content campaign|multiplayer|both]    the problems, exit 1 when any (reads only, no network)
       fresh_deps.py --ensure [--content ...]                         clone / fetch what is missing, then --check"""
import argparse
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
# name -> folder, url, ref (a tag cloned with --branch; None = the default branch), the file that proves it is there, which builds need it.
# tools/setup-repos.ps1 holds the same names, folders, urls and refs (tests/test_fresh_deps.py keeps them equal).
REPOS = {
    "SH4ZAM": ("third_party/sh4zam", "https://github.com/gyrovorbis/sh4zam.git", "v0.10.0", "include/sh4zam/shz_sh4zam.h", ("campaign", "multiplayer", "both")),
    "Invader definitions": ("third_party/invader", "https://github.com/SnowyMouse/invader.git", None, "src/tag/hek/definition", ("campaign", "multiplayer", "both")),
    "OpenCE": ("third_party/OpenCE", "https://github.com/OpenCommunityEdition/OpenCE.git", None, ".git", ("multiplayer", "both")),
}


def opence_revision():
    """The pinned native contract (tools/net/opence_discovery.py OPENCE_REVISION): the commit prepare_directory_tls / _crypto take their files from."""
    text = (ROOT / "tools" / "net" / "opence_discovery.py").read_text(encoding="utf-8")
    return re.search(r'^OPENCE_REVISION = "([0-9a-f]{40})"', text, re.M).group(1)


def config_value(key):
    """The key from the environment, else config/config.local (the last line wins, as mk/directory.mk reads it)."""
    if os.environ.get(key):
        return os.environ[key]
    try:
        lines = (ROOT / "config" / "config.local").read_text(encoding="utf-8").splitlines()
    except OSError:
        return ""
    values = [line.split("=", 1)[1].strip() for line in lines if line.startswith(key + "=")]
    return values[-1] if values else ""


def own_opence():
    """A developer's own OpenCE checkout (OPENCE_SOURCE naming anything but the public clone's folder), else None. The public folder named in the
    environment is still the clone this script makes (Parity 2026-11-12: build-game.ps1 exported it and a fresh tree skipped the clone)."""
    value = config_value("OPENCE_SOURCE")
    if not value:
        return None
    path = Path(value)
    try:
        public = path.resolve() == (ROOT / REPOS["OpenCE"][0]).resolve()
    except OSError:
        public = False
    return None if public else path


def opence_source():
    """OPENCE_SOURCE (a developer's own checkout), else the public clone tools/setup-repos.ps1 makes."""
    return own_opence() or ROOT / REPOS["OpenCE"][0]


def sh4zam_problem():
    """Why third_party/sh4zam is not the SH4ZAM the build compiles ('' when it is): include/sh4zam/shz_version.h must say the pinned version and every
    source tools/sh4zam_lib.mk compiles must be there. An existing folder is never changed here; a stale one is named, not replaced."""
    folder, _, ref, _, _ = REPOS["SH4ZAM"]
    root = ROOT / folder
    try:
        text = (root / "include" / "sh4zam" / "shz_version.h").read_text(encoding="utf-8", errors="replace")
        have = ".".join(re.search(rf"#define SHZ_VERSION_{k}\s+(\d+)", text).group(1) for k in ("MAJOR", "MINOR", "PATCH"))
    except (OSError, AttributeError):
        return "has no readable include/sh4zam/shz_version.h"
    if "v" + have != ref:
        return f"is SH4ZAM v{have}, the build compiles {ref}"
    try:
        mk = (ROOT / "tools" / "sh4zam_lib.mk").read_text(encoding="utf-8")
    except OSError:
        return ""
    missing = [m for m in re.findall(r"\$\(SHZ_DIR\)/(source/[^\s%]+\.[cs])", mk) if not (root / m).is_file()]
    return f"lacks {missing[0]} (tools/sh4zam_lib.mk compiles it)" if missing else ""


def git(args, run=subprocess.run):
    return run(["git", *args], capture_output=True, text=True)


def has_commit(source, revision, run=subprocess.run):
    return git(["-c", f"safe.directory={Path(source).as_posix()}", "-C", str(source), "cat-file", "-e", revision + "^0"], run).returncode == 0   # ^0 peels to the commit like ^{commit}; MSYS2's git (make's PATH) is a Cygwin program and its runtime brace-expands ^{commit} to ^commit: 'lacks pinned commit' with the pin held (#313)


def problems(content="campaign", run=subprocess.run, failed=None):
    """[(name, why, fix)] of what this build lacks. No network. failed: {name: git's last error line} from ensure(), put into the line."""
    failed = failed or {}
    out = []

    def said(name):
        return f" (git: {failed[name]})" if failed.get(name) else ""
    for name, (folder, url, ref, proof, needed) in REPOS.items():
        if content not in needed or (name == "OpenCE" and own_opence()):
            continue
        if not (ROOT / folder / proof).exists():
            out.append((name, f"{folder} is missing{said(name)}",
                        f"check the network, then Build again (it clones {url}{' at ' + ref if ref else ''})" if name in failed
                        else "Build clones it (or: python launcher/launcher.py repos)"))
        elif name == "SH4ZAM" and sh4zam_problem():
            out.append((name, f"{folder} {sh4zam_problem()}", f"move {folder} away (Recycle Bin), then Build clones {ref}"))
    if content in ("multiplayer", "both") and not any(n == "OpenCE" for n, _, _ in out):   # a missing clone is one line, not two
        src, rev = opence_source(), opence_revision()
        if not src.exists():
            out.append(("OpenCE", f"OPENCE_SOURCE {src} does not exist", "fix OPENCE_SOURCE in config/config.local, or remove it to use third_party/OpenCE"))
        elif not has_commit(src, rev, run):
            where = "<OPENCE_SOURCE>" if own_opence() else REPOS["OpenCE"][0]
            out.append(("OpenCE", f"the OpenCE checkout lacks pinned commit {rev[:8]} (the multiplayer directory TLS and crypto come from it){said('OpenCE')}",
                        f"check the network, then Build again; by hand: git -C {where} fetch origin {rev} (no checkout)" if "OpenCE" in failed
                        else f"Build fetches it; by hand: git -C {where} fetch origin {rev} (no checkout)"))
    return out


def last_error(result):
    lines = [line.strip() for line in (result.stderr or "").splitlines() if line.strip()]
    return lines[-1] if lines else f"exit {result.returncode}"


def clone(name, run=subprocess.run, say=print):
    """'' when the folder is there (cloned now or before; an existing folder is never touched, tools/setup-repos.ps1 rule), else git's last error line."""
    folder, url, ref, _, _ = REPOS[name]
    dest = ROOT / folder
    if dest.exists():
        return ""
    say(f"[clone] {name}: {url}{' at ' + ref if ref else ''}")
    dest.parent.mkdir(parents=True, exist_ok=True)
    result = run(["git", "clone", "--depth", "1", *(["--branch", ref] if ref else []), url, str(dest)], capture_output=True, text=True)
    return "" if result.returncode == 0 else last_error(result)


def fetch_pin(source, revision, run=subprocess.run, say=print):
    """Fetch the one pinned commit into the checkout: objects only, no checkout, no branch moved. A shallow clone stays shallow (--depth 1)."""
    source = Path(source)
    safe = ["-c", f"safe.directory={source.as_posix()}", "-C", str(source)]
    shallow = git([*safe, "rev-parse", "--is-shallow-repository"], run).stdout.strip() == "true"
    remote = "origin" if git([*safe, "remote", "get-url", "origin"], run).returncode == 0 else REPOS["OpenCE"][1]
    say(f"[fetch] OpenCE pinned commit {revision[:8]} into {source.name} (no checkout)")
    result = run(["git", *safe, "fetch", *(["--depth", "1"] if shallow else []), remote, revision], capture_output=True, text=True)
    if result.returncode != 0:
        return last_error(result)
    return "" if has_commit(source, revision, run) else "fetched, but the commit is still not in the checkout"


def ensure(content="campaign", run=subprocess.run, say=print):
    """Clone / fetch what this build lacks, then the problems still left (empty = ready), each with git's own last error line when git failed."""
    failed = {}
    for name, (_, _, _, _, needed) in REPOS.items():
        if content in needed and not (name == "OpenCE" and own_opence()):
            err = clone(name, run, say)
            if err:
                failed[name] = err
    if content in ("multiplayer", "both") and "OpenCE" not in failed:
        src, rev = opence_source(), opence_revision()
        if src.exists() and not has_commit(src, rev, run):
            err = fetch_pin(src, rev, run, say)
            if err:
                failed["OpenCE"] = err
    return problems(content, run, failed)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--ensure", action="store_true")
    ap.add_argument("--content", choices=("campaign", "multiplayer", "both"), default="campaign")
    a = ap.parse_args(argv)
    left = ensure(a.content) if a.ensure else problems(a.content)
    for name, why, fix in left:
        print(f"Cannot build yet: {name}: {why}. Fix: {fix}", file=sys.stderr)
    return 1 if left else 0


if __name__ == "__main__":
    sys.exit(main())
