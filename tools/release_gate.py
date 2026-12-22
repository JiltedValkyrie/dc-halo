"""Gates of the tester release path that tools/build-game.ps1 and the Makefile `disc` target run (Parity's audit, queue row 4.1a, Lead 2026-12-03).

    python tools/release_gate.py tree [--root DIR]            an image is built from a clean committed tree: exit 1 with one line when it is not
    python tools/release_gate.py disc FOLDER --cdi IMAGE [--crossplay 0|1] [--directory 0|1]
                                                           the staged single image says the content the image name and the make switches say
    python tools/release_gate.py switches --cdi IMAGE [--env] [--half campaign|both|mp] [--set NAME=VALUE ...]
                                                           a numbered image's make switches agree with its name (SERIAL_VERBOSE and the dev tiers follow PARITYTEST; a TESTER name keeps every test switch at its default)

Standard library only (the Makefile runs it under either Python). Read only: it never writes a file.
"""
from __future__ import annotations

import argparse
import os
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
    if not (Path(root) / ".git").exists():
        return ""   # ZIP extract: no git metadata to check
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


def read_single(folder):
    """The single-image flag of the staged folder's /image.bin (1 = a whole single image, 0 = a partly staged campaign or a release disc: INSERT DISC prompts), or None."""
    try:
        data = (Path(folder) / MARKER).read_bytes()
    except OSError:
        return None
    if len(data) < 9 or data[:6] != MARKER_MAGIC or data[8] not in CONTENT_NAME:
        return None
    return data[7]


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
    without the crossplay and the console online setup of design rule #249)."""
    staged = read_content(folder)
    if staged is None:
        return ""   # no marker: an old stage or a release disc folder; the content check of stage_discs.py already ran where it matters
    wanted = name_content(cdi)
    if read_single(folder) == 0 and NUMBERED.match(Path(str(cdi)).name):   # PF-7: tools/stage_discs.py --marker writes single 0 over a campaign with a map missing
        return (f"{folder} says it is NOT a whole single image (a partly staged half: INSERT DISC prompts would stay on) and {Path(str(cdi)).name} is a numbered image: "
                "stage the whole half (python tools/stage_discs.py --require-whole <folder> --content <half> --cdi <image> names the maps), then build again")
    if staged == 2:
        return f"{folder} is staged for the multiplayer-only image: that image is `make mp-disc`, never `make disc`"
    if staged != wanted and NUMBERED.match(Path(str(cdi)).name):
        return (f"{folder} is staged for a {CONTENT_NAME[staged]} image but {Path(str(cdi)).name} is named for a {CONTENT_NAME[wanted]} one: stage again with the same "
                f"-Content (tools/build-game.ps1 -Content {CONTENT_NAME[staged]}) or name the image for what it holds")
    if staged == 3 and read_single(folder) != 0:   # a release disc (single 0) names what the set holds; disc 1 and 2 have no multiplayer map
        missing = [flag for flag, value in (("MP_CHUPATHINGY=1", crossplay), ("DIRECTORY_CONSOLE_SETUP=1", directory)) if str(value) != "1"]
        if missing:
            return (f"{folder} holds both halves, so the image carries crossplay and the console online setup (rule #249) and `make disc` was run without "
                    f"{' and '.join(missing)}: pass them, or build with tools/build-game.ps1 -Content both, which does")
    return ""


# The switches a numbered image's name decides (Makefile / mk/mp.mk read `?=`, so a make argument or an environment variable of the same name beats the name): each value
# is what the name implies, as make writes it. A PARITYTEST name = the verbose image (every serial row, the dev screens, the dev PVR tier).
DERIVED = {
    "SERIAL_VERBOSE": lambda name: "1" if "PARITYTEST" in name else "0",
    "MP_SERIAL_VERBOSE": lambda name: "1" if "PARITYTEST" in name else "0",
    "NET_LOG": lambda name: "1" if "PARITYTEST" in name else "0",
    "MP_NET_LOG": lambda name: "1" if "PARITYTEST" in name else "0",
    "MP_BENCH_BOTS": lambda name: "1" if "PARITYTEST" in name else "0",
    "MP_SPECTATE": lambda name: "1" if "PARITYTEST" in name else "0",
    "DEV_OVERLAYS": lambda name: "1" if "PARITYTEST" in name else "0",
    "MP_DEV_OVERLAYS": lambda name: "1" if "PARITYTEST" in name else "0",
    "PVR_FX": lambda name: "1" if "PARITYTEST" in name else "2",
    "OCEAN_SCENE": lambda name: "1" if "-OCEAN-" in name else "0",
}
# Held on EVERY numbered name, PARITYTEST too (Parity / Lead 2026-12-03: shipped-state switches, no documented A/B on a numbered image): the value the Makefile gives them.
NUMBERED_FIXED = {"DISC_SORT": "1", "MP_XP_MODEM_PROFILE": "0", "OCEAN_GALLERY": "1"}
# MP_OPENCE / MP_OPENCE_WORLD_PROBE: mk/mp.mk takes `?= 1` (:32-33) when MP_CHUPATHINGY is 1 and the later `?= 0` (:51-52) otherwise (the first `?=` that runs wins), so the release value is
# the crossplay switch itself; MP_CHUPATHINGY=1 with either at 0 is a make error already, either at 1 without it is the "explicit native-PC test image" (mk/mp.mk), never a numbered one.
CROSSPLAY_TIED = ("MP_OPENCE", "MP_OPENCE_WORLD_PROBE", "XP_VEHICLES")   # XP_VEHICLES: decision 2026-12-10 (#538), broadband crossplay takes the host's vehicles
CONTEXT = ("MP_CHUPATHINGY",)   # read, never judged: it decides CROSSPLAY_TIED
MP_SWITCHES = ("MP_SERIAL_VERBOSE", "MP_NET_LOG",
               "MP_BENCH_BOTS", "MP_SPECTATE", "MP_DEV_OVERLAYS", "OCEAN_SCENE", "XP_AUTOJOIN",
               "XP_QA_AUTOPILOT", "NET_CEILING_TEST", "NET_CEILING_AB", "NET_MODEM_DIAG",
               "MP_UPLOAD_LOG",
               "XP_VEHICLES", "MP_XP_MODEM_PROFILE", "OCEAN_GALLERY", *CROSSPLAY_TIED)
# the MP ELF's own (mk/mp.mk defines them): read only when the image carries the multiplayer half
# The test and A/B switches: a TESTER image (a numbered name without PARITYTEST, the one that goes out) keeps every one at the value the Makefile gives it. A PARITYTEST image
# may vary these (the documented A/B runs: `make disc GREN_STAGGER=0`, CINE_SHAKE_OFF=1, COLLISION_O3=0 on a PARITYTEST name). tests/test_release_gate.py pins each default
# against its `?=` line in the Makefile / mk/*.mk, so a changed default is a test failure here, not a silent mismatch.
TESTER_DEFAULTS = {
    "SHADERS_TEST": "0", "SHADOW_BENCH": "0", "X10PERF": "0", "CINE_SHAKE_OFF": "0", "GREN_STAGGER": "0",
    "TITLE_PITCH": "7", "PERF_MARKS": "1", "PERCEPTION_ON": "1", "CAMPAIGN_OCEAN": "1", "FIREFIGHT_BSP_ARENA": "1",
    "COLLISION_O3": "1", "MODEL_SUPPORT_O3": "1", "LEVEL_MODELS_O3": "1", "LEVEL_COLD_SIZE": "1",
    "GALLERY_ONLY": "0", "OPTFLAGS": "-O2", "ASSET_PC_ROOT": "", "SERIAL_BOOT": "1",   # F-SERIAL-OFF (Lead ruling 2026-12-05): a tester image boots at ERRORS; a PARITYTEST one (default OFF) may take SERIAL_BOOT=2
    "XP_AUTOJOIN": "0", "XP_QA_AUTOPILOT": "0", "NET_CEILING_TEST": "0", "NET_CEILING_AB": "0", "NET_MODEM_DIAG": "0", "MP_UPLOAD_LOG": "0",
}


def switch_problem(cdi, values):
    """'' or one line: a numbered image whose name and whose make switches disagree. `values` = {NAME: value} of the switches the caller set (a make argument, the environment,
    or make's final value). A name that is not numbered promises nothing (CDI_OUT=out/x.cdi is the A/B and test image: any switch). An empty value is a value (make keeps it)."""
    name = Path(str(cdi)).name
    if not NUMBERED.match(name):
        return ""
    tester = "PARITYTEST" not in name
    crossplay = "1" if str(values.get("MP_CHUPATHINGY", "0")).strip() == "1" else "0"
    bad = []
    for key, value in sorted(values.items()):
        value = str(value).strip()
        if key in DERIVED:
            want = DERIVED[key](name)
            if value != want:
                bad.append(f"{key}={value or '(empty)'} but the name says {want}")
        elif key in NUMBERED_FIXED:
            if value != NUMBERED_FIXED[key]:
                bad.append(f"{key}={value or '(empty)'} (the release value is {NUMBERED_FIXED[key]})")
        elif key in CROSSPLAY_TIED:
            if value != crossplay:
                bad.append(f"{key}={value or '(empty)'} but MP_CHUPATHINGY is {crossplay} (the release value follows it)")
        elif tester and key in TESTER_DEFAULTS and value != TESTER_DEFAULTS[key]:
            bad.append(f"{key}={value or '(empty)'} on a tester image (its value is {TESTER_DEFAULTS[key]})")
    if not bad:
        return ""
    return (f"{name} is a numbered {'TESTER' if tester else 'PARITYTEST'} image and these switches disagree with it: {'; '.join(bad)}. A numbered image takes them from its name "
            "(PARITYTEST = every serial row and the dev screens, no PARITYTEST = quiet): unset the environment variable / make argument, or name the image what it is. "
            "An A/B or test run uses an unnumbered CDI_OUT (out/x.cdi)")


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
    sp = sub.add_parser("switches")
    sp.add_argument("--cdi", required=True)
    sp.add_argument("--set", action="append", default=[], metavar="NAME=VALUE", help="a switch as make sees it (repeat); NAME= with no value is an empty value")
    sp.add_argument("--env", action="store_true", help="also read every known switch from this process's environment (--set wins)")
    sp.add_argument("--half", choices=("campaign", "both", "mp"), help="the content the image carries: campaign ignores the MP ELF's own switches, mp checks only those (build-game.ps1 -Content)")
    a = ap.parse_args(argv)
    if a.cmd == "switches":
        values = {k: os.environ[k] for k in (*DERIVED, *TESTER_DEFAULTS, *NUMBERED_FIXED, *CROSSPLAY_TIED, *CONTEXT) if a.env and k in os.environ}
        values.update(item.split("=", 1) for item in a.set if "=" in item)
        values = {k: v for k, v in values.items() if k in CONTEXT or a.half is None or a.half == "both" or (k in MP_SWITCHES) == (a.half == "mp")}
        line = switch_problem(a.cdi, values)
    else:
        line = tree_problem(root=a.root) if a.cmd == "tree" else disc_problem(a.folder, a.cdi, a.crossplay, a.directory)
    if line:
        print(f"release_gate: REFUSED: {line}", file=sys.stderr)
        return 1
    print(f"release_gate: {a.cmd} ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
