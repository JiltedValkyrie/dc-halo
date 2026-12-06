"""#122 (her order 2026-11-08, F-GRENADE-FLEE-OFF, DEPARTURE): the grenade flee (notice, dive, walk-off and their probes) is behind DEBUG > RENDER GRENADE FLEE,
this session only, OFF by default on every image: units ignore a live grenade. The vehicle run-over walk (F-AI-DANGER) is unchanged."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


class GrenadeFleeToggle(unittest.TestCase):
    def test_ai_gate(self):
        ai = read("src/ai.c")
        self.assertIn("static int grenade_flee;", ai)   # bss: 0 = off at boot
        self.assertIn("void ai_set_grenade_flee(int on) { grenade_flee = on != 0; }", ai)
        self.assertIn("    if (!grenade_flee) return 0;   /* #122: off by default, the grenade is ignored */", ai)
        tick = ai[ai.index("static int danger_tick("):]
        tick = tick[:tick.index("\n}\n")]
        self.assertLess(tick.index("if (!grenade_flee) return 0;"), tick.index("grenade_zone("))   # off: no zone asked, no probe
        self.assertIn("gren_n = grenade_flee ? gameplay_live_grenades(g, gren_live) : 0;", ai)
        self.assertIn("if (vehicle_danger_fn && vehicle_danger_fn(w->user, a->pos, zone) && danger_escape(w, g, u, a, slot, zone, 0)) return 1;", ai)   # vehicles: unchanged
        self.assertIn("void ai_set_grenade_flee(int on);", read("src/ai.h"))

    def test_menu_bit_is_session_only(self):
        menu_h = read("src/menu.h")
        self.assertIn("MENU_DBG_KEEP_ON = 32768u, MENU_DBG_ALL = 65535u,\n       MENU_DBG_GRENADE_FLEE = 65536u, MENU_DBG_DETOUR_MEMO = 131072u, MENU_DBG_AI_UNREACHABLE = 262144u, MENU_DBG_AI_SWARM = 524288u, MENU_DBG_AI_DETOUR_BUDGET = 1048576u, MENU_DBG_AI_SKIP_ASYNC = 2097152u, MENU_DBG_BSP_CHUNKS = 4194304u, MENU_DBG_AI_FAST_COLL = 8388608u /* set = AI FAST COLL OFF (default ON, 2026-12-05) */, MENU_DBG_AI_HENS_EYES = 16777216u };", menu_h)   # F-AI-HENS-EYES: above MENU_DBG_ALL too (never saved)
        self.assertNotIn("GRENADE_FLEE", read("src/settings.c"))
        self.assertIn("ai_set_grenade_flee((dbg_bits & MENU_DBG_GRENADE_FLEE) != 0);", read("src/level.c"))
        menu_c = read("src/menu.c")
        self.assertIn("{ VROW_DEBUG_GRENADE_FLEE, MENU_DBG_GRENADE_FLEE }, { VROW_DEBUG_DETOUR_MEMO, MENU_DBG_DETOUR_MEMO }, { VROW_DEBUG_AI_UNREACHABLE, MENU_DBG_AI_UNREACHABLE }, { VROW_DEBUG_AI_SWARM, MENU_DBG_AI_SWARM }, { VROW_DEBUG_AI_DETOUR_BUDGET, MENU_DBG_AI_DETOUR_BUDGET }, { VROW_DEBUG_AI_SKIP_ASYNC, MENU_DBG_AI_SKIP_ASYNC }, { VROW_DEBUG_BSP_CHUNKS, MENU_DBG_BSP_CHUNKS }, { VROW_DEBUG_AI_FAST_COLL, MENU_DBG_AI_FAST_COLL }, { VROW_DEBUG_AI_HENS_EYES, MENU_DBG_AI_HENS_EYES } };", menu_c)   # F-AI-HENS-EYES: the row joins the DEBUG table
        self.assertIn("{ VROW_DEBUG_SHIP_CARDS, VROW_DEBUG_ALL_CARDS, VROW_DEBUG_GRENADE_FLEE,", menu_c)   # the flashlight rows follow it (F-FLASH-TUNE)
        self.assertIn("case VROW_CMP_KEEP_ON: case VROW_DEBUG_GRENADE_FLEE:", menu_c)   # the MP ELF greys it
        draw = read("src/menu_draw.c")
        self.assertIn('*label = "GRENADE FLEE";', draw)
        self.assertIn('v->debug_bits & MENU_DBG_GRENADE_FLEE ? "ON" : "OFF"', draw)


class GrenadeStagger(unittest.TestCase):
    """#122 F-GRENADE-STAGGER (her go 2026-11-08, DEPARTURE timing only vs OpenCE actions.c:4432): with the flee on, a grenade's zone is asked on the unit's own tick of four,
    the walk starts on the heading alone and its probe comes on a look tick; tests/ai_test.c counts the probes (mode 0 the OpenCE timing, mode 1 the stagger)."""
    def test_stagger_pieces(self):
        ai = read("src/ai.c")
        self.assertIn("#define AI_GREN_STAGGER 1", ai)   # -DAI_GREN_STAGGER=0 compiles it out (the A / B image)
        self.assertIn("#if AI_GREN_STAGGER\nstatic int gren_stagger = 1;", ai)
        self.assertIn("#define GREN_STAGGER 4u", ai)
        self.assertIn("#define GREN_RELOOK 15u", ai)   # 500 ms at 30 ticks a second
        self.assertIn("if (!look && !walking) return 0;", ai)
        self.assertNotIn("walk > speed * zone[8]", ai)   # Lead ruling 2026-11-08: no fuse stand (OpenCE walks or dives, actions.c:4612-4617), timing only
        self.assertIn("const float dx = side == 1 ? -ay : ay, dy = side == 1 ? ax : -ax;   /* left (-j, i), right (j, -i) */", ai)   # the other sides: OpenCE's perpendiculars of the alignment (:4073-4080)
        self.assertIn("if (n < 0.033333335f) { ax = zone[0] - a->pos[0]; ay = zone[1] - a->pos[1];", ai)   # at rest: toward the grenade (:4048-4065), so the sides are tangential
        self.assertIn("void ai_set_grenade_stagger(int on);", read("src/ai.h"))
        test = read("tests/ai_test.c")
        self.assertIn("CHECK(max_tick[1] <= 2 && max_tick[1] < max_tick[0]);", test)
        self.assertEqual(test.count("ai_set_grenade_stagger(0);"), 2)   # the two OpenCE-timing blocks

    def test_vehicle_path_unchanged(self):
        ai = read("src/ai.c")
        self.assertIn("if (vehicle_danger_fn && vehicle_danger_fn(w->user, a->pos, zone) && danger_escape(w, g, u, a, slot, zone, 0)) return 1;", ai)
        self.assertIn("flee_cache[slot].live == 1) {   /* #122 FLEE CACHE", ai)   # danger_escape reads only its own entries


if __name__ == "__main__":
    unittest.main()
