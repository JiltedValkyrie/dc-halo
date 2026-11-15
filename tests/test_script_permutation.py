"""hs object_set_permutation (a50's prison cell doors, d20's skin divers; OpenCE hs_library_external.c:638 hs_object_set_permutation -> objects.c object_permute_region).

* convert_campaign.py: the op compiles to CAMP_PERM events whose value indexes the region|permutation entries that follow CUSTOM_CLIPS in campaign/customanim.bin.
* The built a50 / d20 models carry the permutations the scripts ask for (the baker keeps every region permutation), which draw_regions reads through shield_swap_permutation.
* level.c wiring as source rules (shield_swap_prepare lays the scripted rows over the Jackal shield swap; a revert drops them)."""
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8").replace("\r\n", "\n")


def models_with(map_name, wanted):
    pak = (ROOT / "assets_build" / map_name / "models.pak").read_bytes()
    found = []
    for i in range(struct.unpack_from("<I", pak, 4)[0]):
        tag, off, size = struct.unpack_from("<III", pak, 8 + 12 * i)
        blob = pak[off:off + size]
        if blob[:4] != b"DCMD":
            continue
        perms, permoff = struct.unpack_from("<H", blob, 10)[0], struct.unpack_from("<I", blob, 44)[0]
        if any(blob[permoff + p * 48:permoff + p * 48 + 32].split(b"\0")[0].decode("latin-1") == wanted for p in range(perms)):
            found.append(tag)
    return found


class Compile(unittest.TestCase):
    def package(self, name):
        import campaign_maps
        import convert_campaign as cc
        module = campaign_maps.load(name)
        report = {}
        cc.package(ROOT / "assets_build" / name, None, module, dry_run=True, report=report)
        return cc, module, report["compiler"]

    @unittest.skipUnless((ROOT / "assets_build/a50/campaign/inventory.json").exists(), "a50 not built")
    def test_a50_prison_doors(self):
        cc, module, comp = self.package("a50")
        events = [i for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["perm"]]
        self.assertEqual(16, len(events))                                    # 2 scripts x 8 cell doors: the 16 skipped nodes of the census
        names = {r["name"]: i for i, r in enumerate(comp.inv["object names"])}
        self.assertTrue(all(i[3] == 0 and int(i[4]) == len(getattr(module, "CUSTOM_CLIPS", ())) for i in events))   # by object name, the first permutation entry after the clips
        self.assertIn(names["cell_a_door_a"], {i[2] for i in events})
        table = cc.build_custom_names(module)
        entry = table[8 + 32 * len(getattr(module, "CUSTOM_CLIPS", ())):8 + 32 * (len(getattr(module, "CUSTOM_CLIPS", ())) + 1)].rstrip(b"\0")
        self.assertEqual(b"|door_off-100", entry)

    @unittest.skipUnless((ROOT / "assets_build/d20/campaign/inventory.json").exists(), "d20 not built")
    def test_d20_skin_divers(self):
        cc, module, comp = self.package("d20")
        perms = [i for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["perm"]]
        events = [i for i in perms if i[3] == 1]
        self.assertEqual(9, len(events))
        self.assertTrue(all(int(i[4]) >> 8 for i in events))   # a unit of an ai reference: (list_get n) + 1 in the high bits
        self.assertEqual({0, 1, 2, 3}, {(int(i[4]) & 255) - len(getattr(module, "CUSTOM_CLIPS", ())) for i in events})
        self.assertEqual(5, len(module.PERMUTATIONS))
        # #370: cutscene_captain's object_set_permutation keyes_flood "head" "punched_head-100" runs in the scene VM (by object name), after its object_create_anew
        names = {r["name"]: i for i, r in enumerate(comp.inv["object names"])}
        captain = [i for i in perms if i[3] == 0]
        self.assertEqual([(names["keyes_flood"], 4)], [(i[2], (int(i[4]) & 255) - len(getattr(module, "CUSTOM_CLIPS", ()))) for i in captain])
        table = cc.build_custom_names(module)
        at = 8 + 32 * (len(getattr(module, "CUSTOM_CLIPS", ())) + 4)
        self.assertEqual(b"head|punched_head-100", table[at:at + 32].rstrip(b"\0"))
        self.assertEqual([], [k for k in comp.skips if k["op"] == "object_set_permutation"])


class Models(unittest.TestCase):
    @unittest.skipUnless((ROOT / "assets_build/a50/models.pak").exists(), "a50 not built")
    def test_a50_door_model_has_the_off_permutation(self):
        self.assertEqual([2071], models_with("a50", "door_off-100"))

    @unittest.skipUnless((ROOT / "assets_build/d20/models.pak").exists(), "d20 not built")
    def test_d20_models_have_the_damaged_permutation(self):
        self.assertGreaterEqual(len(models_with("d20", "~damaged")), 1)

    @unittest.skipUnless((ROOT / "assets_build/d20/models.pak").exists(), "d20 not built")
    def test_d20_captain_has_the_punched_head(self):   # #370: the faceless head the scene sets
        self.assertGreaterEqual(len(models_with("d20", "punched_head-100")), 1)


class Wiring(unittest.TestCase):
    def test_level(self):
        self.assertIn("if(e.type==CAMP_PERM) custom_perm_event(&e);", LEVEL)
        self.assertIn("shield_swap_prepare_shield(m, pl);", LEVEL)
        start = LEVEL.index("static void shield_swap_prepare(const model_t *m, const placement_t *pl) {")
        body = LEVEL[start:LEVEL.index("\n}\n", start)]
        for needle in ("pl->corpse", "script_perm[k].key", "pl->script_name", "!strcasecmp("):
            self.assertIn(needle, body)
        reset = LEVEL[LEVEL.index("static void custom_anim_reset(void) {"):]
        self.assertIn("script_perm_count = 0;", reset[:300])
        self.assertLess(LEVEL.index("static unsigned script_perm_count;"), LEVEL.index("static void shield_swap_prepare_shield("))   # declared before its first use


if __name__ == "__main__":
    unittest.main()
