"""First-person weapon rigs in models.pak / anims.pak (docs/archive/feature/WEAPONS_SPEC.md phase 6). Skipped when the assets are not built."""
import json
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import fp_rigs  # noqa: E402

B = ROOT / "assets_build"
ORDER = ("pistol", "assault rifle", "plasma pistol", "plasma rifle", "sniper rifle", "shotgun", "rocket launcher", "needler")


def built(name):
    return all((B / name / f).exists() for f in ("weapons.json", "models.pak", "anims.pak", "tagindex.bin"))


def present(name):
    wj = json.loads((B / name / "weapons.json").read_text(encoding="utf-8"))["weapons"]
    return [w for w in wj if w.get("fp_model") not in (None, 0xFFFFFFFF)]


class FirstPersonRigs(unittest.TestCase):
    def check_map(self, name):
        if not built(name):
            self.skipTest(f"{name} assets not built")
        r = fp_rigs.report(name)
        self.assertEqual(r["problems"], [])
        models, _ = fp_rigs.read_index(B / name / "models.pak", b"DCMP")
        anims, data = fp_rigs.read_index(B / name / "anims.pak", b"DCAP")
        for w in present(name):
            fp = w["fp_model"]
            self.assertIn(fp, models, w["path"])                                   # gun model
            self.assertIn(fp, anims, w["path"])                                    # gun node map
            self.assertIn(fp_rigs.ARMS_KEY | fp, anims, w["path"])                 # hands over this weapon's graph
            gun, hands = (struct.unpack_from("<I", data, anims[k][0] + 4)[0] for k in (fp, fp_rigs.ARMS_KEY | fp))
            self.assertEqual(gun, hands, "gun and hands share the weapon's graph")
            self.assertIn(fp_rigs.GRAPH_KEY | gun, anims)
        return r

    def kinds(self, r):
        return [Path(k["path"].replace("\\", "/")).name for k in r["kinds"]]

    def test_c40_has_all_eight(self):
        r = self.check_map("c40")
        self.assertEqual(self.kinds(r), list(ORDER))

    def test_a10_has_exactly_its_four(self):
        r = self.check_map("a10")
        self.assertEqual(self.kinds(r), ["pistol", "assault rifle", "plasma pistol", "plasma rifle"])
        anims, _ = fp_rigs.read_index(B / "a10" / "anims.pak", b"DCAP")
        arms = [k for k in anims if k & 0xC0000000 == fp_rigs.ARMS_KEY and not k & 0x20000000 and k >> 30 == 1]
        self.assertEqual(sorted(k & 0xFFFFFF for k in arms), sorted(w["fp_model"] for w in present("a10")))

    def test_every_built_map(self):
        for p in sorted(B.iterdir()) if B.exists() else []:
            if built(p.name):
                with self.subTest(map=p.name):
                    self.check_map(p.name)

    def test_hands_mesh_stored_once(self):
        for name in ("a10", "c40", "d20"):
            if not built(name):
                continue
            with self.subTest(map=name):
                d = (B / name / "tagindex.bin").read_bytes()
                n = struct.unpack_from("<I", d, 4)[0]
                tags = [i for i in range(n) if d[8 + 12 * i:12 + 12 * i] == b"edom"
                        and d[struct.unpack_from("<I", d, 12 + 12 * i)[0]:].split(b"\0", 1)[0].decode() == fp_rigs.HANDS]
                self.assertEqual(len(tags), 1)
                raw = (B / name / "models.pak").read_bytes()
                count = struct.unpack_from("<I", raw, 4)[0]
                keys = [struct.unpack_from("<I", raw, 8 + 12 * i)[0] for i in range(count)]
                self.assertEqual(keys.count(tags[0]), 1)
                self.assertEqual(len(keys), len(set(keys)))   # no per-weapon copy of any model

    def test_budget(self):
        for name in ("a10", "c40", "d20"):
            if built(name):
                with self.subTest(map=name):
                    r = fp_rigs.check(name)
                    self.assertLessEqual(r["total_bytes"], fp_rigs.FP_LIMIT)
        if built("c40"):
            r = fp_rigs.report("c40")
            self.assertLess(r["graph_bytes"], 750000)   # spec estimate 742,536
            self.assertLess(r["hands_bytes"], 120000)   # 33,032 before the hero tiers (Balanced + Fidelity hands, test_model_tier): 116,932

    def test_over_budget_fails_clearly(self):
        if not built("c40"):
            self.skipTest("c40 assets not built")
        old = fp_rigs.FP_LIMIT
        fp_rigs.FP_LIMIT = 1000
        try:
            with self.assertRaisesRegex(ValueError, "over the 1000 B limit"):
                fp_rigs.check("c40")
        finally:
            fp_rigs.FP_LIMIT = old


if __name__ == "__main__":
    unittest.main()
