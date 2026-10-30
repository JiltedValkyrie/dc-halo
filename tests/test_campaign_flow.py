"""Campaign flow audit (dc-halo-vehicles, 2026-10-30): how every map of the chain ends, against the OpenCE scenario scripts.

For a30, a50, b30, b40, c10, c20, c40, d20, d40 (a10 has its own harness): every script of the retail scenario that calls `game_won` / `game_lost` must be a compiled track that emits the
win / lost event, or a static script a compiled win / lost track calls (transitively); and a map must compile a `lost` only where OpenCE has a game_lost (a50: game_lost_script when
Captain Keyes dies; d40: cutscene_lose). Pins the compiled track names. OpenCE: hs.c main_won_map / main_lost_map_evaluate (the level reverts 92 ticks after a loss, main.c:2169).
Reads assets_build/<map>/campaign (scripts.json, inventory.json) and compiles each package (dry run); skipped for a map that is not built."""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import campaign_maps  # noqa: E402
import convert_campaign as cc  # noqa: E402

MAPS = ("a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")
# compiled track names that emit the win / lost event (the dry-run compile), pinned
WIN = {"a30": {"mission_extraction_cliff", "mission_extraction_rubble", "mission_extraction_river"}, "a50": {"game_win_script"}, "b30": {"obj_shafta_goal"}, "b40": {"game_win_script"},
       "c10": {"mission_swamp_b"}, "c20": {"enc7_10"}, "c40": {"end"}, "d20": {"enc7_2"}, "d40": {"endgame_cinematics"}}
LOST = {"a50": {"game_lost_script"}, "d40": {"endgame_cinematics"}}


def closure(inv, scripts, names):
    """names plus every script they call, transitively (script_references of every expression of a listed script)."""
    index = {x["name"]: i for i, x in enumerate(inv["scripts"])}
    out, todo = set(names), list(names)
    while todo:
        n = todo.pop()
        for ex in scripts["expressions"]:
            if ex["name"] == n:
                for r in ex.get("script_references", []):
                    callee = inv["scripts"][r]["name"]
                    if callee not in out:
                        out.add(callee)
                        todo.append(callee)
    return out, index


class FlowTests(unittest.TestCase):
    def setUp(self):
        self._cache = {}

    def map_data(self, name):
        d = ROOT / "assets_build" / name / "campaign"
        if not (d / "scripts.json").exists() or not (d / "inventory.json").exists():
            self.skipTest(f"{name} not built")
        inv, scripts = json.loads((d / "inventory.json").read_text()), json.loads((d / "scripts.json").read_text())
        report = {}
        cc.package(ROOT / "assets_build" / name, None, campaign_maps.load(name), dry_run=True, report=report)
        comp = report["compiler"]
        def tracks_with(event):
            return {t[3] for t in comp.tracks if any(i[0] == cc.OPS["event"] and i[1] == cc.EVENT[event] for i in comp.code[t[0]:t[0] + t[1]])}
        return inv, scripts, tracks_with("win"), tracks_with("lost")

    def callers(self, scripts, op):
        return {ex["name"] for ex in scripts["expressions"] for c in ex.get("calls", []) if c["name"] == op}

    def test_every_game_won_of_the_scenario_is_a_compiled_win(self):
        for name in MAPS:
            try:
                inv, scripts, win, _ = self.map_data(name)
            except unittest.SkipTest:
                continue
            self.assertEqual(WIN[name], win, f"{name}: compiled win tracks")
            reach, _ = closure(inv, scripts, win)
            for caller in self.callers(scripts, "game_won"):
                self.assertIn(caller, reach, f"{name}: the scenario's game_won in {caller} is reached by no compiled win track")

    def test_game_lost_compiles_exactly_where_the_scenario_has_one(self):
        for name in MAPS:
            try:
                inv, scripts, _, lost = self.map_data(name)
            except unittest.SkipTest:
                continue
            self.assertEqual(LOST.get(name, set()), lost, f"{name}: compiled lost tracks")
            has = self.callers(scripts, "game_lost")
            self.assertEqual(bool(has), bool(lost), f"{name}: OpenCE game_lost in {sorted(has)}")
            if lost:
                reach, _ = closure(inv, scripts, lost)
                for caller in has:
                    self.assertIn(caller, reach, f"{name}: game_lost in {caller}")

    def test_every_save_of_a_script_that_can_run_is_compiled(self):
        """A script with game_save / game_save_no_timeout / game_save_totally_unsafe calls must be a compiled track with at least as many checkpoint events, unless it is a dormant script
        nothing wakes (a30 save_rubble_arrival / _wave_1, save_river_wave_1 / 3 / 4, c10 obj_tower and chapter_lost: dead in the retail scenario, OpenCE never runs them) or a static (inlined)."""
        save_ops = ("game_save", "game_save_no_timeout", "game_save_totally_unsafe")
        for name in MAPS:
            d = ROOT / "assets_build" / name / "campaign"
            if not (d / "scripts.json").exists():
                continue
            inv, scripts, _, _ = self.map_data(name)
            report = {}
            cc.package(ROOT / "assets_build" / name, None, campaign_maps.load(name), dry_run=True, report=report)
            comp = report["compiler"]
            kind = {x["name"]: x["script type"] for x in inv["scripts"]}
            index = {x["name"]: i for i, x in enumerate(inv["scripts"])}
            nodes = {n["datum"]: n for n in scripts["nodes"]}
            woken = set()
            for ex in scripts["expressions"]:
                woken |= set(ex.get("script_references", []))
                for c in ex.get("calls", []):
                    if c["name"] in ("wake", "sleep", "sleep_until", "script_stop"):
                        for a in c["arguments"]:
                            n = nodes.get(a)
                            if n and n["flags"] & 1 and n["type_id"] == 10:
                                woken.add(n["data"] & 0xffff)
            checkpoints = {t[3]: sum(1 for i in comp.code[t[0]:t[0] + t[1]] if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["checkpoint"]) for t in comp.tracks}
            for ex in scripts["expressions"]:
                saves = sum(1 for c in ex.get("calls", []) if c["name"] in save_ops)
                if not saves or kind[ex["name"]] == "static":
                    continue
                if kind[ex["name"]] == "dormant" and index[ex["name"]] not in woken:
                    continue
                self.assertGreaterEqual(checkpoints.get(ex["name"], 0), saves, f"{name}: {ex['name']} has {saves} saves, {checkpoints.get(ex['name'], 0)} checkpoint events")


class LostMapRules(unittest.TestCase):
    def test_a_lost_map_writes_no_checkpoint(self):
        """Haiku review 2026-10-30: the 92 ticks between game_lost and the revert must not write a checkpoint (it would restore a thread already past game_lost and the revert could loop):
        the CAMP_LOST event cancels the autosave and the frame skips autosave_frame while map_lost."""
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace(chr(13) + chr(10), chr(10))
        self.assertIn("if(e.type==CAMP_LOST) { map_lost=1;autosave_cancel(&autosave);death_timer_start(&death_clock,gameplay.tick); }", level)
        self.assertIn("if(!gameplay.player.dead && !map_lost) autosave_frame(dt);", level)


if __name__ == "__main__":
    unittest.main()
