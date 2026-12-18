"""Lane B, wave 2: ai_allegiance / ai_allegiance_remove, the faction tests of the level glue and the DCMC blob log (docs/archive/campaign/CAMPAIGN_RUNTIME.md "Lane B, wave 2").

* The compiler (tools/assets/convert_campaign.py `allegiance`): a pair of two different real factions is CAMP_ALLEGIANCE (arg and aux the OpenCE game teams, value 1 create / 0
  remove, ai/ai_script.c:3297 and :2758); player+human is one faction in the port, so that pair (every a10, a30, a50, b30 and b40 use) stays a skipped, logged op; a NONE team does
  nothing; default / unused teams and teams past the ten are skipped.
* The real scripts: c10 and c20 (no campaign module yet: compiled through a stub one, node by node) give the events the runtime was built for; a30, a50 and b30 still skip their
  player+human calls and their packages do not change.
* tests/allegiance_test.c: src/level.c's own script_allegiance / allegiance_pack / allegiance_apply (sliced out of the file), the event row validation in src/campaign.c, the save word.
* Wiring: no faction number is compared by hand in level.c / aim.c any more; the DCMC blob that load_graph cannot keep is logged.
Nothing here writes into assets_build or a user directory: harnesses live in a temporary directory.
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import types
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tests"))
import campaign_maps  # noqa: E402
import convert_campaign as cc  # noqa: E402
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import test_vehicle_scripts as tvs   # noqa: E402
else:
    tvs = None

CC = shutil.which(os.environ.get("CC", "gcc"))
TEAM = lambda n: ("ref", 33, n)                       # a literal team datum (hs type 33)
INVENTORY = {"globals": [], "trigger volumes": [], "scripts": []}
MODULE = types.SimpleNamespace(threads=lambda inventory, scripts: (), SKIPPED_STATICS={}, MOVIES=(), SIMULATED_VEHICLES=(), DROPSHIP_INTERIM=False, SEAT_LABELS={})
# game.h _game_team_*: default 0, player 1, human 2, covenant 3, flood 4, sentinel 5, unused 6..9; the port's GP_* factions (src/gameplay.h)
GP_HUMAN, GP_COVENANT, GP_FLOOD, GP_SENTINEL, GP_UNUSED6, GP_PLAYER = 1, 2, 3, 4, 5, 6


def read(path):
    return (ROOT / path).read_text(encoding="utf8")


@unittest.skipUnless(INVADER, invader_defs.REASON)
class CompilerTests(unittest.TestCase):
    def compiler(self, *statements, strict=False):
        nodes, data = tvs.hs_nodes(*statements)
        c = cc.Compiler(INVENTORY, {"nodes": nodes, "expressions": []}, strict=strict, module=MODULE)
        c.owner = "t"
        for d in data:
            c.statement(d)
        return c

    def events(self, c):
        return [tuple(r[2:]) for r in c.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["allegiance"]]

    def test_the_event_type_is_the_next_one_after_vehicle(self):
        self.assertEqual(cc.EVENT["allegiance"], 32)
        self.assertEqual(list(cc.EVENT)[31:33], ["vehicle", "allegiance"])   # d40 appended hud_timer and lost after it
        self.assertEqual(cc.TEAM_FACTION, {1: GP_PLAYER, 2: GP_HUMAN, 3: GP_COVENANT, 4: GP_FLOOD, 5: GP_SENTINEL, 6: GP_UNUSED6})

    def test_a_pair_of_two_real_factions_is_an_event(self):
        c = self.compiler(["ai_allegiance", TEAM(1), TEAM(5)], ["ai_allegiance", TEAM(5), TEAM(1)], ["ai_allegiance", TEAM(2), TEAM(4)], ["ai_allegiance", TEAM(3), TEAM(4)])
        self.assertEqual(c.skips, [])
        self.assertEqual(self.events(c), [(1, 5, 1.0), (5, 1, 1.0), (2, 4, 1.0), (3, 4, 1.0)])
        self.assertEqual(len(c.audit), 4)
        self.assertIn("not enemies", c.audit[0]["adaptation"])

    def test_remove_is_the_same_event_with_value_zero(self):
        c = self.compiler(["ai_allegiance", TEAM(1), TEAM(4)], ["ai_allegiance_remove", TEAM(1), TEAM(4)])
        self.assertEqual(c.skips, [])
        self.assertEqual(self.events(c), [(1, 4, 1.0), (1, 4, 0.0)])
        self.assertIn("enemies again", c.audit[1]["adaptation"])

    def test_strict_mode_compiles_it_too(self):
        c = self.compiler(["ai_allegiance", TEAM(1), TEAM(5)], strict=True)
        self.assertEqual(self.events(c), [(1, 5, 1.0)])

    def test_the_player_and_human_pair_is_a_real_pair_now(self):
        """The player has a team of its own (GP_PLAYER): ai_allegiance player human is an event, the remove form too (OpenCE would make them enemies)."""
        c = self.compiler(["ai_allegiance", TEAM(1), TEAM(2)], ["ai_allegiance", TEAM(2), TEAM(1)], ["ai_allegiance_remove", TEAM(1), TEAM(2)], strict=True)
        self.assertEqual(c.skips, [])
        self.assertEqual(self.events(c), [(1, 2, 1.0), (2, 1, 1.0), (1, 2, 0.0)])

    def test_one_team_with_itself_is_still_refused(self):
        for statement in (["ai_allegiance", TEAM(1), TEAM(1)], ["ai_allegiance", TEAM(2), TEAM(2)], ["ai_allegiance_remove", TEAM(3), TEAM(3)]):
            c = self.compiler(statement)
            self.assertEqual(self.events(c), [], statement)
            self.assertEqual([(k["op"], k["kind"]) for k in c.skips], [(statement[0], "action")], statement)
            self.assertIn("one faction", c.skips[0]["reason"])

    def test_default_unused_and_far_teams_are_skipped(self):
        for a, b in ((0, 1), (1, 0), (7, 3), (9, 5), (12, 1), (1, 200)):
            c = self.compiler(["ai_allegiance", TEAM(a), TEAM(b)])
            self.assertEqual(self.events(c), [], (a, b))
            self.assertEqual([k["op"] for k in c.skips], ["ai_allegiance"], (a, b))

    def test_unused6_is_the_sixth_faction(self):
        c = self.compiler(["ai_allegiance", TEAM(6), TEAM(1)], ["ai_allegiance_remove", TEAM(6), TEAM(3)])
        self.assertEqual(c.skips, [])
        self.assertEqual(self.events(c), [(6, 1, 1.0), (6, 3, 0.0)])

    def test_a_none_team_does_nothing_like_the_opence_function(self):
        c = self.compiler(["ai_allegiance", TEAM(0xffff), TEAM(5)], ["ai_allegiance_remove", TEAM(3), TEAM(0xffff)])
        self.assertEqual((self.events(c), c.skips), ([], []))
        self.assertEqual(len(c.audit), 2)
        self.assertIn("NONE", c.audit[0]["adaptation"])

    def test_a_team_that_is_not_a_literal_is_skipped(self):
        c = self.compiler(["ai_allegiance", TEAM(1)])                                                                       # one argument
        self.assertEqual([k["op"] for k in c.skips], ["ai_allegiance"])
        c = self.compiler(["ai_allegiance", ["+", 1.0, 2.0], TEAM(5)])                                                      # an expression
        self.assertEqual([k["op"] for k in c.skips], ["ai_allegiance"])


@unittest.skipUnless(INVADER, invader_defs.REASON)
class HeaderTests(unittest.TestCase):
    def test_the_enum_and_the_compiler_table_agree(self):
        text = re.sub(r"/\*.*?\*/", "", read("src/campaign.h"), flags=re.S)
        body = text[text.index("enum { CAMP_MOVIE"):]
        body = body[:body.index("};")]
        names = re.findall(r"\bCAMP_[A-Z_]+\b", body)
        self.assertEqual(names[31:33], ["CAMP_VEHICLE", "CAMP_ALLEGIANCE"])
        self.assertEqual(names.index("CAMP_ALLEGIANCE"), cc.EVENT["allegiance"])
        self.assertEqual(len(names), len(cc.EVENT))
        self.assertEqual([n[len("CAMP_"):].lower() for n in names], list(cc.EVENT))
        self.assertIn("#define CAMPAIGN_GAME_TEAMS 10", read("src/campaign.h"))
        self.assertEqual(cc.GAME_TEAMS, 10)
        self.assertEqual(cc.VERSION, 7)   # CAMPAIGN_VERSION 7 (spawn rows without the waypoint block); 6 (192 tracks, the sixth faction, the blind / deaf ops); the event type itself changed no row

    def test_the_package_validator_knows_the_new_type(self):
        source = read("src/campaign.c")
        text = re.sub(r"/\*.*?\*/", "", read("src/campaign.h"), flags=re.S)
        body = text[text.index("enum { CAMP_MOVIE"):]
        last = re.findall(r"\bCAMP_[A-Z_]+\b", body[:body.index("};")])[-1]
        self.assertIn("if (in->a>" + last + ") return 0;", source)   # the last event type (appended: d40 CAMP_HUD_TIMER, CAMP_LOST; 2026-10-30 CAMP_TARGET, CAMP_ANIM, CAMP_PERM, CAMP_SOUND_CLASS)
        self.assertNotIn("in->a>CAMP_VEHICLE", source)
        self.assertIn("in->a==CAMP_ALLEGIANCE && (in->b>=CAMPAIGN_GAME_TEAMS || in->c>=CAMPAIGN_GAME_TEAMS", source)


def stub_compiler(name):
    root = ROOT / "assets_build" / name / "campaign"
    inv = json.loads((root / "inventory.json").read_text())
    scripts = json.loads((root / "scripts.json").read_text())
    c = cc.Compiler(inv, scripts, strict=False, module=MODULE)
    c.owner = "t"
    return c


def allegiance_calls(c):
    """The (datum, op) of every ai_allegiance / ai_allegiance_remove call of the map, in node order."""
    found = []
    for n in c.scripts["nodes"]:
        if n["flags"] & 1:
            continue
        name = c.inv["scripts"][n["index_union"]]["name"] if n["flags"] & 2 else c.nodes[n["child"]].get("text")
        if name in ("ai_allegiance", "ai_allegiance_remove"):
            found.append((n["datum"], name))
    return found


@unittest.skipUnless(INVADER, invader_defs.REASON)
class RealScriptsTests(unittest.TestCase):
    def events_of(self, name):
        c = stub_compiler(name)
        rows = []
        for datum, op in allegiance_calls(c):
            before = len(c.code)
            c.statement(datum)
            rows.append((op, [tuple(r[2:]) for r in c.code[before:] if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["allegiance"]]))
        return c, rows

    @unittest.skipUnless((ROOT / "assets_build/c10/campaign/scripts.json").exists(), "c10 campaign data not built")
    def test_c10_makes_the_pairs_the_runtime_was_built_for(self):
        c, rows = self.events_of("c10")
        # mission_c10: player+sentinel, human+sentinel, player+human, player+flood, then ai_allegiance_remove player flood: every call is an event (the player has a team of its own)
        self.assertEqual(rows, [("ai_allegiance", [(1, 5, 1.0)]), ("ai_allegiance", [(2, 5, 1.0)]), ("ai_allegiance", [(1, 2, 1.0)]), ("ai_allegiance", [(1, 4, 1.0)]),
                                ("ai_allegiance_remove", [(1, 4, 0.0)])])
        self.assertEqual([k["op"] for k in c.skips], [])

    @unittest.skipUnless((ROOT / "assets_build/c20/campaign/scripts.json").exists(), "c20 campaign data not built")
    def test_c20_allies_the_sentinels_with_the_player(self):
        c, rows = self.events_of("c20")
        self.assertEqual(rows, [("ai_allegiance", [(5, 1, 1.0)])])
        self.assertEqual(c.skips, [])

    def test_the_playable_maps_compile_every_allegiance_call(self):
        expected = {"a30": 1, "a50": 3, "b30": 1, "b40": 2, "c10": 5}   # calls of ai_allegiance / ai_allegiance_remove in the map's scripts: none is skipped any more
        for name, count in expected.items():
            root = ROOT / "assets_build" / name
            if not (root / "campaign/inventory.json").exists():
                continue
            with self.subTest(map=name):
                report = {}
                cc.package(root, None, campaign_maps.load(name), dry_run=True, report=report)
                comp = report["compiler"]
                self.assertEqual([k for k in comp.skips if k["op"] in ("ai_allegiance", "ai_allegiance_remove")], [])
                events = [r for r in comp.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["allegiance"]]
                self.assertGreaterEqual(len(events), count if name != "c10" else 5)


@unittest.skipUnless(CC, "host gcc not installed")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class RuntimeHarness(unittest.TestCase):
    def test_level_glue_event_row_and_save_word(self):
        source = read("src/level.c")
        start = source.index("static void script_allegiance(")
        end = source.index("/* The checkpoint (or, for a won map, nothing but the header and the script) as a save")
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "level_allegiance_block.h").write_text(source[start:end], encoding="utf8")
            exe = Path(tmp) / "allegiance_test.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-Dmemalign(a,n)=malloc(n)",
                            "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", tmp, str(ROOT / "tests/allegiance_test.c"),
                            *[str(ROOT / "src" / n) for n in ("campaign.c", "savegame.c", "gameplay.c", "weapon.c", "collision.c")],
                            str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True, cwd=ROOT, env=dict(os.environ, TEMP=tmp, TMPDIR=tmp))
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("allegiance: ok", run.stdout)
        table = {int(m.group(1)): int(m.group(2)) for m in re.finditer(r"^team (\d+) faction (\d+)$", run.stdout, re.M)}
        self.assertEqual(len(table), 10)
        self.assertEqual({t: f for t, f in table.items() if f}, cc.TEAM_FACTION)          # the compiler's table is gameplay.c's gameplay_faction_of_team
        self.assertEqual(int(re.search(r"^CAMP_ALLEGIANCE (\d+)$", run.stdout, re.M).group(1)), cc.EVENT["allegiance"])


@unittest.skipUnless(INVADER, invader_defs.REASON)
class WiringTests(unittest.TestCase):
    def test_no_faction_number_is_compared_by_hand_in_the_level_glue(self):
        level = read("src/level.c")
        code = re.sub(r"/\*.*?\*/", "", level, flags=re.S)
        code = re.sub(r"^_Static_assert\(.*?\);[^\n]*$", "", code, flags=re.M)   # a compile time roster check (firefight_waves.h) compares nothing at run time
        for needle in ("faction>=", "faction >=", "faction!=GP_HUMAN", "faction!=GP_SENTINEL"):
            self.assertNotIn(needle, code, needle)
        for faction in ("GP_COVENANT", "GP_FLOOD"):   # the faction words alone: GP_FLOODCOMBAT is an actor KIND (#111 flood_fx_event asks the kind), not a faction
            self.assertIsNone(re.search(r"\b" + faction + r"\b", code), faction)
        # the helper's definition and six sites: the four below, object_reach_rule's actor branch (OBJECT DISTANCE: a hostile actor is never faded out, level.c
        # object_reach_rule asks the helper, it compares no faction number) and placement_enemy (a live hostile actor keeps its authored lowest mesh far away)
        self.assertEqual(code.count("faction_hostile_to_player("), 14)   # 13: + #429 ally near-LOD (level.c placement_ally, the helper, no faction number); + ENEMY HIDE (level.c actor_veil_frame) + ENEMY FADE-IN (the same function, F-ENEMY-FADE-IN); 9: one more site from another lane (2026-10-30); 14: + the enemy rider of a fixed turret (level.c vehicle_turret_enemy_manned, 2026-12-18)
        self.assertIn("return gameplay_factions_hostile(&gameplay, faction, GP_PLAYER_FACTION);", level)
        aim = re.sub(r"/\*.*?\*/", "", read("src/aim.c"), flags=re.S)
        self.assertNotIn("GP_COVENANT", aim)
        self.assertNotIn("GP_FLOOD", aim)
        self.assertIn("gameplay_factions_hostile(g, faction, GP_PLAYER_FACTION)", aim)
        self.assertIn("!hostile_to_player(g, a->faction)", aim)

    def test_the_four_level_sites(self):
        level = read("src/level.c")
        self.assertIn("a->weapon == WPN_SNIPER && faction_hostile_to_player(a->faction)", level)                       # the shooter list
        self.assertIn("(faction_hostile_to_player(a->faction) ? HUD_UNIT_ENEMY : 0)", level)                           # the motion sensor
        self.assertIn("int enemy=faction_hostile_to_player(s->faction);", level)                                       # scripted_actor_health
        self.assertIn("list[listed].enemy=(uint8_t)faction_hostile_to_player(a->faction)", level)                      # the one-sided machines
        self.assertIn("(!firefight_mode && (actor_shooter(pl->actor) || faction_hostile_to_player(gameplay.actors[pl->actor].faction)))", level)   # OBJECT DISTANCE: a hostile actor keeps no fade in the campaign (784d83c: FIREFIGHT fades enemies too)
        self.assertIn("a->occupied && a->state != GP_DEAD && faction_hostile_to_player(a->faction)", level)           # placement_enemy: live hostile actors stay drawn far away

    def test_the_event_is_applied_after_the_ack_and_the_save_keeps_it(self):
        level = read("src/level.c")
        events = re.search(r"^static int campaign_events\(float dt\) \{.*?^\}", level, re.M | re.S).group()
        self.assertGreater(events.index("script_allegiance(e.arg,e.aux,e.value!=0.0f)"), events.index("campaign_ack(&campaign,e.id)"))
        build = re.search(r"^static save_t \*save_build\(int won\) \{.*?^\}", level, re.M | re.S).group()
        self.assertIn("s->allegiance=allegiance_pack(&checkpoint.combat);", build)
        self.assertGreater(build.index("s->allegiance="), build.index("if(won || !checkpoint_valid) return s;"))              # a header-only save has none
        apply_ = re.search(r"^static int save_apply\(const save_t \*s\) \{.*?^\}", level, re.M | re.S).group()
        self.assertLess(apply_.index("gameplay_init(&checkpoint.combat,s->difficulty,7);"), apply_.index("allegiance_apply(&checkpoint.combat,s->allegiance);"))
        # a new game and a retry from the start begin with gameplay_init, which is the map's start state (game_allegiance_initialize_for_new_map)
        begin = re.search(r"^static int campaign_begin_state\(unsigned difficulty\) \{.*?^\}", level, re.M | re.S).group()
        self.assertIn("gameplay_init(&gameplay,difficulty,7)", begin)

    def test_the_save_word_is_the_old_header_pad(self):
        header, source = read("src/savegame.h"), read("src/savegame.c")
        self.assertIn("#define SAVE_VERSION 10 ", header)                                 # 9: the player team (fifteen pairs); 10: the script-hash trailer of #391 / #384 R2 (7447b440); a version 6 file is read and expanded (SAVE_MIN_VERSION)
        self.assertIn("#define SAVE_MIN_VERSION 6", header)
        self.assertIn("#define SAVE_ALLEGIANCE_PAIRS 15", header)
        self.assertIn("put16(&head, s->spawn_count); put16(&head, s->allegiance);", source)

    def test_the_dcmc_blob_that_cannot_be_kept_is_logged(self):
        level = read("src/level.c")
        body = re.search(r"^static graph_t \*load_graph_read\(uint32_t antr_tag\) \{.*?^\}", level, re.M | re.S).group()
        self.assertIn("#define MELEE_BLOB_MAX 1024u", level)
        self.assertIn("size < 8 || size > MELEE_BLOB_MAX", body)
        self.assertEqual(body.count('printf("DCMC row of antr'), 2)                       # too large or too small, then a failed allocation or read
        self.assertNotIn("size >= 8 && size <= 1024", body)                              # the silent test is gone

    def test_every_baked_melee_row_fits_the_runtime_limit(self):
        for name in ("b30",):
            pak = ROOT / "assets_build" / name / "anims.pak"
            if not pak.exists():
                continue
            data = pak.read_bytes()
            count = int.from_bytes(data[4:8], "little")
            sizes = [int.from_bytes(data[8 + 12 * i + 8:8 + 12 * i + 12], "little") for i in range(count)
                     if int.from_bytes(data[8 + 12 * i:12 + 12 * i], "little") & 0xF0000000 == 0x30000000]
            with self.subTest(map=name):
                self.assertTrue(all(8 <= size <= 1024 for size in sizes), sizes)


if __name__ == "__main__":
    unittest.main()
