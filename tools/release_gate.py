"""Gates of the tester release path that tools/build-game.ps1 and the Makefile `disc` target run (Parity's audit, queue row 4.1a, Lead 2026-12-03).

    python tools/release_gate.py tree [--root DIR]            an image is built from a clean committed tree: exit 1 with one line when it is not
    python tools/release_gate.py disc FOLDER --cdi IMAGE [--crossplay 0|1] [--directory 0|1]
                                                           the staged single image says the content the image name and the make switches say

Standard library only (the Makefile runs it under either Python). Read only: it never writes a file.
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
# What the compile and the disc stage read: an untracked file under these paths changes the image like an edit does (git diff never sees it, so the Makefile's
# own -dirty stamp needs the same list: Makefile BUILD_HASH).
INPUT_PREFIXES = ("src/", "mk/", "tools/", "import/")
INPUT_FILES = ("Makefile",)
EXEMPT = ("docs/BUILDS.md",)   # the row of the image before this one stays uncommitted until Lead commits it: not a change of the code (Makefile BUILD_HASH excludes it too)
MARKER = "image.bin"           # tools/stage_discs.py image_marker: b"DCEIMG", version 1, single flag, content bits (1 campaign, 2 multiplayer, 3 both), 7 zero bytes
MARKER_MAGIC = b"DCEIMG"
CONTENT_NAME = {1: "campaign", 2: "multiplayer", 3: "both"}
NUMBERED = re.compile(r"^halo-dce-v\d+\.\d+(?:\.\d+)?-b\d+", re.I)   # docs/VERSIONING.md: only a numbered name promises a content; a test image's own name (CDI_OUT=out/x.cdi) promises none


def tree_problem(run=subprocess.run, root=ROOT):
    """'' when the tree is clean for an image, else one line: tracked changes (docs/BUILDS.md aside) or untracked files under the build inputs."""
    done = run(["git", "-C", str(root), "status", "--porcelain", "--untracked-files=all"], capture_output=True, text=True)
    if done.returncode:
        return "git status failed: an image is built from a committed tree and the tree cannot be read"
    tracked, untracked = [], []
    for line in done.stdout.splitlines():
        if len(line) < 4:
            continue
        path = line[3:].strip().strip('"').split(" -> ")[-1]
        if path in EXEMPT:
            continue
        if line[:2] == "??":
            if path.startswith(INPUT_PREFIXES) or path in INPUT_FILES:
                untracked.append(path)
        else:
            tracked.append(path)
    if not tracked and not untracked:
        return ""
    parts = []
    if tracked:
        parts.append(f"{len(tracked)} changed tracked file(s) (first: {tracked[0]})")
    if untracked:
        parts.append(f"{len(untracked)} untracked file(s) under the build inputs (first: {untracked[0]})")
    return ("the tree is not clean: " + " and ".join(parts) + ". An image is built from a clean committed tree (no -dirty image, no BUILDS row for one): "
            "commit them, or move the untracked files out")


def read_content(folder):
    """The halves the staged folder's /image.bin says it holds (1 campaign, 2 multiplayer, 3 both), or None: no marker, or not a marker."""
    try:
        data = (Path(folder) / MARKER).read_bytes()
    except OSError:
        return None
    if len(data) < 9 or data[:6] != MARKER_MAGIC or data[8] not in CONTENT_NAME:
        return None
    return data[8]


def name_content(cdi):
    """The content an image name promises (docs/VERSIONING.md "CDI file names"): -full-mp<0.NN> both, -mp<0.NN> multiplayer only, else campaign."""
    name = Path(str(cdi)).name.lower()
    if "-full-mp" in name:
        return 3
    if "-mp" in name:
        return 2
    return 1


def disc_problem(folder, cdi, crossplay="", directory=""):
    """'' or one line: the direct `make disc` of a staged folder that is not the image the name and the switches describe. build-game.ps1 sets the name and the two
    switches from -Content; a bare make takes them from the environment, so it can disagree with what was staged (a campaign stage under a -full-mp name, a both stage
    without the crossplay and the console online setup of her rule #249)."""
    staged = read_content(folder)
    if staged is None:
        return ""   # no marker: an old stage or a release disc folder; the content check of stage_discs.py already ran where it matters
    wanted = name_content(cdi)
    if staged == 2:
        return f"{folder} is staged for the multiplayer-only image: that image is `make mp-disc`, never `make disc`"
    if staged != wanted and NUMBERED.match(Path(str(cdi)).name):
        return (f"{folder} is staged for a {CONTENT_NAME[staged]} image but {Path(str(cdi)).name} is named for a {CONTENT_NAME[wanted]} one: stage again with the same "
                f"-Content (tools/build-game.ps1 -Content {CONTENT_NAME[staged]}) or name the image for what it holds")
    if staged == 3:
        missing = [flag for flag, value in (("MP_CHUPATHINGY=1", crossplay), ("DIRECTORY_CONSOLE_SETUP=1", directory)) if str(value) != "1"]
        if missing:
            return (f"{folder} holds both halves, so the image carries crossplay and the console online setup (rule #249) and `make disc` was run without "
                    f"{' and '.join(missing)}: pass them, or build with tools/build-game.ps1 -Content both, which does")
    return ""


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    tp = sub.add_parser("tree")
    tp.add_argument("--root", default=str(ROOT))
    dp = sub.add_parser("disc")
    dp.add_argument("folder")
    dp.add_argument("--cdi", required=True)
    dp.add_argument("--crossplay", default="")
    dp.add_argument("--directory", default="")
    a = ap.parse_args(argv)
    line = tree_problem(root=a.root) if a.cmd == "tree" else disc_problem(a.folder, a.cdi, a.crossplay, a.directory)
    if line:
        print(f"release_gate: REFUSED: {line}", file=sys.stderr)
        return 1
    print(f"release_gate: {a.cmd} ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
