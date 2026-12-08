"""#441 DEBUG > AI rows (dev images, session only): AI MOVE HZ (gameplay_set_move_groups) and AI DETOUR MEMO (ai_set_detour_memo). Both default to today's behaviour BYTE FOR BYTE: the host harness
(tests/ai_walk_test.c, the real gameplay.c + ai.c over a10a) gives the same numbers unset, with groups 1 and with the memo untouched; groups 3 steps a third as often; the source pins keep the rows
dev-only, unsaved, and greyed in a match."""
import re
import unittest
from pathlib import Path

from test_ai_walk import run_harness

ROOT = Path(__file__).resolve().parents[1]


def read(name):
    return (ROOT / name).read_text(encoding="utf-8")


def stable(values):
    return {k: v for k, v in values.items() if "_us" not in k}   # the timing keys are host clock


class MoveGroupsAndMemo(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.base = stable(run_harness())
        cls.one = stable(run_harness(env_extra={"AI_MOVE_GROUPS": "1"}))
        cls.three = stable(run_harness(env_extra={"AI_MOVE_GROUPS": "3"}))

    def test_one_group_is_byte_identical(self):
        self.assertEqual(self.base, self.one)

    def test_three_groups_step_a_third_as_often(self):
        self.assertLess(self.three["step_calls"], 0.45 * self.base["step_calls"])
        self.assertGreater(self.three["step_calls"], 0.2 * self.base["step_calls"])

    def test_memo_off_is_the_default(self):
        self.assertEqual(self.base, stable(run_harness(env_extra={"X_UNUSED": "1"})))


class Pins(unittest.TestCase):
    def test_gameplay_runtime_groups(self):
        gp = read("src/gameplay.c")
        self.assertIn("static unsigned gp_move_groups = 1;", gp)
        self.assertIn("#define GP_MOVE_GROUPS gp_move_groups", gp)
        self.assertIn("speed * (GP_STEP * (float)gp_cur_n)", gp)   # F-AI-RATE-TIER: gp_cur_n = gp_move_groups outside the tiers
        self.assertIn("(1.0f / (float)gp_cur_n)", gp)
        self.assertIn("int due = (unsigned)i % GP_MOVE_GROUPS == g->tick % GP_MOVE_GROUPS;", gp)
        self.assertIn("if (due) move_actor(g, a, world);", gp)   # attack() stays on every tick, after it

    def test_ai_memo_is_off_by_default_and_keyed_to_a_quarter_wu(self):
        ai = read("src/ai.c")
        self.assertIn("static int detour_memo_on;", ai)
        self.assertIn("#define DMEMO_CELLS_PER_WU 4.0f", ai)
        self.assertIn("const int memo_r = detour_memo_on ? dmemo_get(a, target, memo_pt) : 0;", ai)
        self.assertIn("if (!known_none && memo_r == 0 && !nc->detour_ring && w && w->body_trace) {", ai)

    def test_rows_are_dev_only_unsaved_and_locked_in_a_match(self):
        level, menu, draw, mh = read("src/level.c"), read("src/menu.c"), read("src/menu_draw.c"), read("src/menu.h")
        self.assertIn("ai_set_detour_memo((ai_bits & MENU_DBG_DETOUR_MEMO) != 0);", level)
        self.assertIn("gameplay_set_move_groups(menu_dev_image && campaign_mode && !firefight_mode && !mp_mode && !cinema_mode && !cinematic_on ? (unsigned)((30 + menu_ai_move_hz_value() / 2) / menu_ai_move_hz_value()) : 1u);", level)
        self.assertIn("menu_ai_move_hz = MENU_AI_HZ_DEFAULT_IDX;", menu)   # a release image keeps 30
        self.assertIn("int menu_ai_move_hz = MENU_AI_HZ_DEFAULT_IDX;", menu)
        self.assertIn("#define MENU_AI_HZ_STEPS 31", mh)   # F-AI-RATE-TIER: 1 .. 30 Hz, then TIERS
        self.assertIn("#define MENU_AI_HZ_DEFAULT_IDX 30", mh)   # the default is the last step, TIERS
        self.assertNotIn("DETOUR_MEMO", read("src/settings.c"))
        self.assertNotIn("ai_move_hz", read("src/settings.c"))
        self.assertIn("{ VROW_DEBUG_AI_MOVE_HZ, VROW_DEBUG_DETOUR_MEMO, VROW_DEBUG_AI_UNREACHABLE, VROW_DEBUG_AI_SWARM, VROW_DEBUG_AI_DETOUR_BUDGET, VROW_DEBUG_AI_SKIP_ASYNC, VROW_DEBUG_BSP_CHUNKS, VROW_DEBUG_AI_FAST_COLL, VROW_DEBUG_AI_HENS_EYES },", menu)   # F-AI-HENS-EYES: the row joins the AI tab
        self.assertEqual(len(re.findall(r"VROW_DEBUG_AI_MOVE_HZ: case VROW_DEBUG_DETOUR_MEMO: case VROW_DEBUG_AI_UNREACHABLE: case VROW_DEBUG_AI_SWARM: case VROW_DEBUG_AI_DETOUR_BUDGET: case VROW_DEBUG_AI_SKIP_ASYNC: case VROW_DEBUG_BSP_CHUNKS: case VROW_DEBUG_AI_FAST_COLL: case VROW_DEBUG_AI_HENS_EYES:", menu)), 1)   # the MP ELF greys all rows (menu_dbg_row_locked)
        self.assertIn('*label = "AI MOVE HZ";', draw)
        self.assertIn('*label = "AI DETOUR MEMO";', draw)
        self.assertIn('"TOOLS", "AI", "CONTROLLERS", /* LANG DEV END */', draw)

    def test_unreachable_pins(self):
        ai, level, draw = read("src/ai.c"), read("src/level.c"), read("src/menu_draw.c")
        self.assertIn("static int unreach_on;", ai)
        self.assertIn("#define UNR_TICKS 150u", ai)   # OpenCE actor_perception.c:4351-4355: 150 ticks
        self.assertIn("if (unreach_on && unreach_marked(e->first_position + i, a->kind)) { unr_stat[1]++; marked_skipped++; continue; }", ai)
        self.assertIn("else if (unreach_on && unr_all_marked) {", ai)   # hold when every position is marked
        self.assertIn("ai_set_unreachable((ai_bits & MENU_DBG_AI_UNREACHABLE) != 0);", level)
        self.assertIn('*label = "AI UNREACHABLE";', draw)
        self.assertNotIn("UNREACHABLE", read("src/settings.c"))

    def test_notes_are_short_and_neutral(self):
        draw = read("src/menu_draw.c")
        for note in ("Steps a second enemies walk. Not saved.", "Stuck enemies reuse a way round found nearby. Not saved.", "Enemies drop firing spots they cannot reach. Not saved.", "Infection forms run straight at you. Not saved.", "Stuck enemies look for a way round one at a time. Not saved.", "Enemies check a shortcut over several ticks. Not saved."):
            self.assertIn('*note = "%s";' % note, draw)
            self.assertLessEqual(len(note), 100)


class DetourBudget(unittest.TestCase):
    """#441 AI DETOUR BUDGET (a DEBUG row, default off = today): one detour ring (two body probes) a tick over all stuck units; the rest hold and ask again next tick, none waits more than 30 ticks.
    Host harness over a10a (tests/ai_walk_test.c, AI_DETOUR_BUDGET=1): the units still arrive as often; the real c40 / a50 / b40 measurements are in docs/plans/FEATURE_GAPS.md F-AI-DETOUR-BUDGET-441."""

    def test_pins(self):
        ai, level, draw = read("src/ai.c"), read("src/level.c"), read("src/menu_draw.c")
        self.assertIn("#define DETOUR_BUDGET 1", ai)
        self.assertIn("#define DETOUR_MAX_WAIT 30", ai)
        self.assertIn("if (nc->detour_ring && !detour_budget_take(nc)) {", ai)
        self.assertIn("if (detour_budget_take(nc)) found = detour_search(w, a, nc, target, dest);", ai)
        self.assertIn("detour_budget_left = DETOUR_BUDGET;", ai)
        self.assertIn("ai_set_detour_budget((ai_bits & MENU_DBG_AI_DETOUR_BUDGET) != 0);", level)
        self.assertIn('*label = "AI DETOUR BUDGET";', draw)
        self.assertNotIn("DETOUR_BUDGET", read("src/settings.c"))   # session only

    def test_default_off_is_today_and_on_arrives_as_often(self):
        base = stable(run_harness(env_extra={"AI_ASYNC": "0"}))
        on = stable(run_harness(env_extra={"AI_ASYNC": "0", "AI_DETOUR_BUDGET": "1"}))
        self.assertEqual(base["detour_deferred"], 0)
        arrived = lambda v: v["walk_arrived"] + v["fight_arrived"] + v["fightgrunt_arrived"]
        self.assertGreaterEqual(arrived(on), arrived(base) * 0.95)


class SkipAsync(unittest.TestCase):
    """#441 AI SKIP ASYNC (a DEBUG row, default off = today; timing only): the corner skip's body probe is a job the level runs 3 mover calls a tick (the pick's jobs first), the unit walks the
    waypoint it has until the answer comes, and a clear answer skips it only while the unit is still within 3 wu of where it asked. The job's answer is the immediate probe's, bit for bit:
    the host harness (tests/ai_walk_test.c over a10a) walks every job's question again as the immediate probe and compares the reach's bits."""

    def test_pins(self):
        ai, level, draw = read("src/ai.c"), read("src/level.c"), read("src/menu_draw.c")
        self.assertIn("#define AI_SKIP_WAITS 2", ai)
        self.assertIn("#define SKIP_ASYNC_DIST 3.0f", ai)
        self.assertIn("#define AI_SKIP_PUMP_EXTRA 2", ai)
        self.assertIn("if (skip_async_on && probe_start_fn && w && w->body_trace && nc->index < nc->count && nc->phase == 0 && !gp_kind_flies(a->kind)) {", ai)
        self.assertIn("nc->plan_gen != skip_wait[q].plan_gen", ai)   # an answer of an older plan is dropped
        self.assertIn("(aiq[k].caller==AI_PROBE_SKIP)==(pass==1)", level)   # the pick's jobs run before the skip's
        self.assertIn("ai_set_skip_async((ai_bits & MENU_DBG_AI_SKIP_ASYNC) != 0);", level)
        self.assertIn('*label = "AI SKIP ASYNC";', draw)
        self.assertNotIn("SKIP_ASYNC", read("src/settings.c"))   # session only

    def test_off_is_today_on_is_the_same_answers_and_arrives(self):
        base = stable(run_harness())
        on = stable(run_harness(env_extra={"AI_SKIP_ASYNC": "1"}))
        self.assertEqual(base["skip_async_started"], 0)
        self.assertGreater(on["skip_async_started"], 0)
        self.assertEqual(on["async_mismatch"], 0)   # every job answered what the immediate probe answers
        self.assertGreater(on["async_checked"], base["async_checked"])
        arrived = lambda v: v["walk_arrived"] + v["fight_arrived"] + v["fightgrunt_arrived"]
        self.assertGreaterEqual(arrived(on), arrived(base) * 0.95)


class InfectionSwarm(unittest.TestCase):
    """#441 AI INFECTION SWARM (a DEBUG row, default off): the infection form walks at its target in a direct vector, no path and no probe (OpenCE actor_type_infection.c:643-657), over the real c20 map with the
    flood harness (tests/ai_flood_walk_test.c): the same strikes and the same closest approach as the steered walk, and the form asks no body probe."""

    def test_pins(self):
        ai, level, draw, menu = read("src/ai.c"), read("src/level.c"), read("src/menu_draw.c"), read("src/menu.c")
        self.assertIn("static int infection_swarm_on;", ai)
        self.assertIn("if (infection_swarm_on && a->kind == GP_INFECTION) {", ai)
        self.assertIn("ai_set_infection_swarm((ai_bits & MENU_DBG_AI_SWARM) != 0);", level)
        self.assertIn('*label = "AI INFECTION SWARM";', draw)
        self.assertIn("case VROW_DEBUG_AI_SWARM:", menu)
        self.assertNotIn("SWARM", read("src/settings.c"))   # session only

    def run_flood(self, swarm):
        import os
        import shutil
        import subprocess
        import tempfile
        cc = shutil.which(os.environ.get("CC", "gcc"))
        bsp = ROOT / "assets_build/c20/bsp"
        need = [bsp / "c20_1.dcc", bsp / "c20_1.dcb", bsp / "c20_1.dcv", ROOT / "assets_build/c20/campaign/ai.bin", ROOT / "assets_build/c40/weapons.bin", bsp / "c20_1.dcm"]
        if not cc or not all(n.exists() for n in need):
            self.skipTest("host gcc or the built c20 / c40 assets missing")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "ai_flood_walk.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/ai_flood_walk_test.c"),
                            *[str(ROOT / "src" / f) for f in ("ai.c", "ai_nav.c", "campaign.c", "gameplay.c", "weapon.c", "collision.c", "actor_mover.c", "bipmove.c")],
                            "-lm", "-o", str(exe)], check=True)
            env = dict(os.environ)
            env.pop("AI_SWARM", None)
            if swarm:
                env["AI_SWARM"] = "1"
            out = subprocess.run([str(exe), *map(str, need)], capture_output=True, text=True, cwd=ROOT, env=env)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.assertIn("ai_flood_walk_test ok", out.stdout)
        values = {}
        for line in out.stdout.splitlines():
            m = re.match(r"infection_probes (\d+)", line)
            if m:
                values["probes"] = int(m.group(1))
            m = re.search(r"infection form struck (\d+)", line)
            if m:
                values["struck"] = int(m.group(1))
            m = re.match(r"closest approach: .* infection form ([0-9.]+)", line)
            if m:
                values["closest"] = float(m.group(1))
        return values

    def test_same_strikes_and_no_probes(self):
        steered, swarm = self.run_flood(False), self.run_flood(True)
        self.assertGreater(steered["probes"], 0)   # c20_1: 18 probes of the steered infection forms
        self.assertEqual(swarm["probes"], 0)
        self.assertEqual(steered["struck"], swarm["struck"])
        self.assertAlmostEqual(steered["closest"], swarm["closest"], places=2)


class ReleaseOn(unittest.TestCase):
    """F-AI-RELEASE-ON (her order 2026-11-23): a release image has no DEBUG rows; the five AI toggles she tried are ON in the CAMPAIGN, the dev rows keep their session-only default off."""
    def test_release_mask_is_the_five_and_campaign_only(self):
        level = read("src/level.c")
        self.assertIn("#define AI_RELEASE_ON (MENU_DBG_DETOUR_MEMO | MENU_DBG_AI_UNREACHABLE | MENU_DBG_AI_SWARM | MENU_DBG_AI_DETOUR_BUDGET | MENU_DBG_AI_SKIP_ASYNC)", level)
        self.assertIn("const unsigned ai_base = (campaign_mode || firefight_mode) && !mp_mode && !cinema_mode && !cinematic_on ? AI_RELEASE_ON : 0u;", level)   # Lead call 2026-12-05: FIREFIGHT too
        self.assertIn("const unsigned ai_bits = menu_dev_image ? ai_base & ~dbg_bits : ai_base;", level)   # dev / PARITYTEST: ON by default, the DEBUG bit = OFF
        self.assertIn('printf("AI SWITCHES detour_memo %d unreachable %d swarm %d detour_budget %d skip_async %d hens_eyes %d', level)   # serial, on a change
        draw = read("src/menu_draw.c")
        for bit in ("DETOUR_MEMO", "AI_UNREACHABLE", "AI_SWARM", "AI_DETOUR_BUDGET", "AI_SKIP_ASYNC"):
            self.assertIn(f'v->debug_bits & MENU_DBG_{bit} ? "OFF" : "ON"', draw)   # the rows show ON when the bit is clear
        self.assertNotIn("ai_set_infection_swarm(menu_dev_image", level)   # the setters read ai_bits now
        mask = level[level.index("#define AI_RELEASE_ON"):].splitlines()[0]
        for not_in in ("GRENADE_FLEE", "BSP_CHUNKS", "PERCEPTION", "HIDE_OFF"):
            self.assertNotIn(not_in, mask)   # the diagnostics and the compare toggles stay off
        self.assertIn("ai_set_grenade_flee((dbg_bits & MENU_DBG_GRENADE_FLEE) != 0);", level)   # untouched

    def test_gate_mutation_is_caught(self):
        gate = "(campaign_mode || firefight_mode) && !mp_mode && !cinema_mode && !cinematic_on ? AI_RELEASE_ON : 0u"
        level = read("src/level.c")
        self.assertIn(gate, level)
        self.assertNotIn(gate, level.replace("(campaign_mode || firefight_mode) && !mp_mode", "(campaign_mode || firefight_mode)"))   # mutation: a match would get the ON set


if __name__ == "__main__":
    unittest.main()
