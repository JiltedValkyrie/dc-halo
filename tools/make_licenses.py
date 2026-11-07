#!/usr/bin/env python3
"""LICENSES.TXT and, on a crossplay disc, SOURCE.TXT, from third_party/licenses/manifest.json. Standard library only.

  make_licenses.py <disc dir> [--crossplay 0|1] [--commit HASH]   write them into a staged disc
  make_licenses.py --notices                                      rewrite THIRD_PARTY_NOTICES.md at the repository root

The disc's kind comes from what is staged: any <map>/mpgame.bin makes it a multiplayer disc. tools/verify_build_inputs.py refuses a disc whose file
is missing or differs from what this makes. Files on the disc only: no ELF byte changes.
"""
import argparse
import json
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT / "third_party" / "licenses" / "manifest.json"
NOTICES = ROOT / "THIRD_PARTY_NOTICES.md"


def manifest(root=ROOT):
    return json.loads((Path(root) / "third_party/licenses/manifest.json").read_text(encoding="utf-8"))


def disc_kind(disc, crossplay=False):
    if crossplay:
        return "crossplay"
    return "mp" if any(Path(disc).glob("*/mpgame.bin")) else "campaign"


def licenses_text(kind, root=ROOT):
    """Same bytes for the same manifest and texts, whatever the commit, so a disc's other files need not change."""
    rows = [e for e in manifest(root)["entries"] if kind in e["images"]]
    out = ["Halo: DCE: third-party notices", "",
           "Game code: MIT, except as listed below. These notices cover code and fonts only: game data comes from your own discs.", "",
           "Contents:"]
    out += [f"  {e['name']}: {e['licence']}. {e['use']}." for e in rows]
    if kind == "crossplay":
        out += ["", "This crossplay image as a whole is offered under AGPL-3.0-or-later. Its source is named in SOURCE.TXT on this disc."]
    for e in rows:
        text = (Path(root) / e["text"]).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n").strip()
        out += ["", "=" * 72, f"{e['name']} ({e['licence']})", "=" * 72, "", text]
    return ("\n".join(out) + "\n").replace("\n", "\r\n").encode("utf-8")


def source_text(commit, root=ROOT):
    m = manifest(root)
    out = ["Halo: DCE crossplay image: corresponding source", "",
           "This image is covered by AGPL-3.0-or-later and GPL-3.0-or-later. Its complete source is available at no charge:", "",
           f"  This game: {m['repository']} commit {commit}"]
    out += [f"  {name}: {pin['url']} commit {pin['commit']}" for name, pin in m["pins"].items()]
    out += ["", "Build steps: docs/MULTIPLAYER_BUILD.md in that commit, with MP_OPENCE=1 MP_CHUPATHINGY=1. Game data is not part of the source: it comes from your own discs."]
    return ("\n".join(out) + "\n").replace("\n", "\r\n").encode("utf-8")


def repo_commit(root=ROOT):
    run = subprocess.run(["git", "-C", str(root), "rev-parse", "HEAD"], capture_output=True, text=True)
    return run.stdout.strip() if run.returncode == 0 else None


def write(disc, crossplay=False, commit=None, root=ROOT):
    disc = Path(disc)
    (disc / "LICENSES.TXT").write_bytes(licenses_text(disc_kind(disc, crossplay), root))
    source = disc / "SOURCE.TXT"
    if crossplay:
        commit = commit or repo_commit(root)
        if not commit:
            raise SystemExit("make_licenses: a crossplay disc needs a commit: pass --commit")
        source.write_bytes(source_text(commit, root))
    elif source.exists():
        source.unlink()


def problems(disc, crossplay=False, root=ROOT):
    """For verify_build_inputs. Each line names the fix."""
    disc = Path(disc)
    fix = f"python tools/make_licenses.py {disc} --crossplay {int(crossplay)}"
    found = []
    path = disc / "LICENSES.TXT"
    if not path.is_file():
        found.append(f"{path} is missing. Fix: {fix}")
    elif path.read_bytes() != licenses_text(disc_kind(disc, crossplay), root):
        found.append(f"{path} is stale or for another image kind. Fix: {fix}")
    source = disc / "SOURCE.TXT"
    if crossplay and not source.is_file():
        found.append(f"{source} is missing: a crossplay disc must name its source. Fix: {fix}")
    if crossplay and source.is_file():
        text = source.read_text(encoding="utf-8", errors="replace")
        for name, pin in manifest(root)["pins"].items():
            if pin["commit"] not in text:
                found.append(f"{source} lacks the {name} pin. Fix: {fix}")
    if not crossplay and source.exists():
        found.append(f"{source} is on a disc that is not crossplay. Fix: {fix}")
    return found


def notices_text(root=ROOT):
    m = manifest(root)
    out = ["# Third-party notices", "",
           "Our code is MIT (`LICENSE`). Written by `tools/make_licenses.py --notices` from `third_party/licenses/manifest.json`; each disc carries the texts in `LICENSES.TXT`.", "",
           "| Component | Used for | Licence | Text | Images |", "|---|---|---|---|---|"]
    for e in m["entries"]:
        out.append(f"| {e['name']} | {e['use']} | {e['licence']} | `{e['text']}` | {', '.join(e['images'])} |")
    out += ["", "Crossplay images (`MP_CHUPATHINGY=1`) are AGPL-3.0-or-later as a whole and carry `SOURCE.TXT`. Default images link none of that code.", "",
            "The browser tool's core is GPL: see `tools/browser-test/core-patches/NOTICE.md`."]
    return "\n".join(out) + "\n"


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("disc", nargs="?", type=Path)
    p.add_argument("--crossplay", choices=("0", "1"), default="0")
    p.add_argument("--commit")
    p.add_argument("--notices", action="store_true")
    a = p.parse_args(argv)
    if a.notices:
        NOTICES.write_text(notices_text(), encoding="utf-8", newline="\n")
        return 0
    if not a.disc:
        p.error("disc dir required")
    write(a.disc, a.crossplay == "1", a.commit)
    return 0


if __name__ == "__main__":
    sys.exit(main())
