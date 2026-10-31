"""Map kinds of the bitmap converter: the campaign leaves out UI art it never draws, a multiplayer kind keeps it (docs/archive/feature/HUD.md "Disc")."""
import json
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import convert_bitmaps as cb  # noqa: E402
import export_hud_sprites as eh  # noqa: E402

B = chr(92)
SHELL = ("loading", "xdemos_wait", "postgame_carnage_report", "alert_bkd")
SCOPES = ("sniper_scope_mask_sm", "sniper_scope_mask2", "pistol_scope_mask", "pistol_scope_mask split", "hud_sweeper", "hud_sweeper_mask")
KEPT = ("menu_bkds", "pausebox_left", "helpbox_center", "a_butn_sm")


def shell(leaf):
    return B.join(("ui", "shell", "bitmaps", leaf))


class KindTests(unittest.TestCase):
    def test_campaign_skips_unused_shell_screens(self):
        for leaf in SHELL:
            self.assertTrue(cb.skipped_for_kind(shell(leaf), cb.KIND_CAMPAIGN), leaf)

    def test_campaign_skips_scope_masks_and_sweeper(self):
        for leaf in SCOPES:
            self.assertTrue(cb.skipped_for_kind(B.join(("ui", "hud", "bitmaps", "x", leaf)), cb.KIND_CAMPAIGN), leaf)

    def test_campaign_keeps_what_it_draws(self):
        for leaf in KEPT:
            self.assertFalse(cb.skipped_for_kind(shell(leaf), cb.KIND_CAMPAIGN), leaf)
        for leaf in ("hud_unit_meters", "hud_ammo_meters", "hud_reticles", "hud_counter_numbers", "sniper_scope_crosshairs2"):
            self.assertFalse(cb.skipped_for_kind(B.join(("ui", "hud", "bitmaps", "combined", leaf)), cb.KIND_CAMPAIGN), leaf)
        # the same leaf outside ui\shell is a world texture, never touched
        self.assertFalse(cb.skipped_for_kind(B.join(("levels", "a10", "bitmaps", "loading")), cb.KIND_CAMPAIGN))

    def test_mp_kind_keeps_everything(self):
        for leaf in SHELL + SCOPES:
            self.assertFalse(cb.skipped_for_kind(shell(leaf), cb.KIND_MP), leaf)

    def test_sprite_list_follows_the_kind(self):
        name = shell("postgame_carnage_report")
        try:
            eh.KIND = cb.KIND_CAMPAIGN
            self.assertFalse(eh.wanted(name))
            eh.KIND = cb.KIND_MP
            self.assertTrue(eh.wanted(name))
        finally:
            eh.KIND = cb.KIND_CAMPAIGN

    def test_unknown_kind_is_refused(self):
        with self.assertRaises(ValueError):
            eh.main(["--kind", "bogus"])


def sprite_table(path):
    """hud_sprites.pak (export_hud_sprites.py layout) -> ([(tag, [sprite index])], set of metered / traced sprite indices)."""
    b = path.read_bytes()
    nt, ns, nsp = struct.unpack_from("<III", b, 4)
    tags = [struct.unpack_from("<III", b, 16 + i * 12) for i in range(nt)]
    off = 16 + nt * 12
    seqs = [struct.unpack_from("<II", b, off + i * 8) for i in range(ns)]
    off += ns * 8 + nsp * 28
    (nm,) = struct.unpack_from("<I", b, off)
    metered = {struct.unpack_from("<I", b, off + 4 + i * 12)[0] for i in range(nm)}
    sheets = []
    for tag, first, count in tags:
        sheets.append((tag, [k for q in range(first, first + count) for k in range(seqs[q][0], seqs[q][0] + seqs[q][1])]))
    return sheets, metered


class StubTests(unittest.TestCase):
    def test_stub_list_is_campaign_only_and_ui_hud_only(self):
        for leaf in cb.STUB_SHEETS:
            self.assertTrue(cb.stubbed_for_kind(B.join(("ui", "hud", "bitmaps", "combined", leaf)), cb.KIND_CAMPAIGN), leaf)
            self.assertFalse(cb.stubbed_for_kind(B.join(("ui", "hud", "bitmaps", "combined", leaf)), cb.KIND_MP), leaf)
            self.assertFalse(cb.stubbed_for_kind(B.join(("levels", "a10", "bitmaps", leaf)), cb.KIND_CAMPAIGN), leaf)
        for leaf in ("hud_ammo_alphas", "hud_counter_numbers", "hud_unit_backgrounds"):
            self.assertFalse(cb.stubbed_for_kind(B.join(("ui", "hud", "bitmaps", "combined", leaf)), cb.KIND_CAMPAIGN), leaf)

    def test_no_stubbed_sheet_is_ever_uploaded(self):
        """level.c hud_keep_mark uploads every sprite hud_game_each_texture lists: each non-metered, non-traced sprite of every sheet but
        the messaging icons. A stubbed sheet must have none of those (its meters and traced shapes never touch a texture)."""
        checked = 0
        for m in "a10 a30 a50 b30 b40 c10 c20 c40 d20 d40".split():
            base = ROOT / "assets_build" / m
            if not (base / "hud_sprites.pak").exists() or not (base / "bitmaps.json").exists():
                continue
            names = {r["tag"]: r["name"] for r in json.loads((base / "bitmaps.json").read_text(encoding="utf-8")) if "tag" in r and "name" in r}
            sheets, metered = sprite_table(base / "hud_sprites.pak")
            for tag, sprites in sheets:
                name = names.get(tag, "")
                if not cb.stubbed_for_kind(name, cb.KIND_CAMPAIGN):
                    continue
                checked += 1
                if name.lower().endswith(("hud_msg_icons", "hud_msg_icons_sm")):
                    continue   # hudg messaging icons: hud_game_each_texture skips this tag outright (prompts are text); the _sm sheet (menu button glyphs, globals goo map2) is in the sprite table, but a size 0 stub is never marked or uploaded (hud_keep_mark)
                drawn = [k for k in sprites if k not in metered]
                self.assertEqual(drawn, [], f"{m}: {name} is stubbed but sprites {drawn} would be uploaded")
        if not checked:
            self.skipTest("assets_build hud_sprites.pak / bitmaps.json missing")

    def test_level_refuses_a_stub(self):
        src = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertRegex(src, r"if \(!entries\[entry\]\.size\)\s+return NULL;")
        self.assertIn("entry >= 0 && entries[entry].size) hud_keep[entry] = 1", src)


if __name__ == "__main__":
    unittest.main()
