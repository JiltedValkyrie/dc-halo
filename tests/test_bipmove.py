"""OpenCE's biped movement as portable C (src/bipmove.c): the .dcm query against the Python reference and the raw bsp2d walk, the mover against an independent
port of OpenCE's own functions over the raw sbsp tables, feature depth against the exact polygon distance, hand built worlds (floor, walls, corners, creases,
ramps, lips, a convex pillar, the 16 collision limit), paired walks against the current coll_slide_height path, the step-up places, the memory per BSP and a
host benchmark. tests/bipmove_test.c holds the C side.

Real data: assets_build/<map>/bsp/<name>.dcc + .dcm and assets_build/<map>/tags.pak (for the raw tables); tests skip when absent.
Run:  PATH="/c/Program Files/Python312:/c/msys64/mingw64/bin:$PATH" python -m unittest tests.test_bipmove
More: BIPMOVE_FULL=1 runs 10x the moves / queries; BIPMOVE_CFLAGS="-ffast-math -ffp-contract=fast -fno-math-errno" builds the tests with the game's MATHFLAGS.
"""
import math
import os
import random
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
sys.path.insert(0, str(ROOT / "tests"))
import numpy as np  # noqa: E402

import bipmove_fixtures as fx  # noqa: E402
import collision_features as cf  # noqa: E402
import convert_collision as cc  # noqa: E402

BUILD = ROOT / "assets_build"
FULL = bool(os.environ.get("BIPMOVE_FULL"))
SCALE = 10 if FULL else 1
MAPS = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")
SIZE_LIMIT = 600 * 1024     # hard limit per BSP (task: AGENTS RAM rule, the game peaks at 14.7-14.9 of 16 MB)
SIZE_TARGET = 400 * 1024

_TMP = None
_EXE = None
BIPMOVE_SRC = os.environ.get("BIPMOVE_SRC") or str(ROOT / "src/bipmove.c")     # the mutation tests and the baseline runs build a modified copy
_OCEB = {}


def tmp():
    global _TMP
    if _TMP is None:
        _TMP = tempfile.mkdtemp(prefix="bipmove_test_")
    return Path(_TMP)


def tearDownModule():
    global _TMP, _EXE
    if _TMP:
        shutil.rmtree(_TMP, ignore_errors=True)
    _TMP, _EXE = None, None       # a suite run from inside a test (MutationTests) tears the module down: nothing cached may point into the deleted directory
    _OCEB.clear()
    CompiledOpenCETests._exe = None


def exe():
    """The test binary: bipmove.c + collision.c (the current path, for the paired walks) + the oracle + bipmove_test.c."""
    global _EXE
    if _EXE is None:
        cc_path = shutil.which(os.environ.get("CC", "gcc"))
        if not cc_path:
            raise unittest.SkipTest("host compiler unavailable")
        out = tmp() / f"bipmove_test_{Path(BIPMOVE_SRC).stem}.exe"        # one binary per source (mutants and the original side by side)
        subprocess.run([cc_path, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-DBIPMOVE_STATS",
                        *os.environ.get("BIPMOVE_CFLAGS", "").split(),
                        "-I" + str(ROOT / "src"), "-I" + str(ROOT / "tests"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                        str(ROOT / "tests/bipmove_test.c"), BIPMOVE_SRC, str(ROOT / "src/collision.c"), str(ROOT / "tests/bipmove_oracle.c"),
                        "-lm", "-o", str(out)], check=True)
        _EXE = out
    return _EXE


def run(*args, timeout=900):
    r = subprocess.run([str(exe())] + [str(a) for a in args], capture_output=True, text=True, timeout=timeout)
    return r


def files(map_name, bsp):
    d = BUILD / map_name / "bsp"
    dcc, dcm = d / f"{bsp}.dcc", d / f"{bsp}.dcm"
    if not (dcc.exists() and dcm.exists()):
        raise unittest.SkipTest(f"{map_name}/{bsp} .dcc / .dcm not built")
    return dcc, dcm


def dump_oceb(map_name, bsp):
    """The raw sbsp collision tables as the oracle reads them (OCEB): counts, then nodes, planes, leaves, bsp2d references, bsp2d nodes, surfaces, edges, vertices."""
    key = (map_name, bsp)
    if key in _OCEB:
        return _OCEB[key]
    d = BUILD / map_name
    if not (d / "tags.pak").exists() or not (d / "tagindex.bin").exists():
        raise unittest.SkipTest(f"{map_name} tags.pak not built")
    index, pak = cc.read_index(d), cc.read_pak(d)
    sizes = dict(nodes=12, planes=16, leaves=8, refs=8, b2nodes=20, surfaces=12, edges=24, vertices=16)
    for idx, (cls, blob) in sorted(pak.items()):
        if cls != "sbsp" or index[idx][1].replace("\\", "/").split("/")[-1] != bsp:
            continue
        _, off, _ = struct.unpack_from("<III", blob, cc.SBSP_COLL_BSP)
        tables = []
        for i, name in enumerate(sizes):
            c, o, _ = struct.unpack_from("<III", blob, off + 12 * i)
            tables.append((c, bytes(blob[o:o + c * sizes[name]])))
        path = tmp() / f"{bsp}.oceb"
        path.write_bytes(b"OCEB" + struct.pack("<8I", *[c for c, _ in tables]) + b"".join(b for _, b in tables))
        _OCEB[key] = path
        return path
    raise unittest.SkipTest(f"{bsp} not in {map_name} tags.pak")


def read_dcc(path):
    d = Path(path).read_bytes()
    nn, pn = struct.unpack_from("<II", d, 8)
    nodes = [struct.unpack_from("<III", d, 16 + 12 * i) for i in range(nn)]
    base = 16 + ((nn * 12 + 15) & ~15)
    planes = [struct.unpack_from("<4f", d, base + 16 * i) for i in range(pn)]
    return nodes, planes


def real_bsp(map_name, bsp):
    d = BUILD / map_name
    if not (d / "tags.pak").exists():
        raise unittest.SkipTest(f"{map_name} tags.pak not built")
    index, pak = cc.read_index(d), cc.read_pak(d)
    for idx, (cls, blob) in pak.items():
        if cls == "sbsp" and index[idx][1].replace("\\", "/").split("/")[-1] == bsp:
            _, off, _ = struct.unpack_from("<III", blob, cc.SBSP_COLL_BSP)
            return cf.Bsp(blob, off)
    raise unittest.SkipTest(f"{bsp} missing")


def verdict(test, result, what):
    """Every C mode prints one PASS / FAIL line; echo it and fail the test with the whole output otherwise."""
    lines = [ln for ln in result.stdout.splitlines() if ln.startswith(("PASS", "FAIL"))]
    print(f"[{what}] " + (" || ".join(lines) if lines else result.stdout.strip()[:300]))
    test.assertEqual(result.returncode, 0, f"{what}:\n{result.stdout}\n{result.stderr}")
    test.assertTrue(lines and all(ln.startswith("PASS") for ln in lines), f"{what}:\n{result.stdout}")


# ---------------------------------------------------------------------------------------------------------------- the query

class QueryTests(unittest.TestCase):
    CASES = (("a10", "a10a"), ("a30", "a30_b"), ("b30", "b30a"), ("c20", "c20_3"), ("d40", "d40b"), ("a50", "a50_hangar"))

    def queries(self, dcm, n, seed):
        rng = random.Random(seed)
        cases = []
        for _ in range(n):
            sf = dcm.surface(rng.randrange(dcm.ns))
            v = dcm.vertex(rng.choice(sf[4]))
            c = [v[0] + rng.uniform(-1, 1), v[1] + rng.uniform(-1, 1), v[2] + rng.uniform(-1, 1)]
            cases.append((c, rng.choice([0.26, 0.3, 0.5, 0.9, 1.7])))
        return cases

    def test_query_equals_python_reference(self):
        """bipmove_query_sphere against collision_features.query_baked (the executable spec): same surfaces, vertices, feature edges, leaves, same order."""
        total = bad = skipped = truncated = 0
        for map_name, bsp in self.CASES:
            dcc, dcm_path = files(map_name, bsp)
            nodes, planes = read_dcc(dcc)
            dcm = cf.Dcm(dcm_path.read_bytes())
            cases = self.queries(dcm, 300 * SCALE, 7)
            case_file = tmp() / f"{bsp}.cases"
            case_file.write_text("".join("%.9g %.9g %.9g %.9g\n" % (*c, r) for c, r in cases))
            out = run("query", dcc, dcm_path, case_file)
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
            got = out.stdout.splitlines()
            self.assertEqual(len(got), len(cases))
            pl = [tuple(float(x) for x in p) for p in planes]
            for (c, r), line in zip(cases, got):
                s, e, v, l = cf.query_baked(dcm, nodes, pl, tuple(np.float32(x) for x in c), np.float32(r))
                if len(s) >= 256 or len(v) >= 256:
                    skipped += 1       # saturated: the cap keeps whichever entries came first, and invalid edges count in OpenCE (see below)
                    continue
                m = re.match(r"S([\d ]*)\| V([\d ]*)\| E([\d: ]*)\| L([\d ]*)", line)
                have = ([int(x) for x in m.group(1).split()], [int(x) for x in m.group(2).split()],
                        [tuple(int(y) for y in x.split(":")) for x in m.group(3).split()], [int(x) for x in m.group(4).split()])
                exp = (list(s), list(v), [tuple(int(x) for x in k) for k in e], list(l))
                total += 1
                if have == exp:
                    continue
                # OpenCE's edge array holds 256 entries and counts every ring edge the sphere touches (feature or not); the python reference counts feature edges only,
                # so a query that touches 256 edges keeps a prefix of the reference's feature edges
                if have[0] == exp[0] and have[1] == exp[1] and have[3] == exp[3] and have[2] == exp[2][:len(have[2])] and len(have[2]) < len(exp[2]):
                    truncated += 1
                    continue
                bad += 1
                if bad <= 3:
                    print("DIFF", bsp, c, r, "exp", exp[0][:20], "got", have[0][:20])
        print(f"[query vs python reference] {total} queries on {len(self.CASES)} BSPs, {bad} differences, {truncated} with the edge array full (a prefix of the reference), {skipped} surface / vertex arrays full skipped")
        self.assertEqual(bad, 0)
        self.assertGreater(total, 1000 if not FULL else 5000)

    def test_query_equals_raw_bsp2d_walk(self):
        """The same sets as OpenCE's own walk over the raw tables (leaf -> bsp2d references -> bsp2d nodes with the distance cuts), edges counted as OpenCE counts them."""
        for map_name, bsp in (("a10", "a10a"), ("b30", "b30a")):
            dcc, dcm_path = files(map_name, bsp)
            raw = real_bsp(map_name, bsp)
            model = cf.build_model(raw)
            dcm = cf.Dcm(dcm_path.read_bytes())
            cases = self.queries(dcm, 150 * SCALE, 11)
            case_file = tmp() / f"{bsp}.cases2"
            case_file.write_text("".join("%.9g %.9g %.9g %.9g\n" % (*c, r) for c, r in cases))
            got = run("query", dcc, dcm_path, case_file).stdout.splitlines()
            by_key = {e: k for k, e in model.edge_keys.items()}      # sbsp edge index -> (owner, canonical start) in .dcm numbering
            bad = checked = 0
            for (c, r), line in zip(cases, got):
                s, e, v, _ = cf.query_faithful(raw, tuple(np.float32(x) for x in c), np.float32(r))
                if len(s) >= 256 or len(v) >= 256 or len(e) >= 256:
                    continue
                es = sorted(by_key[x] for x in e if x in by_key)
                exp = (sorted(model.new[x] for x in s), sorted(model.vnew[x] for x in v), es)
                m = re.match(r"S([\d ]*)\| V([\d ]*)\| E([\d: ]*)\| L", line)
                have = (sorted(int(x) for x in m.group(1).split()), sorted(int(x) for x in m.group(2).split()),
                        sorted(tuple(int(y) for y in x.split(":")) for x in m.group(3).split()))
                checked += 1
                if exp != have:
                    bad += 1
            print(f"[query vs raw bsp2d walk] {bsp}: {checked} queries, {bad} differing sets")
            self.assertEqual(bad, 0, bsp)
            self.assertGreater(checked, 100)

    def test_decoded_tables_equal_reference_reader(self):
        """Every surface (plane, flags, material, ring, vertex positions, feature edge owners) and every leaf list the C decoder returns equals Dcm."""
        dcc, dcm_path = files("a10", "a10a")
        dcm = cf.Dcm(dcm_path.read_bytes())
        lines = run("dump", dcc, dcm_path, 0, dcm.ns).stdout.splitlines()
        self.assertEqual(len(lines), dcm.ns)
        for s, line in enumerate(lines):
            t = line.split()
            plane, flags, n, mat, verts, owners = dcm.surface(s)
            self.assertEqual((int(t[0]), (int(t[1]) & 0x7FFF) | ((int(t[1]) >> 15) << 31), int(t[2]), int(t[3]), int(t[4])), (s, plane, flags, n, mat))
            pos = t[5:5 + 4 * n]
            for k in range(n):
                vid = int(pos[4 * k])
                self.assertEqual(vid, verts[k])
                self.assertEqual(tuple(np.float32(x) for x in pos[4 * k + 1:4 * k + 4]), tuple(np.float32(x) for x in dcm.vertex(vid)), f"surface {s} vertex {k}")
            mask = int(t[5 + 4 * n][1:])
            for k in range(n):
                self.assertEqual(bool(mask >> k & 1), owners[k][0])
            own = {int(x[1:].split(":")[0]): int(x.split(":")[1]) for x in t[6 + 4 * n:]}
            for k in range(n):
                if owners[k][0]:
                    self.assertEqual(own[k], owners[k][1], f"surface {s} edge {k}")
        leaves = run("leaves", dcc, dcm_path).stdout.splitlines()
        self.assertEqual(len(leaves), dcm.nl)
        for li, line in enumerate(leaves):
            t = [int(x) for x in line.split()]
            self.assertEqual((t[0], t[2:]), (li, list(dcm.leaf(li))), f"leaf {li}")
        print(f"[decoder vs reference reader] a10a: {dcm.ns} surfaces, {dcm.nl} leaves, {dcm.nv} vertices identical")


# ---------------------------------------------------------------------------------------------------------------- memory

class MemoryTests(unittest.TestCase):
    def test_every_bsp_loads_and_fits_the_budget(self):
        """All BSPs: bipmove_init accepts the pair, the cache sizes hold the real leaf blocks, the per BSP cost is the .dcm plus the struct (caches)."""
        rows, missing = [], 0
        for m in MAPS:
            d = BUILD / m / "bsp"
            for dcm in sorted(d.glob("*.dcm")) if d.exists() else []:
                dcc = dcm.with_suffix(".dcc")
                if not dcc.exists():
                    missing += 1
                    continue
                r = run("size", dcc, dcm)
                self.assertEqual(r.returncode, 0, f"{dcm}: {r.stdout}{r.stderr}")
                mm = re.search(r"SIZE dcm (\d+) struct (\d+) total (\d+) max_leaf_items (\d+) max_block_items (\d+)", r.stdout)
                self.assertTrue(mm, r.stdout)
                rows.append((m, dcm.stem) + tuple(int(x) for x in mm.groups()))
        if not rows:
            self.skipTest("no .dcm built")
        per_map = {}
        for m, name, dcm_size, struct_size, total, max_leaf, max_block in rows:
            self.assertLessEqual(total, SIZE_LIMIT + 40 * 1024, f"{m}/{name}: {total} bytes over the budget")
            self.assertLess(max_leaf, 1024, f"{m}/{name}: a leaf of {max_leaf} surfaces overflows the scratch list")
            self.assertLessEqual(max_block, 224, f"{m}/{name}: a leaf block of {max_block} items does not fit a cache slot (it still works, slower)")
            per_map.setdefault(m, []).append((dcm_size, total))
        allsizes = [t for v in per_map.values() for t in v]
        print("[memory] per loaded BSP = .dcm blob + bipmove_bsp_t (caches %d B) ; static scratch of the mover (feature lists) is shared" % rows[0][3])
        for m, v in per_map.items():
            print(f"  {m}: {len(v)} BSPs, .dcm mean {sum(a for a, _ in v) / len(v) / 1024:.1f} KB largest {max(a for a, _ in v) / 1024:.1f} KB, with caches largest {max(t for _, t in v) / 1024:.1f} KB")
        print(f"  all: {len(rows)} BSPs, mean {sum(t for _, t in allsizes) / len(allsizes) / 1024:.1f} KB, largest {max(t for _, t in allsizes) / 1024:.1f} KB "
              f"(target {SIZE_TARGET // 1024}, hard limit {SIZE_LIMIT // 1024}); max leaf items {max(r[5] for r in rows)}, max block items {max(r[6] for r in rows)}")


# ---------------------------------------------------------------------------------------------------------------- the mover

class MoverTests(unittest.TestCase):
    CASES = (("a10", "a10a"), ("a30", "a30_a"), ("b30", "b30a"))

    def test_move_matches_independent_port(self):
        """bipmove_move_pill against the oracle (a hand port of OpenCE's functions over the raw tables with the bsp2d walk): sphere and pill moves from floor samples."""
        for map_name, bsp in self.CASES:
            dcc, dcm = files(map_name, bsp)
            verdict(self, run("diff", dcc, dcm, dump_oceb(map_name, bsp), 12000 * SCALE), f"diff {bsp}")

    def test_feature_depth_equals_exact_polygon_distance(self):
        for map_name, bsp in self.CASES:
            dcc, dcm = files(map_name, bsp)
            verdict(self, run("depth", dcc, dcm, dump_oceb(map_name, bsp), 4000 * SCALE), f"depth {bsp}")

    def test_collision_limit_16(self):
        dcc, dcm = files("a10", "a10a")
        verdict(self, run("cap", dcc, dcm, dump_oceb("a10", "a10a"), 40000 * SCALE), "cap a10a")

    def test_hand_built_worlds(self):
        """Flat floor holds, fall and landing, wall slide, push out of a start inside a feature, corner, three planes, crease, pill, hit cap argument, fix_pill, probe,
        ramps against the slope limit, a convex pillar edge, lips."""
        d = tmp() / "syn"
        d.mkdir(exist_ok=True)
        fx.room_scene().write(d, "room")
        fx.room_scene(solid=((1, -0.5, 0), (2, 0.5, 1.5))).write(d, "pillar")
        fx.posts_scene().write(d, "posts")
        for c in (2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 15, 20, 30):
            fx.room_scene(solid=((1, -2.5, 0), (2.5, 2.5, c / 100))).write(d, "lip_%02d" % c)
        for deg in (30, 44, 46, 50, 60):
            fx.ramp_scene(deg).write(d, "ramp%d" % deg)
        r = run("synth", d)
        print(r.stdout.strip())
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("PASS: synth", r.stdout)

    def test_fixture_builder_makes_what_the_exporter_checks(self):
        """The hand built worlds go through the real exporter; its sets are those of the raw tables (the exporter's own checks run in build_model)."""
        sc = fx.room_scene(solid=((1, -0.5, 0), (2, 0.5, 1.5)))
        b = sc.sbsp()
        model = cf.build_model(b)
        self.assertEqual(len(model.surfaces), 12)
        self.assertEqual(int(model.valid_edges.sum()), 12)          # the pillar's twelve convex edges, none of the room's concave ones
        dcm = cf.Dcm(cf.encode(model, len(b.n3), len(b.pl), b"")[0])
        self.assertEqual((dcm.ns, dcm.nv), (12, 16))


sys.path.insert(0, str(ROOT / "tests/oracle"))


REAL_MAX = 3.4028234663852886e38
P_FMT = "P %u" + " %.9g" * 34 + " %d" + " %.9g %.9g %d\n"


def p_line(in_flags, pos, forward, aiming, vel, crouch_velocity, md, penalty, acc, air_acc, height, width, gtv, gta, min_k, scales, gn, gd, existing, std_height=0.7, radius=0.2, player=0):
    """One `P` case line (the field order of tests/oracle/opence_physics.inc). scales = (dk0, dk1, dscale, uk0, uk1, uscale). existing is the support surface id as the reader numbers it."""
    return P_FMT % (in_flags, *pos, *forward, *aiming, *vel, crouch_velocity, *md, penalty, acc, air_acc, height, width, gtv, gta, min_k, *scales, *gn, gd, existing, std_height, radius, player)


def surface_plane(dcm, planes, sid):
    """(unit normal, d) of surface sid with the designator's flip applied."""
    designator = dcm.surface(sid)[0]
    pl = planes[designator & 0x7FFFFFFF]
    sign = -1.0 if designator & 0x80000000 else 1.0
    return [sign * pl[0], sign * pl[1], sign * pl[2]], sign * pl[3]



class CompiledOpenCETests(unittest.TestCase):
    """Golden vectors from OpenCE's OWN compiled collision code (tests/oracle/opence_oracle.py: collision_features.c whole, collision_bsp_test_sphere,
    collision_move_pill and collision_move_point copied by name out of the OpenCE tree, host built). Skips when the OpenCE tree (OPENCE_SOURCE) is absent."""

    _exe = None

    @classmethod
    def oracle(cls):
        if cls._exe is None:
            import opence_oracle
            try:
                cls._exe = opence_oracle.build(tmp() / "opence_oracle", quiet=True)
            except RuntimeError as e:
                if "compile failed" in str(e):
                    raise
                raise unittest.SkipTest(str(e).splitlines()[0])
        return cls._exe

    def cases(self, map_name, bsp, moves, seed):
        dcc, dcm_path = files(map_name, bsp)
        _, planes = read_dcc(dcc)
        dcm = cf.Dcm(dcm_path.read_bytes())
        rng = random.Random(seed)
        out, specs = [], []
        for i in range(moves):
            chosen = None
            while chosen is None:
                designator, flags, n, mat, verts, owners = dcm.surface(rng.randrange(dcm.ns))
                plane = planes[designator & 0x7FFFFFFF]
                sign = -1.0 if designator & 0x80000000 else 1.0
                if plane[2] * sign > 0.3 or i % 3:
                    chosen = (plane, sign)
            pts = [dcm.vertex(v) for v in verts]
            c = [sum(p[k] for p in pts) / len(pts) for k in range(3)]
            lift = 0.2 + rng.uniform(0.0, 0.4) if i % 8 else rng.uniform(0.05, 0.2)
            pos = [c[0] + chosen[0][0] * chosen[1] * lift + rng.uniform(-0.3, 0.3), c[1] + chosen[0][1] * chosen[1] * lift + rng.uniform(-0.3, 0.3),
                   c[2] + chosen[0][2] * chosen[1] * lift + rng.uniform(-0.1, 0.3)]
            speed = rng.uniform(0.01, 0.06) if i % 3 == 0 else rng.uniform(0.02, 0.5)
            ang = rng.uniform(0, 6.2831853)
            vel = [speed * float(np.cos(ang)), speed * float(np.sin(ang)), -1.0 / 128 if i % 2 else rng.uniform(-0.1, 0.1)]
            height = 0.3 if i % 4 == 3 else 0.0
            radius = 0.18 if i % 5 == 0 else 0.2
            out.append("T %.9g %.9g %.9g %.9g %.9g\n" % (*pos, height, radius))
            out.append("M %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g 16\n" % (*pos, *vel, height, radius))
            specs.append((pos, vel, height, radius))
        return "".join(out), specs

    @staticmethod
    def parse(text):
        """[(start depth, [count, pos, vel, hits])] from the T / M / H lines."""
        res, depth, cur = [], 0.0, None
        for line in text.splitlines():
            t = line.split()
            if t[0] == "T":
                depth = float(t[1])
            elif t[0] == "M":
                cur = [int(t[1]), np.array([float(x) for x in t[2:5]]), np.array([float(x) for x in t[5:8]]), []]
                res.append((depth, cur))
            elif t[0] == "H":
                cur[3].append(dict(t=float(t[1]), n=np.array([float(x) for x in t[5:8]]), surface=int(t[9]), flags=int(t[10])))
        return res

    def test_moves_equal_compiled_opence(self):
        total = clean = bad = pen = 0
        worst = 0.0
        for map_name, bsp in (("a10", "a10a"), ("a30", "a30_a"), ("b30", "b30a")):
            dcc, dcm_path = files(map_name, bsp)
            raw = real_bsp(map_name, bsp)
            model = cf.build_model(raw)
            text, specs = self.cases(map_name, bsp, 3000 * SCALE, 31)
            case_file = tmp() / f"{bsp}.golden"
            case_file.write_text(text)
            theirs = subprocess.run([str(self.oracle()), str(dump_oceb(map_name, bsp)), str(case_file)], capture_output=True, text=True)
            self.assertEqual(theirs.returncode, 0, theirs.stderr)
            mine = run("golden", dcc, dcm_path, case_file)
            self.assertEqual(mine.returncode, 0, mine.stdout + mine.stderr)
            a, b = self.parse(theirs.stdout), self.parse(mine.stdout)
            self.assertEqual(len(a), len(specs))
            self.assertEqual(len(b), len(specs))
            surface_diff = 0
            for (da, ra), (db, rb) in zip(a, b):
                total += 1
                if da > 1e-4 or db > 1e-4:
                    pen += 1                 # a start inside a feature: t = 0 ties are decided by discovery order (docs/archive/reference/ASSETS.md)
                    continue
                clean += 1
                real_a, real_b = [h for h in ra[3] if h["surface"] >= 0], [h for h in rb[3] if h["surface"] >= 0]
                dp, dv = float(np.linalg.norm(ra[1] - rb[1])), float(np.linalg.norm(ra[2] - rb[2]))
                worst = max(worst, dp, dv)
                ok = len(real_a) == len(real_b) and dp < 2e-4 and dv < 2e-4
                if ok:
                    for ha, hb in zip(real_a, real_b):
                        if float(np.linalg.norm(ha["n"] - hb["n"])) > 1e-3 or ha["flags"] != hb["flags"]:
                            ok = False
                        if model.order[hb["surface"]] != ha["surface"]:
                            surface_diff += 1
                if not ok:
                    bad += 1
            print(f"[compiled OpenCE vs bipmove] {bsp}: surface ids differ in {surface_diff} hits")
        print(f"[compiled OpenCE vs bipmove] {total} moves: {clean} clean starts, {pen} starts inside a feature (not compared), {bad} clean mismatches, worst clean |pos| / |vel| {worst:.2e}")
        self.assertGreater(clean, 2000 * SCALE)
        self.assertLessEqual(bad * 1000, clean, "more than 0.1% of the clean moves differ from OpenCE's compiled code")
        self.assertLess(worst, 5e-3)

    def test_start_inside_a_feature_equals_compiled_opence(self):
        """K2-C4: a body that BEGINS inside a feature (the a30_b "boulder 209" start was inside a pine's hull, 0.2 wu under the floor) is shoved far by OpenCE's own collision_move_pill too:
        the clip planes of such a start disagree (a floor's offset plane above a lowered ceiling plane, or a feature slab it starts past the back of) and the plane intersections of
        collision_move_point are points far away. Same starts, compiled OpenCE against bipmove: the same positions (t = 0 ties by discovery order aside) and the same set of moves over 0.8 wu."""
        starts = same = big_theirs = big_mine = big_both = 0
        for map_name, bsp in (("a10", "a10a"), ("a30", "a30_a"), ("b30", "b30a")):
            dcc, dcm_path = files(map_name, bsp)
            text, specs = self.cases(map_name, bsp, 3000 * SCALE, 77)
            case_file = tmp() / f"{bsp}.inside"
            case_file.write_text(text)
            theirs = subprocess.run([str(self.oracle()), str(dump_oceb(map_name, bsp)), str(case_file)], capture_output=True, text=True)
            self.assertEqual(theirs.returncode, 0, theirs.stderr)
            mine = run("golden", dcc, dcm_path, case_file)
            self.assertEqual(mine.returncode, 0, mine.stdout + mine.stderr)
            a, b = self.parse(theirs.stdout), self.parse(mine.stdout)
            self.assertEqual((len(a), len(b)), (len(specs), len(specs)))
            for (da, ra), (db, rb), (pos, _vel, _h, _r) in zip(a, b, specs):
                if da <= 1e-4 and db <= 1e-4:
                    continue                                 # a clean start: test_moves_equal_compiled_opence
                starts += 1
                same += float(np.linalg.norm(ra[1] - rb[1])) < 2e-4
                far_a, far_b = float(np.linalg.norm(ra[1] - np.array(pos))) > 0.8, float(np.linalg.norm(rb[1] - np.array(pos))) > 0.8
                big_theirs += far_a
                big_mine += far_b
                big_both += far_a and far_b
        print(f"[compiled OpenCE vs bipmove, starts inside a feature] {starts} starts: {same} identical, moves over 0.8 wu: OpenCE {big_theirs}, bipmove {big_mine}, both {big_both}")
        self.assertGreater(starts, 1500)
        self.assertGreater(big_theirs, 10, "OpenCE's own mover shoves a body that begins inside a feature: that is the class the a30_b report is")
        self.assertEqual((big_mine, big_both), (big_theirs, big_theirs))
        self.assertGreaterEqual(same * 100, starts * 97)

    def test_query_equals_compiled_opence(self):
        for map_name, bsp in (("a10", "a10a"), ("c20", "c20_3")):
            dcc, dcm_path = files(map_name, bsp)
            raw = real_bsp(map_name, bsp)
            model = cf.build_model(raw)
            dcm = cf.Dcm(dcm_path.read_bytes())
            cases = QueryTests().queries(dcm, 300 * SCALE, 41)
            case_file = tmp() / f"{bsp}.qgolden"
            case_file.write_text("".join("Q %.9g %.9g %.9g %.9g\n" % (*c, r) for c, r in cases))
            theirs = subprocess.run([str(self.oracle()), str(dump_oceb(map_name, bsp)), str(case_file)], capture_output=True, text=True).stdout.splitlines()
            mine = run("golden", dcc, dcm_path, case_file).stdout.splitlines()
            by_key = {e: k for k, e in model.edge_keys.items()}
            bad = checked = 0
            for o, g in zip(theirs, mine):
                m = re.match(r"Q S([\d ]*)\| V([\d ]*)\| E([\d ]*)\| L", o)
                s, v, e = ([int(x) for x in m.group(i).split()] for i in (1, 2, 3))
                if len(s) >= 256 or len(v) >= 256 or len(e) >= 256:
                    continue
                exp = (sorted(model.new[x] for x in s), sorted(model.vnew[x] for x in v), sorted(by_key[x] for x in e if x in by_key))
                mm = re.match(r"Q S([\d ]*)\| V([\d ]*)\| E([\d: ]*)\| L", g)
                have = (sorted(int(x) for x in mm.group(1).split()), sorted(int(x) for x in mm.group(2).split()),
                        sorted(tuple(int(y) for y in x.split(":")) for x in mm.group(3).split()))
                checked += 1
                bad += exp != have
            print(f"[compiled OpenCE query vs bipmove] {bsp}: {checked} queries, {bad} differing sets")
            self.assertEqual(bad, 0, bsp)
            self.assertGreater(checked, 100)



    def run_pair(self, map_name, bsp, tx, mx, tag):
        """Run P (and other) case lines through the compiled OpenCE oracle (tx) and bipmove (mx); returns the two output line lists."""
        dcc, dcm_path = files(map_name, bsp)
        fa, fb = tmp() / f"{bsp}.{tag}.a", tmp() / f"{bsp}.{tag}.b"
        fa.write_text(tx)
        fb.write_text(mx)
        ra = subprocess.run([str(self.oracle()), str(dump_oceb(map_name, bsp)), str(fa)], capture_output=True, text=True)
        self.assertEqual(ra.returncode, 0, ra.stderr)
        rb = run("golden", dcc, dcm_path, fb)
        self.assertEqual(rb.returncode, 0, rb.stdout + rb.stderr)
        la, lb = ra.stdout.splitlines(), rb.stdout.splitlines()
        self.assertEqual(len(la), len(lb))
        return la, lb

    @staticmethod
    def p_compare(a, b, model, vel_tol=2e-3):
        """Compare one oracle P output line with bipmove's."""
        ta, tb_ = a.split(), b.split()
        fa_, fb_ = int(ta[1]) & 0xF, int(tb_[1]) & 0xF         # airborne, slipping, cannot stand, splatter (volatile needs objects)
        sa, sb = int(ta[2]), int(tb_[2])
        ka, kb = int(ta[3]), int(tb_[3])
        support_ok = (sa == -1 and sb == -1) or (sa >= 0 and sb >= 0 and model.order[sb] == sa)
        stick_ok = (ka == -1 and kb == -1) or (ka >= 0 and kb >= 0 and model.order[kb] == ka)
        va, vb = np.array([float(x) for x in ta[4:]]), np.array([float(x) for x in tb_[4:]])
        dist_a = float(np.dot(va[8:11], va[:3]) - va[11])         # the ground plane seen from the new position: invariant to where the contact sits on it
        dist_b = float(np.dot(vb[8:11], vb[:3]) - vb[11])
        ok = (fa_ == fb_ and float(np.abs(va[:6] - vb[:6]).max()) < 5e-4 and abs(va[6] - vb[6]) < vel_tol and abs(va[7] - vb[7]) < vel_tol and
              float(np.abs(va[8:11] - vb[8:11]).max()) < 1e-3 and abs(dist_a - dist_b) < 1e-3)
        return dict(ok=ok, flags=fa_ == fb_, support_ok=support_ok, stick_ok=stick_ok, stuck=ka >= 0, stick_missed=ka >= 0 and kb < 0, stick_extra=ka < 0 and kb >= 0,
                    airborne=bool(fa_ & 1) and bool(fb_ & 1), vel_err=float(np.abs(va[3:6] - vb[3:6]).max()))

    def walker_fuzz(self, map_name, bsp, walkers, ticks, seed, climber_fraction=0.5):
        """Chained random walks, the port's state fed back each tick, against the compiled OpenCE biped_update_physics on the same input. Climbers (climbs_anything,
        in_flags 512) start on a ring edge of a random surface (hover at 1 to 1.4 widths, support surface set like biped_find_nearby_support_surface) and walk
        along / off the edge, so the bipeds.c:2709 stick across ring edges (not only the climbable ones) happens. The rest are AI ground / airborne walkers.
        Returns counters plus the first few differing lines."""
        dcc, dcm_path = files(map_name, bsp)
        _, planes = read_dcc(dcc)
        dcm = cf.Dcm(dcm_path.read_bytes())
        model = cf.build_model(real_bsp(map_name, bsp))
        rng = random.Random(seed)
        width = 0.2
        ws = []
        for i in range(walkers):
            climber = i < walkers * climber_fraction
            sid = rng.randrange(dcm.ns)
            n, d = surface_plane(dcm, planes, sid)
            ring = dcm.surface(sid)[4]
            k = rng.randrange(len(ring))
            a, c = np.array(dcm.vertex(ring[k])), np.array(dcm.vertex(ring[(k + 1) % len(ring)]))
            pt = a + (c - a) * rng.random()
            lift = width * rng.uniform(1.0, 1.4)
            pos = [float(pt[j] + n[j] * lift) for j in range(3)]
            ang = rng.uniform(0, 6.2831853)
            ws.append(dict(climber=climber, pos=pos, vel=[0.0, 0.0, 0.0], gn=n if climber else [0.0, 0.0, 1.0], gd=d if climber else -256.0, support=sid if climber else -1,
                           airborne=not climber, slipping=False, ang=ang, pitch=rng.uniform(-0.6, 0.6), speed=rng.uniform(0.0, 0.05), side=rng.uniform(-0.03, 0.03), up=rng.uniform(-0.03, 0.03)))
        stats = dict(ticks=0, climber_ticks=0, stuck=0, stick_missed=0, stick_extra=0, stick_surface_diff=0, bad=0, flag_bad=0, soft_bad=0, examples=[], stick_cases=[])
        for t in range(ticks):
            tx, mx = [], []
            for w in ws:
                if rng.random() < 0.06:
                    w["ang"] += rng.uniform(-1.5, 1.5)
                    w["pitch"] = max(-1.2, min(1.2, w["pitch"] + rng.uniform(-0.5, 0.5)))
                    w["speed"], w["side"], w["up"] = rng.uniform(0.0, 0.05), rng.uniform(-0.03, 0.03), rng.uniform(-0.03, 0.03)
                forward = [float(np.cos(w["ang"])), float(np.sin(w["ang"])), 0.0]
                aiming = [float(np.cos(w["ang"]) * np.cos(w["pitch"])), float(np.sin(w["ang"]) * np.cos(w["pitch"])), float(np.sin(w["pitch"]))]
                md = [w["speed"], w["side"], w["up"] if w["climber"] else 0.0]
                in_flags = (512 if w["climber"] else 0) | (1 if w["airborne"] else 0) | (2 if w["slipping"] else 0)
                acc = REAL_MAX if not (w["airborne"] or w["slipping"]) else 0.0107
                args = (in_flags, w["pos"], forward, aiming, w["vel"], 0.0, md, 0.0, acc, 0.0053, 0.0, width, REAL_MAX, 0.0, 0.5, (-0.5, -0.9, 1.25, 0.5, 0.9, 0.65), w["gn"], w["gd"])
                sup = w["support"]
                tx.append(p_line(*args, model.order[sup] if sup >= 0 else -1))
                mx.append(p_line(*args, sup))
            la, lb = self.run_pair(map_name, bsp, "".join(tx), "".join(mx), "fuzz")
            for wi, (w, a, b) in enumerate(zip(ws, la, lb)):
                r = self.p_compare(a, b, model)
                stats["ticks"] += 1
                stats["climber_ticks"] += w["climber"]
                stats["stuck"] += r["stuck"]
                stats["stick_missed"] += r["stick_missed"]
                stats["stick_extra"] += r["stick_extra"]
                stats["stick_surface_diff"] += r["stuck"] and not r["stick_missed"] and not r["stick_ok"]
                stats["bad"] += not r["ok"]
                stats["flag_bad"] += not r["flags"]
                stats["soft_bad"] += r["ok"] and not (r["support_ok"] and r["stick_ok"])
                if (not r["ok"] or r["stick_missed"] or r["stick_extra"]) and len(stats["examples"]) < 4:
                    stats["examples"].append((bsp, t, w["climber"], a, b))
                if r["stick_missed"] or r["stick_extra"] or r["stuck"] and not r["stick_ok"]:
                    stats["stick_cases"].append((mx[wi], a, b))
                tb_ = b.split()
                v = [float(x) for x in tb_[4:]]
                w["pos"], w["vel"], w["gn"], w["gd"] = v[0:3], v[3:6], v[8:11], v[11]
                out = int(tb_[1])
                w["support"], w["airborne"], w["slipping"] = int(tb_[2]), bool(out & 1), bool(out & 2)
        return stats

    def test_walkers_equal_compiled_opence(self):
        """Chained climbs_anything and AI walks against biped_update_physics: the stick to a neighbouring surface across EVERY ring edge (bipeds.c:2709, flood forms)
        is found at run time (bipmove.c neighbour_across), so no stick tick of OpenCE is missed and none is invented."""
        total = dict(ticks=0, climber_ticks=0, stuck=0, stick_missed=0, stick_extra=0, stick_surface_diff=0, bad=0, flag_bad=0, soft_bad=0)
        examples = []
        for map_name, bsp in (("a10", "a10a"), ("a30", "a30_a"), ("b30", "b30a")):
            st = self.walker_fuzz(map_name, bsp, 300, 60 * SCALE, 11, 0.5)
            print(f"[chained walkers {bsp}] " + ", ".join(f"{k} {v}" for k, v in st.items() if k != "examples"))
            for k in total:
                total[k] += st[k]
            examples += st["examples"]
        for e in examples:
            print("WALKER DIFF", *e)
        print("[chained walkers all] " + ", ".join(f"{k} {v}" for k, v in total.items()))
        self.assertGreater(total["stuck"], 100 * SCALE, "the fuzz must exercise the stick surface")
        self.assertEqual(total["stick_missed"], 0, "OpenCE sticks to a neighbour the port misses")
        self.assertEqual(total["stick_extra"], 0, "the port sticks where OpenCE does not")
        self.assertLessEqual(total["bad"] * 200, total["ticks"])

    def physics_cases(self, map_name, bsp, count, seed, model):
        """P lines for biped_update_physics: ground ticks of animation driven AI, airborne ticks, the player's pill (crouch / cannot stand), flying-free climbers,
        sometimes standing on a surface with climbable neighbours. Returns (OpenCE text, bipmove text): they differ in the surface numbering of the support."""
        dcc, dcm_path = files(map_name, bsp)
        _, planes = read_dcc(dcc)
        dcm = cf.Dcm(dcm_path.read_bytes())
        climb_edges = [(row[0], e[0], e[1]) for row in dcm.climb() for e in row[1]]
        rng = random.Random(seed)
        theirs, mine = [], []
        real_max = 3.4028234663852886e38
        for i in range(count):
            mode = i % 5      # 0 AI ground, 1 AI airborne, 2 player ground, 3 player crouching, 4 climbs anything
            designator, flags, n, mat, verts, owners = dcm.surface(rng.randrange(dcm.ns))
            plane = planes[designator & 0x7FFFFFFF]
            sign = -1.0 if designator & 0x80000000 else 1.0
            pts = [dcm.vertex(v) for v in verts]
            c = [sum(p[k] for p in pts) / len(pts) for k in range(3)]
            lift = 0.2 + rng.uniform(-0.01, 0.1)
            pos = [c[0] + plane[0] * sign * lift + rng.uniform(-0.3, 0.3), c[1] + plane[1] * sign * lift + rng.uniform(-0.3, 0.3), c[2] + plane[2] * sign * lift + rng.uniform(0.0, 0.2)]
            ang = rng.uniform(0, 6.2831853)
            forward = [float(np.cos(ang)), float(np.sin(ang)), 0.0]
            speed = rng.uniform(0.0, 0.05)
            md = [speed, rng.uniform(-0.02, 0.02) * (mode in (2, 3)), 0.0]
            vel = [rng.uniform(-0.02, 0.02), rng.uniform(-0.02, 0.02), rng.uniform(-0.05, 0.0) if mode == 1 else -1.0 / 128 * rng.random()]
            tilt = rng.uniform(0.0, 0.8) if i % 3 == 0 else 0.0
            gn = [float(np.sin(tilt) * np.cos(ang)), float(np.sin(tilt) * np.sin(ang)), float(np.cos(tilt))]
            gd = rng.uniform(-3, 3)
            in_flags = {0: 0, 1: 1, 2: 0, 3: 4 | 8, 4: 512}[mode]
            if mode == 1:
                in_flags |= 2 * (i % 7 == 0)
            height = 0.3 if mode in (2, 3) else 0.0
            width = rng.choice([0.2, 0.18])
            min_k = rng.choice([0.5, 0.70710677])
            existing_oce, existing_mine = -1, -1
            if mode != 4 and climb_edges and i % 4 == 0:
                # hover beside the ring edge shared with a climbable neighbour, clear of every feature, drifting away from the neighbour: bipeds.c:2637 may stick to it
                sid, nb, k = rng.choice(climb_edges)
                ds, dn = dcm.surface(sid), dcm.surface(nb)
                ps, pn = planes[ds[0] & 0x7FFFFFFF], planes[dn[0] & 0x7FFFFFFF]
                ns = [x * (-1.0 if ds[0] & 0x80000000 else 1.0) for x in ps[:3]]
                nn = [x * (-1.0 if dn[0] & 0x80000000 else 1.0) for x in pn[:3]]
                a = np.array(dcm.vertex(ds[4][k])), np.array(dcm.vertex(ds[4][(k + 1) % ds[2]]))
                mid = (a[0] + a[1]) / 2
                pos = [float(mid[j] + ns[j] * width * rng.uniform(1.02, 1.5) + nn[j] * width * rng.uniform(1.02, 1.5)) for j in range(3)]
                existing_mine, existing_oce = sid, model.order[sid]
                md = [0.0, 0.0, 0.0]
                vel = [nn[0] * 0.002, nn[1] * 0.002, nn[2] * 0.002]
                in_flags = 0
                height = 0.0
            fields = (in_flags, *pos, *forward, *forward, *vel, 0.0, *md, 0.0,
                      real_max if mode in (0, 4) else 0.0107, real_max if mode == 99 else 0.0053, height, width, real_max, 0.0,
                      min_k, -0.5, -0.9, 1.25, 0.5, 0.9, 0.65, *gn, gd)
            tail = (0.7, 0.2, 1 if mode in (2, 3) else 0)
            fmt = "P %u" + " %.9g" * 34 + " %d" + " %.9g %.9g %d\n"
            theirs.append(fmt % (*fields, existing_oce, *tail))
            mine.append(fmt % (*fields, existing_mine, *tail))
        return "".join(theirs), "".join(mine)

    def test_physics_equals_compiled_opence(self):
        """biped_update_physics (support rule, ground plane, stick surface, landing, cannot stand) against the OpenCE function compiled from units/bipeds.c."""
        total = bad = flag_bad = soft_bad = 0
        stick_cases = 0
        for map_name, bsp in (("a10", "a10a"), ("b30", "b30a")):
            dcc, dcm_path = files(map_name, bsp)
            raw = real_bsp(map_name, bsp)
            model = cf.build_model(raw)
            tx, mx = self.physics_cases(map_name, bsp, 2500 * SCALE, 5, model)
            fa, fb = tmp() / f"{bsp}.pa", tmp() / f"{bsp}.pb"
            fa.write_text(tx)
            fb.write_text(mx)
            ra = subprocess.run([str(self.oracle()), str(dump_oceb(map_name, bsp)), str(fa)], capture_output=True, text=True)
            self.assertEqual(ra.returncode, 0, ra.stderr)
            rb = run("golden", dcc, dcm_path, fb)
            self.assertEqual(rb.returncode, 0, rb.stdout + rb.stderr)
            la, lb = ra.stdout.splitlines(), rb.stdout.splitlines()
            self.assertEqual(len(la), len(lb))
            for a, b in zip(la, lb):
                ta, tb_ = a.split(), b.split()
                total += 1
                fa_, fb_ = int(ta[1]) & 0xF, int(tb_[1]) & 0xF         # airborne, slipping, cannot stand, splatter (volatile needs objects)
                sa, sb = int(ta[2]), int(tb_[2])
                ka, kb = int(ta[3]), int(tb_[3])
                support_ok = (sa == -1 and sb == -1) or (sa >= 0 and sb >= 0 and model.order[sb] == sa)
                stick_ok = (ka == -1 and kb == -1) or (ka >= 0 and kb >= 0 and model.order[kb] == ka)
                stick_cases += ka >= 0
                va, vb = np.array([float(x) for x in ta[4:]]), np.array([float(x) for x in tb_[4:]])
                dist_a = float(np.dot(va[8:11], va[:3]) - va[11])         # the ground plane seen from the new position: invariant to where the contact sits on it
                dist_b = float(np.dot(vb[8:11], vb[:3]) - vb[11])
                ok = (fa_ == fb_ and float(np.abs(va[:6] - vb[:6]).max()) < 5e-4 and abs(va[6] - vb[6]) < 2e-3 and abs(va[7] - vb[7]) < 2e-3 and
                      float(np.abs(va[8:11] - vb[8:11]).max()) < 1e-3 and abs(dist_a - dist_b) < 1e-3)
                soft_bad += ok and not (support_ok and stick_ok)
                bad += not ok
                flag_bad += fa_ != fb_
                if not ok and bad <= 3:
                    print("PHYSICS DIFF", bsp, a, b)
        print(f"[compiled OpenCE biped_update_physics vs bipmove] {total} ticks ({stick_cases} stuck to a climbable neighbour), {bad} differences, {flag_bad} with different out flags; support / stick surface ids differ on {soft_bad} ticks whose planes agree (near equal normals tie)")
        self.assertLessEqual(bad * 200, total, "more than 0.5% of the physics ticks differ")
        self.assertLessEqual(soft_bad * 50, total)
        self.assertGreater(stick_cases, 20)



    # fields shared by the stateless case generators below
    SCALES = (-0.5, -0.9, 1.25, 0.5, 0.9, 0.65)
    CLIMB_BSPS = (("a10", "a10a"), ("a10", "a10e"), ("d40", "d40f"))      # BSPs with climbable surfaces and neighbours (a10e 912 entries, d40f 798, a10a 240)

    def run_cases(self, map_name, bsp, lines_oce, lines_mine, tag, model, vel_tol=2e-3):
        """Run paired P lines, return (list of p_compare dicts, oracle lines, port lines)."""
        la, lb = self.run_pair(map_name, bsp, "".join(lines_oce), "".join(lines_mine), tag)
        return [self.p_compare(a, b, model, vel_tol) for a, b in zip(la, lb)], la, lb

    def flag_cases(self, map_name, bsp, count, seed, model):
        """P cases that set what the first suite never did: crouch_velocity != 0 and every in_flags bit (flying 16, absolute movement 32, no collision 64, dead 128,
        pass through bipeds 256, with climb 512 / airborne 1 / slipping 2 / crouched 4 / trying to stand 8). Returns (oracle lines, port lines, category per case)."""
        dcc, dcm_path = files(map_name, bsp)
        _, planes = read_dcc(dcc)
        dcm = cf.Dcm(dcm_path.read_bytes())
        rng = random.Random(seed)
        names = ("crouch_velocity", "flying", "absolute", "no_collision", "dead", "pass_through", "combo")
        theirs, mine, cats = [], [], []
        for i in range(count):
            cat = names[i % len(names)]
            sid = rng.randrange(dcm.ns)
            n, d = surface_plane(dcm, planes, sid)
            pts = [dcm.vertex(v) for v in dcm.surface(sid)[4]]
            c = [sum(p[k] for p in pts) / len(pts) for k in range(3)]
            lift = 0.2 + rng.uniform(-0.01, 0.15)
            pos = [c[0] + n[0] * lift + rng.uniform(-0.3, 0.3), c[1] + n[1] * lift + rng.uniform(-0.3, 0.3), c[2] + n[2] * lift + rng.uniform(0.0, 0.2)]
            ang = rng.uniform(0, 6.2831853)
            pitch = rng.uniform(-1.0, 1.0)
            forward = [float(np.cos(ang)), float(np.sin(ang)), 0.0]
            aiming = [float(np.cos(ang) * np.cos(pitch)), float(np.sin(ang) * np.cos(pitch)), float(np.sin(pitch))]
            speed = rng.choice([0.0, 3e-5, 2e-4, 5e-4, 2e-3, rng.uniform(0.0, 0.05)])  # tiny movement vectors: normalize3 leaves a vector shorter than 1e-4 alone (not 1e-4 itself: a coin flip)
            md = [speed, rng.uniform(-0.03, 0.03) * rng.randrange(2), rng.uniform(-0.03, 0.03) * rng.randrange(2)]
            vel = [rng.uniform(-0.03, 0.03), rng.uniform(-0.03, 0.03), rng.uniform(-0.06, 0.02)]
            in_flags = {"crouch_velocity": rng.choice([0, 1, 1, 2, 4 | 8, 512]), "flying": 16 | rng.choice([0, 1]), "absolute": 32 | rng.choice([0, 1, 512]),
                        "no_collision": 64 | rng.choice([0, 1, 512]), "dead": 128 | rng.choice([0, 1, 1, 512]), "pass_through": 256 | rng.choice([0, 1]),
                        "combo": rng.randrange(1024)}[cat]
            if in_flags & 16:
                in_flags &= ~(1 << 7)                               # OpenCE clears the flying bit of a dead biped before it gets here
            cv = rng.choice([0.0, rng.uniform(0.004, 0.03), -rng.uniform(0.004, 0.03)]) if cat in ("crouch_velocity", "combo") else rng.choice([0.0, 0.0, 0.012])
            height = rng.choice([0.0, 0.0, 0.3]) if cat != "flying" else 0.0
            player = int(height > 0 and rng.random() < 0.7)
            width = rng.choice([0.2, 0.18])
            acc = rng.choice([REAL_MAX, 0.0107]) if not in_flags & 16 else 0.0107
            gn = n if rng.random() < 0.6 else [0.0, 0.0, 1.0]
            gd = d if gn is n else -256.0
            args = (in_flags, pos, forward, aiming, vel, cv, md, rng.choice([0.0, 0.0, 0.3]), acc, 0.0053, height, width, REAL_MAX, 0.0, rng.choice([0.5, 0.70710677]),
                    self.SCALES, gn, gd)
            theirs.append(p_line(*args, -1, 0.7, 0.2, player))
            mine.append(p_line(*args, -1, 0.7, 0.2, player))
            cats.append(cat)
        return theirs, mine, cats

    def test_physics_flags_equal_compiled_opence(self):
        """crouch_velocity != 0 and in_flags 16 / 32 / 64 / 128 / 256 (flying, absolute movement, no collision, dead, pass through bipeds) and combinations against the
        compiled biped_update_physics. Airborne ticks (gravity, air acceleration) must agree on the velocity to 1e-5, not the 2e-3 of the ground ticks: a 1% gravity error is 3.6e-5."""
        total = bad = vel_bad = 0
        per_cat = {}
        worst = 0.0
        for map_name, bsp in (("a10", "a10a"), ("b30", "b30a")):
            model = cf.build_model(real_bsp(map_name, bsp))
            tx, mx, cats = self.flag_cases(map_name, bsp, 3500 * SCALE, 21, model)
            res, la, lb = self.run_cases(map_name, bsp, tx, mx, "flags", model)
            for r, cat, a, b in zip(res, cats, la, lb):
                total += 1
                per_cat.setdefault(cat, [0, 0])[0] += 1
                airborne_free = r["airborne"] and r["ok"]
                if airborne_free:
                    worst = max(worst, r["vel_err"])
                if not r["ok"]:
                    bad += 1
                    per_cat[cat][1] += 1
                    if bad <= 3:
                        print("FLAGS DIFF", bsp, cat, a, b)
                elif airborne_free and r["vel_err"] > 1e-5:
                    vel_bad += 1
                    per_cat[cat][1] += 1
                    if vel_bad <= 3:
                        print("FLAGS VELOCITY", bsp, cat, a, b)
        print(f"[compiled OpenCE biped_update_physics, flags and crouch velocity] {total} ticks, {bad} differences, {vel_bad} airborne ticks with velocity error over 1e-5 "
              f"(worst {worst:.2e}); per category (ticks, differing): {per_cat}")
        self.assertLessEqual(bad * 200, total, "more than 0.5% of the flag ticks differ")
        self.assertLessEqual(vel_bad * 200, total, "airborne velocities differ from OpenCE by more than 1e-5")

    def test_climbable_approach_equals_compiled_opence(self):
        """Surfaces with the climbable flag approached with every facing: the support rule's walkable branch (bipeds.c:2823, facing.n > 0.5 is not chosen) and the DEAD term."""
        total = bad = supported = 0
        for map_name, bsp in self.CLIMB_BSPS:
            dcc, dcm_path = files(map_name, bsp)
            _, planes = read_dcc(dcc)
            dcm = cf.Dcm(dcm_path.read_bytes())
            model = cf.build_model(real_bsp(map_name, bsp))
            climbable = [s for s in range(dcm.ns) if dcm.surface(s)[1] & 4]
            if len(climbable) < 3:
                continue
            rng = random.Random(77)
            tx, mx = [], []
            for i in range(1500 * SCALE):
                sid = rng.choice(climbable)
                n, d = surface_plane(dcm, planes, sid)
                ring = [np.array(dcm.vertex(v)) for v in dcm.surface(sid)[4]]
                weights = np.array([rng.random() + 0.05 for _ in ring])
                pt = sum(w * v for w, v in zip(weights, ring)) / weights.sum()
                width = 0.2
                lift = width * rng.uniform(0.99, 1.04)
                pos = [float(pt[k] + n[k] * lift) for k in range(3)]
                horizontal = float(np.hypot(n[0], n[1]))
                base = float(np.arctan2(n[1], n[0])) if horizontal > 1e-3 else rng.uniform(0, 6.28)
                ang = base + rng.uniform(0, 6.2831853)           # n . facing sweeps -1 .. 1, the 0.5 threshold included
                into = rng.uniform(0.005, 0.04)
                vel = [-n[0] * into, -n[1] * into, -n[2] * into]
                md = [rng.uniform(0.0, 0.04), rng.uniform(-0.02, 0.02), 0.0]
                in_flags = rng.choice([1, 1, 0, 128 | 1, 128, 512 | 1])
                gn = n if rng.random() < 0.5 else [0.0, 0.0, 1.0]
                if i % 2 == 0 and horizontal > 0.3:
                    # standing against the surface (ground branch, ground plane = the surface) facing so that n . facing is 0.3 .. 0.8: the 0.5 rule of bipeds.c:2823
                    # only sees the facing the ground branch computes (the airborne branch leaves it zero)
                    ang = base + rng.choice([-1.0, 1.0]) * float(np.arccos(min(1.0, rng.uniform(0.3, 0.8) / horizontal)))
                    in_flags, gn, md = rng.choice([0, 0, 128]), n, [rng.uniform(0.005, 0.04), 0.0, 0.0]
                forward = [float(np.cos(ang)), float(np.sin(ang)), 0.0]
                args = (in_flags, pos, forward, forward, vel, 0.0, md, 0.0, REAL_MAX if in_flags & 1 == 0 else 0.0107, 0.0053, 0.0, width, REAL_MAX, 0.0, 0.5, self.SCALES,
                        gn, d if gn is n else -256.0)
                tx.append(p_line(*args, -1))
                mx.append(p_line(*args, -1))
            res, la, lb = self.run_cases(map_name, bsp, tx, mx, "climbable", model)
            for j, (r, a, b) in enumerate(zip(res, la, lb)):
                total += 1
                supported += int(a.split()[2]) >= 0
                if not (r["ok"] and r["support_ok"]):
                    bad += 1
                    if bad <= 3:
                        print("CLIMBABLE DIFF", bsp, "IN", mx[j].strip(), "OCE", a, "PORT", b)
        print(f"[compiled OpenCE support rule on climbable surfaces] {total} ticks, {supported} with a support surface, {bad} differences")
        self.assertGreater(total, 1000)
        self.assertGreater(supported, total // 10, "the cases must reach the walkable branch")
        self.assertLessEqual(bad * 200, total)

    def test_stick_boundaries_equal_compiled_opence(self):
        """bipeds.c:2637 stick surface near its limits: velocity . neighbour normal around 1.6 / 30, the distance to the neighbour plane around the +-0.5 width windows, the edge
        distance around 2 widths. Exact velocity through absolute movement (in_flags 32), hovering beside a ring edge: climbers (512) over every edge, others over climbable ones."""
        total = bad = stuck = stuck_climber = 0
        for map_name, bsp in self.CLIMB_BSPS:
            dcc, dcm_path = files(map_name, bsp)
            _, planes = read_dcc(dcc)
            dcm = cf.Dcm(dcm_path.read_bytes())
            raw = real_bsp(map_name, bsp)
            model = cf.build_model(raw)
            truth = neighbour_truth(raw, model)
            all_edges, i = [], 0
            for sid in range(dcm.ns):
                for k in range(len(dcm.surface(sid)[4])):
                    if truth[i] >= 0:
                        all_edges.append((sid, int(truth[i]), k))
                    i += 1
            climb_edges = [(row[0], e[0], e[1]) for row in dcm.climb() for e in row[1]]
            rng = random.Random(9)
            tx, mx = [], []
            width = 0.2
            for i in range(3000 * SCALE):
                climber = i % 2 == 0
                sid, nb, k = rng.choice(all_edges if climber else climb_edges)
                ds, dn = dcm.surface(sid), dcm.surface(nb)
                ns_, _ = surface_plane(dcm, planes, sid)
                nn, _ = surface_plane(dcm, planes, nb)
                a = np.array(dcm.vertex(ds[4][k])), np.array(dcm.vertex(ds[4][(k + 1) % ds[2]]))
                edge_pt = a[0] + (a[1] - a[0]) * rng.uniform(0.1, 0.9)
                u1, u2 = rng.uniform(1.0, 1.6), rng.choice([rng.uniform(0.2, 2.4), 1.5 + rng.uniform(-0.03, 0.03), 0.5 + rng.uniform(-0.03, 0.03), 1.0 + rng.uniform(-0.03, 0.03)])
                pos = [float(edge_pt[j] + ns_[j] * width * u1 + nn[j] * width * u2) for j in range(3)]
                limit = 1.6 / 30.0
                vd = rng.choice([limit * (1 + rng.uniform(-0.02, 0.02)), limit * (1 + rng.uniform(-0.2, 0.2)), rng.uniform(0.0, 0.1), limit * (1 + rng.choice([-1, 1]) * 1e-3)])
                vel_dir = nn if rng.random() < 0.8 else [x + rng.uniform(-0.3, 0.3) for x in nn]
                mag = float(np.linalg.norm(vel_dir))
                vhat = [x / mag for x in vel_dir]
                scale = vd / float(np.dot(nn, vhat))
                md = [x * scale for x in vhat]                      # velocity . nn == vd exactly
                in_flags = 32 | (512 if climber else 0)
                args = (in_flags, pos, [1.0, 0.0, 0.0], [1.0, 0.0, 0.0], [0.0, 0.0, 0.0], 0.0, md, 0.0, REAL_MAX, 0.0053, 0.0, width, REAL_MAX, 0.0, 0.5, self.SCALES,
                        [0.0, 0.0, 1.0], -256.0)
                tx.append(p_line(*args, model.order[sid]))
                mx.append(p_line(*args, sid))
            res, la, lb = self.run_cases(map_name, bsp, tx, mx, "stickb", model)
            for j, (r, a, b) in enumerate(zip(res, la, lb)):
                total += 1
                stuck += r["stuck"]
                stuck_climber += r["stuck"] and j % 2 == 0
                if not (r["ok"] and r["stick_ok"]):
                    bad += 1
                    if bad <= 3:
                        print("STICK BOUNDARY DIFF", bsp, "climber" if j % 2 == 0 else "walker", "IN", mx[j].strip(), "OCE", a, "PORT", b)
        print(f"[compiled OpenCE stick surface near its limits] {total} ticks, {stuck} stuck ({stuck_climber} climbers), {bad} differences")
        self.assertGreater(stuck, 200 * SCALE, "the cases must exercise the stick surface")
        self.assertGreater(stuck_climber, 50 * SCALE)
        self.assertLessEqual(bad * 200, total)


    def synth_run(self, scene, name, lines):
        """Case lines on a synthetic scene: the compiled OpenCE oracle over the scene's raw tables (OCEB) against bipmove over its .dcc / .dcm."""
        d = tmp() / name
        d.mkdir(exist_ok=True)
        scene.write(d, name)
        oceb = d / f"{name}.oceb"
        oceb.write_bytes(fx.oceb_bytes(scene.sbsp()))
        case = d / "cases.txt"
        case.write_text("".join(lines))
        ra = subprocess.run([str(self.oracle()), str(oceb), str(case)], capture_output=True, text=True)
        self.assertEqual(ra.returncode, 0, ra.stderr)
        rb = run("golden", d / f"{name}.dcc", d / f"{name}.dcm", case)
        self.assertEqual(rb.returncode, 0, rb.stdout + rb.stderr)
        return ra.stdout, rb.stdout

    def test_gentle_creases_equal_compiled_opence(self):
        """Neighbouring surfaces whose planes differ by 0.06 to 0.57 degrees (|n0 x n1|^2 between 1e-6 and 1e-4: line_from_planes3d gives no crease line below 1e-4):
        a pill that touches both and moves on is clipped to the planes only. Moves start on the edge between the two, 1 to 1.3 widths off the mean plane."""
        total = clean = bad = 0
        for map_name, bsp in (("a30", "a30_a"), ("c20", "c20_3"), ("b30", "b30a")):
            dcc, dcm_path = files(map_name, bsp)
            _, planes = read_dcc(dcc)
            dcm = cf.Dcm(dcm_path.read_bytes())
            raw = real_bsp(map_name, bsp)
            model = cf.build_model(raw)
            found = []
            for e in raw.edge.tolist():
                s0, s1 = e[4], e[5]
                if s0 == s1:
                    continue
                n0, _ = surface_plane(dcm, planes, model.new[s0])
                n1, _ = surface_plane(dcm, planes, model.new[s1])
                if 1.05e-3 < float(np.linalg.norm(np.cross(n0, n1))) < 9.5e-3:
                    found.append((e, n0, n1))
            self.assertGreater(len(found), 100, bsp)
            rng = random.Random(1)
            verts = raw.vert["p"]
            lines, w = [], 0.2
            for i in range(2500 * SCALE):
                e, n0, n1 = rng.choice(found)
                p0, p1 = verts[e[0]], verts[e[1]]
                mid = np.array(n0) + np.array(n1)
                mid /= np.linalg.norm(mid)
                pos = p0 + (p1 - p0) * rng.uniform(0.1, 0.9) + mid * w * rng.uniform(1.0, 1.3)
                ang = rng.uniform(0, 6.2831853)
                sp = rng.uniform(0.02, 0.08)
                lines.append("T %.9g %.9g %.9g 0 %.9g\n" % (*pos, w))
                lines.append("M %.9g %.9g %.9g %.9g %.9g %.9g 0 %.9g 16\n" % (*pos, sp * np.cos(ang), sp * np.sin(ang), -rng.uniform(0.0, 0.05), w))
            case_file = tmp() / f"{bsp}.creases"
            case_file.write_text("".join(lines))
            theirs = subprocess.run([str(self.oracle()), str(dump_oceb(map_name, bsp)), str(case_file)], capture_output=True, text=True)
            self.assertEqual(theirs.returncode, 0, theirs.stderr)
            mine = run("golden", dcc, dcm_path, case_file)
            self.assertEqual(mine.returncode, 0, mine.stdout + mine.stderr)
            a, b = self.parse(theirs.stdout), self.parse(mine.stdout)
            self.assertEqual(len(a), len(lines) // 2)
            self.assertEqual(len(b), len(lines) // 2)
            for (da, ra), (db, rb) in zip(a, b):
                total += 1
                if da > 1e-4 or db > 1e-4:
                    continue                      # starts inside a feature: t = 0 ties (docs/archive/reference/ASSETS.md)
                clean += 1
                dp, dv = float(np.linalg.norm(ra[1] - rb[1])), float(np.linalg.norm(ra[2] - rb[2]))
                bad += not (ra[0] == rb[0] and dp < 2e-4 and dv < 2e-4)
        print(f"[compiled OpenCE, gentle creases] {total} moves, {clean} clean starts, {bad} differences")
        self.assertGreater(clean, 1000 * SCALE)
        self.assertLessEqual(bad * 500, clean)

    def test_fix_pill_nudge_equals_compiled_opence(self):
        """collision_fix_pill_nudge_collision (collisions.c:1915): the contact of the ground probe lies in solid space (a thin solid sheet without surfaces just above the
        floor's expanded plane), so the contact is backed out in steps of 1/32 of the probe. None of 36,000 fix_pill repairs on real maps iterates that loop."""
        scene = fx.SheetRoom()
        rng = random.Random(8)
        lines = []
        for i in range(400 * SCALE):
            lines.append("F %.9g %.9g %.9g %.9g %.9g %.9g\n" % (rng.uniform(-2.5, 2.5), rng.uniform(-2.5, 2.5), rng.uniform(-0.05, 0.12), rng.choice([0.5, 1.0, 2.0]), 0.0, 0.2))
        ta, tb_ = self.synth_run(scene, "sheet", lines)
        nudged = bad = 0
        for src, a, b in zip(lines, ta.splitlines(), tb_.splitlines()):
            x = a.split()
            y = b.split()
            pa, pb = np.array([float(v) for v in x[2:5]]), np.array([float(v) for v in y[2:5]])
            nudged += x[1] == "1" and pa[2] > 0.2 + 1e-3 and float(src.split()[3]) < pa[2]
            bad += x[1] != y[1] or float(np.linalg.norm(pa - pb)) > 2e-3
        print(f"[compiled OpenCE collision_fix_pill nudge] {len(lines)} repairs, {nudged} backed out of the sheet, {bad} differences")
        self.assertGreater(nudged, len(lines) // 4)
        self.assertEqual(bad, 0)


    def test_plane_intersections_equal_compiled_opence(self):
        """line_from_planes3d / point_from_planes3d (the crease line and corner point of collision_move_point) against OpenCE's compiled functions, with plane pairs
        whose |n0 x n1|^2 straddles the 1e-4 refusal limit (the real maps never clip a pill to two planes that parallel, see the gentle crease test) and triples around the
        1e-4 triple product limit."""
        rng = random.Random(12)

        def unit(v):
            return v / np.linalg.norm(v)

        def plane():
            n = unit(np.array([rng.gauss(0, 1) for _ in range(3)]))
            return n, rng.uniform(-30, 30)

        lines, kinds = [], []
        for i in range(3000 * SCALE):
            n0, d0 = plane()
            if i % 3 == 0:
                n1, d1 = plane()                                   # generic
            else:                                                  # |n0 x n1| = sin(angle) from 5e-4 to 0.05, parallel or anti-parallel
                axis = unit(np.cross(n0, unit(np.array([rng.gauss(0, 1) for _ in range(3)]))))
                angle = math.exp(rng.uniform(math.log(5e-4), math.log(0.05)))
                n1 = unit(n0 * math.cos(angle) + axis * math.sin(angle))
                if rng.random() < 0.5:
                    n1 = -n1
                d1 = rng.uniform(-30, 30)
            lines.append("L %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n" % (*n0, d0, *n1, d1))
            kinds.append("L")
            n2, d2 = plane() if i % 2 else (unit(n0 + (n1 - n0) * rng.uniform(0.3, 3.0) + 0.01 * np.array([rng.gauss(0, 1) for _ in range(3)])), rng.uniform(-30, 30))
            lines.append("K %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n" % (*n0, d0, *n1, d1, *n2, d2))
            kinds.append("K")
        dcc, dcm_path = files("a10", "a10a")
        case_file = tmp() / "planes.txt"
        case_file.write_text("".join(lines))
        theirs = subprocess.run([str(self.oracle()), str(dump_oceb("a10", "a10a")), str(case_file)], capture_output=True, text=True)
        self.assertEqual(theirs.returncode, 0, theirs.stderr)
        mine = run("golden", dcc, dcm_path, case_file)
        self.assertEqual(mine.returncode, 0, mine.stdout + mine.stderr)
        la, lb = theirs.stdout.splitlines(), mine.stdout.splitlines()
        self.assertEqual(len(la), len(lines))
        self.assertEqual(len(lb), len(lines))
        accepted = refused = bad = near_limit = 0
        for src, kind, a, b in zip(lines, kinds, la, lb):
            x, y = a.split(), b.split()
            self.assertEqual(x[0], kind)
            if x[1] != y[1]:
                v = [float(t) for t in src.split()[1:]]
                if kind == "L":
                    n0, n1 = np.array(v[0:3]), np.array(v[4:7])
                    limit_distance = abs(float(np.dot(np.cross(n0, n1), np.cross(n0, n1))) / 1e-4 - 1.0)
                else:
                    n0, n1, n2 = np.array(v[0:3]), np.array(v[4:7]), np.array(v[8:11])
                    limit_distance = abs(abs(float(np.dot(np.cross(n0, n1), n2))) / 1e-4 - 1.0)
                if limit_distance < 1e-3:
                    near_limit += 1                                 # float noise decides a value within 0.1% of the limit
                    continue
                bad += 1
                if bad <= 3:
                    print("PLANES DIFF", src.strip(), a, b)
                continue
            if x[1] == "0":
                refused += 1
                continue
            accepted += 1
            pa, pb = np.array([float(t) for t in x[2:]]), np.array([float(t) for t in y[2:]])
            scale = max(1.0, float(np.abs(pa).max()))
            if float(np.abs(pa - pb).max()) > 2e-3 * scale:
                bad += 1
                if bad <= 3:
                    print("PLANES VALUE DIFF", src.strip(), a, b)
        print(f"[compiled OpenCE line / point from planes] {len(lines)} cases, {accepted} accepted, {refused} refused, {near_limit} within 0.1% of the limit (skipped), {bad} differences")
        self.assertGreater(accepted, 1000)
        self.assertGreater(refused, 1000)
        self.assertEqual(bad, 0)

    def test_fix_pill_equals_compiled_opence(self):
        """collision_fix_pill (the spawn / teleport repair: 17 offsets, ground probe, fallback) against the OpenCE function."""
        total = bad = moved = 0
        for map_name, bsp in (("a10", "a10a"), ("b30", "b30a"), ("d20", "d20_hangar")):
            dcc, dcm_path = files(map_name, bsp)
            text, specs = self.cases(map_name, bsp, 2500 * SCALE, 77)
            lines = []
            rng = random.Random(3)
            for pos, vel, height, radius in specs:
                dist = rng.choice([0.25, 0.5, 1.0, 2.0])      # 2.0: the fallback probe often ends inside solid space and collision_fix_pill_nudge_collision backs out (44 of 6000 on a10a)
                p = [pos[0], pos[1], pos[2] - rng.uniform(0.0, 0.6)]
                lines.append("F %.9g %.9g %.9g %.9g %.9g %.9g\n" % (*p, dist, height, radius))
            case_file = tmp() / f"{bsp}.fixpill"
            case_file.write_text("".join(lines))
            theirs = subprocess.run([str(self.oracle()), str(dump_oceb(map_name, bsp)), str(case_file)], capture_output=True, text=True)
            self.assertEqual(theirs.returncode, 0, theirs.stderr)
            mine = run("golden", dcc, dcm_path, case_file)
            self.assertEqual(mine.returncode, 0, mine.stdout + mine.stderr)
            for src, a, b in zip(lines, theirs.stdout.splitlines(), mine.stdout.splitlines()):
                ta, tb_ = a.split(), b.split()
                total += 1
                p0 = np.array([float(x) for x in src.split()[1:4]])
                pa, pb = np.array([float(x) for x in ta[2:5]]), np.array([float(x) for x in tb_[2:5]])
                moved += float(np.linalg.norm(pa - p0)) > 1e-4
                if ta[1] != tb_[1] or float(np.linalg.norm(pa - pb)) > 2e-3:
                    bad += 1
                    if bad <= 3:
                        print("FIX_PILL DIFF", bsp, src.strip(), a, b)
        print(f"[compiled OpenCE collision_fix_pill vs bipmove] {total} bases, {moved} had to move, {bad} differences")
        self.assertLessEqual(bad * 100, total)
        self.assertGreater(moved, total // 10)


def neighbour_truth(raw, model):
    """int32 per ring entry in .dcm surface order: the .dcm id of OpenCE's edge->surface_indices[!reverse] (bipeds.c:2691), -1 for none."""
    rings = cf.rings_of(raw)
    edges = raw.edge.tolist()
    out = []
    for s in model.order:
        for (e, rev, _, _) in rings[s]:
            t = edges[e][4 + (0 if rev else 1)]
            out.append(model.new[t] if 0 <= t < len(model.order) else -1)
    return np.array(out, dtype="<i4")


class ActorTests(unittest.TestCase):
    def test_actor_step_in_flags(self):
        """bipmove_actor_step keeps ABSOLUTE_MOVEMENT, derives CROUCHED from crouch != 0 and only then TRYING_TO_STAND (bipeds.c:3956), ignores a CROUCHED from the caller."""
        dcc, dcm = files("a10", "a10a")
        verdict(self, run("actorflags", dcc, dcm), "actor in_flags")


class NeighbourTests(unittest.TestCase):
    """climbs_anything bipeds stick to the neighbour across ANY ring edge (bipeds.c:2709): bipmove_surface_neighbour (the .dcm 'neigh' table for the edges a vertex
    pair cannot give, a sphere query at the edge middle for the rest) against the neighbours of the raw edge records, EVERY ring edge."""

    BSPS = (("a10", "a10a"), ("a30", "a30_a"), ("b30", "b30a"), ("c10", "c10_interiord"), ("d40", "d40h"))

    def check(self, map_name, bsp):
        dcc, dcm = files(map_name, bsp)
        raw = real_bsp(map_name, bsp)
        model = cf.build_model(raw)
        truth = tmp() / f"{bsp}.neigh"
        truth.write_bytes(neighbour_truth(raw, model).tobytes())
        r = run("neighbours", dcc, dcm, truth)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        return r.stdout.strip().splitlines()[-1]

    @staticmethod
    def every_bsp():
        out = []
        for m in MAPS:
            d = BUILD / m
            if not (d / "tags.pak").exists():
                continue
            index, pak = cc.read_index(d), cc.read_pak(d)
            out += [(m, index[i][1].replace("\\", "/").split("/")[-1]) for i, (cls, _) in sorted(pak.items()) if cls == "sbsp"]
        return out

    def test_every_ring_edge_neighbour(self):
        """5 BSPs by default (the ones with the most table rows and the sky boxes), all 68 with BIPMOVE_FULL=1 (about 30 s)."""
        for map_name, bsp in (self.every_bsp() if FULL else self.BSPS):
            print(f"[neighbours {bsp}] {self.check(map_name, bsp)}")

    def test_table_is_the_complete_disambiguation(self):
        """The writer lists a ring edge unless exactly one other surface runs the edge backwards over its two vertices and that surface is the true neighbour."""
        dcc, dcm_path = files("a10", "a10a")
        dcm = cf.Dcm(dcm_path.read_bytes())
        self.assertEqual(dcm.h["version"], 2)
        raw = real_bsp("a10", "a10a")
        model = cf.build_model(raw)
        listed = {(sid, k): nb for sid, row in dcm.neigh() for nb, k, _ in row}
        self.assertEqual(len(listed), sum(len(r) for _, r in model.neigh))
        self.assertGreater(len(listed), 0)
        truth = neighbour_truth(raw, model)
        i = 0
        for sid, s in enumerate(model.order):
            ring = dcm.surface(sid)[4]
            for k in range(len(ring)):
                if (sid, k) in listed:
                    nb = listed[(sid, k)]
                    self.assertEqual(-1 if nb == 0xFFFF else nb, truth[i])
                i += 1

class WalkTests(unittest.TestCase):
    """Paired straight walks: the OpenCE mover (one sphere, ground branch) against the current coll_slide_height + coll_ground on the same legal starts."""

    # Recorded agreement (measured 2026-10-21 on the first run). The guards sit a little outside the measured values; they are regression guards, not fidelity claims.
    # K2 (2026-10-21): the comparator coll_slide_height lost its step-up redo, so on a10a (stairs, cryo rim) the OpenCE mover climbs where the plain slide stops: agreement 0.78 -> 0.737.
    EXPECT = {"a10a": (0.70, 0.05), "a30_a": (0.90, 0.03), "b30a": (0.92, 0.03)}

    def test_paired_walks(self):
        for (map_name, bsp), (min_within, max_less) in zip((("a10", "a10a"), ("a30", "a30_a"), ("b30", "b30a")), self.EXPECT.values()):
            dcc, dcm = files(map_name, bsp)
            r = run("walk", dcc, dcm, 3000 * SCALE, 60, 0.5)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            line = [ln for ln in r.stdout.splitlines() if ln.startswith("WALK")][0]
            print(f"[walk {bsp}] {line}")
            m = re.search(r"WALK (\d+) walks.*port (\d+) oce (\d+); oce vs port within 10%: (\d+) \(([\d.]+)%\), oce less (\d+) \(([\d.]+)%\), oce more (\d+) \(([\d.]+)%\)", line)
            self.assertTrue(m, line)
            walks, port_stuck, oce_stuck = int(m.group(1)), int(m.group(2)), int(m.group(3))
            self.assertGreater(walks, 1000, bsp)
            self.assertGreaterEqual(float(m.group(5)) / 100, min_within, f"{bsp} agreement")
            self.assertLessEqual(float(m.group(7)) / 100, max_less, f"{bsp}: OpenCE makes much less progress than the port")
            self.assertLessEqual(oce_stuck, port_stuck, f"{bsp}: OpenCE sticks more than the port")

    def test_step_up_places(self):
        """The 140 a10a places where the redo succeeded: 84 have an OpenCE legal rest; the OpenCE mover (no step-up code) walks over most of them."""
        dcc, dcm = files("a10", "a10a")
        places = ROOT / "tests/data/stepup_places_a10a.txt"
        results = {}
        for ticks in (4, 8, 15, 30):
            r = run("stepup", dcc, dcm, places, ticks, 0.5)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            line = [ln for ln in r.stdout.splitlines() if ln.startswith("STEPUP")][0]
            print(f"[step-up places, {ticks} ticks] {line}")
            m = re.search(r"STEPUP (\d+) places \((\d+) without an OpenCE legal rest\), (\d+) legal.*both pass (\d+), port \(with the redo\) only (\d+), OpenCE only (\d+), neither (\d+)", line)
            self.assertTrue(m, line)
            results[ticks] = tuple(int(x) for x in m.groups())
        total, skipped, legal, both, port_only, oce_only, neither = results[8]
        self.assertEqual((total, legal), (140, 84))
        self.assertGreaterEqual(both + oce_only, 50, "OpenCE passes fewer step-up places than recorded")
        self.assertLessEqual(port_only, 5)


class BenchTests(unittest.TestCase):
    def test_benchmark(self):
        """Host numbers (x86-64 TSC, one core): microseconds per move, free and blocked, against the current path. No threshold: the Dreamcast cost is not these numbers."""
        dcc, dcm = files("a10", "a10a")
        r = run("bench", dcc, dcm, 200 * SCALE, 60, 0.7071)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        print(r.stdout.strip())
        self.assertIn("OpenCE mover", r.stdout)



# Mutations of src/bipmove.c that the compiled-OpenCE comparisons must notice (the reviewer's survivors of the first suite plus the cheaper ones). Each is
# (name, [(old, new, occurrences)]): the exact text, what replaces it, how many times it occurs (all are replaced).
MUTANTS = [
    ("crouch_velocity_dropped", [("    velocity[2] += p->crouch_velocity;", "    ;", 1)]),
    ("walkable_facing_0.6", [("c->plane.n[0] * facing[0] + c->plane.n[1] * facing[1] > 0.5f", "c->plane.n[0] * facing[0] + c->plane.n[1] * facing[1] > 0.6f", 1)]),
    ("dead_term_dropped", [("int walkable = !(in_flags & BIPMOVE_IN_DEAD) && (climbing ||", "int walkable = (climbing ||", 1)]),
    ("stick_vdot_limit_1_over_30", [("best_velocity_dot <= 1.6f / BIPMOVE_TICKS_PER_SECOND", "best_velocity_dot <= 1.0f / BIPMOVE_TICKS_PER_SECOND", 1)]),
    ("stick_width_window_0.25", [("> p->width * -0.5f", "> p->width * -0.25f", 2)]),
    ("gravity_x1.01", [("BIPMOVE_GRAVITY;", "BIPMOVE_GRAVITY * 1.01f;", 2)]),
    ("normalize_epsilon_1e-3", [("    if (!(REAL_EPSILON > fabsf(m))) {\n        float inv = shz_invf(m);\n        v[0] *= inv;", "    if (!(0.001f > fabsf(m))) {\n        float inv = shz_invf(m);\n        v[0] *= inv;", 1)]),
    ("line_from_planes_epsilon_1e-6", [("    float det = mag2(dir);\n    if (fabsf(det) < REAL_EPSILON)", "    float det = mag2(dir);\n    if (fabsf(det) < 0.000001f)", 1)]),
    ("fix_pill_nudge_step_0.0625", [("collision->t - 0.03125f", "collision->t - 0.0625f", 1)]),
]


class MutationTests(unittest.TestCase):
    """Every mutant above must make at least one compiled-OpenCE test fail (BIPMOVE_MUTATE=1 runs them: one compile and one pass of the oracle tests each, minutes;
    BIPMOVE_MUTANTS=name1,name2 picks some). The same text edits are what the first reviewer hand-applied."""

    SUITE = ("test_moves_equal_compiled_opence", "test_physics_equals_compiled_opence", "test_physics_flags_equal_compiled_opence",
             "test_climbable_approach_equals_compiled_opence", "test_stick_boundaries_equal_compiled_opence", "test_walkers_equal_compiled_opence",
             "test_fix_pill_equals_compiled_opence", "test_gentle_creases_equal_compiled_opence", "test_fix_pill_nudge_equals_compiled_opence",
             "test_plane_intersections_equal_compiled_opence")

    @unittest.skipUnless(os.environ.get("BIPMOVE_MUTATE"), "set BIPMOVE_MUTATE=1 to run the mutation tests")
    def test_every_mutant_is_killed(self):
        global BIPMOVE_SRC, _EXE
        wanted = set(filter(None, os.environ.get("BIPMOVE_MUTANTS", "").split(",")))
        original = Path(BIPMOVE_SRC).read_text(encoding="utf-8").replace("\r\n", "\n")
        survivors = []
        saved = (BIPMOVE_SRC, _EXE)
        try:
            for name, edits in MUTANTS:
                if wanted and name not in wanted:
                    continue
                text = original
                for old, new, count in edits:
                    self.assertEqual(text.count(old), count, f"{name}: {old!r} occurs {text.count(old)} times")
                    text = text.replace(old, new)
                path = tmp() / f"bipmove_mutant_{name}.c"
                path.write_text(text, encoding="utf-8")
                BIPMOVE_SRC, _EXE = str(path), None
                suite = unittest.TestSuite(CompiledOpenCETests(t) for t in self.SUITE)
                result = unittest.TestResult()
                suite.run(result)
                killed = len(result.failures) + len(result.errors)
                print(f"[mutant {name}] killed by {[str(t).split()[0] for t, _ in result.failures + result.errors]}")
                if not killed:
                    survivors.append(name)
        finally:
            BIPMOVE_SRC, _EXE = saved
        self.assertEqual(survivors, [], "mutants the oracle tests do not notice")

if __name__ == "__main__":
    unittest.main()
