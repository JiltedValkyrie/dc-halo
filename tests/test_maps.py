"""M7: every campaign map (docs/archive/campaign/MAPS.md). The runtime map table, map.bin, the Alpha package, build_map staging."""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
B = ROOT / "assets_build"
sys.path.insert(0, str(ROOT / "tools/assets"))
import build_map as bm  # noqa: E402


class MapTableTests(unittest.TestCase):
    def test_map_c(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "map_test.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/map_test.c"),
                            str(ROOT / "src/map.c"), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe), str(B)], capture_output=True, text=True, check=True).stdout
        self.assertIn("map_test: ok", out)

    def test_runtime_table_matches_the_build(self):
        """src/map.c's BSP names are each built map's scenario structure bsps (bsp/<name>.dcb). The F-BSP-CHUNKS halves (cut_bsp_chunks.SPLITS: a30_a_out,
        a30_a_cave, cut from a30_a by the bsp-chunks step) are the one other kind of .dcb in a built map's bsp/: no table row (no BSP index; level.c's
        bsp_chunk_def loads them by name), and every one of them must be present, no other stray .dcb may be."""
        import re
        import cut_bsp_chunks as cut
        whole = (ROOT / "src/map.c").read_text(encoding="utf-8")
        source = whole[whole.index("static const map_info_t maps[MAP_COUNT]"):whole.index("};", whole.index("static const map_info_t maps[MAP_COUNT]"))]   # the campaign table (the MP ELF's match rows follow it)
        rows = re.findall(r'\{ "(\w+)", "[^"]+", (\d), (\d), (\d+),(?:\s*/\*.*?\*/)?\s*\{([^}]*)\} \}', source)
        self.assertEqual([r[0] for r in rows], list(bm.MAPS))
        for name, disc, alpha, count, bsps in rows:
            names = re.findall(r'"(\w+)"', bsps)
            self.assertEqual((int(disc), int(alpha), int(count)), (bm.MAPS[name], int(name not in bm.CAMPAIGN), len(names)), name)
            if bm.built(name):   # a map being converted has only some of its BSPs yet
                halves = set(cut.SPLITS[name]["chunks"]) if name in cut.SPLITS else set()
                stems = {p.stem for p in (B / name / "bsp").glob("*.dcb")}
                self.assertEqual(sorted(names), sorted(stems - halves), name)   # the table: the scenario BSPs, no halves
                self.assertEqual(sorted(stems - set(names)), sorted(halves), name)   # the only other .dcb: this map's chunk halves, all of them

    def test_match_rows_match_the_mp_set(self):
        """src/map.c's MP rows (MP ELF only) are tools/assets/mp_maps.py's set: each CE map in its own folder, each hosted Halo 2 map in its host's."""
        import re
        sys.path.insert(0, str(ROOT / "tools/assets"))
        import mp_maps
        whole = (ROOT / "src/map.c").read_text(encoding="utf-8")
        block = whole[whole.index("static const map_mp_t mp_maps[MAP_MP_COUNT]"):]
        block = " ".join(block[:block.index("};")].split())   # a row may wrap over lines
        rows = re.findall(r'\{ \{ "(\w+)", "[^"]+", (\d), 0, 1, \{ "(\w+)" \} \}, "(\w+)", "(\w+\.bin)", "(\w+\.bin)", (NULL|"\w+\.bin"), (NULL|"\w+") \}', block)
        want = [(m, str(d), m, m, "mpgame.bin", "mpnav.bin", "NULL", "NULL") for m, d in mp_maps.MP_MAPS.items()]
        want += [(h2, str(mp_maps.MP_MAPS[host]), h2, host, f"mpgame_{h2}.bin", f"mpnav_{h2}.bin", f'"vehicles_{h2}.bin"' if h2 in mp_maps.MP_H2_VEHICLES else "NULL", f'"{h2}"' if h2 in mp_maps.MP_VEHICLE_ARENAS else "NULL") for h2, host in mp_maps.MP_H2_ALL.items()]   # every row, the Map Pack ones too (#589: fixed rows, on the disc or not); the last field: the arena of a map with imported vehicle types
        self.assertEqual(rows, want)
        self.assertIn(f"#define MAP_MP_COUNT {len(want)}", (ROOT / "src/map_mp.h").read_text(encoding="utf-8"))
        self.assertFalse(set(mp_maps.MP_MAPS) & set(bm.MAPS))   # never in the campaign build list


class StagingTests(unittest.TestCase):
    def test_strip_sbsp_keeps_every_other_blob(self):
        rows = [(3, b"rncs"[::-1][::-1], b"scnr-blob"), (5, b"psbs", b"sbsp-big-blob" * 10), (9, b"paew", b"weap")]
        head = 8 + 16 * len(rows)
        table, body = b"", b""
        for index, cls, blob in rows:
            table += struct.pack("<I4sII", index, cls, head + len(body), len(blob))
            body += blob + b"\0" * (-len(blob) % 4)
        data = b"DCTG" + struct.pack("<I", len(rows)) + table + body
        out = bm.strip_sbsp(data)
        count = struct.unpack_from("<I", out, 4)[0]
        kept = {}
        for i in range(count):
            index, cls, offset, size = struct.unpack_from("<I4sII", out, 8 + 16 * i)
            self.assertEqual(offset % 4, 0)
            kept[index] = out[offset:offset + size]
        self.assertEqual(kept, {3: b"scnr-blob", 9: b"weap"})
        with self.assertRaises(ValueError):
            bm.strip_sbsp(b"XXXX" + data[4:])

    def test_steps_are_per_map_and_alpha_only(self):
        from unittest import mock
        with mock.patch.object(bm, "CAMPAIGN", bm.CAMPAIGN - {"d40"}), mock.patch.object(bm, "DIALOGUE_MAPS", bm.DIALOGUE_MAPS - {"d40"}):   # every map is compiled and has dialogue: d40 stands in for an Alpha map
            table = bm.steps("d40")
        self.assertTrue(all("--map" in c and c[c.index("--map") + 1] == "d40" for k, c in table.items() if k != "discography-arena"))   # d40 hosts FIREFIGHT: that step takes --audio
        self.assertIn("--skip-not-automatic", table["placements"])
        self.assertEqual(table["audio"][-2:], ["--categories", "sfx"])
        self.assertIn("--alpha", table["campaign-runtime"])
        with self.assertRaises(SystemExit):
            bm.build("a10")

    def test_pc_only_files_never_reach_the_disc(self):
        """The disc carries runtime files only: no json reports, previews or PC map editor files (the editor is PC only)."""
        for name in ("placements.json", "x/preview.png", "index.json", "notes.md"):
            self.assertFalse(bm.disc_file(Path(name)), name)
        self.assertFalse(bm.disc_file(ROOT / "assets_editable/dce-map-editor/project.bin"))
        self.assertTrue(bm.disc_file(Path("a10/models.pak")))
        with tempfile.TemporaryDirectory() as tmp, self.assertRaises(ValueError):
            bm.copy(Path(tmp) / "x.json", Path(tmp) / "disc/x.json")
        disc = B / "disc"
        if disc.is_dir():
            bad = [p for p in disc.rglob("*") if p.is_file() and not bm.disc_file(p)]
            self.assertEqual(bad, [], "PC-only files on the staged disc")

    def test_staging_writes_only_its_map(self):
        if not bm.built("a30"):
            self.skipTest("a30 not built")
        with tempfile.TemporaryDirectory() as tmp:
            disc = Path(tmp)
            (disc / "a10").mkdir()
            (disc / "a10" / "keep.bin").write_bytes(b"x")
            size = bm.stage_map("a30", disc)
            self.assertTrue((disc / "a10" / "keep.bin").exists())    # another map is never touched
            files = {str(p.relative_to(disc / "a30")).replace("\\", "/") for p in (disc / "a30").rglob("*") if p.is_file()}
            self.assertTrue({"map.bin", "tags.pak", "models.pak", "bsp/a30_a.dcb", "campaign/a30.dccp"} <= files)
            self.assertFalse(any(f.endswith(".json") for f in files))
            tags = (disc / "a30" / "tags.pak").read_bytes()
            classes = {struct.unpack_from("<I4sII", tags, 8 + 16 * i)[1][::-1] for i in range(struct.unpack_from("<I", tags, 4)[0])}
            self.assertNotIn(b"sbsp", classes)
            self.assertGreater(size, 1 << 20)


@unittest.skipUnless((B / "c10/campaign/inventory.json").exists() and (B / "c10/tags.pak").exists(), "c10 not built")
class AlphaPackageTests(unittest.TestCase):
    def test_alpha_package(self):
        """The Alpha package (`convert_campaign.py --alpha`, no map uses it since the disc 2 bring-up made all ten maps compiled campaigns), built from c10's sources in a
        scratch folder (hard links, the real c10.dccp is never touched): a scriptless package of volumes, switches, doors and one start point per BSP."""
        import convert_campaign as cc
        import os
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "c10"
            for rel in ["tags.pak", "tagindex.bin", "campaign/inventory.json"] + [str(p.relative_to(B / "c10")) for p in (B / "c10/bsp").glob("*.dcb")]:
                (root / rel).parent.mkdir(parents=True, exist_ok=True)
                try: os.link(B / "c10" / rel, root / rel)
                except OSError: shutil.copyfile(B / "c10" / rel, root / rel)
            target, _ = cc.alpha_package(root, "c10")
            p = cc.read_package(target)
        self.assertEqual((p["version"], p["flags"], len(p["spawns"]), len(p["tracks"]), len(p["globals"])), (cc.VERSION, 0, 0, 1, 128))
        names = [r[0].split(b"\0")[0] for r in p["points"]]
        self.assertTrue(names and all(n.startswith(b"__start_") for n in names), names)    # a start point per BSP that has one
        self.assertEqual(p["instructions"][0][0], cc.OPS["end"])

    @unittest.skipUnless((B / "a30/campaign/a30.dccp").exists(), "a30 not built")
    def test_a30_is_a_compiled_campaign(self):
        """P-A4: the staged a30 package is the full compile (scripts, 250 units and the named gunner, checkpoints), not the Alpha one; rebuild with
        `build_map.py --map a30 --only campaign,campaign-runtime` when this fails after a compiler change."""
        import campaign_maps
        import convert_campaign as cc
        p = cc.read_package(B / "a30/campaign/a30.dccp")
        self.assertEqual((p["version"], p["flags"], len(p["spawns"]), len(p["tracks"])), (cc.VERSION, 0, 230, 142))   # 142 tracks: 105 (+ save_cave_bridge, the cave bridge cutscene is baked, 5fb9c0e) + 37 conversation tracks (F-CONV-TRACKS)
        self.assertEqual(sum(1 for t in p["tracks"] if t[2] & cc.TRACK_DORMANT), 123)   # 86 (+ save_cave_bridge, woken by the baked bridge scene, 5fb9c0e) + 37 conversation tracks, woken by their encounters (F-CONV-TRACKS)
        self.assertEqual(len(p["switches"]), 2)                       # the scenario's bsp switch trigger volumes
        names = [r[0].split(b"\0")[0] for r in p["points"]]
        self.assertEqual([n for n in names if n.startswith(b"__start_")], [b"__start_0", b"__start_1"])
        self.assertTrue(campaign_maps.load("a30").PLAYABLE)
        for extra in ("objects.bin", "ai.bin", "cameras.bin", "runtime_audit.json"):
            self.assertTrue((B / "a30/campaign" / extra).exists(), extra)
        import cutscene_profiles as cp
        pin = cp.map_pin("a30", B / "a30")   # as convert_campaign.main: the map's own editor pin reaches the package through its spawn rows (F-MAP-PIN-BAKE)
        profile = {"id": pin.get("id"), "name": pin.get("name"), "spawns": pin.get("spawns", [])} if pin and pin.get("spawns") else None
        report = {}
        cc.package(B / "a30", profile, campaign_maps.load("a30"), dry_run=True, report=report)
        self.assertEqual((B / "a30/campaign/a30.dccp").read_bytes(), report["files"]["a30.dccp"], "a30.dccp is stale: rebuild it")

    def test_a10_package_keeps_its_gates(self):
        import convert_campaign as cc
        path = B / "a10/campaign/a10.dccp"
        if not path.exists():
            self.skipTest("a10 not built")
        p = cc.read_package(path)
        self.assertEqual((p["version"], p["flags"]), (cc.VERSION, cc.FLAG_A10_STAGES))


@unittest.skipUnless((B / "a30/map.bin").exists(), "a30 map.bin not built")
class MapInfoTests(unittest.TestCase):
    def test_map_bin(self):
        import export_map_info as mi
        for name, alpha in (("a10", 0), ("a30", 0), ("a50", 0)):   # a30 (P-A4) and a50 (J1) are compiled campaigns: bit 0 clear
            path = B / name / "map.bin"
            if not path.exists():
                continue
            v = struct.unpack_from(mi.FORMAT, path.read_bytes())
            self.assertEqual((v[0], v[1], v[2], len(path.read_bytes())), (b"DCMI", 3, alpha, mi.SIZE), name)
        data = (B / "a30/map.bin").read_bytes()
        v = struct.unpack_from(mi.FORMAT, data)
        self.assertGreaterEqual(v[-1], 90.0)                              # every map but a10: the far clip is its skies' fog distance
        skies = struct.unpack_from("<I", data, 64)[0]
        models = [struct.unpack_from(mi.SKY, data, 68 + 20 * i)[0] for i in range(skies)]
        self.assertTrue(skies >= 2 and all(m != 0xFFFFFFFF for m in models[1:]))   # a30 skydusk0 / skydusk1
        self.assertEqual((v[4], v[5], v[7], v[8]), (60, 120, 12, 64))   # AR 60/120, pistol 12/64 (players.c:1497)
        self.assertNotIn(0xFFFFFFFF, v[14:19])                            # every hud warning sound resolved on a30


class StagedPackageTests(unittest.TestCase):
    def test_staged_packages_match_runtime_version(self):
        """A staged .dccp of another CAMPAIGN_VERSION makes the map fail with "Campaign header invalid" on the console."""
        import re
        version = int(re.search(r"#define CAMPAIGN_VERSION (\d+)u", (ROOT / "src/campaign.h").read_text(encoding="utf-8")).group(1))
        disc = B / "disc"
        packages = sorted(disc.glob("*/campaign/*.dccp")) if disc.is_dir() else []
        if not packages:
            self.skipTest("no staged disc")
        for path in packages:
            with self.subTest(map=path.stem):
                self.assertEqual(struct.unpack_from("<4sI", path.read_bytes())[1], version, f"{path} is stale: restage (build_map.py --stage)")


if __name__ == "__main__":
    unittest.main()
