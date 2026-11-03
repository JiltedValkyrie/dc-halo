"""The build number (user 2026-10-26): a build is one image made, not a commit. The number counts the images made for the current version and
starts at 1 again when the version changes. docs/BUILDS.md is the record, one table row per image.
  build_number.py next                      print the number the next image gets (highest recorded for this version + 1)
  build_number.py record CDI [--hash H]     append a row after the image was made (sha256 of CDI, today's date)
  build_number.py name                      print the image file name the next build writes: halo-dce-v<M.m.p>-b<N>.cdi
  build_number.py name --content C          C = campaign (the name above), multiplayer (-b<N>-mp.cdi) or both (-b<N>-full.cdi); one counter for all
                                            three (docs/VERSIONING.md); an MP image carries -PARITYTEST until her MP approval (MP_APPROVED)
Run from anywhere; paths are relative to the repository. Use only after a successful image: a failed build leaves no row, so no gap."""
import argparse
import datetime
import hashlib
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILDS = ROOT / "docs" / "BUILDS.md"
HEADER = """# Builds

One row per image made (the build number is images made for that version, not commits; see [VERSIONING.md](VERSIONING.md)).
`tools/build_number.py` reads and appends this table; `tools/build-game.ps1` calls it after a successful image.
Build profiles (F15.content, Lead 2026-11-03): one counter for every image; the name says the content: `halo-dce-v<M.m.p>-b<N>.cdi` campaign + OUTPOST,
`-b<N>-mp.cdi` MULTIPLAYER only, `-b<N>-full.cdi` both (after F15.exec). MP images carry `-PARITYTEST` until she approves MULTIPLAYER.

| Version | Build | Commit | Image | sha256 | Date |
|---|---|---|---|---|---|
"""


def version():
    h = (ROOT / "src" / "version.h").read_text(encoding="utf-8")
    return ".".join(re.search(r"#define HALO_VERSION_%s (\d+)" % k, h).group(1) for k in ("MAJOR", "MINOR", "PATCH"))


# F15.content (Lead 2026-11-03): the build profiles share one build counter; the suffix names the content. An image with the MULTIPLAYER half stays a
# Parity test image (-PARITYTEST, never to testers) until she approves MULTIPLAYER: then this turns True (and mk/mp.mk mp-disc's name rule with it).
CONTENT_SUFFIX = {"campaign": "", "multiplayer": "-mp", "both": "-full"}
MP_APPROVED = False


def image_name(ver=None, text=None, content="campaign"):
    """The numbered image file name for the next build: halo-dce-v<M.m.p>-b<N><suffix>.cdi (docs/VERSIONING.md "CDI file names")."""
    ver = ver or version()
    suffix = CONTENT_SUFFIX[content] + ("-PARITYTEST" if content != "campaign" and not MP_APPROVED else "")
    return "halo-dce-v%s-b%d%s.cdi" % (ver, next_build(ver, text), suffix)


def rows(text=None):
    text = BUILDS.read_text(encoding="utf-8") if text is None and BUILDS.exists() else (text or "")
    return [(m.group(1), int(m.group(2))) for m in re.finditer(r"^\| (\d+\.\d+\.\d+) \| (\d+) \|", text, re.M)]


def next_build(ver=None, text=None):
    ver = ver or version()
    return max([b for v, b in rows(text) if v == ver] or [0]) + 1


def stamped():
    """(build number, hash) the image was stamped with (build/version_stamp.h, written by the Makefile), or (None, None)."""
    st = ROOT / "build" / "version_stamp.h"
    if not st.exists():
        return None, None
    t = st.read_text(encoding="utf-8")
    n = re.search(r"HALO_BUILD_NUMBER (\d+)", t)
    h = re.search(r'HALO_BUILD_HASH "([^"]+)"', t)
    return (int(n.group(1)) if n else None), (h.group(1) if h else None)


def record(cdi, commit=None, ver=None, today=None, number=None):
    """Append the row for an image just made. The row carries what the image was stamped with (number and hash, -dirty included), so the record
    always matches the title screen; without a stamp it falls back to the next number and HEAD."""
    ver = ver or version()
    cdi = Path(cdi)
    digest = hashlib.sha256()
    with cdi.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 22), b""):
            digest.update(chunk)
    sn, sh = stamped()
    if commit is None:
        commit = sh or subprocess.run(["git", "-C", str(ROOT), "rev-parse", "--short=7", "HEAD"], capture_output=True, text=True).stdout.strip() or "nogit"
    n = number if number is not None else (sn if sn is not None else next_build(ver))
    text = BUILDS.read_text(encoding="utf-8") if BUILDS.exists() else HEADER
    if (ver, n) in rows(text):
        sys.exit("build %s of %s is already recorded: refusing a second row" % (n, ver))
    if not text.endswith("\n"):
        text += "\n"
    text += "| %s | %d | %s | %s | %s | %s |\n" % (ver, n, commit, cdi.name, digest.hexdigest(), today or datetime.date.today().isoformat())
    BUILDS.write_text(text, encoding="utf-8", newline="\n")
    return n


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd", choices=("next", "record", "name"))
    ap.add_argument("cdi", nargs="?")
    ap.add_argument("--hash")
    ap.add_argument("--content", choices=tuple(CONTENT_SUFFIX), default="campaign")
    a = ap.parse_args()
    if a.cmd == "next":
        print(next_build())
    elif a.cmd == "name":
        print(image_name(content=a.content))
    else:
        if not a.cdi:
            sys.exit("record needs the image path")
        print(record(a.cdi, a.hash))
