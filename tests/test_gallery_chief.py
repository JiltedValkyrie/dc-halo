"""The ONI DATABASE viewer shows the REAL campaign Chief (her word 2026-10-30, FEATURE_GAPS F77): build_gallery.py builds MASTER CHIEF as a PACKAGE entry (the map's built blob with its hand cut tiers, the baked colour
map, the 512 twin, the grey mask entry 0xF0) with the row flag ROW_BAKED; level.c then draws him as a baked scene (no per-vertex armour pass, the per pixel mask pass), and the CHIEF tabs' ROOM light reaches the
viewer's draw. A pak without the flag (every pak before the rebake) looks as before."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
BUILD = (ROOT / "tools" / "assets" / "build_gallery.py").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(text, start):
    i = text.index(start)
    return text[i:text.index("\n}\n", i)]


class Level(unittest.TestCase):
    def test_flag_is_the_same_bit_in_the_builder_and_the_viewer(self):
        import build_gallery as bg
        self.assertEqual(int(re.search(r"#define GALLERY_ROW_BAKED (\d+)u", LEVEL).group(1)), bg.ROW_BAKED)
        self.assertEqual(bg.ROW_BAKED & (bg.ROW_ANIMS | bg.ROW_START_FIRST | bg.ROW_HIDDEN | bg.ROW_BUMP | bg.ROW_DETAIL | bg.ROW_ALT | bg.ROW_BODY), 0)   # a bit of its own

    def test_the_flag_is_read_per_entry_and_cleared_on_exit(self):
        self.assertIn("gallery_baked_entry = row ? (row->flags & GALLERY_ROW_BAKED) != 0 : 0;", LEVEL)
        self.assertIn("    gallery_on = 0;\n    gallery_baked_entry = 0;", LEVEL)

    def test_an_old_pak_keeps_the_old_look(self):
        # both gates need the flag in the viewer; with it unset they are exactly what they were (!gallery_on / cinema_mode)
        self.assertIn("ev->mask >= 0 && (!gallery_on || gallery_baked_entry); }", LEVEL)
        gate = body(LEVEL, "static int cine_armour_mask_on(")
        self.assertIn("(m->chief || cinema_mode || (gallery_on && gallery_baked_entry)) && !draw_env_base_missing && m->env &&", gate)   # F85: the Chief in play too; the viewer still needs the flag

    def test_the_viewers_draw_takes_the_rooms_light(self):
        draw = LEVEL[LEVEL.index("const objlight_lighting_t *room = chief_room_lighting(m);"):]
        draw = draw[:draw.index("if (!translucent && !pose_skip) gallery_shadow_capture(m, pl, dist2);")]
        self.assertIn("const objlight_lighting_t *gallery_light = room ? room : GALLERY_LIGHTS_USE_KEY(gallery_lights) ? &key_fill : NULL;", draw)
        self.assertIn("build_ctx(m, pl, gallery_posed ? gallery_skin : NULL, gallery_light);", draw)
        self.assertIn("env_light_update(m, pl, room);", draw)   # the mask pass strength is the room's tint alpha


class Builder(unittest.TestCase):
    def test_the_chief_is_a_package_entry(self):
        import build_gallery as bg
        self.assertEqual(bg.PACKAGES["MASTER CHIEF"], ("a10", bg.CYBORG))
        self.assertIn("CORTANA", bg.PACKAGES)

    def test_the_mask_levels_name_the_armour_record(self):
        import build_gallery as bg
        self.assertIn(bg.ENV_LEVEL_FULL, bg.MASK_LEVELS)
        self.assertEqual(bg.ENV_LEVEL_FULL, 3)   # src/env_levels.h ENV_LEVEL_FULL
        self.assertEqual(bg.MASK_DATA_INDEX, 0xF0)
        self.assertIn("#define ENV_MASK_DATA_INDEX 0xF0", (ROOT / "src" / "env_levels.h").read_text(encoding="utf-8", errors="replace")) if "ENV_MASK_DATA_INDEX" in (ROOT / "src" / "env_levels.h").read_text(encoding="utf-8", errors="replace") else None

    def test_real_a10_package_has_the_baked_flag_the_mask_row_and_the_512_map(self):
        import build_gallery as bg
        assets = ROOT / "assets_build"
        if not (assets / "a10" / "models.pak").is_file() or not (assets / bg.CHIEF_ANIM_MAP / "anims.pak").is_file():
            self.skipTest("no assets_build")
        mapname, model_tag, blob, stats, maps, _ = bg.build_package_entry({"label": "MASTER CHIEF"}, assets)
        self.assertEqual(mapname, "a10")
        self.assertEqual(stats["row_flags"], bg.ROW_ANIMS | bg.ROW_BAKED)
        self.assertTrue(stats["anims"])                                     # the gameplay graph, as the ISO entry had it
        self.assertEqual([di for _, di, _ in stats["extra_rows"]], [0xF0])  # the cyborg multipurpose mask
        self.assertIn(stats["extra_rows"][0][0], bg.bitmap_ids(blob))       # and it is a tag the blob names (so it is renumbered with the rest)
        sides = sorted(e[3] for e in maps.values())
        self.assertIn(512, sides)                                           # the 512 twin is the base map's picture


if __name__ == "__main__":
    unittest.main()
