"""Character tiers (user rulings 2026-10-22: no super high on the Dreamcast; Balanced the medium, Fidelity and Xtreme the high, each cut by hand).
convert_models.py CHARACTER_TIERS stores a character whose low, medium and high are all cut in import/3d as three whole blobs: models.pak the
Performance one, models_b.pak / models_f.pak (DCMT side paks) Balanced and Fidelity; level.c model_row loads the one of the level's tier.
docs/archive/graphics/PROP_REDUCTIONS.md "Character cuts"."""
import re
import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import build_map  # noqa: E402
import build_map as ba  # noqa: E402   (a10's staging helpers, until 2026-10-27 build_a10.py)
import convert_models as cm  # noqa: E402

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


def body(name):
    start = LEVEL.index(name)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


def blob(tag):
    return b"DCMD" + bytes(92) + struct.pack("<I", tag) * 8


def part(v=3, t=1):
    return {"vertex count": v, "triangle count": t}


def character(index=420, path="characters\\marine_armored\\marine_armored"):
    """Halo's five slots over geometries 0..4 (super low 0 .. super high 4), one region, two permutations (the second without a medium)."""
    perm = {"super low": 0, "low": 1, "medium": 2, "high": 3, "super high": 4}
    other = dict(perm, medium=-1)
    node = {"geometries": [{"parts": [part(), part(0, 0)]} for _ in range(5)], "regions": [{"permutations": [perm, other]}]}
    return SimpleNamespace(index=index, path=path, node=node)


class SidePakTests(unittest.TestCase):
    def test_roundtrip(self):
        rows = [(777, blob(777), 0x1234), (420, blob(420), 0xABCD)]
        data = cm.write_tier_pak(rows)
        self.assertEqual(data[:4], b"DCMT")
        self.assertEqual(cm.read_tier_pak(data), sorted(rows))   # sorted by tag
        n, = struct.unpack_from("<I", data, 4)
        self.assertEqual(n, 2)
        for i in range(n):
            _, off, _, _ = struct.unpack_from("<IIII", data, 8 + 16 * i)
            self.assertEqual(off % 32, 0)   # level.c memalign(32) reads
        self.assertEqual(cm.read_tier_pak(cm.write_tier_pak([])), [])
        with self.assertRaises(ValueError):
            cm.read_tier_pak(b"DCMP" + bytes(4))

    def test_floor_counts_heaviest_tier(self):
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            small, big = blob(1), blob(1) + bytes(4000)
            pak = b"DCMP" + struct.pack("<I", 2) + struct.pack("<III", 1, 64, len(small)) + struct.pack("<III", 2, 192, 96)
            pak += bytes(64 - len(pak)) + small + bytes(192 - 64 - len(small)) + blob(2)
            (d / "models.pak").write_bytes(pak)
            self.assertEqual(ba.model_entries(d)[1][1], len(small))   # no side paks: models.pak as it is
            (d / "models_b.pak").write_bytes(cm.write_tier_pak([(1, small + bytes(32), zlib.crc32(small))]))
            (d / "models_f.pak").write_bytes(cm.write_tier_pak([(1, big, zlib.crc32(small))]))
            entries = ba.model_entries(d)
            self.assertEqual(entries[1], (64, len(big)))   # the heaviest tier, the models.pak offset
            self.assertEqual(entries[2], (192, 96))        # an untiered model unchanged
        src = (ROOT / "tools" / "assets" / "campaign_floor.py").read_text(encoding="utf-8")
        self.assertIn("models = ba.model_entries(src)", src)

    def test_staged_on_the_disc(self):
        self.assertTrue(build_map.disc_file(Path("assets_build/a30/models_b.pak")))
        self.assertTrue(build_map.disc_file(Path("assets_build/a30/models_f.pak")))
        text = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8")
        for name, part in (("stage_a10_disc", text[text.index("def stage_a10_disc("):text.index("def main(")]), ("stage_map", text[text.index("def stage_map("):text.index("def built(")])):
            self.assertIn('"models.pak", "models_b.pak", "models_f.pak"', part, name)
        self.assertEqual(set(cm.CHARACTER_TIER_PAKS.values()), set(ba.TIER_PAKS))


class QualifyTests(unittest.TestCase):
    def setUp(self):
        self.saved = (set(cm.BIPED_MODELS), dict(cm.OVERRIDE), cm.CHARACTER_TIERS_ON)
        cm.BIPED_MODELS.clear()
        cm.BIPED_MODELS.add(420)
        cm.OVERRIDE.clear()
        cm.CHARACTER_TIERS_ON = True

    def tearDown(self):
        cm.BIPED_MODELS.clear()
        cm.BIPED_MODELS.update(self.saved[0])
        cm.OVERRIDE.clear()
        cm.OVERRIDE.update(self.saved[1])
        cm.CHARACTER_TIERS_ON = self.saved[2]

    def test_slot_fallback(self):
        t = character()
        perm, other = t.node["regions"][0]["permutations"]
        self.assertEqual(cm.slot_geometry(perm, t.node["geometries"], "medium"), 2)
        self.assertEqual(cm.slot_geometry(other, t.node["geometries"], "medium"), 1)   # Halo's fallback: the next lower slot
        self.assertEqual(cm.slot_geometry(dict(other, low=-1, **{"super low": -1}), t.node["geometries"], "medium"), -1)

    def test_needs_all_three_cut(self):
        t = character()
        self.assertFalse(cm.character_tiered(t))
        cm.OVERRIDE.update({(1, 0): None, (2, 0): None})
        self.assertFalse(cm.character_tiered(t))   # high not cut
        cm.OVERRIDE[(3, 0)] = None
        self.assertTrue(cm.character_tiered(t))    # the empty part (0 vertices) needs no cut; super high and super low never decide
        cm.CHARACTER_TIERS_ON = False
        self.assertFalse(cm.character_tiered(t))   # --no-character-tiers
        cm.CHARACTER_TIERS_ON = True
        self.assertFalse(cm.character_tiered(character(421)))                                  # not a biped of the map
        cm.BIPED_MODELS.add(9)
        self.assertFalse(cm.character_tiered(character(9, "characters\\cyborg\\cyborg")))      # a hero: HALO_LODS

    def test_kill_switch_flag(self):
        src = (ROOT / "tools" / "assets" / "convert_models.py").read_text(encoding="utf-8")
        self.assertIn('CHARACTER_TIERS_ON = "--no-character-tiers" not in argv and "--lod-only-low" not in argv and everything is None', src)
        self.assertEqual(cm.CHARACTER_TIERS, (("performance", "low"), ("balanced", "medium"), ("fidelity", "high")))   # never super high

    def test_convert_tiers_slot(self):
        t = character()
        seen = []
        with mock.patch.object(cm, "convert", side_effect=lambda m, tag, only_low=False: seen.append(cm.CHAR_TIER_SLOT) or (b"", {}, None)):
            out = cm.convert_tiers(None, t)
        self.assertEqual(seen, ["low", "medium", "high"])
        self.assertEqual(list(out), ["performance", "balanced", "fidelity"])
        self.assertIsNone(cm.CHAR_TIER_SLOT)


class RuntimeTests(unittest.TestCase):
    def test_every_blob_read_goes_through_model_row(self):
        """(lead condition b) no reader of the models.pak index outside model_row: placements, load_slot (held weapons, vehicle crew, actors,
        cinematic preload), player_body_load, the sky and ring meshes."""
        outside = LEVEL.replace(body("static void model_row("), "")
        size_only = re.search(r"^static uint32_t model_pak_row_bytes\(.*$", LEVEL, re.M).group()   # F141: a row's size for the serial rows, no blob read
        self.assertIn("return table[slot * 3 + 2];", size_only)
        outside = outside.replace(size_only, "")
        # the other {key, offset, size} indexes: anims.pak, impostors.pak (DCIP), the scripted cards (DCSP), cinematic_anims.pak
        for name, magic in (("static const uint8_t *anim_entry(", "anim_table[i * 3 + 1]"), ("static void load_cards(void) {", 'memcmp(head, "DCIP", 4)'),
                            ("static void load_motion_cards(void) {", 'memcmp(head, "DCSP", 4)'),
                            ("static void open_scene_animations(unsigned scene) {", 'memcmp(head, "DCAP", 4)')):
            other = body(name)
            self.assertIn(magic, other, name)
            outside = outside.replace(other, "")
        self.assertEqual(re.findall(r"(?:table|model_index)\[[^\]]*\*\s*3\s*\+\s*[12]\]", outside), [])
        calls = [m.start() for m in re.finditer(r"\bload_model\(", LEVEL)]
        slot = body("static int load_model_slot_read(model_t *m, FILE *pakf, const uint32_t *table, uint32_t slot) {")   # F141: load_model_slot times it
        bodies = body("static void ff_bodies_load(FILE *pakf, const uint32_t *table, uint32_t mcount) {")   # FIREFIGHT's Halo 1 Chief for a bot when an alternate player body is on: its row comes from model_row(.., 1, &row) just above the load_model
        self.assertIn("model_row(pakf, table, row_slot, 1, &row);", bodies)
        xfar = body("static void xfar_load_meshes(void) {")   # XFAR (2026-10-27): the far-far meshes of models_x.pak, its own DCMT side pak (model_tier_pak_find rows), never models.pak's index
        self.assertIn('fopen(map_file("models_x.pak"), "rb")', xfar)
        sxfar = body("static void sxfar_load_meshes(void) {")   # SUPER XFAR (731de0c7, #265): the under-24 px character meshes, models_x.pak rows (model_sxfar_row), never models.pak's index
        self.assertIn("model_sxfar_row(", sxfar)
        aimf = body("static void aimf_pump(void) {")   # AIMED DETAIL (F-AIMED-FIDELITY): the aimed enemy's Fidelity blob, models_f.pak's own rows (aimf_open), never models.pak's index
        self.assertIn("MODEL_TIER_PAK_FIDELITY", body("static int aimf_open(void) {"))
        female = body("static void mp_female_load(void) {")   # MULTIPLAYER female Spartan (2026-11-03): its own file spartan_f.bin, never models.pak's index
        self.assertIn('fopen(map_file("spartan_f.bin"), "rb")', female)
        for c in calls:
            line = LEVEL[LEVEL.rindex("\n", 0, c) + 1:LEVEL.index("\n", c)]
            self.assertTrue(line.startswith("static int load_model(") or line.strip() in slot or line.strip() in bodies or line.strip() in xfar or line.strip() in sxfar or line.strip() in female or line.strip() in aimf, line)
        self.assertNotRegex(LEVEL, r"(?:loading_read|read_at)\(\s*(?:model_pak|pakf)\s*,\s*(?:table|model_index)")

    def test_latched_at_level_load(self):
        self.assertIn("#define CHARACTER_TIER_PAKS 1", LEVEL)
        opener = body("static void tier_pak_open(")
        self.assertIn("CHARACTER_TIER_PAKS ? model_tier_pak_tier(cinema_mode ? cine_tier : play_tier) : MODEL_TIER_PAK_NONE", opener)
        options = body("static void video_apply_options(")
        self.assertIn("play_tier = hero_tier == MODEL_TIER_BALANCED ? MODEL_TIER_PERFORMANCE : hero_tier;", options)
        self.assertIn("cd = video ? video->cutscene_detail", options)
        self.assertIn('memcmp(head, "DCMT", 4)', opener)
        loads = body("static int load_models(const char *name) {")
        self.assertIn("tier_pak_open();", loads)
        self.assertLess(loads.index('fopen(map_file("models.pak"), "rb")'), loads.index("tier_pak_open();"))
        self.assertNotIn("tier_pak_open", body("static void video_apply_options("))   # a resume never reloads the characters
        self.assertIn("tier_pak_close();", body("static void unload_models(void) {"))
        self.assertIn("m->model_crc = slimmed ? 0 : row->tier ? row->crc : impostor_crc32(d, size);", body("static int load_model(model_t *m, const model_row_t *row) {"))   # F85: the gameplay slice is another file, the card crc is the whole blob's

    def test_docs(self):
        readme = (ROOT / "docs/GAME_GUIDE.md").read_text(encoding="utf-8")
        self.assertIn("change **at each load**", readme)
        self.assertIn("reaches them at the next load (the next area of the map, the next map or a new game)", (ROOT / "docs" / "CONTROLS.md").read_text(encoding="utf-8"))
        self.assertEqual((ROOT / "src" / "menu_draw.c").read_text(encoding="utf-8").split("static const char *const level_notes[", 1)[1].split("static const char *const wall_levels[", 1)[0].count("Next load."), 0)   # her rule 2026-11-15: two values (LOW, DYNAMIC), Gouache's notes carry no load wording; level_notes keeps six slots by stored value
        if (ROOT / "docs" / "archive" / "graphics" / "PROP_REDUCTIONS.md").exists():
            doc = (ROOT / "docs" / "archive" / "graphics" / "PROP_REDUCTIONS.md").read_text(encoding="utf-8")
            self.assertIn("## Character cuts", doc)
            self.assertIn("models.c` `render_model` :1046-1050", doc)


if __name__ == "__main__":
    unittest.main()
