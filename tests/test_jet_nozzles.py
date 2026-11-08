"""The plume fix's nozzles on the REAL baked models (her pick 2026-11-08: the pillars; Senior's gate): tests/jet_nozzles_test.c runs src/jet_glow.c
jet_glow_part_nozzles with level.c jet_nozzles_of's glue (geom 0, the fade-source parts, the thruster marker at bind pose through src/anim.c) on every
models.pak entry that has a fade-source shader.

- The Pelican: 8 nozzles (4 hover on A out, 4 jet on B out), one a pod, each no longer than 1.25 x its pod's box and no wider than it; the hover axes point
  down (z < -0.8), the jet axes back (x < -0.95); each nozzle end is the end with the larger cross section AND sits at a thruster marker (the gate).
- Every other model with a fade-source part (the warthog chain gun blur, the a30 / c10 torpedo bridges, the fighterbomber's one part across both engines)
  gets none, so it keeps its textured plume; the dropship has no fade-source part at all.
Skipped without a host gcc or without assets_build/<map>/models.pak (a skipped run proves nothing)."""
import json
import os
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MAPS = ("a10", "a30", "a50", "b30", "b40", "c10", "c40", "d20", "d40")
NO_WINDOW = getattr(subprocess, "CREATE_NO_WINDOW", 0)


def fade_models(map_name):
    """(name, blob, {shader: fade}) for each DCMD v3 model of the map whose texanim records carry a fade source."""
    pak_path, names_path = ROOT / "assets_build" / map_name / "models.pak", ROOT / "assets_build" / map_name / "models.json"
    if not pak_path.exists() or not names_path.exists():
        return None
    pak = pak_path.read_bytes()
    names = {e["tag"]: e["name"] for e in json.loads(names_path.read_text(encoding="utf-8"))}
    out = []
    for i in range(struct.unpack_from("<I", pak, 4)[0]):
        tag, o, size = struct.unpack_from("<III", pak, 8 + 12 * i)
        blob = pak[o:o + size]
        if blob[:4] != b"DCMD" or struct.unpack_from("<H", blob, 18)[0] < 3 or tag not in names:
            continue
        toff = struct.unpack_from("<I", blob, 96)[0]
        fn_count, _, recs = struct.unpack_from("<BBH", blob, toff)
        at = toff + 32 + fn_count * 64
        fade = {}
        for r in range(recs):
            index, _, src = struct.unpack_from("<HBB", blob, at + r * 80)
            if src:
                fade[index] = src
        if fade:
            out.append((names[tag], blob, fade))
    return out


@unittest.skipUnless(shutil.which(os.environ.get("CC", "gcc")), "host gcc unavailable")
class JetNozzles(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.tmp.name) / "jet_nozzles_test.exe"
        build = subprocess.run(
            [shutil.which(os.environ.get("CC", "gcc")), "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-DSH4DER_CORE_NO_SH4ZAM",
             "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"), "-I", str(ROOT / "third_party/sh4dow-dc/include"),
             "-I", str(ROOT / "third_party/sh4der-core/include"), str(ROOT / "tests/jet_nozzles_test.c"), str(ROOT / "src/jet_glow.c"),
             str(ROOT / "src/anim.c"), str(ROOT / "third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(cls.exe)],
            capture_output=True, text=True, cwd=cls.tmp.name, creationflags=NO_WINDOW)
        if build.returncode:
            raise AssertionError(build.stdout + build.stderr)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def nozzles(self, blob, fade):
        path = Path(self.tmp.name) / "model.bin"
        path.write_bytes(blob)
        run = subprocess.run([str(self.exe), str(path), ",".join(f"{k}:{v}" for k, v in fade.items())], capture_output=True, text=True,
                             creationflags=NO_WINDOW)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        parts = {}   # fade source -> the set of "accepted" (ret > 0) per fade part
        for line in run.stdout.splitlines():
            if line.startswith("part "):
                f = line.split()
                parts.setdefault(int(f[3]), set()).add(int(f[5]) > 0)
        for src, kinds in parts.items():   # level.c jet_plume_replaced matches by source: a source must be all accepted or all refused
            self.assertEqual(len(kinds), 1, f"fade source {src} mixes accepted and refused parts")
        return [[float(x) for x in line.split()[1:]] for line in run.stdout.splitlines() if line.startswith("nozzle ")]

    def test_real_models(self):
        seen = 0
        for map_name in MAPS:
            models = fade_models(map_name)
            if models is None:
                continue
            seen += 1
            self.assertFalse([n for n, _, _ in models if "c_dropship" in n], f"{map_name}: the dropship has no fade-source part (no glow, no plume lost)")
            for name, blob, fade in models:
                got = self.nozzles(blob, fade)
                with self.subTest(map=map_name, model=name):
                    if name != "vehicles\\pelican\\pelican":
                        self.assertEqual(got, [], f"{name} must keep its textured plume (no glow)")
                        continue
                    self.assertEqual(len(got), 8, "one nozzle a pod: 4 hover + 4 jet")
                    self.assertEqual(sorted(int(n[1]) for n in got), [1, 1, 1, 1, 2, 2, 2, 2], "4 on A out (hover), 4 on B out (jet)")
                    self.assertEqual(len({(int(n[0]), int(n[1])) for n in got}), 8, "a different pod node each")
                    for node, src, ox, oy, oz, ax, ay, az, length, radius, box in got:
                        self.assertLessEqual(length, 1.25 * box, f"node {node}: no longer than 1.25 x its pod")
                        self.assertLessEqual(2 * radius, box, f"node {node}: no wider than its pod")
                        self.assertAlmostEqual(ax * ax + ay * ay + az * az, 1.0, places=3)
                        if src == 1:
                            self.assertLess(az, -0.8, f"hover node {node}: the plume points down")
                        else:
                            self.assertLess(ax, -0.95, f"jet node {node}: the plume points back")
        if not seen:
            raise unittest.SkipTest("no baked models.pak in assets_build")


class Source(unittest.TestCase):
    """level.c's glue reads the same rule (the C the harness mirrors)."""

    def test_glue(self):
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
        i = level.index("static const jet_nozzles_t *jet_nozzles_of(const model_t *m) {")
        body = level[i:level.index("\n}\n", i)]
        self.assertIn("jet_glow_part_nozzles(", body)
        self.assertIn('"hover thrusters"', body)
        self.assertIn('"jet thrusters"', body)
        self.assertIn("m->data + m->off[5]", body)   # geom 0 only


if __name__ == "__main__":
    unittest.main()
