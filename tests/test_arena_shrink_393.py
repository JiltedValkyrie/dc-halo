"""#393 d40 arena shrink (her b2 d40 end-load RAM gate; Parity memo_392, Junior memo_393). v2.

The d40 BSP arena is d40c's size (3,506,320 B = 3,424 KB, the biggest BSP) for every BSP of the map. At the FIRST CHECKPOINT written while d40f / d40g / d40h is loaded
(save_checkpoint -> campaign_arena_shrink_d40) it shrinks in place to the biggest BSP still ahead (d40h, 3,062,088 B): +434 KB free on d40f / d40g / d40h. Why the checkpoint:
a death retry restores the last checkpoint, so after it a retry loads that BSP or a later one; nothing walks back (the scenario's BSP switch volumes have 4 -> 5 and no 5 -> 4)
and no script after enc6 switches to d40a-e. A BSP the shrunk arena cannot carry (RESTART LEVEL, a scene) asks the full hold again (campaign_bsp_hold_named ->
campaign_bsp_hold_early -> hold_size frees the arena and takes the hole), the cap going with the arena. Text pins on level.c; sizes and scripts from assets_build/d40 when built."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
BSP = ROOT / "assets_build" / "d40" / "bsp"
AHEAD = ("d40f", "d40g", "d40h", "d40_terrain")
BEHIND = ("d40a", "d40b", "d40c", "d40d", "d40e")
NAMES = "d40a d40b d40c d40d d40e d40f d40g d40h d40_terrain d40_space".split()
WASTE_MAX_D40 = 2900 * 1024
# the scenario's `bsp switch trigger volumes` (source, destination), read from the d40 scnr tag (halotags, 2026-11-15): walking between BSPs
SWITCH_VOLUMES = [(1, 0), (0, 1), (2, 1), (1, 2), (2, 3), (3, 2), (4, 3), (3, 4), (5, 6), (6, 7), (5, 6), (6, 5), (4, 5)]


from tests import xiso_config   # HALO_XISO: a named skip on each class; the module imports without the disc
XISO = xiso_config.present()
def func(name):
    i = re.search(r"static (?:void|void \*) ?" + name + r"\([^)]*\) \{", LEVEL).start()
    j = LEVEL.index("\n}\n", i)
    return LEVEL[i:j]


@unittest.skipUnless(XISO, xiso_config.REASON)
class ArenaShrink(unittest.TestCase):
    def test_the_shrink_waits_for_a_checkpoint_on_d40f_g_h(self):
        body = func("campaign_arena_shrink_d40")
        self.assertIn("map_current() != MAP_D40 || campaign_arena_cap || !campaign_bsp_placeholder || !bsp_in_arena", body)
        self.assertIn('strstr(arena_bsp_path, "/d40f.dcb") || strstr(arena_bsp_path, "/d40g.dcb") || strstr(arena_bsp_path, "/d40h.dcb")', body)
        self.assertIn('static const char *const ahead[] = { "d40f", "d40g", "d40h", "d40_terrain" };', body)
        self.assertIn("void *p = realloc(campaign_bsp_placeholder, keep);", body)
        self.assertIn("campaign_bsp_placeholder_size = keep;\n    campaign_arena_cap = keep;", body)
        save = LEVEL[LEVEL.index("static void save_checkpoint(void) {"):]
        save = save[:save.index("\n}\n")]
        self.assertIn("campaign_arena_shrink_d40();", save)   # after the snapshot is complete
        load = LEVEL[LEVEL.index("static int load_assets(const char *name) {"):]
        self.assertNotIn("campaign_arena_shrink_d40", load[:20000])   # not at the load

    def test_the_cap_rules(self):
        named = func("campaign_bsp_hold_named")
        self.assertIn("if (campaign_arena_cap && campaign_bsp_file_size(bsp_name) <= campaign_arena_cap) return;", named)   # the shrunk arena stands for a BSP that fits it
        self.assertIn("if (BSP_ARENA_MAP(map_current())) { campaign_bsp_hold_early(map_current()); return; }", named)       # a bigger one asks the full hold: hold_size regrows
        early = func("campaign_bsp_hold_early")
        self.assertNotIn("campaign_arena_cap", early)   # a fresh start / a scene always asks the full size
        self.assertIn("campaign_arena_cap = 0;", func("campaign_bsp_placeholder_free"))   # the cap goes with the arena (the map's end, a regrow)
        hold = func("campaign_bsp_hold_size")
        self.assertIn("if (!BSP_ARENA_MAP(map_current()) || campaign_bsp_placeholder_size >= want) return;", hold)
        self.assertIn("campaign_bsp_placeholder_free();", hold)   # an arena too small for the wanted BSP goes back, then the hole is taken again

    def test_restart_level_regrows_the_arena_as_a_fresh_start(self):
        # Lead 2026-11-15: RESTART LEVEL after the shrink frees the arena and takes the full hold first, exactly as a fresh map start (d40b -> d40c behave as before the shrink)
        regrow = func("campaign_arena_regrow")
        self.assertIn("if (!campaign_arena_cap) return;", regrow)                       # no shrink, nothing to do
        self.assertLess(regrow.index("campaign_bsp_placeholder_free();"), regrow.index("campaign_bsp_hold_early(map_current());"))   # release, then the full hold
        # the fresh start: the same two calls in the same order (level_campaign, action 1 / 5 / no campaign)
        fresh = LEVEL[LEVEL.index("if(action==1 || action==5 || !campaign_valid) {"):]
        fresh = fresh[:fresh.index("char package[64];")]
        self.assertIn("campaign_bsp_hold_early(map_current());", fresh)
        self.assertNotIn("campaign_arena_cap", fresh)                                   # hold_early takes the full size whatever the cap says (the cap went with the arena at the free)
        # the restart: no checkpoint -> restore_checkpoint fails -> the regrow, before campaign_begin_state and every load of the restarted map
        call = LEVEL.index("                campaign_arena_regrow();")
        self.assertIn("if(restore_checkpoint()<0) {", LEVEL[call - 160:call])           # inside the no checkpoint branch
        self.assertIn("campaign_begin_state(retry_difficulty)", LEVEL[call:call + 400])   # before the restarted map's state and loads
        self.assertEqual(LEVEL.count("campaign_arena_regrow();"), 1)                    # one call site: the retry with a checkpoint keeps the shrunk arena (its BSP is d40f or later)

    def test_a_bsp_the_shrunk_arena_cannot_carry_falls_back_to_the_plain_path(self):
        # arena_take refuses (size < n) -> campaign_bsp_hold_take hands the hold back -> memalign: the way the BSP loaded before the arena existed (F79)
        take = func("campaign_bsp_arena_take")
        self.assertIn("campaign_bsp_placeholder_size >= n && campaign_bsp_placeholder_size - n <= BSP_ARENA_WASTE(map_current())", take)
        self.assertIn("return NULL;", take)
        hold_take = func("campaign_bsp_hold_take")
        self.assertIn("if (!held || campaign_bsp_placeholder_size < n) { campaign_bsp_placeholder_free(); return NULL; }", hold_take)
        load = LEVEL[LEVEL.index("static int load_assets(const char *name) {"):]
        self.assertIn("if (!bsp) bsp = memalign(32, (size_t)n);", load[:20000])

    def test_sizes(self):
        sizes = {n: (BSP / f"{n}.dcb").stat().st_size for n in AHEAD + BEHIND if (BSP / f"{n}.dcb").exists()}
        if len(sizes) < len(AHEAD + BEHIND):
            self.skipTest("assets_build/d40 not built")
        arena = max(sizes.values())
        self.assertEqual(arena, sizes["d40c"])   # the biggest BSP is d40c
        keep = (max(sizes[n] for n in AHEAD) + 31) & ~31
        self.assertEqual(keep, sizes["d40h"] + (-sizes["d40h"] % 32))
        self.assertGreater(arena - keep, 400 * 1024)   # the gain: 434 KB
        for n in AHEAD:   # every BSP ahead fits the shrunk arena and stays under the waste cap (campaign_bsp_arena_take)
            self.assertLessEqual(sizes[n], keep, n)
            self.assertLessEqual(keep - sizes[n], WASTE_MAX_D40, n)
        self.assertTrue(any(sizes[n] > keep for n in BEHIND))   # d40b / d40c / d40e would not fit: they ask the full hold

    def test_no_walk_back_from_d40f(self):
        self.assertIn((4, 5), SWITCH_VOLUMES)       # d40e -> d40f
        self.assertNotIn((5, 4), SWITCH_VOLUMES)    # and no way back
        for src, dst in SWITCH_VOLUMES:
            if src >= 5:
                self.assertGreaterEqual(dst, 5, (NAMES[src], NAMES[dst]))   # past d40f a volume only leads to d40f / g / h
        events = ROOT / "assets_build" / "d40" / "campaign" / "events.json"
        if not events.exists():
            return
        import json
        goes = {}
        for ev in json.loads(events.read_text(encoding="utf-8")):
            if ev.get("name") == "switch_bsp":
                goes.setdefault(ev["owner"], set()).add(NAMES[int(re.search(r"\(switch_bsp (\d+)\)", ev["review_expression"]).group(1))])
        for script in ("cutscene_lose", "x70_finale", "hack_thingie_for_jason", "happy_easter"):
            self.assertTrue(goes[script] <= set(AHEAD) | {"d40_space"}, (script, goes[script]))   # the scripts that run once the player is past enc6
        self.assertEqual(goes["x70_bridge"], {"d40b", "d40e"})                  # enc2_5 -> cinematic_bridge: the bridge scene, before enc6
        self.assertEqual(goes["cutscene_insertion"], {"d40a", "d40_terrain"})   # mission -> cinematic_intro: the start

    def test_live_scenario_switch_volumes(self):
        try:
            sys.path.insert(0, str(ROOT / "tools" / "assets"))
            import halotags as ht
            scnr = [t for t in ht.load_map("d40").find("scnr")][0].node
            live = [(r["source"], r["destination"]) for r in scnr["bsp switch trigger volumes"]]
        except Exception as exc:   # no map data on this machine
            self.skipTest(f"d40 map not readable: {type(exc).__name__}")
        self.assertEqual(live, SWITCH_VOLUMES)


if __name__ == "__main__":
    unittest.main()
