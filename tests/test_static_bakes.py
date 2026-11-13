"""Locked static bakes (#310, docs/archive/build/STATIC_BAKES_PLAN.md, tools/assets/static_bakes.py): the approved chunk visibility of the existing maps is reused, never rebaked.
No ray here: the producer is a spy, the geometry a few synthetic chunks."""
import hashlib
import json
import re
import shutil
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))
import static_bakes as sb   # noqa: E402
import build_map as bm   # noqa: E402
import verify_build_inputs as vbi   # noqa: E402

LOCKED_BYTES = 1_145_356   # the six sidecars adopted 2026-11-12


def dcb(chunks, opaque=(), shift=0.0, uv=0.0):
    """A tiny DCBS file: one cluster (sky), one material per chunk (opacity field 0 = opaque), chunk i a triangle strip of 4 vertices at x = i."""
    nm = nch = len(chunks)
    verts, idx, rows = [], [], []
    for i, _ in enumerate(chunks):
        fv, fi = len(verts), len(idx)
        for k in range(4):
            verts.append((i + (k & 1) + shift, (k >> 1), 0.0, uv, uv, 0.0, 0.0, 0.0))
        idx += [4, 0, 1, 2, 3]
        rows.append(struct.pack("<HHIIII6f4x", 0, i, fi, 5, fv, 4, i, 0, 0, i + 1, 1, 0))   # 48-byte chunk rows
    mats = b"".join(struct.pack("<IhHIHH", 0, 0, 0, 0, 0 if i in opaque else 1, 0) for i in range(nm))
    cl = struct.pack("<IIIIhhhh8x", 0, 0, 0, 0, 0, 0, 0, 0)   # 32-byte cluster row, sky 0 = outdoor
    body = [mats, cl, b"".join(rows), b"".join(struct.pack("<8f", *v) for v in verts), struct.pack(f"<{len(idx)}H", *idx)]
    offs, at = [], 128
    for part in body:
        offs.append(at)
        at += len(part)
    head = b"DCBS" + b"\0" * 4 + struct.pack("<7I", nm, 1, nch, len(verts), len(idx), 0, 0) + b"\0" * 28 + struct.pack("<7I", *offs, 0, 0)
    return head.ljust(128, b"\0") + b"".join(body)


class Key(unittest.TestCase):
    def test_recipe_r1_is_the_exporter_today(self):
        # an exporter constant that moves is a named decision (a new recipe + developer refresh), never a silent rebake of every locked map
        self.assertEqual(sb.RECIPES[sb.CURRENT_RECIPE], sb.exporter_recipe())

    def test_key_reads_only_what_the_exporter_reads(self):
        base = sb.visibility_key(dcb([0, 1, 2], opaque={0, 1}))
        self.assertEqual(base, sb.visibility_key(dcb([0, 1, 2], opaque={0, 1}, uv=0.5)))   # uv / colour bytes: not inputs
        self.assertNotEqual(base, sb.visibility_key(dcb([0, 1, 2], opaque={0, 1}, shift=0.01)))   # positions
        self.assertNotEqual(base, sb.visibility_key(dcb([0, 1, 2], opaque={0})))   # opacity
        self.assertNotEqual(base, sb.visibility_key(dcb([0, 1, 2, 3], opaque={0, 1})))   # chunk count / order
        r2 = dict(sb.RECIPES, r2=dict(sb.RECIPES["r1"], cell=4.0))
        old = sb.RECIPES
        try:
            sb.RECIPES = r2
            self.assertNotEqual(base, sb.visibility_key(dcb([0, 1, 2], opaque={0, 1}), "r2"))   # the pinned recipe
        finally:
            sb.RECIPES = old

    def test_key_matches_the_exporter_triangles(self):
        import numpy as np
        import export_chunk_vis as ev
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "x.dcb"
            p.write_bytes(dcb([0, 1], opaque={0}))
            b = ev.load_bsp(p)
        self.assertEqual([2, 2], [len(t) for t in b["tris"]])
        self.assertEqual([True, False], b["opaque"])
        self.assertTrue(np.array_equal(b["tris"][0][0], [[0, 0, 0], [1, 0, 0], [0, 1, 0]]))

    def test_standard_library_only(self):
        """verify_build_inputs.py imports it, and make disc may run that under the MSYS2 python (no numpy)."""
        src = (ROOT / "tools/assets/static_bakes.py").read_text(encoding="utf-8")
        top = {line.split()[1].split(".")[0] for line in src.splitlines() if line.startswith(("import ", "from "))}
        self.assertLessEqual(top, {"argparse", "hashlib", "json", "os", "struct", "sys", "pathlib"})

    def test_unreadable_dcb_is_a_value_error(self):
        with self.assertRaises(ValueError):
            sb.visibility_key(b"DCBS" + b"\0" * 20)


class Manifest(unittest.TestCase):
    def setUp(self):
        self.m = sb.load_manifest()

    def test_the_six_tables_are_in_the_store_byte_for_byte(self):
        tables = {n: r for n, r in self.m["bsps"].items() if r["status"] != "intentional-none"}
        self.assertEqual(set(tables), {"a50_exterior", "d20_exterior", "d40g", "a30_b", "b40_b", "c40_c"})
        total = 0
        for name, r in tables.items():
            data = (sb.ARTIFACTS / r["artifact"]).read_bytes()
            self.assertEqual(r["vis_sha256"], hashlib.sha256(data).hexdigest(), name)
            self.assertEqual(r["vis_bytes"], len(data), name)
            self.assertEqual(r["chunks"], struct.unpack_from("<I", data, 8)[0], name)
            self.assertEqual(b"DCVS", data[:4])
            self.assertEqual("", sb.table_problem(data, r["chunks"]), name)   # the check a developer refresh puts every candidate through
            total += len(data)
        self.assertEqual(LOCKED_BYTES, total)
        self.assertEqual(sorted(p.name for p in sb.ARTIFACTS.iterdir()), sorted(r["artifact"] for r in tables.values()))

    def test_runtime_eligibility_is_level_c(self):
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        ok = set(re.findall(r'"(\w+)"', re.search(r"chunk_vis_validated\(const char \*name\) \{\s*static const char \*const ok\[\] = \{([^}]*)\}", level).group(1)))
        on = {n for n, r in self.m["bsps"].items() if r.get("runtime_enabled")}
        self.assertEqual(ok, on)
        self.assertEqual("rejected", self.m["bsps"]["c40_c"]["status"])   # culled visible geometry: stays off, staged as before
        self.assertEqual(self.m["outdoor_bsps"], list(__import__("export_chunk_vis").OUTDOOR_BSPS))   # exact: refresh refuses on any difference

    def test_a10_and_every_other_bsp_is_recorded_none(self):
        a10 = {n: r for n, r in self.m["bsps"].items() if r["map"] == "a10"}
        self.assertEqual(9, len(a10))
        self.assertTrue(all(r["status"] == "intentional-none" for r in a10.values()))
        for name, r in self.m["bsps"].items():
            self.assertEqual(name in self.m["outdoor_bsps"], r["status"] != "intentional-none", name)

    def test_no_local_path_in_the_lock(self):
        text = sb.MANIFEST.read_text(encoding="utf-8")
        self.assertNotRegex(text, r"[A-Za-z]:[\\/]|/Users/|/home/")


class Resolve(unittest.TestCase):
    """A synthetic map 'zz' with an outdoor BSP 'zz_out' (locked) and a room 'zz_room' (intentional-none), in a temporary assets_build and store."""

    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.built, self.store = self.tmp / "assets_build", self.tmp / "store"
        self.bsp = self.built / "zz" / "bsp"
        self.bsp.mkdir(parents=True)
        (self.store / "chunkvis").mkdir(parents=True)
        self.geom = dcb([0, 1, 2], opaque={0, 1})
        self.vis = sb.empty_table(3)[:32] + struct.pack("<I", 1) + b"\0" * 4 + b"approved table bytes"
        (self.bsp / "bsp_index.json").write_text(json.dumps(["zz_out", "zz_room"]))
        (self.bsp / "zz_out.dcb").write_bytes(self.geom)
        (self.bsp / "zz_room.dcb").write_bytes(dcb([0]))
        (self.store / "chunkvis" / "zz_out.vis").write_bytes(self.vis)
        self.manifest = {"format": "dce-static-bakes/chunkvis", "version": 1, "outdoor_bsps": ["zz_out", "zz_new"], "bsps": {
            "zz_out": {"map": "zz", "status": "artifact", "artifact": "zz_out.vis", "vis_sha256": hashlib.sha256(self.vis).hexdigest(), "vis_bytes": len(self.vis),
                       "chunks": 3, "recipe": "r1", "key": sb.visibility_key(self.geom), "dcb_sha256": hashlib.sha256(self.geom).hexdigest()},
            "zz_room": {"map": "zz", "status": "intentional-none", "reason": "room"}}}
        (self.store / "chunkvis.json").write_text(json.dumps(self.manifest))
        self.saved = (sb.MANIFEST, sb.ARTIFACTS, bm.B)
        sb.MANIFEST, sb.ARTIFACTS, bm.B = self.store / "chunkvis.json", self.store / "chunkvis", self.built

    def tearDown(self):
        sb.MANIFEST, sb.ARTIFACTS, bm.B = self.saved
        shutil.rmtree(self.tmp)

    def actions(self):
        return {n: a for n, a, _ in sb.resolve("zz", self.built)}

    def test_missing_table_is_restored_without_rays(self):
        self.assertEqual({"zz_out": "restore", "zz_room": "none"}, self.actions())
        self.assertEqual([], sb.lock_step("zz", self.built, log=lambda *a, **k: None))
        self.assertEqual(self.vis, (self.bsp / "zz_out.vis").read_bytes())
        self.assertEqual({"zz_out": "reuse", "zz_room": "none"}, self.actions())   # second build: reuse

    def test_other_local_bytes_are_replaced_store_never_written(self):
        (self.bsp / "zz_out.vis").write_bytes(b"stale")
        before = (self.store / "chunkvis" / "zz_out.vis").stat().st_mtime_ns
        sb.lock_step("zz", self.built, log=lambda *a, **k: None)
        self.assertEqual(self.vis, (self.bsp / "zz_out.vis").read_bytes())
        self.assertEqual(before, (self.store / "chunkvis" / "zz_out.vis").stat().st_mtime_ns)

    def test_reconverted_bsp_with_same_visibility_inputs_keeps_the_table(self):
        (self.bsp / "zz_out.dcb").write_bytes(dcb([0, 1, 2], opaque={0, 1}, uv=0.25))   # a texture / uv edit: other .dcb bytes, same key
        self.assertEqual("restore", self.actions()["zz_out"])

    def test_moved_geometry_stops_before_any_bake(self):
        (self.bsp / "zz_out.dcb").write_bytes(dcb([0, 1, 2], opaque={0, 1}, shift=0.5))
        self.assertEqual("mismatch", self.actions()["zz_out"])
        (self.bsp / "zz_out.vis").write_bytes(self.vis)
        with self.assertRaises(SystemExit) as e:
            sb.lock_step("zz", self.built)
        self.assertIn("zz/zz_out: visibility inputs changed", str(e.exception))
        self.assertEqual(self.vis, (self.bsp / "zz_out.vis").read_bytes())   # nothing written on a mismatch

    def test_damaged_store_stops(self):
        (self.store / "chunkvis" / "zz_out.vis").write_bytes(b"corrupt")
        self.assertEqual("damaged", self.actions()["zz_out"])
        (self.store / "chunkvis" / "zz_out.vis").unlink()
        self.assertEqual("damaged", self.actions()["zz_out"])

    def test_stray_table_of_a_none_bsp_is_cleared(self):
        (self.bsp / "zz_room.vis").write_bytes(self.vis)
        self.assertEqual("clear", self.actions()["zz_room"])
        sb.lock_step("zz", self.built, log=lambda *a, **k: None)
        self.assertEqual(sb.empty_table(1), (self.bsp / "zz_room.vis").read_bytes())

    def test_new_outdoor_bsp_bakes_once(self):
        idx = ["zz_out", "zz_room", "zz_new"]
        (self.bsp / "bsp_index.json").write_text(json.dumps(idx))
        self.assertEqual("bake", self.actions()["zz_new"])
        self.assertEqual(["zz_new"], sb.lock_step("zz", self.built))
        self.assertEqual(self.vis, (self.bsp / "zz_out.vis").read_bytes())   # the locked neighbour was restored all the same

    def spy_build(self, only=None):
        calls = []
        old = (bm.run, bm.run_exclusive, bm.steps, bm.record_bake, bm.check_cs_patch)
        bm.run = lambda cmd, env=None: calls.append(("run", cmd))
        bm.run_exclusive = lambda cmd: calls.append(("vis", cmd))
        bm.steps = lambda name: {"bsp": ["bsp"], "chunk-vis": ["chunk-vis"]}
        bm.record_bake = lambda *a: None
        bm.check_cs_patch = lambda name: ()
        try:
            bm.build("zz", only)
        finally:
            bm.run, bm.run_exclusive, bm.steps, bm.record_bake, bm.check_cs_patch = old
        return calls

    def test_build_never_runs_the_producer_for_a_locked_map(self):
        self.assertEqual([("run", ["bsp"])], self.spy_build())
        self.assertEqual([], self.spy_build(["chunk-vis"]))   # --only chunk-vis does not defeat the lock
        self.assertEqual(self.vis, (self.bsp / "zz_out.vis").read_bytes())

    def test_build_runs_the_producer_for_a_new_map(self):
        (self.bsp / "bsp_index.json").write_text(json.dumps(["zz_out", "zz_new"]))
        (self.bsp / "zz_new.dcb").write_bytes(dcb([0, 1]))
        self.assertEqual([("run", ["bsp"]), ("vis", ["chunk-vis", "--bsp", "zz_new"])], self.spy_build())   # the new BSP only, never the locked one

    def table(self, nch, fill=1):
        """A well-formed one-cell DCVS v1 table (what the fake exporter writes)."""
        words = (nch + 31) // 32
        return (sb.TABLE_HEADER.pack(b"DCVS", 1, nch, 3.0, 0.0, 0.0, 1, 1, 1) + struct.pack("<2I", 0, 1) + struct.pack("<2f", 0.4, 4.2)
                + struct.pack(f"<{words}I", *([fill] * words)))

    def refresh(self, bsp, write=None):
        """static_bakes.refresh with a fake exporter that writes `write` (bytes, or None = no table) into --out; -> the exporter calls."""
        import export_chunk_vis as ev
        calls = []
        def run(argv):
            calls.append(argv)
            if write is not None:
                Path(argv[argv.index("--out") + 1], f"{bsp}.vis").write_bytes(write)
        old = ev.OUTDOOR_BSPS
        ev.OUTDOOR_BSPS = getattr(self, "exporter_list", ("zz_out", "zz_new"))   # = the manifest's list unless a test moves it
        try:
            sb.refresh("zz", bsp, self.built, run=run, log=lambda *a, **k: None)
        finally:
            ev.OUTDOOR_BSPS = old
        return calls

    def test_refresh_unchanged_inputs_runs_nothing(self):
        self.assertEqual([], self.refresh("zz_out", self.table(3)))
        self.assertEqual(self.manifest, json.loads((self.store / "chunkvis.json").read_text()))

    def test_refresh_publishes_a_new_map_once_then_builds_reuse(self):
        (self.bsp / "bsp_index.json").write_text(json.dumps(["zz_out", "zz_room", "zz_new"]))
        (self.bsp / "zz_new.dcb").write_bytes(dcb([0, 1], opaque={0}))
        new = self.table(2)
        self.assertEqual([["--map", "zz", "--bsp", "zz_new", "--out", str(self.built / "zz" / "static_bakes_candidate")]], self.refresh("zz_new", new))
        m = json.loads((self.store / "chunkvis.json").read_text())
        rec = m["bsps"]["zz_new"]
        self.assertEqual(2, m["revision"])
        self.assertEqual(("rejected", False), (rec["status"], rec["runtime_enabled"]))   # not in level.c chunk_vis_validated: staged, never enabled here
        self.assertEqual(new, (self.store / "chunkvis" / rec["artifact"]).read_bytes())
        self.assertEqual([], sb.lock_step("zz", self.built, log=lambda *a, **k: None))   # the next build: no exporter
        self.assertEqual(self.manifest["bsps"]["zz_out"], m["bsps"]["zz_out"])   # the existing map's record untouched
        self.assertEqual([], self.refresh("zz_new", new))   # a second refresh: nothing to bake

    def test_refresh_of_moved_geometry_keeps_the_old_table(self):
        moved = dcb([0, 1, 2], opaque={0, 1}, shift=0.5)
        (self.bsp / "zz_out.dcb").write_bytes(moved)
        new = self.table(3, fill=3)
        self.refresh("zz_out", new)
        rec = json.loads((self.store / "chunkvis.json").read_text())["bsps"]["zz_out"]
        self.assertEqual(sb.visibility_key(moved), rec["key"])
        self.assertEqual(self.manifest["bsps"]["zz_out"], rec["history"][-1])   # the record it replaced
        self.assertEqual(self.vis, (self.store / "chunkvis" / "zz_out.vis").read_bytes())   # approved bytes stay archived
        self.assertEqual(new, (self.bsp / "zz_out.vis").read_bytes())
        self.assertEqual("reuse", self.actions()["zz_out"])

    def test_failed_refresh_changes_nothing(self):
        (self.bsp / "zz_out.dcb").write_bytes(dcb([0, 1, 2], opaque={0, 1}, shift=0.5))
        (self.bsp / "zz_out.vis").write_bytes(self.vis)
        for bad, why in ((None, "wrote no table"), (self.table(4), "built for 4 chunks"), (self.table(3)[:-4], "bytes, the header says"),
                         (b"XXXX" + self.table(3)[4:], "not DCVS")):
            with self.assertRaises(SystemExit) as e:
                self.refresh("zz_out", bad)
            self.assertIn(why, str(e.exception))
            self.assertEqual(self.manifest, json.loads((self.store / "chunkvis.json").read_text()))
            self.assertEqual(["zz_out.vis"], sorted(p.name for p in (self.store / "chunkvis").iterdir()))
            self.assertEqual(self.vis, (self.bsp / "zz_out.vis").read_bytes())

    def test_refresh_never_carries_an_exporter_list_change(self):
        (self.bsp / "zz_out.dcb").write_bytes(dcb([0, 1, 2], opaque={0, 1}, shift=0.5))
        self.exporter_list = ("zz_out", "zz_new", "zz_other")
        with self.assertRaises(SystemExit) as e:
            self.refresh("zz_out", self.table(3))
        self.assertIn("differs from chunkvis.json outdoor_bsps", str(e.exception))
        self.assertEqual(self.manifest, json.loads((self.store / "chunkvis.json").read_text()))

    def test_refresh_refuses_a_store_file_with_other_bytes_than_its_name(self):
        (self.bsp / "zz_out.dcb").write_bytes(dcb([0, 1, 2], opaque={0, 1}, shift=0.5))
        new = self.table(3, fill=3)
        squat = self.store / "chunkvis" / f"zz_out.{hashlib.sha256(new).hexdigest()[:12]}.vis"
        squat.write_bytes(b"bad bytes under a good name")
        with self.assertRaises(SystemExit) as e:
            self.refresh("zz_out", new)
        self.assertIn("exists with other bytes", str(e.exception))
        self.assertEqual(b"bad bytes under a good name", squat.read_bytes())   # never overwritten
        self.assertEqual(self.manifest, json.loads((self.store / "chunkvis.json").read_text()))

    def test_refresh_refuses_a_moved_exporter_recipe(self):
        import export_chunk_vis as ev
        old = ev.CELL
        ev.CELL = 2.5
        try:
            with self.assertRaises(SystemExit) as e:
                self.refresh("zz_out", self.table(3))
        finally:
            ev.CELL = old
        self.assertIn("match no recipe", str(e.exception))

    def test_refresh_only_from_the_cli_with_one_map_and_bsp(self):
        with self.assertRaises(SystemExit):
            sb.main(["--refresh", "--maps", "zz,yy", "--bsp", "zz_out"])
        with self.assertRaises(SystemExit):
            sb.main(["--refresh", "--maps", "zz"])

    def test_verifier_compares_staged_tables(self):
        root = self.tmp / "root"
        (root / "tools" / "assets").mkdir(parents=True)
        shutil.copytree(self.store, root / "tools" / "assets" / "static_bakes")
        disc = self.tmp / "disc"
        (disc / "zz" / "bsp").mkdir(parents=True)
        (disc / "zz" / "bsp" / "zz_out.dcb").write_bytes(self.geom)
        (disc / "zz" / "bsp" / "zz_room.dcb").write_bytes(dcb([0]))
        self.assertIn("missing", " ".join(vbi.chunkvis_problems(disc, root)))
        (disc / "zz" / "bsp" / "zz_out.vis").write_bytes(self.vis)
        self.assertEqual([], vbi.chunkvis_problems(disc, root))
        (disc / "zz" / "bsp" / "zz_room.vis").write_bytes(self.vis)   # a table on a none BSP
        self.assertIn("does not approve", " ".join(vbi.chunkvis_problems(disc, root)))
        (disc / "zz" / "bsp" / "zz_room.vis").write_bytes(sb.empty_table(1))
        (disc / "zz" / "bsp" / "zz_out.vis").write_bytes(b"x" * 64)
        self.assertIn("not the locked table", " ".join(vbi.chunkvis_problems(disc, root)))


if __name__ == "__main__":
    unittest.main()
