"""Map kinds of the bitmap converter: the campaign leaves out UI art it never draws, a multiplayer kind keeps it (docs/HUD.md "Disc")."""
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


if __name__ == "__main__":
    unittest.main()
