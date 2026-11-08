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
        self.assertIn("return grenade_flee && grenade_zone(w, g, a, slot, zone) && danger_escape(w, g, u, a, slot, zone, 1);", ai)
        self.assertIn("gren_n = grenade_flee ? gameplay_live_grenades(g, gren_live) : 0;", ai)
        self.assertIn("if (vehicle_danger_fn && vehicle_danger_fn(w->user, a->pos, zone) && danger_escape(w, g, u, a, slot, zone, 0)) return 1;", ai)   # vehicles: unchanged
        self.assertIn("void ai_set_grenade_flee(int on);", read("src/ai.h"))

    def test_menu_bit_is_session_only(self):
        menu_h = read("src/menu.h")
        self.assertIn("MENU_DBG_KEEP_ON = 32768u, MENU_DBG_ALL = 65535u,\n       MENU_DBG_GRENADE_FLEE = 65536u };", menu_h)   # above MENU_DBG_ALL: never saved
        self.assertNotIn("GRENADE_FLEE", read("src/settings.c"))
        self.assertIn("ai_set_grenade_flee((dbg_bits & MENU_DBG_GRENADE_FLEE) != 0);", read("src/level.c"))
        menu_c = read("src/menu.c")
        self.assertIn("{ VROW_DEBUG_GRENADE_FLEE, MENU_DBG_GRENADE_FLEE } };", menu_c)
        self.assertIn("{ VROW_DEBUG_SHIP_CARDS, VROW_DEBUG_ALL_CARDS, VROW_DEBUG_GRENADE_FLEE },", menu_c)
        self.assertIn("case VROW_CMP_KEEP_ON: case VROW_DEBUG_GRENADE_FLEE:\n", menu_c)   # the MP ELF greys it
        draw = read("src/menu_draw.c")
        self.assertIn('*label = "GRENADE FLEE";', draw)
        self.assertIn('v->debug_bits & MENU_DBG_GRENADE_FLEE ? "ON" : "OFF"', draw)


if __name__ == "__main__":
    unittest.main()
