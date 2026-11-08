#!/usr/bin/env python3
"""Refresh the shipped Recommended Settings from her SAVED map-editor profiles (her ruling 2026-11-08: "my saved file is always to be used as the recommended default
settings for someone who clones the repo and builds from scratch. It ships with the game."; all maps, as saved: nothing is stripped, nothing of the tool's own is added).

Per map the source is her live profile folder (assets_editable/dce-map-editor for a10, .../maps/<id> for the others), READ ONLY: the saved version project.json names as
build_version_id (versions/<id>.json), else working.json. The shipped file (tools/mapeditor/recommended/profiles/<map>.json) is that profile's content with only the envelope
ours: name 'Recommended Settings', a derived uuid5 id (so File > Recommended Settings adds a fresh version instead of reusing her stored one), created_utc of the source.
No local path is written (tests/test_recommended_settings checks), json indent 2 with sorted keys, one trailing newline.

usage: python tools/recommended_refresh.py [--live DIR] [--maps a10,a30,...] [--write]     (default: dry run, prints what would change per map)
"""
import argparse
import json
import sys
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SHIPPED = ROOT / "tools" / "mapeditor" / "recommended" / "profiles"
LIVE = ROOT / "assets_editable" / "dce-map-editor"
MAPS = ("a10", "a30", "a50", "b30", "b40", "c10", "d40")


def load(path):
    return json.loads(Path(path).read_text(encoding="utf-8"))


def source_of(folder: Path):
    """(profile dict, version id, which file) of her saved profile in a live folder, or None."""
    project = folder / "project.json"
    if not project.is_file():
        return None
    build = load(project).get("build_version_id")
    saved = folder / "versions" / f"{build}.json"
    if build and saved.is_file():
        return load(saved), build, f"versions/{build}.json"
    working = folder / "working.json"
    if working.is_file():
        raw = load(working)
        return raw, raw.get("id", ""), "working.json"
    return None


def shipped_profile(raw: dict, map_id: str, version_id: str) -> dict:
    out = {k: v for k, v in raw.items() if k not in ("id", "name", "created_utc")}
    out["id"] = str(uuid.uuid5(uuid.NAMESPACE_URL, f"dce-recommended-{map_id}-{version_id}"))
    out["name"] = "Recommended Settings"
    out["created_utc"] = raw.get("created_utc", "")
    return out


def render(profile: dict) -> str:
    return json.dumps(profile, indent=2, sort_keys=True) + "\n"


def summarize(old: dict, new: dict) -> str:
    def rows(p, key):
        return {json.dumps({k: v for k, v in r.items()}, sort_keys=True) for r in p.get(key, [])}
    parts = []
    for key in ("placements", "actors", "spawns"):
        a, b = rows(old, key), rows(new, key)
        parts.append(f"{key} {len(old.get(key, []))}->{len(new.get(key, []))} (+{len(b - a)} / -{len(a - b)} rows)")
    off = sum(1 for r in new.get("spawns", []) if r.get("disabled"))
    actors_off = sum(1 for r in new.get("placements", []) if r.get("kind") in ("biped", "vehicle") and r.get("disabled"))
    parts.append(f"disabled in new: {off} spawns, {actors_off} biped/vehicle")
    return "; ".join(parts)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--live", type=Path, default=LIVE)
    ap.add_argument("--maps", default=",".join(MAPS))
    ap.add_argument("--write", action="store_true")
    args = ap.parse_args(argv)
    for map_id in args.maps.split(","):
        folder = args.live if map_id == "a10" else args.live / "maps" / map_id
        got = source_of(folder)
        target = SHIPPED / f"{map_id}.json"
        if got is None:
            print(f"{map_id}: no live profile in {folder}: shipped file left as it is")
            continue
        raw, version_id, which = got
        new = shipped_profile(raw, map_id, version_id)
        old = load(target) if target.is_file() else {}
        text = render(new)
        same = target.is_file() and target.read_text(encoding="utf-8") == text
        print(f"{map_id}: source {which} ({raw.get('name', '?')}); {'unchanged' if same else summarize(old, new)}")
        if args.write and not same:
            target.write_text(text, encoding="utf-8", newline="\n")
            print(f"  wrote {target.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
