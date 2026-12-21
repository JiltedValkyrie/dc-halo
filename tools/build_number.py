"""The build number (2026-10-26): a build is one image made, not a commit. The number counts the images made for the current campaign and MP version pair and
starts at 1 again when either version changes (2026-12-10). docs/BUILDS.md is the record, one table row per image. #411 (2026-11-15: a clone built elsewhere showed
"b0"): the number itself is COMMITTED, src/version.h HALO_BUILD, set by dc-halo-lead before each image; a clone of the same code shows the same build, and
an image made anywhere else never moves it (record only adds the row to that tree's docs/BUILDS.md).
  build_number.py next                      print the number the next image gets (src/version.h HALO_BUILD)
  build_number.py check                     exit 1 when docs/BUILDS.md already holds that number for this version from another commit (Lead: set HALO_BUILD first);
                                            tools/build-game.ps1 runs it before the bake of a numbered image, and `record` exits 3 on the same condition (no silent skip)
  build_number.py record CDI [--hash H]     append a row after the image was made (sha256 of CDI, today's date)
  build_number.py name                      print the image file name the next build writes: halo-dce-v<NN>-b<N>.cdi
  build_number.py name --content C          C = campaign (the name above), multiplayer (-b<N>-mp<0.NN>.cdi) or both (-b<N>-full-mp<0.NN>.cdi); one counter for all
                                            three (docs/VERSIONING.md); the MP version <0.NN> is a LABEL in the name (src/version.h), never a counter;
                                            an MP image carries -PARITYTEST (always last) until her MP approval (MP_APPROVED)
  build_number.py name --content both --tester the TESTER name (no -PARITYTEST): only when Lead builds an MP-carrying image for testers on . Makefile / mk/mp.mk take SERIAL_VERBOSE 0
                                            from the name, so the tester image is quiet with no other change; a PARITYTEST image stays the default
  build_number.py mpversion                 print the MP version label <0.NN>, 2 digits after the point (src/version.h HALO_MP_VERSION_*)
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
Build profiles (F15.content, Lead 2026-11-03): one counter for every image; the name says the content: `halo-dce-v<NN>-b<N>.cdi` campaign + OUTPOST,
`-b<N>-mp<0.NN>.cdi` MULTIPLAYER only, `-b<N>-full-mp<0.NN>.cdi` both (after F15.exec); <0.NN> is the MP version, a label and not a counter.
The version is the percent, two digits: `v0.55` = 55 %, old rows spell it `0.5.5`; both are the same version and share one build counter.
MP images carry `-PARITYTEST` (always last) until she approves MULTIPLAYER.

| Version | Build | Commit | Image | sha256 | Date |
|---|---|---|---|---|---|
"""


VERSION_TEXT = re.compile(r"\d+\.\d+(?:\.\d+)?")   # both spellings of a version: the old triple "0.5.5" and the percent spelling "0.55" (docs/VERSIONING.md "Spelling")


def percent_of(text):
    """The percent a version stands for, whichever way it is spelled: "0.5.5" and "0.55" are 55, "1.0.0" and "1.00" are 100 (the number IS the percent)."""
    parts = str(text).split(".")
    if len(parts) == 3:   # the old triple: MAJOR.MINOR.PATCH = 100 * MAJOR + 10 * MINOR + PATCH
        return 100 * int(parts[0]) + 10 * int(parts[1]) + int(parts[2])
    if len(parts) == 2:   # the percent spelling: MAJOR.NN, NN two digits
        return 100 * int(parts[0]) + int(parts[1])
    raise ValueError("not a version: %r" % (text,))


def spell(percent):
    """The ONE formatting helper: the percent as image names and BUILDS rows spell it from now on, "0.55" (55 %), "0.15", "1.00" (100 %)."""
    return "%d.%02d" % divmod(int(percent), 100)


def _define_percent(h, prefix):
    parts = [re.search(r"#define %s_%s (\d+)" % (prefix, k), h) for k in ("MAJOR", "MINOR", "PATCH")]
    if not all(parts):
        return None
    major, minor, patch = (int(m.group(1)) for m in parts)
    return 100 * major + 10 * minor + patch


def version(text=None):
    """The campaign version in the percent spelling ("0.55"), from src/version.h HALO_VERSION_MAJOR / MINOR / PATCH (percent = 100 * MAJOR + 10 * MINOR + PATCH;
    no second constant). The title / log strings in src/version.c keep the triple and are NOT respelled."""
    h = (ROOT / "src" / "version.h").read_text(encoding="utf-8") if text is None else text
    percent = _define_percent(h, "HALO_VERSION")
    if percent is None:
        sys.exit("src/version.h has no HALO_VERSION_MAJOR / MINOR / PATCH")
    return spell(percent)


def mp_version(text=None):
    """The MULTIPLAYER version in the percent spelling ("0.15"), from src/version.h HALO_MP_VERSION_MAJOR / _MINOR / _PATCH. A label in the MP image names, and
    half of the counter's key: the build number counts images at the campaign and MP version pair (recorded_next / taken)."""
    h = (ROOT / "src" / "version.h").read_text(encoding="utf-8") if text is None else text
    percent = _define_percent(h, "HALO_MP_VERSION")
    if percent is None:
        sys.exit("src/version.h has no HALO_MP_VERSION_MAJOR / MINOR / PATCH: an MP image cannot be named")
    return spell(percent)


# F15.content (Lead 2026-11-03): the build profiles share one build counter; the suffix names the content. An image with the MULTIPLAYER half stays a
# Parity test image (-PARITYTEST, never to testers) until approved MULTIPLAYER: then this turns True (and mk/mp.mk mp-disc's name rule with it).
CONTENT_SUFFIX = {"campaign": "", "multiplayer": "-mp{mp}", "both": "-full-mp{mp}"}   # {mp} = the MP version label 0.NN (mp_version())
MP_APPROVED = False


def image_name(ver=None, build=None, content="campaign", mp=None, tester=False):
    """The numbered image file name for the next build: halo-dce-v<NN>-b<N><suffix>.cdi (docs/VERSIONING.md "CDI file names"). The campaign name
    is the percent spelling now; an MP / full name carries the MP version label (mp, default src/version.h), and -PARITYTEST is always last.
    tester=True (Lead, on ; `name --tester`): the MP-carrying name WITHOUT -PARITYTEST, the image the testers get. It is not MP_APPROVED: that stays False,
    build: the number (default effective_build())."""
    ver = key(ver) if ver else version()
    label = (key(mp) if mp else mp_version()) if content != "campaign" else ""
    suffix = CONTENT_SUFFIX[content].format(mp=label) + ("-PARITYTEST" if content != "campaign" and not MP_APPROVED and not tester else "")
    n = effective_build(ver, label or None) if build is None else int(build)
    return "halo-dce-v%s-b%d%s.cdi" % (ver, n, suffix)


def key(ver):
    """The one key a version counts under: the percent spelling ("0.55") of either spelling ("0.5.5" or "0.55")."""
    return spell(percent_of(ver))


def rows(text=None):
    """[(key, build)] of the BUILDS table. Old rows spell the version as a triple ("0.5.5"), new rows as the percent ("0.55"); both give the same key, so the
    build number continues across the respelling (old rows are never rewritten)."""
    text = BUILDS.read_text(encoding="utf-8") if text is None and BUILDS.exists() else (text or "")
    return [(key(m.group(1)), int(m.group(2))) for m in re.finditer(r"^\| (\d+\.\d+(?:\.\d+)?) \| (\d+) \|", text, re.M)]


def committed_build(text=None):
    """#411: the build number the next image of this code carries, src/version.h HALO_BUILD (committed; dc-halo-lead sets it). Not from docs/BUILDS.md, so a
    clone shows the same build and a local image never moves it."""
    h = (ROOT / "src" / "version.h").read_text(encoding="utf-8") if text is None else text
    m = re.search(r"^#define HALO_BUILD (\d+)", h, re.M)
    if not m:
        sys.exit("src/version.h has no HALO_BUILD")
    return int(m.group(1))


MP_LABEL = re.compile(r"-mp(\d+\.\d\d)")


def row_mp(image):
    """The MP version label an image name carries ("0.80"), or None for a name without one (a campaign-only or odd test image)."""
    m = MP_LABEL.search(image or "")
    return m.group(1) if m else None


def same_counter(row_image, mp, unlabelled):
    """2026-12-10 (project decision): the counter restarts when EITHER version steps, so a row counts under the current MP version only when its name carries
    that label. A row with no label (a campaign-only image) cannot say which MP version it was: taken() counts it under every one, so a clash is never missed;
    recorded_next() skips it, so the three autojoin test images of 1.00 do not push the first number of a new MP version past 1."""
    label = row_mp(row_image)
    return label == mp or (label is None and unlabelled)


def recorded_next(ver=None, text=None, mp=None):
    """The number after docs/BUILDS.md's highest row for the campaign and MP version pair (1 for a pair with no row)."""
    ver = key(ver) if ver else version()
    mp = key(mp) if mp else mp_version()
    text = BUILDS.read_text(encoding="utf-8") if text is None and BUILDS.exists() else (text or "")
    found = [int(m.group(2)) for m in re.finditer(r"^\| (\d+\.\d+(?:\.\d+)?) \| (\d+) \| [^|]* \| ([^|]*) \|", text, re.M)
             if key(m.group(1)) == ver and same_counter(m.group(3).strip(), mp, False)]
    return max(found or [0]) + 1


def effective_build(ver=None, mp=None, text=None):
    """The build number this image takes: max(src/version.h HALO_BUILD, latest recorded row + 1), so a stale HALO_BUILD never stops a build."""
    return max(committed_build(), recorded_next(ver, text=text, mp=mp))


def taken(ver=None, build=None, commit=None, text=None, mp=None):
    """The docs/BUILDS.md rows [(commit, image)] that already hold this campaign and MP version pair and build number from ANOTHER commit (the PARITYTEST and
    TESTER images of one tree share a number: same commit, not taken). Empty: the number is free for this code."""
    ver = key(ver) if ver else version()
    mp = key(mp) if mp else mp_version()
    build = effective_build(ver, mp, text=text) if build is None else int(build)
    text = BUILDS.read_text(encoding="utf-8") if text is None and BUILDS.exists() else (text or "")
    found = []
    for m in re.finditer(r"^\| (\d+\.\d+(?:\.\d+)?) \| (\d+) \| ([^|]*) \| ([^|]*) \|", text, re.M):
        if key(m.group(1)) == ver and int(m.group(2)) == build and same_counter(m.group(4).strip(), mp, True) \
                and m.group(3).strip().replace("-dirty", "") != (commit or "").replace("-dirty", ""):
            found.append((m.group(3).strip(), m.group(4).strip()))
    return found


def stamped(cdi=None):
    """(build number, hash) the image was stamped with, or (None, None): build/version_stamp.h (written by the Makefile), or for a MULTIPLAYER-only image (a name
    with -mp, no -full-mp) the MP ELF's own, build/mp/version_stamp.h."""
    name = Path(cdi).name if cdi else ""
    mp_only = MP_LABEL.search(name) is not None and "-full-mp" not in name
    st = ROOT / "build" / ("mp" if mp_only else "") / "version_stamp.h"
    if not st.exists():
        return None, None
    t = st.read_text(encoding="utf-8")
    n = re.search(r"HALO_BUILD_NUMBER (\d+)", t)
    h = re.search(r'HALO_BUILD_HASH "([^"]+)"', t)
    return (int(n.group(1)) if n else None), (h.group(1) if h else None)


def record(cdi, commit=None, ver=None, today=None, number=None, strict=False):
    """Append the row for an image just made. The row carries what the image was stamped with (number and hash, -dirty included), so the record
    always matches the title screen; without a stamp it falls back to the next number and HEAD. An image stamped -dirty gets NO row (Parity 4.1a, Lead 2026-12-03: a
    row names a commit, and a dirty tree is no commit). strict (the command line): a number already recorded for another commit is an error (exit 3), not a silent skip."""
    ver = key(ver) if ver else version()
    cdi = Path(cdi)
    digest = hashlib.sha256()
    with cdi.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 22), b""):
            digest.update(chunk)
    sn, sh = stamped(cdi)
    if commit is None:
        commit = sh or subprocess.run(["git", "-C", str(ROOT), "rev-parse", "--short=7", "HEAD"], capture_output=True, text=True).stdout.strip() or "nogit"
    n = number if number is not None else (sn if sn is not None else effective_build(ver, text=text))
    text = BUILDS.read_text(encoding="utf-8") if BUILDS.exists() else HEADER
    if any(m.group(1) == cdi.name for m in re.finditer(r"^\|[^|]*\|[^|]*\|[^|]*\| ([^|]*?) \|", text, re.M)):
        sys.exit("%s is already recorded: refusing a second row" % cdi.name)
    if str(commit).endswith("-dirty"):
        print("%s was built from a dirty tree (%s): no row in docs/BUILDS.md" % (cdi.name, commit))
        return None
    if taken(ver, n, commit, text):   # #411: the committed number of other code; the row would lie (a clone's own image, or HALO_BUILD not set for a new image)
        line = "build %s of %s is already recorded for another commit: no row (dc-halo-lead sets src/version.h HALO_BUILD before a numbered image)" % (n, ver)
        if strict:
            print(line, file=sys.stderr)
            sys.exit(3)
        print(line)
        return None   # as a function: not an error (the tests and a clone's own image); the command line is strict
    if not text.endswith("\n"):
        text += "\n"
    text += "| %s | %d | %s | %s | %s | %s |\n" % (ver, n, commit, cdi.name, digest.hexdigest(), today or datetime.date.today().isoformat())
    BUILDS.write_text(text, encoding="utf-8", newline="\n")
    return n


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd", choices=("next", "check", "record", "name", "mpversion"))
    ap.add_argument("cdi", nargs="?")
    ap.add_argument("--hash")
    ap.add_argument("--content", choices=tuple(CONTENT_SUFFIX), default="campaign")
    ap.add_argument("--tester", action="store_true", help="name: an MP-carrying image for testers, no -PARITYTEST (Lead, on her word)")
    a = ap.parse_args()
    if a.tester and a.cmd != "name":
        sys.exit("--tester only goes with name")
    if a.cmd == "next":
        print(effective_build())
    elif a.cmd == "check":
        head = subprocess.run(["git", "-C", str(ROOT), "rev-parse", "--short=7", "HEAD"], capture_output=True, text=True).stdout.strip()
        cb = committed_build()
        eb = effective_build()
        if eb != cb:
            print("src/version.h HALO_BUILD %d is taken; this image uses %d (latest recorded + 1)" % (cb, eb))
        print("build %d of %s for %s" % (eb, version(), head or "nogit"))
    elif a.cmd == "name":
        print(image_name(content=a.content, tester=a.tester))
    elif a.cmd == "mpversion":
        print(mp_version())
    else:
        if not a.cdi:
            sys.exit("record needs the image path")
        n = record(a.cdi, a.hash, strict=True)
        if n is not None:
            print(n)
