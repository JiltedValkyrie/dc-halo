"""Read-only audio consistency check of a baked tree: every map's streamed dialogue / music index fits its paks and is what build_dialogue rebuilds from
the manifest, music / cutscene rows are stitched (fixed per-map baseline), no sound has more than 32 permutations, every SFX row sits inside its pak group,
and each Halo 2 hosting map's ambient bank holds its arenas. The release gate (tools/release_build.py gates, docs/BUILD.md "Release path"); Parity's
night check of 2026-11-10 moved into the repo for #316. Mirrors tests/test_a30_audio.py, test_campaign_audio.py, test_h2_ambience.py for EVERY map.

    python tools/audio_consistency.py [tree]     tree = a folder with tools/ and assets_build/ (default: this repo). Exit 1 when any map fails. Writes nothing.
"""
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
# Tags with no "next permutation" links and no run of same-named chunks are never stitched (stitch_music.versions() returns []): a fixed baseline per map,
# identical in the b8 bake and the b11 repair. More = stitch-music did not run after audio.
UNSTITCHED_BASELINE = {"a10": 2, "a50": 1, "b40": 1, "c10": 6, "c20": 2, "c40": 4, "d20": 3, "d40": 1}


def check(root=ROOT, say=print, built=None):
    """Problems found (0 = consistent); one line per map through say. built: the baked folder (default <root>/assets_build)."""
    root = Path(root).resolve()
    sys.path[:0] = [str(root / "tools"), str(root / "tools" / "assets"), str(root / "tools" / "audio")]
    import build_dialogue as bd
    import ambient_bank as ab
    import mp_maps

    built = Path(built) if built else root / "assets_build"
    bad = 0
    if not built.is_dir():
        say(f"audio_consistency: no assets_build in {root}")
        return 1
    for mdir in sorted(p for p in built.iterdir() if p.is_dir() and ((p / "audio").is_dir() or (p / "sfx").is_dir()) and p.name != "audio"):
        m = mdir.name
        audio, sfx = (built / "audio" if m == "a10" else mdir / "audio"), mdir / "sfx"
        notes, fails = [], []
        idx, man = audio / "dialogue_index.bin", audio / "audio_manifest.json"
        if idx.is_file() and man.is_file():
            blob = idx.read_bytes()
            manifest = json.loads(man.read_text(encoding="utf-8"))
            magic, version, rows, _loops, entry, _loop = struct.unpack_from("<4s5I", blob)
            sizes = {n: (audio / f"{n}.bin").stat().st_size if (audio / f"{n}.bin").is_file() else 0 for n in bd.PAKS}
            if magic != b"DCDL" or version not in (1, 2, 3, 4):
                fails.append("dialogue_index.bin header")
            fmt = "<IIIIHBBHHII" if version == 4 else "<IIIIHBBHH"
            for row in struct.iter_unpack(fmt, blob[24:24 + rows * entry]):
                tag, offset, size, pak = row[0], row[1], row[2], row[6] & 0x0f
                if pak >= len(bd.PAKS) or offset + size > sizes[bd.PAKS[pak]]:
                    fails.append(f"streamed sound {tag} reaches {offset + size}, past its pak ({bd.PAKS[pak] if pak < len(bd.PAKS) else pak})")
                    break
            unstitched = sum(1 for e in manifest["entries"] if e["pak"] in ("music", "cutscene") and not e.get("stitched"))
            if unstitched > UNSTITCHED_BASELINE.get(m, 0):
                fails.append(f"{unstitched} music / cutscene rows are not stitched (baseline {UNSTITCHED_BASELINE.get(m, 0)}: stitch-music did not run after audio)")
            elif unstitched:
                notes.append(f"{unstitched} unstitched row(s) (baseline, no stitchable chain)")
            per_tag = {}
            for e in manifest["entries"]:
                if e["pak"] in bd.PAKS:
                    per_tag[e["tag"]] = per_tag.get(e["tag"], 0) + 1
            if per_tag and max(per_tag.values()) > 32:
                fails.append("a sound has more than 32 permutations (build_dialogue bound)")
            try:
                if bd.build_index(manifest, sizes) != blob:
                    fails.append("dialogue_index.bin is not what build_dialogue.build_index makes from the manifest and the paks")
            except Exception as e:  # the same errors the failing tests print
                fails.append(f"build_dialogue.build_index: {e}")
            notes.append(f"dialogue ok ({rows} rows)")
        sidx = sfx / "sfx_index.bin"
        if sidx.is_file():
            data = sidx.read_bytes()
            _magic, _version, groups, rows, _areas, _tags, _preload = struct.unpack_from("<4s6I", data)
            start = 28 + groups * 24
            group_sizes = []
            for i in range(groups):
                name = data[28 + i * 24:52 + i * 24].split(b"\0", 1)[0].decode("ascii")
                p = sfx / f"sfx_{name}.bin"
                group_sizes.append(p.stat().st_size if p.is_file() else 0)
            for tag, offset, size, _, _, _, group, _, _flags in struct.iter_unpack("<IIIIHBBHH", data[start:start + rows * 24]):
                if group >= len(group_sizes) or offset + size > group_sizes[group]:
                    fails.append(f"SFX tag {tag} outside pak group {group}")
                    break
            notes.append(f"sfx ok ({rows} rows)")
        hosted = [a for a, host in mp_maps.MP_H2_HOSTED.items() if host == m]
        bank = sfx / "ambient.bin"
        if hosted and bank.is_file():
            names = {b["name"] for b in ab.read_bank(bank.read_bytes())["bsps"]}
            missing = [a for a in hosted if a not in names]
            if missing:
                fails.append(f"ambient.bin lacks the hosted arenas {missing} (h2-ambience step)")
            else:
                notes.append("h2 arenas ok " + ",".join(hosted))
        for f in fails:
            say(f"FAIL {m}: {f}")
        bad += len(fails)
        say(("ok   " if not fails else "     ") + f"{m}: " + "; ".join(notes))
    say(f"audio_consistency: {'FAILED' if bad else 'all consistent'} ({bad} problem(s))")
    return bad


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    sys.dont_write_bytecode = True
    return 1 if check(Path(argv[0]) if argv else ROOT) else 0


if __name__ == "__main__":
    sys.exit(main())
