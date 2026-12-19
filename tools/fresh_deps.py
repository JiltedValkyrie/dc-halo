#!/usr/bin/env python3
"""What a fresh clone needs from outside the repository before a build, and the fix for each (#313, #309; docs/BUILD.md "Fresh clone").

The launcher (prepare_build_env) and tools/build-game.ps1 run `--ensure` before any long step: a missing public source repo is cloned at its pin, and the
OpenCE checkout gets the pinned commit the multiplayer directory TLS / crypto is taken from (a fetch of that one commit: no checkout, no branch moved).
What cannot be fetched stops here with one line that says what and how, never after the compile. Standard library only.

Fresh-clone dependency audit (who provides each, what happens when it is missing):
  in the repo           kcp, JBrooksBSI, saira-semi-condensed, exo2 (third_party/, tracked): nothing to fetch
  REPOS below           SH4DER-PVR at one pinned commit (the effect library with SH4DOW-DC) and the two submodules that commit records, KOSMOS Maths
                        (third_party/SH4DER-PVR/third_party/kosmaths) and SH4ZAM (.../third_party/sh4zam): the game's only copy of each. Fetched by commit;
                        an existing folder is checked: each of the three trees is that commit's, byte for byte (TREES), each submodule is the commit
                        SH4DER-PVR records (when the folder is a git checkout), and every tools/sh4zam_lib.mk source is there,
                        HACC at one pinned commit (the PowerVR pixel-maths library the bloom uses;
                        whole repository, its LICENSE kept),
                        OpenCE + pinned commit (MP directory), Invader definitions (tag schema; existence only): --ensure clones / fetches
  launcher install      KallistiOS + sh-elf toolchain (install kos; build_problem stops first), mkdcdisc (install mkdcdisc; prepare_build_env asks)
  launcher automatic    build Python packages (tools/setup_build_venv.py; numpy, Pillow, pymeshlab), numba (build-game.ps1: speed only)
  launcher asks         FFmpeg (winget), host gcc (MSYS2 pacman), make (MSYS2): prepare_build_env / doctor
  the player's own      Halo CE and Halo 2 discs, BIOS: never fetched (setup)

usage: fresh_deps.py --check [--content campaign|multiplayer|both]    the problems, exit 1 when any (reads only, no network)
       fresh_deps.py --ensure [--content ...]                         clone / fetch what is missing, then --check"""
import argparse
import hashlib
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
# name -> folder, url, ref (a tag cloned with --branch, a 40-digit commit fetched by itself; None = the default branch), the file that proves it is there,
# which builds need it.
# tools/setup-repos.ps1 holds the same names, folders, urls and refs; keep the two equal by hand.
REPOS = {
    "SH4DER-PVR": ("third_party/SH4DER-PVR", "https://github.com/JiltedValkyrie/SH4DER-PVR.git", "a2059d3c10d140e437074b901d3bfafc24b81bf2", "include/sh4der_core.h", ("campaign", "multiplayer", "both")),
    "HACC": ("third_party/HACC", "https://github.com/JiltedValkyrie/HACC.git",
             "049ae845c6782407ae23780fd20720bf74784de5", "include/hacc/hacc.h",
             ("campaign", "multiplayer", "both")),
    "Invader definitions": ("third_party/invader", "https://github.com/SnowyMouse/invader.git", None, "src/tag/hek/definition", ("campaign", "multiplayer", "both")),
    "OpenCE": ("third_party/OpenCE", "https://github.com/OpenCommunityEdition/OpenCE.git", None, ".git", ("multiplayer", "both")),
}


# The submodules of the pinned SH4DER-PVR commit that the game builds from (its dc-forerunner folder is plain content, nothing to initialise):
# folder inside SH4DER-PVR -> (the commit SH4DER-PVR records for it, the file that proves it is there). Moving SH4DER-PVR's pin moves these.
SUBMODULES = {
    "third_party/kosmaths": ("e119f73691e4b59d9bdec7110d7090ff1862ab1c", "include/ksma.h"),
    "third_party/sh4zam": ("60eda9edcba941c4f9e0be57aeae9a1c5e24d8ee", "include/sh4zam/shz_sh4zam.h"),
}
# sha256 (tree_digest) of the parts of each pinned tree the game compiles or its tests read: a copy without .git is checked by its content.
TREES = {
    "": (("include", "src", "test", "bench", "example", "Makefile", "README.md", "LICENSE", "AGENTS.md"),
         "ffa203407373b04331e1781f486b51c707a0bb8f618155816c4fe2b756053a31"),
    "third_party/kosmaths": (("include", "tests", "LICENSE"), "86451ef9be5b32518493110a2042c09082665f3f977f20c8b268a8fac61cb662"),
    "third_party/sh4zam": (("include", "source"), "a8b288cf3336396512e01106d002230e5442a50831eda88b9967831adc5f2204"),
}
COMMIT = re.compile(r"^[0-9a-f]{40}$")


def tree_digest(root, parts):
    """sha256 over the given folders and files of a tree: each file's path (sorted, / separators) and bytes, CRLF folded to LF (a Windows checkout).
    Python's __pycache__ is left out (running a library's own check script writes one)."""
    h = hashlib.sha256()
    files = []
    for part in parts:
        p = root / part
        files += [p] if p.is_file() else [f for f in p.rglob("*") if f.is_file() and "__pycache__" not in f.relative_to(root).parts]
    for rel, p in sorted((f.relative_to(root).as_posix(), f) for f in files):
        h.update(rel.encode() + b"\0" + p.read_bytes().replace(b"\r\n", b"\n") + b"\0")
    return h.hexdigest()


def sh4der_pvr(sub=""):
    """The fetched SH4DER-PVR folder, or one of its submodules (sub: a SUBMODULES key)."""
    return ROOT / REPOS["SH4DER-PVR"][0] / sub


def sh4zam_tree(root):
    """The SH4ZAM part of TREES: include/ and source/."""
    return tree_digest(root, TREES["third_party/sh4zam"][0])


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


def sh4der_pvr_problem(run=subprocess.run):
    """Why third_party/SH4DER-PVR is not the tree the build compiles ('' when it is): each submodule is there, SH4DER-PVR and each submodule
    hold the pinned commit's content (TREES), every source tools/sh4zam_lib.mk compiles is there, and in a git checkout each submodule is the
    commit SH4DER-PVR records. A version string is not read (several SH4ZAM commits carry one). An existing folder is never changed here; a
    stale one is named, not replaced."""
    ref = REPOS["SH4DER-PVR"][2]
    for sub, (_, proof) in SUBMODULES.items():
        if not (sh4der_pvr(sub) / proof).is_file():
            return f"has no {sub} (its submodule; a clone without --recurse-submodules)"
    try:
        mk = (ROOT / "tools" / "sh4zam_lib.mk").read_text(encoding="utf-8")
    except OSError:
        mk = ""
    missing = [m for m in re.findall(r"\$\(SHZ_DIR\)/(source/[^\s%]+\.[cs])", mk) if not (sh4der_pvr("third_party/sh4zam") / m).is_file()]
    if missing:
        return f"lacks third_party/sh4zam/{missing[0]} (tools/sh4zam_lib.mk compiles it)"
    for sub, (parts, digest) in TREES.items():
        if tree_digest(sh4der_pvr(sub), parts) != digest:
            return f"is not SH4DER-PVR {ref[:7]} ({sub or 'the library'}: {', '.join(parts)} differ from that commit's)"
    if (sh4der_pvr() / ".git").exists():
        for sub, (commit, _) in SUBMODULES.items():
            recorded = git(["-c", "safe.directory=*", "-C", str(sh4der_pvr()), "ls-tree", "HEAD", sub], run).stdout.split()
            held = git(["-c", "safe.directory=*", "-C", str(sh4der_pvr(sub)), "rev-parse", "HEAD"], run).stdout.strip()
            if held != commit:   # the game may pin a submodule commit newer than the one SH4DER-PVR records
                return f"{sub} is at {held[:7] or 'no commit'}, SH4DER-PVR {ref[:7]} records {(recorded[2:3] or ['nothing'])[0][:7]} and the game pins {commit[:7]}"
    return ""


def git(args, run=subprocess.run):
    return run(["git", *args], capture_output=True, text=True)


def has_commit(source, revision, run=subprocess.run):
    return git(["-c", "safe.directory=*", "-C", str(source), "cat-file", "-e", revision + "^0"], run).returncode == 0   # ^0 peels to the commit like ^{commit}; MSYS2's git (make's PATH) is a Cygwin program and its runtime brace-expands ^{commit} to ^commit: 'lacks pinned commit' with the pin held (#313)


def problems(content="campaign", run=subprocess.run, failed=None):
    """[(name, why, fix)] of what this build lacks. No network. failed: {name: git's last error line} from ensure(), put into the line."""
    failed = failed or {}
    out = []

    def said(name):
        return f" (git: {failed[name]})" if failed.get(name) else ""
    for name, (folder, url, ref, proof, needed) in REPOS.items():
        if content not in needed or (name == "OpenCE" and own_opence()):
            continue
        part = f"{folder}.part"
        if (ROOT / folder).exists() and not (ROOT / folder / proof).exists():   # clone() never touches an existing folder, so "Build clones it" would repeat forever
            out.append((name, f"{folder} is there but incomplete (no {proof})", f"move {folder} away (Recycle Bin), then Build clones it"))
        elif not (ROOT / folder / proof).exists():
            out.append((name, f"{folder} is missing{said(name)}",
                        f"check the network, then Build again (it clones {url}{' at ' + ref if ref else ''}); if the same git error comes back, "
                        f"move {part} away (Recycle Bin): a fetch that was stopped can leave it unusable" if name in failed and (ROOT / part).exists()
                        else f"check the network, then Build again (it clones {url}{' at ' + ref if ref else ''})" if name in failed
                        else "Build clones it (or: python launcher/launcher.py repos)"))
        elif name == "SH4DER-PVR" and sh4der_pvr_problem(run):
            out.append((name, f"{folder} {sh4der_pvr_problem(run)}", f"move {folder} away (Recycle Bin), then Build clones {ref} with its submodules"))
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
    if ref and COMMIT.match(ref):   # a commit, not a tag: --branch cannot name it; fetch that one commit (GitHub serves it by its full id) and check it out
        part = dest.with_name(dest.name + ".part")   # built beside the folder and renamed into place last, so a failed fetch never leaves a half-made folder that later runs keep
        subs = list(SUBMODULES) if name == "SH4DER-PVR" else []   # only the submodules the game builds from, each at the commit SH4DER-PVR records
        for argv in (["git", "init", "-q", str(part)], ["git", "-C", str(part), "fetch", "--depth", "1", url, ref],
                     ["git", "-C", str(part), "checkout", "-q", "-f", "--detach", "FETCH_HEAD"],
                     *([["git", "-C", str(part), "submodule", "update", "--init", "--force", "--depth", "1", "--", *subs]] if subs else []),
                     *[argv for sub in subs for argv in (
                         ["git", "-C", str(part / sub), "fetch", "--depth", "1", "origin", SUBMODULES[sub][0]],   # the commit the game pins for it
                         ["git", "-C", str(part / sub), "checkout", "-q", "-f", "--detach", "FETCH_HEAD"])]):
            result = run(argv, capture_output=True, text=True)
            if result.returncode != 0:
                return last_error(result)   # the next run reuses the .part folder: git init on it only reinitialises, and -f / --force check out over files a stopped checkout left
        part.rename(dest)
        return ""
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
