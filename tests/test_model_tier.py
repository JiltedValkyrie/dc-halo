"""Hero detail tiers. The Chief (convert_models.py HALO_LODS, user ruling 2026-10-21): Halo's own levels of detail, never decimated: Performance low
(lod0), far super low (lod1), Balanced medium, Fidelity high, Xtreme super high, the far switch OpenCE's cutoff (models.c:1059-1064). The first person
hands (HERO_TIERS, user ruling 2026-10-20): Balanced and Fidelity (the whole Xbox source, first_person_weapons.c:601-614) next to the Performance lod0.
src/model_tier.h picks one by OBJECT DETAIL (compiled and run on the host), level.c draw_regions / draw_models apply it."""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_models as cm  # noqa: E402

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
CHIEF, HANDS = "characters\\cyborg\\cyborg", "characters\\cyborg\\fp\\fp"


from tests import xiso_config   # HALO_XISO: a named skip on each class; the module imports without the disc
XISO = xiso_config.present()
@unittest.skipUnless(XISO, xiso_config.REASON)
class RuleTests(unittest.TestCase):
    def test_model_tier_c(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "model_tier_test.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests" / "model_tier_test.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("model tier ok", result.stdout)

    def test_wiring(self):
        self.assertIn('#include "model_tier.h"', LEVEL)
        self.assertIn("m->tier = model_tier_table(d, size, m->perms);", LEVEL)
        self.assertIn("hero_tier = (unsigned)(object_detail - impostor_detail_levels);", LEVEL)   # OBJECT DETAIL 0 / 1 / 2 / 3
        start = LEVEL.index("static void draw_regions(")
        body = LEVEL[start:LEVEL.index("\n}\n", start)]
        self.assertIn("if (!lod && m->tier.rows) g = (int16_t)model_tier_geom(&m->tier, perm, draw_tier, g, m->geoms);", body)   # near only, far untouched
        start = LEVEL.index("static void draw_models(")
        body = LEVEL[start:LEVEL.index("\n}\n", start)]
        self.assertIn("const int lod_far = !pl->vehicle && (!pl->bot || model_tier_far_allowed(dist2)) &&\n                            (floor_far_state ? model_tier_far_hold(&m->tier, tier_focal, pl->scale, lod_depth,", body)   # a gameplay vehicle keeps vehicle_lod
        self.assertNotIn("near_wu", body)   # her ruling 2026-11-13: the Jackal and the Flood have no distance switch, they follow the grunts and elites
        self.assertNotIn("near_wu_rule_on", LEVEL)
        self.assertIn("static inline int cinematic_johnson_high", LEVEL)
        self.assertIn("(cinema_mode && pl->movie_star) || johnson_high", body)
        self.assertIn("const int halo_lod_far = lod_far && !char_floor;", body)   # characters: the near floor (test_character_floor)
        # OpenCE render_objects.c:456-471: a cinematic movie star never switches (the argument of both calls above, `cinema_mode && pl->movie_star`)
        self.assertIn("mode = lod_far ? IMPOSTOR_DRAW_FAR : IMPOSTOR_DRAW_NEAR;", body)
        # the cinematic Chief (user ruling 2026-10-21): OpenCE's movie star / ladder pick; gameplay and every other model OBJECT DETAIL
        self.assertIn("const unsigned tier = camera_in_hull ? MODEL_TIER_XTREME : johnson_high && m->tier.rows ? MODEL_TIER_FIDELITY : cinema_mode && m->chief", body)   # CUTSCENE DETAIL (cine_tier), not OBJECT DETAIL, picks the cutscene Chief (commit e0f5888)
        self.assertIn("fwd_axis[2])), pl->movie_star))\n            : chief_low_only(m) ? MODEL_TIER_PERFORMANCE", body)   # F85 (her ruling 2026-10-31): the Chief draws Halo's low outside a baked cutscene and the viewer, at every OBJECT DETAIL
        self.assertIn(": cinematic_on && m->character && !m->chief ? cine_tier : m->character ? play_tier : hero_tier;", body)   # every other character as before (a baked scene's: F-CUTSCENE-DETAIL, test_chief_cine_tier); F83: an in-level cinematic is not a baked cutscene   # F83 (her directive 2026-10-31): an in-level cinematic (x30) draws the Chief as gameplay does; only the baked cutscenes pick his tier
        self.assertIn("const unsigned tier = camera_in_hull ? MODEL_TIER_XTREME : johnson_high && m->tier.rows ? MODEL_TIER_FIDELITY", body)
        self.assertLess(body.index("draw_tier = drawn_tier;"), body.index("draw_regions(sx_dm, mode == IMPOSTOR_DRAW_FAR, translucent, pl_variant_key(pl));"))
        self.assertIn("q->tier = (uint8_t)drawn_tier;", body)   # the detail layer lies on the same geometry
        # the Chief seated in a gameplay vehicle or dead: Halo's low; cutscenes keep their pick (user ruling 2026-10-24)
        self.assertIn("const unsigned rider_tier = model_tier_rider(tier, m->chief && (pl->seated || pl->corpse || pl->bot), cinema_mode || cinematic_on);", body)
        self.assertIn("const unsigned drawn_tier = m->alt_campaign && rider_tier > CHIEF2_TIER_MAX ? CHIEF2_TIER_MAX : rider_tier;", body)   # the campaign's Halo 2 Chief: MEDIUM at most (Chief 2 RAM rule)
        start = LEVEL.index("static void draw_model_detail(")
        self.assertIn("draw_tier = q->tier;", LEVEL[start:LEVEL.index("\n}\n", start)])
        self.assertIn("draw_tier = hero_tier;", LEVEL[LEVEL.index("static void video_apply_options("):])
        self.assertNotIn("performance_chief_far", LEVEL)   # the old 12 wu Performance cutscene switch is gone

    def test_bots_are_always_low(self):
        """FIREFIGHT's Chief bots (placement_t.bot) draw Halo's low whatever OBJECT DETAIL says (her rule 2026-10-25); the player's own body keeps its tier."""
        self.assertIn("pl->seated || pl->corpse || pl->bot", LEVEL)
        self.assertIn("p->bot = (uint8_t)(i + 1);", LEVEL)   # firefight_bot_bodies marks the placement
        self.assertIn("const int lod_far = !pl->vehicle && (!pl->bot || model_tier_far_allowed(dist2)) &&\n                            (floor_far_state ? model_tier_far_hold(", LEVEL)   # the far mesh, never up close
        self.assertIn("const int near_guard = !char_floor && (placement_enemy(pl) || pl->bot) && !model_tier_far_allowed(dist2);", LEVEL)   # enemies without a far head of their own
        self.assertIn("const int floor_near = (char_floor && !lod_far) || near_guard;", LEVEL)
        self.assertNotIn("p->bot", LEVEL[LEVEL.index("static void firefight_player_body(void) {"):LEVEL.index("static void sync_actor_models(void) {")].split("static void firefight_bot_bodies")[0])   # the third person player is not a bot

    def test_johnson_cutscene_high_source(self):
        self.assertEqual(cm.CINEMATIC_HIGH_MODELS["characters\\marine_armored\\marine_armored"], "medium")


@unittest.skipUnless(XISO, xiso_config.REASON)
class ChiefCutTests(unittest.TestCase):
    """The user, 2026-10-22: Halo's super high Chief is replaced by a hand cut ("This will be the new benchmark"), the 3D back vents kept, mirror
    symmetric (tools/assets/blender_cut_chief.py, docs/archive/graphics/PROP_REDUCTIONS.md "The Chief's super high")."""

    def test_the_cut_settings(self):
        text = (ROOT / "tools" / "assets" / "blender_cut_chief.py").read_text(encoding="utf-8")
        self.assertIn('CUT = {"geometry": 0, "parts": ("P2",), "ratio": 0.3, "maxerr": 0.03, "uv_tol": 0.02, "area_tol": 0.3, "keep": (("P3", 0.02),), '
                      '"keep_detail": (0.0015, -0.02),', text)
        self.assertIn('mirror if SPEC.get("mirror", True) else None', text)

    def test_the_built_maps_draw_the_cut_at_xtreme(self):
        seen = 0
        for models in sorted((ROOT / "assets_build").glob("*/models.json")):
            m = models.parent.name
            if not (ROOT / "import" / "3d" / ("" if m == "a10" else m) / "characters" / "cyborg" / "cyborg.obj").exists():
                continue
            import json
            chief = next((r for r in json.loads(models.read_text()) if r.get("name") == CHIEF), None)
            if chief is None:
                continue
            seen += 1
            self.assertEqual([(t["tier"], t["triangles"], t["vertices"]) for t in chief["tiers"]],
                             [("balanced", 1134, 940), ("fidelity", 1605, 1686), ("xtreme", 1767, 1982)], m)
        if not seen:
            self.skipTest("no built map with the Chief cut in import/3d")


def tier_rows(blob):
    off, count = struct.unpack_from("<II", blob, 88)
    flags = count >> 16
    words = flags & 0xFF
    head = (20 if flags & cm.TIER_LADDER else 8) if words else 0
    words = words or 2
    return [struct.unpack_from(f"<{words}h", blob, off + head + 2 * words * i) for i in range(count & 0xFFFF)]


def geom_verts(blob, g):
    offs = struct.unpack_from("<9I", blob, 36)
    first, count = struct.unpack_from("<HH", blob, offs[5] + 8 * g)
    return sum(struct.unpack_from("<I", blob, offs[6] + 40 * k + 8)[0] for k in range(first, first + count))


def geom_tris(blob, g):
    offs = struct.unpack_from("<9I", blob, 36)
    first, count = struct.unpack_from("<HH", blob, offs[5] + 8 * g)
    return sum(struct.unpack_from("<I", blob, offs[6] + 40 * k + 16)[0] for k in range(first, first + count)) // 3


@unittest.skipUnless(XISO, xiso_config.REASON)
class ConvertTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            import halotags as ht
            cls.m = ht.load_map("a10")
            cls.tags = {t.path: t for t in cls.m.find("mode")}
        except Exception as e:  # noqa: BLE001
            raise unittest.SkipTest(f"a10 tags unavailable: {e!r}")

    def convert(self, path, budget):
        tag = self.tags[path]
        with mock.patch.dict(cm.BUDGETS, {tag.index: budget, -1: 0} if budget else {}, clear=True), \
                mock.patch.object(cm, "DECIMATE", cm.MODEL_DECIMATE.get(path)):
            return cm.convert(self.m, tag)

    def source_verts(self, path, slot):
        """Vertices of the tag's own geometry at `slot` (first permutation), as convert_models reads them: a decimated geometry has fewer."""
        n = self.tags[path].node
        g = n["regions"][0]["permutations"][0][slot]
        return sum(len(cm.read_part(self.m, p)[0]) for p in n["geometries"][g]["parts"] if p["vertex count"] and p["triangle count"])

    def test_chief_is_halo_lods(self):
        blob, stats, _ = self.convert(CHIEF, 1200)   # a budget is set: the Chief ignores it
        perm_off = struct.unpack_from("<9I", blob, 36)[2]
        near, far = struct.unpack_from("<hh", blob, perm_off + 32)
        self.assertEqual(geom_verts(blob, near), self.source_verts(CHIEF, "low"))         # Performance: Halo's low, whole
        self.assertEqual(geom_verts(blob, far), self.source_verts(CHIEF, "super low"))    # far: Halo's super low, whole
        self.assertEqual((geom_tris(blob, near), geom_tris(blob, far)), (653, 313))     # 644 / 310 + the weakly wound triangles orient() doubles
        self.assertEqual(stats["triangles"], geom_tris(blob, near) + geom_tris(blob, far))   # lod0 + lod1, the seated Chief gate
        rows = tier_rows(blob)
        self.assertEqual(len(rows), stats["perms"])
        self.assertEqual([geom_verts(blob, g) for g in rows[0]],
                         [self.source_verts(CHIEF, s) for s in ("medium", "high", "super high")])   # Balanced, Fidelity, Xtreme
        self.assertEqual([geom_tris(blob, g) for g in rows[0]], [1134, 1605, 2023])
        self.assertEqual([t["tier"] for t in stats["tiers"]], ["balanced", "fidelity", "xtreme"])
        off, count = struct.unpack_from("<II", blob, 88)
        self.assertEqual(count >> 16, 3 | cm.TIER_LADDER)
        far_pixels, radius, *ladder = struct.unpack_from("<5f", blob, off)
        self.assertEqual(far_pixels, 50.0)                  # OpenCE detail_cutoff_pixels[1] (low) of the cyborg tag
        self.assertAlmostEqual(radius, 0.45, places=5)      # the cyborg biped's bounding radius
        self.assertEqual(ladder, [120.0, 250.0, 400.0])     # detail_cutoff_pixels[2..4]: medium, high, super high (model_tier_cinematic)
        self.assertEqual(len(blob), off + 20 + 6 * stats["perms"])   # the tier section ends the blob

    def test_chief_every_lod_has_its_own_visor(self):
        blob, _, _ = self.convert(CHIEF, 1200)
        offs = struct.unpack_from("<9I", blob, 36)
        nparts = struct.unpack_from("<H", blob, 16)[0]
        parts = [struct.unpack_from("<hHIIII", blob, offs[6] + 40 * k) + struct.unpack_from("<HH", blob, offs[6] + 40 * k + 32) for k in range(nparts)]
        visors = [p for p in parts if p[0] == 3 and p[6]]   # shader 3 is the visor; the records with tessellated alternatives
        self.assertEqual(len(visors), 4)                    # Performance, Balanced, Fidelity, Xtreme: each geometry's own
        self.assertEqual(len({p[2:] for p in visors}), 4)   # own vertices, indices and 4x / 16x alternatives
        self.assertEqual(sorted(p[5] // 3 for p in visors), [8, 32, 40, 104])   # the tag's visor parts of low, medium, high, super high

    def test_hands_tiers(self):
        blob, stats, _ = self.convert(HANDS, None)
        self.assertEqual(stats["triangles"], 1066)  # Performance (1067 before the RT audit dropped one no-area sliver, cm.drop_no_area): HAND_PART_CUTS rubber part, MODEL_DECIMATE 0.5 armour part (tests/test_fp_hands_cut.py)
        balanced, fidelity = (geom_tris(blob, g) for g in tier_rows(blob)[0])
        self.assertTrue(stats["triangles"] < balanced < fidelity)
        self.assertEqual(fidelity, 1618)            # the whole Xbox hands

    def test_other_models_have_no_tier_table(self):
        tag = self.tags["characters\\marine\\marine"] if "characters\\marine\\marine" in self.tags else next(
            t for p, t in self.tags.items() if p.startswith("characters\\") and p not in (CHIEF, HANDS))
        with mock.patch.dict(cm.BUDGETS, {tag.index: 1200, -1: 0}, clear=True), mock.patch.object(cm, "DECIMATE", None):
            blob, stats, _ = cm.convert(self.m, tag)
        self.assertEqual(struct.unpack_from("<II", blob, 88), (0, 0))
        self.assertNotIn("tiers", stats)

    def test_lod_only_low_has_no_tiers(self):
        tag = self.tags[CHIEF]
        with mock.patch.dict(cm.BUDGETS, {tag.index: 1200, -1: 0}, clear=True), mock.patch.object(cm, "DECIMATE", None):
            blob, _, _ = cm.convert(self.m, tag, True)
        self.assertEqual(struct.unpack_from("<II", blob, 88), (0, 0))


@unittest.skipUnless(XISO, xiso_config.REASON)
class JackalTiers(unittest.TestCase):
    """The Jackal's two tiers and the card (her ruling 2026-11-10, Halo: DCE DEPARTURE): Halo's super low near at every OBJECT DETAIL, Cortana's sealed cut far
    (import/3d jackal_far.obj, FAR_OVERRIDE). Her ruling 2026-11-13 reverses the world-distance switch: the Jackal and the Flood forms follow the grunts and elites
    (OBJECT DETAIL BALANCED's near set, the pixel switch at the other settings)."""
    JACKAL = r"characters\jackal\jackal"

    def test_converter_rows(self):
        self.assertEqual(cm.CHARACTER_SLOT_LODS[self.JACKAL], ("super low", "super low"))
        self.assertIn(self.JACKAL, cm.CHARACTER_FAR_CUTS)
        self.assertIn(self.JACKAL, cm.CHARACTER_FAR_HEAD)
        self.assertFalse(hasattr(cm, "TIER_NEAR_WU"))      # the distance flag is gone from the blob
        self.assertFalse(hasattr(cm, "CHARACTER_NEAR_WU"))
        self.assertNotIn("MODEL_TIER_NEAR_WU", (ROOT / "src" / "model_tier.h").read_text(encoding="utf-8"))
        text = (ROOT / "tools" / "assets" / "convert_models.py").read_text(encoding="utf-8")
        self.assertIn("tier_words = 1" + chr(10), text)

    def test_balanced_rule_asks_it(self):
        self.assertIn("!m->far_lighter || m->hero || pl->vehicle", LEVEL)
        self.assertIn("m->far_lighter && !m->hero", LEVEL)
        self.assertNotIn("tier.near_wu", LEVEL)


if __name__ == "__main__":
    unittest.main()
