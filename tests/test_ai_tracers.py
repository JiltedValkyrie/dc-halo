"""Campaign AI tracers and muzzle flash (FEATURE_GAPS F-AI-TRACERS, R1; refs #172 family, #154).

OpenCE items/weapons.c:2582 (rounds_between_tracers: every round is counted, a tracer round is `seq++ >= N`) and
items/projectiles.c:368-375 (only a bullet with a contrail shows a tracer); items/weapons.c:2717 (weapon_trigger_fire: the firing effect each shot, every owner).
Port: gameplay.c actor_shoot counts each AI hitscan round per actor slot (bullet_tracer_round, src/bullet_tracer.h) and emits
GP_EVENT_ACTOR_TRACER for a tracer round of a contrail bullet; level.c combat_event draws it (add_bullet_tracer, the 24 ring
shared with the player) and the flash (fx_ai_flash). Campaign only (#if !DCE_MULTIPLAYER); FIREFIGHT keeps its own flash.
Run: python -m unittest tests.test_ai_tracers"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body_of(src, head, end="\n}\n"):
    body = src[src.index(head):]
    return body[:body.index(end)]


class Cadence(unittest.TestCase):
    """The AI counter uses the same rule as the player (bullet_tracer_round): N = 0 every round, rate 0 every round, else every N+1th."""

    def test_rule_matches_opence(self):
        seq = 0
        # Python mirror of src/bullet_tracer.h bullet_tracer_round (the C host test covers the header itself).
        def tracer(between, rate=1.0):
            nonlocal seq
            if rate == 0.0:
                return 1
            if seq >= between:
                seq = 0
                return 1
            seq += 1
            return 0
        pattern = [tracer(3) for _ in range(8)]
        self.assertEqual(pattern, [0, 0, 0, 1, 0, 0, 0, 1])
        seq = 0
        self.assertEqual([tracer(0) for _ in range(4)], [1, 1, 1, 1])


class Wiring(unittest.TestCase):
    def setUp(self):
        self.gp = read("src/gameplay.c")
        self.gh = read("src/gameplay.h")
        self.lv = read("src/level.c")
        self.fx = read("src/fx.c")
        self.fxh = read("src/fx.h")

    def test_event_kind_is_new_and_unique(self):
        self.assertIn("GP_EVENT_ACTOR_TRACER = 16777216", self.gh)
        self.assertEqual(len(re.findall(r"= 16777216\b", self.gh)), 1)

    def test_actor_shoot_counts_each_hitscan_round_and_emits_tracer_rounds(self):
        body = body_of(self.gp, "static void actor_shoot(", "\n}\n")
        block = body[body.index("#if !DCE_MULTIPLAYER"):body.index("#endif", body.index("#if !DCE_MULTIPLAYER"))]
        self.assertIn("bullet_tracer_round(&aitracer_seq[slot], t->rounds_between_tracers, t->rof_final)", block)
        self.assertIn("weapon_tracers_known() && bullet_tracer_round(&aitracer_seq[slot]", block)   # a stale v16 weapons.bin: no AI tracers either (#172 v3)
        self.assertIn("ctd->contrail_tag != WPN_NONE", block)
        self.assertIn("a->kind != GP_SENTINEL_K && a->weapon != WPN_SNIPER", block)
        self.assertIn("emit(g, world, GP_EVENT_ACTOR_TRACER, a->id, from, cend);", block)
        self.assertIn("shz_vec3_add(shz_vec3_init(from[0], from[1], from[2]), shz_vec3_scale(shz_vec3_init(dir[0], dir[1], dir[2]), crange))", block)   # SH4ZAM (Parity)
        # the counter sits before the sniper / sentinel trail, which is unchanged
        self.assertLess(body.index("aitracer_seq[slot]"), body.index("GP_EVENT_SNIPER_TRAIL"))

    def test_counter_is_campaign_only_and_reset_per_level(self):
        self.assertIn("static unsigned aitracer_seq[GP_MAX_ACTORS];", self.gp)
        reset = body_of(self.gp, "void gameplay_aifire_reset(void) {", "\n}\n")
        self.assertIn("memset(aitracer_seq, 0, sizeof(aitracer_seq));", reset)
        self.assertLessEqual(self.gp.count("aitracer_seq"), 5)

    def test_level_draws_tracer_and_flash_campaign_only(self):
        self.assertIn("if(kind==GP_EVENT_ACTOR_TRACER) ai_tracer_event(pos,target);", self.lv)
        helpers = body_of(self.lv, "static void ai_tracer_event(", "\n}\n")
        self.assertIn("!firefight_mode", helpers)
        self.assertIn("add_bullet_tracer(from, to)", helpers)
        flash = body_of(self.lv, "static void ai_muzzle_flash(", "\n}\n")
        self.assertIn("fx_ai_flash(&fx_pool, pos, plasma)", flash)
        self.assertNotIn("!firefight_mode", flash)   # FIREFIGHT bots get it; its enemies take the fx_enemy_flash branch (no double)
        cb = self.lv[self.lv.index("if(firefight_mode && !ff_is_bot_id(id)) {"):]
        self.assertLess(cb.index("fx_enemy_flash("), cb.index("else ai_muzzle_flash("))   # the flash is the else of the FIREFIGHT enemy branch
        # MP bots: their own flash + streak in mp_fire_as_actor -> mp_fx_shot (fx_muzzle + add_tracer); R1 stays campaign (no double in MP)
        self.assertIn("if (!i) mp_fx_shot(mp_fx_muzzle(slot, origin), end, t);", self.lv)
        self.assertIn("#if !DCE_MULTIPLAYER", self.lv[self.lv.index("#define AI_FLASH_RANGE 40.0f") - 600:self.lv.index("#define AI_FLASH_RANGE 40.0f")])
        self.assertIn("else ai_muzzle_flash(pos,t && !t->hitscan);", self.lv)
        self.assertIn("#define AI_FLASH_RANGE 40.0f", self.lv)
        self.assertIn("#define AI_TRACER_RANGE 90.0f", self.lv)

    def test_fx_helper_is_one_additive_flash_quad(self):
        body = body_of(self.fx, "void fx_ai_flash(", "\n}\n")
        self.assertEqual(body.count("spawn("), 1)
        self.assertIn("FX_SHEET_FLASH, FX_ADDITIVE, pos, 0.07f, 0.047f, 0.067f", body)   # Gouache: the FP petal sheet at 2/3
        self.assertIn("void fx_ai_flash(fx_t *fx, const float pos[3], int plasma);", self.fxh)

    def test_no_per_frame_printf_added(self):
        self.assertNotIn("printf", body_of(self.lv, "static void ai_tracer_event(", "\n}\n"))
        self.assertNotIn("printf", body_of(self.fx, "void fx_ai_flash(", "\n}\n"))


if __name__ == "__main__":
    unittest.main()
