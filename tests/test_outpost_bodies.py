"""OUTPOST / FIREFIGHT bot bodies (Halo: DCE DEPARTURE, not OpenCE): the seed rule of src/outpost_bodies.h (CRC-32 = zlib's, HEAD ID, classes, companions,
twins, the walk-ins' 90 / 10), the body rows' tool (tools/assets/outpost_bodies.py) and the FIREFIGHT wiring in src/level.c."""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class Seed(unittest.TestCase):
    def test_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/outpost_bodies_test.c"), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("outpost_bodies_test: ok", out.stdout)
        crcs = dict((l.split()[1] if len(l.split()) == 3 else "", l.split()[-1]) for l in out.stdout.splitlines() if l.startswith("crc "))
        for name, got in crcs.items():
            self.assertEqual(int(got, 16), zlib.crc32(name.encode("ascii")), name)
        walk = next(l for l in out.stdout.splitlines() if l.startswith("walkin 7 3"))
        self.assertEqual(int(walk.split()[-1], 16), zlib.crc32(bytes([7, 0, 3])))
        head = next(l for l in out.stdout.splitlines() if l.startswith("headid REEF"))
        self.assertEqual(head.split()[-1], "%02X" % ((zlib.crc32(b"REEF") >> 16) & 0xFF))

    def test_names_list(self):
        """53's list (tools/assets/outpost_names.json, its own patch): when present, no walk-in name is a companion, and every class has names."""
        p = ROOT / "tools/assets/outpost_names.json"
        if not p.exists():
            self.skipTest("outpost_names.json is 53's patch")
        names = json.loads(p.read_text())["names"]
        self.assertFalse({n["callsign"] for n in names} & {"REEF", "KILN", "QUILL"})
        self.assertEqual({(n["gender"], n["kind"]) for n in names}, {("M", "SP"), ("F", "SP"), ("M", "MAR"), ("F", "MAR")})


class Tables(unittest.TestCase):
    def test_tool_and_header_agree(self):
        import re
        h = read("src/outpost_bodies.h")
        import outpost_bodies as ob
        rows = re.findall(r'\{ "([A-Z ]+)", OB_CLASS_\w+, (\d+|OB_NO_ROW), (\d+) \}', h)
        rows = [r for r in rows if r[1] != "OB_NO_ROW"]   # the Chief's own body has no row
        self.assertEqual([r[0] for r in rows[:len(ob.BODIES)]], [b[0] for b in ob.BODIES])
        self.assertEqual([int(r[1]) for r in rows[:len(ob.BODIES)]], list(range(len(ob.BODIES))))
        self.assertIn("#define OB_ROW_CATALOG 0xFE00u", h)
        self.assertEqual(ob.CATALOG_BODY, 0xFE00)
        bg = read("tools/assets/build_gallery.py")
        self.assertIn("ROW_BODY = 64", bg)
        self.assertIn('base = stats.get("id_base", row_id_base(row_no))', bg)   # a body row keeps its id_base; other rows their own span (5a23074)
        self.assertEqual(ob.ROW_BODY, 64)
        self.assertIn("#define GALLERY_ROW_BODY 64u", read("src/level.c"))

    def test_companions(self):
        h = read("src/outpost_bodies.h")
        for line in ('{ "REEF", OB_MARINE_F_LORRAINE, OB_BLUE },', '{ "KILN", OB_SPARTAN_M, OB_RED },', '{ "QUILL", OB_SPARTAN_F, OB_WHITE },'):
            self.assertIn(line, h)
        allies = read("src/firefight_allies.h")
        self.assertIn("0xff4f8cffu, 0xffe05050u, 0xfff0f0f0u", allies)   # the bot colours the companions use

    def test_marine_cut_data(self):
        d = json.loads(read("tools/assets/outpost_bodies_marine.json"))
        tris = {}
        for p in d["parts"]:
            tris[p["region"]] = tris.get(p["region"], 0) + len(p["tris"])
            self.assertEqual(len(p["positions"]), len(p["uvs"]))
            self.assertEqual(len(p["positions"]), len(p["n0"]))
            self.assertLess(max(max(p["n0"]), max(p["n1"])), 20)
        body = tris["arms"] + tris["legs"] + tris["torso"]
        self.assertEqual([body + tris[h] for h in ("head_marcus", "head_charles", "head_marcus_cap")], [558, 558, 542])


def _sources():
    """The body tool's sources (the Halo 1 ISO of config/config.local, assets_build/a10/models.pak), or a skip reason."""
    import halotags as ht
    assets = Path(os.environ.get("DCE_ASSETS", ROOT / "assets_build"))
    if not ht.config().get("HALO_XISO") or not (assets / "a10" / "models.pak").exists():
        return None, "needs HALO_XISO and assets_build/a10/models.pak"
    import outpost_bodies as ob
    return ob.Sources(assets), None


def _face_agreement(P, T, N):
    """Share of triangles whose (b-a)x(c-a) agrees with the sum of their corners' normals."""
    import numpy as np
    fn = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    return float(np.mean(np.einsum("ij,ij->i", fn, N[T].sum(1)) > 0))


def _dcmd_parts(blob):
    """(shader, vertices p, n, tris) of each part of a DCMD blob, and the env records (None without a table)."""
    import struct
    import numpy as np
    import convert_models as cm
    import env_reflect as er
    nshaders, ngeom, nparts = struct.unpack_from("<3H", blob, 12)
    offs = struct.unpack_from("<9I", blob, 36)
    V = np.frombuffer(blob, cm.VOUT, struct.unpack_from("<I", blob, 20)[0], offs[7])
    I = np.frombuffer(blob, "<u2", struct.unpack_from("<I", blob, 24)[0], offs[8])
    parts = []
    for k in range(nparts):
        sh, _fl, fv, nv, fi, ni = struct.unpack_from("<hHIIII", blob, offs[6] + 40 * k)
        alts = struct.unpack_from("<HH", blob, offs[6] + 40 * k + 32)
        v = V[fv:fv + nv]
        parts.append((sh, v["p"].astype(float), v["n"].astype(float), I[fi:fi + ni].astype(int).reshape(-1, 3), alts))
    env_off, env_count = struct.unpack_from("<II", blob, 80)
    envs = [er.ENV_ENTRY.unpack_from(blob, env_off + er.ENV_ENTRY.size * i) for i in range(env_count)] if env_off else None
    return parts, envs


class Winding(unittest.TestCase):
    """Her playtest, build 513: QUILL (SPARTAN F) was drawn inside out with no visor. Halo 1's strips are clockwise-front; the tool took its normals
    from the winding, so every normal pointed in and the row was wound inside out. Each body row's triangles must face out (the face normal along
    its corners' vertex normals) and agree with the Halo 1 Chief low's own normals; QUILL's visor keeps KILN's reflection."""

    def test_spartan_f_faces_like_the_chief_low(self):
        import numpy as np
        src, why = _sources()
        if src is None:
            self.skipTest(why)
        import outpost_bodies as ob
        import convert_models as cm
        n = ob.h1_tag(src, ob.CYBORG).node
        g = n["regions"][0]["permutations"][0]["low"]
        normals = {}
        for p in n["geometries"][g]["parts"]:
            if p["vertex count"] and p["triangle count"]:
                v, _ = cm.read_part(src.h1(), p)
                normals[n["shaders"][p["shader index"]]["shader"].path.split("\\")[-1]] = v["n"].astype(float)
        parts, _tex, info = ob.spartan_f(src)
        self.assertEqual(sorted(k for k, _ in parts), ["armor", "visor"])
        allP, allT, base = [], [], 0
        for key, p in parts:
            self.assertGreater(_face_agreement(p["positions"], p["triangles"], normals[key]), 0.95, key)
            self.assertGreater(_face_agreement(p["positions"], p["triangles"], ob.vertex_normals(p["positions"], p["triangles"])), 0.95, key)
            allP.append(p["positions"]); allT.append(p["triangles"] + base); base += len(p["positions"])
        P, T = np.concatenate(allP), np.concatenate(allT)
        vol = np.einsum("ij,ij->i", P[T[:, 0]], np.cross(P[T[:, 1]], P[T[:, 2]])).sum() / 6.0
        self.assertGreater(vol, 0.0)   # the closed armour + visor: outward winding has a positive signed volume
        self.assertIn("visor", info.get("env", {}))   # the visor's reflection source (KILN's record)

    def test_spartan_f_row(self):
        src, why = _sources()
        if src is None:
            self.skipTest(why)
        import outpost_bodies as ob
        body = [b[0] for b in ob.BODIES].index("SPARTAN F")
        entry, _map, _tag, blob, stats, maps, _ = ob.build_body(src, body)
        parts, envs = _dcmd_parts(blob)
        self.assertIsNotNone(envs, "no env table: the visor lost its reflection")
        visor = [k for k, e in enumerate(envs) if e[0] != 0xFFFFFFFF]
        self.assertEqual(len(visor), 1)
        self.assertIn(envs[visor[0]][0], maps)   # its sphere map travels in the row
        geom = struct_unpack_parts(blob)
        drawn = 0
        for k, (sh, P, N, T, alts) in enumerate(parts[:geom]):
            self.assertGreater(_face_agreement(P, T, N), 0.95, f"part {k}")
            drawn += len(T)
            if sh == visor[0]:
                self.assertNotEqual(alts, (0, 0))   # the 4x / 16x alternatives
                for a in alts:
                    self.assertGreater(_face_agreement(parts[a - 1][1], parts[a - 1][3], parts[a - 1][2]), 0.95, f"alternative {a - 1}")
        self.assertGreaterEqual(drawn, 612)   # Model.part doubles the few edge-on (weak) triangles two sided
        self.assertEqual(stats["triangles"], 612)

    def test_every_row_faces_out(self):
        """Every body row's drawn mesh has a positive signed volume (outward winding). The male marines (Halo 1 order in outpost_bodies_marine.json)
        were inside out the same way as QUILL; the female marines (Halo 2) need her Halo 2 maps and are skipped without them."""
        import numpy as np
        src, why = _sources()
        if src is None:
            self.skipTest(why)
        import outpost_bodies as ob
        F = None
        for body, (label, kind, _head) in enumerate(ob.BODIES):
            if kind == "mark_vi_f":
                import h2_chief as hc
                import h2map
                missing = [name for name in hc.NEEDED if not h2map.find_map(name)]
                if missing:
                    with self.subTest(body=label):
                        self.skipTest("Halo 2 maps missing: " + ", ".join(missing))
                    continue
            if kind == "marine_f":
                try:
                    F = F or ob.female_levels(src)
                except SystemExit:
                    continue
            blob = ob.build_body(src, body, F)[3]
            parts, _ = _dcmd_parts(blob)
            P, T, base = [], [], 0
            for _sh, p, _n, t, _alts in parts[:struct_unpack_parts(blob)]:
                P.append(p); T.append(t + base); base += len(p)
            P, T = np.concatenate(P), np.concatenate(T)
            vol = np.einsum("ij,ij->i", P[T[:, 0]], np.cross(P[T[:, 1]], P[T[:, 2]])).sum() / 6.0
            self.assertGreater(vol, 0.0, label)


def struct_unpack_parts(blob):
    """The geometry's part count (geoms section: first, count)."""
    import struct
    offs = struct.unpack_from("<9I", blob, 36)
    return struct.unpack_from("<HH", blob, offs[5])[1]


class Wiring(unittest.TestCase):
    def test_level(self):
        level = read("src/level.c")
        for needle in ('#include "outpost_bodies.h"', "static void ff_bodies_prepare(void) {", "static void ff_bodies_load(FILE *pakf, const uint32_t *table, uint32_t mcount) {",
                       "    if (firefight_mode) ff_bodies_prepare();\n    alt_chief_prepare();\n    make_glass_header();", "if (firefight_mode && player_body >= 0) ff_bodies_load(pakf, table, mcount);",
                       "const int bm = ff_body_model[i] >= 0 ? ff_body_model[i] : player_body;"):
            self.assertIn(needle, level, needle)
        # the campaign never reads the rows: every caller is behind firefight_mode
        self.assertEqual(level.count("if (firefight_mode) ff_bodies_prepare();"), 2)   # load_assets and load_assets_firefight
        self.assertEqual(level.count("ff_bodies_load(pakf, table, mcount);"), 1)


class Bones(unittest.TestCase):
    """O2b's bone table (docs/archive/outpost/OUTPOST.md 3.8): Halo 2's 33 body and hand bones -> the cyborg's 19 nodes, name by name."""

    def test_table(self):
        import outpost_bodies as ob
        bones = ob.H2_BODY_BONES
        self.assertEqual(len(bones), 33)
        self.assertEqual(len(ob.CYB_NAMES), 19)
        self.assertEqual(len(ob.CYB_PARENTS), 19)
        names = [b[0] for b in bones]
        self.assertEqual(len(set(names)), 33)
        for i, (name, parent, node) in enumerate(bones):
            self.assertTrue(parent is None or names.index(parent) < i, name)   # parents first (the render model's order)
            self.assertIn(node, range(19), name)
            cyb = "bip01 " + name.replace("_", " ")
            if cyb in ob.CYB_NAMES:   # a fitted bone: its own node, and its parent's node is the cyborg parent
                self.assertEqual(ob.CYB_NAMES.index(cyb), node, name)
                self.assertEqual(ob.CYB_PARENTS[node], -1 if parent is None else bones[names.index(parent)][2], name)
            elif name.endswith("_toe"):
                self.assertEqual(node, ob.CYB_NAMES.index("bip01 %s foot" % name[0]), name)
            else:   # a finger rides its hand
                self.assertRegex(name, r"^[lr]_(index|ring|thumb)[12]$")
                self.assertEqual(node, ob.CYB_NAMES.index("bip01 %s hand" % name[0]), name)
        fitted = [b[2] for b in bones if "bip01 " + b[0].replace("_", " ") in ob.CYB_NAMES]
        self.assertEqual(sorted(fitted), list(range(19)))   # every cyborg node has exactly one H2 bone fitted onto it
        self.assertEqual(ob.H2_DROPPED, 20)

    def test_disc(self):
        """With her Halo 2 disc's map: the table is the disc's skeleton, and the bend female_levels makes uses it."""
        import h2map
        import outpost_bodies as ob
        if not h2map.find_map(ob.H2_MAP):
            self.skipTest("needs export/h2/maps/01b_spacestation.map (her own Halo 2 disc)")
        rm = h2map.H2Map(h2map.find_map(ob.H2_MAP)).render_model(ob.FEMALE)
        names = [n["name"] for n in rm["nodes"]]
        table = ob.check_h2_bones(names, [n["parent"] for n in rm["nodes"]])
        self.assertEqual(len(table), 33)
        self.assertEqual(sorted(set(names) - {b[0] for b in ob.H2_BODY_BONES}),
                         sorted(["physics_control", "eye_left", "eye_right", "jaw"] + ["f_%s_%s" % (s, p) for s in "lr" for p in
                                ("brow_inner", "brow_outer", "cheek", "eyelid_lower", "eyelid_upper", "lip_upper", "mouth", "lip_lower")]))


class Grunt(unittest.TestCase):
    """The grunt row (a refused callsign's player body; Halo: DCE DEPARTURE, docs/archive/outpost/OUTPOST.md "GRUNT"): the grunt's super low (far) mesh only, on the cyborg's rig, soles at
    z = 0, the one fixed neon pink, drawn at its real size by a placement scale the tool measures and the header carries."""

    def test_header_and_tool_agree(self):
        import re
        import outpost_bodies as ob
        h = read("src/outpost_bodies.h")
        self.assertEqual(ob.BODIES[8], ("GRUNT", "grunt", None))
        self.assertIn("OB_GRUNT,", h)
        self.assertEqual(int(re.search(r"#define OB_GRUNT_SCALE_PM (\d+)", h).group(1)), ob.GRUNT_SCALE_PM)
        self.assertEqual(ob.GRUNT_PINK_ARGB, 0xFFFF10F0)
        self.assertIn("static inline float ob_body_scale(int body) { return body == OB_GRUNT ?", h)
        self.assertNotIn("OB_GRUNT", h.split("static const uint8_t ob_class_first")[1].split(chr(10))[0])   # no class starts at the grunt: no seed or squad slot reaches it

    def test_pink_bake(self):
        import numpy as np
        from PIL import Image
        import outpost_bodies as ob
        rng = np.random.default_rng(1)
        px = rng.integers(0, 256, (16, 16, 4), dtype=np.uint8)
        out = np.asarray(ob.pink_bake(Image.fromarray(px, "RGBA"))).astype(int)
        self.assertEqual(out.shape, (16, 16, 4))
        self.assertTrue((out[..., 3] == px[..., 3]).all())            # alpha untouched
        self.assertLessEqual(int(out[..., 1].max()), 0x10)            # the pink's green: never a lighter, whiter pixel
        self.assertGreaterEqual(int(out[..., 0].min()), int(0.6 * 255) - 1)   # never darker than 60 % of the pink: neon, not a dull rose
        self.assertGreaterEqual(int(out[..., 2].min()), int(0.6 * 0xF0) - 1)
        self.assertLessEqual(int(out[..., 0].max()), 255)
        self.assertGreater(int(out[..., 0].max()) - int(out[..., 0].min()), 20)   # the map's own light and dark survive

    def test_stretch_bend_without_hands(self):
        """The grunt's skeleton has the cyborg's first 17 nodes and no hands: the forearms (whose child is a hand node) keep their length, nothing raises."""
        import numpy as np
        import outpost_bodies as ob
        def worlds(scale):
            W = []
            for i, par in enumerate(ob.CYB_PARENTS):
                M = np.eye(4)
                M[:3, 3] = [0.0, 0.01 * (i % 3), 0.05 * scale] if par >= 0 else [0.0, 0.0, 0.3 * scale]
                W.append(M if par < 0 else W[par] @ M)
            return np.array(W)
        W_cyb, W_src = worlds(1.0), worlds(0.7)[:17]
        bend, s = ob.stretch_bend(W_src, list(range(17)), [None] * 17, W_cyb, ob.CYB_PARENTS)
        self.assertEqual(bend.shape, (17, 4, 4))
        self.assertTrue(np.isfinite(bend).all())
        self.assertGreater(s, 1.0)
        for i in (15, 16):   # forearms: no child in the source, identity stretch: the bend is a rigid map of the scaled bind onto the cyborg's
            R = bend[i][:3, :3] / s
            self.assertTrue(np.allclose(R @ R.T, np.eye(3), atol=1e-6), i)

    def test_row(self):
        import struct
        import numpy as np
        src, why = _sources()
        if src is None:
            self.skipTest(why)
        import outpost_bodies as ob
        import convert_models as cm
        entry, _map, _tag, blob, stats, maps, _ = ob.build_body(src, 8)
        self.assertEqual(entry["index"], 0xFE08)
        self.assertTrue(entry["hidden"])
        self.assertEqual(stats["row_flags"], 4 | ob.ROW_BODY)
        self.assertEqual(stats["triangles"], 342)   # the grunt's super low, base00 (the tag's "triangle count" fields count strip indices: 807)
        self.assertEqual(stats["info"]["scale_pm"], ob.GRUNT_SCALE_PM)
        self.assertEqual(len(maps), 3)   # arms and legs, torso, head and back; no colour copies, no swatch
        self.assertNotIn("copies", stats)
        nshaders, ngeom, nparts = struct.unpack_from("<3H", blob, 12)
        self.assertEqual(ngeom, 1)       # ONE geometry: the far mesh is the only mesh, so no LOD logic in level.c
        self.assertEqual(struct_unpack_parts(blob), nparts)
        self.assertEqual(nshaders, 3)
        offs = struct.unpack_from("<9I", blob, 36)
        for k in range(nshaders):   # no change colour flag (the pink is baked in)
            self.assertEqual(struct.unpack_from("<I", blob, offs[4] + k * 16 + 12)[0], 0, k)
        # the node table is the cyborg's own 19 nodes (the Chief graph's node count)
        self.assertIn(src.node_bytes, blob)
        parts, _envs = _dcmd_parts(blob)
        P, T, base = [], [], 0
        for _sh, p, _n, t, _alts in parts:
            P.append(p); T.append(t + base); base += len(p)
        P, T = np.concatenate(P), np.concatenate(T)
        vol = np.einsum("ij,ij->i", P[T[:, 0]], np.cross(P[T[:, 1]], P[T[:, 2]])).sum() / 6.0
        self.assertGreater(vol, 0.0)   # outward winding
        # skin: only nodes 0..16 (no hand node), the sole at z = 0
        V = np.frombuffer(blob, cm.VOUT, struct.unpack_from("<I", blob, 20)[0], offs[7])
        self.assertLessEqual(int(max(V["n0"].max(), V["n1"].max())), 16)
        self.assertAlmostEqual(float(P[:, 2].min()), 0.0, delta=0.003)
        # its real size: the bent body times the scale is the tag's own super low height
        n = ob.h1_tag(src, ob.GRUNT).node
        z = []
        for region in n["regions"]:
            perm = next(q for q in region["permutations"] if q["name"] == ob.GRUNT_PERM)
            for part in n["geometries"][perm["super low"]]["parts"]:
                if part["vertex count"] and part["triangle count"]:
                    z.append(cm.read_part(src.h1(), part)[0]["p"].astype(float)[:, 2])
        z = np.concatenate(z)
        self.assertAlmostEqual(float(P[:, 2].max() - P[:, 2].min()) * ob.GRUNT_SCALE_PM / 1000.0, float(z.max() - z.min()), delta=0.02 * float(z.max() - z.min()))


class Budget(unittest.TestCase):
    """docs/archive/outpost/OUTPOST.md 3.8: each body at its approved triangle count, the worst squad of four (four female marines) 3,384."""

    def test_counts(self):
        import re
        h = read("src/outpost_bodies.h")
        rows = dict((n, int(t)) for n, t in re.findall(r'\{ "([A-Z ]+)", OB_CLASS_\w+, (?:\d+|OB_NO_ROW), (\d+) \}', h))
        self.assertEqual(rows, {"MARINE M MARCUS": 558, "MARINE M CHARLES": 558, "MARINE M CAP": 542, "MARINE F LAURA": 750, "MARINE F LORRAINE": 802,
                                "MARINE F MICHELLE": 846, "SPARTAN F": 612, "SPARTAN M": 653, "SPARTAN F MARK VI": 819, "GRUNT": 342})
        self.assertEqual(4 * max(rows.values()), 3384)


if __name__ == "__main__":
    unittest.main()
