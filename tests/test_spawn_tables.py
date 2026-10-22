"""The spawn tables sized at load (lead decision A', 2026-10-22; docs/CAMPAIGN_RUNTIME.md "Spawn tables sized at load").

CAMPAIGN_MAX_SPAWNS is 1216 (c10 has 1196 rows). campaign_snapshot_t keeps its arrays by value at that size (+5,040 B per copy), so every snapshot copy stays a plain struct copy;
the heavy per-spawn tables are heap blocks sized to the campaign's rows (package rows + runtime rows, rounded up to 32): ai_state_t.unit / service (73 B a row), gameplay_t's
record pool (32 B a row) and level.c's scratch (campaign_spawn_pos 12 B, populate_actors' candidates 8 B and seat marks 1 B a row). Pinned here:
  * no raw copy of the two pointer-backed states anywhere in src/ or tests/ (gameplay_copy / ai_state_copy are the one deep copy each; an `=` would alias the checkpoint);
  * tests/spawn_tables_test.c: save, mutate, restore, byte compare, no aliasing, sizing and failure paths, for both types;
  * level.c: the tables are sized at the campaign's start (the checkpoint's copies too, so a save or a revert never allocates) and released before the next map's assets;
  * the RAM per map against the old fixed tables (768 rows), from the built packages.
"""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import convert_campaign as cc

BANNED = [
    (r"\bcheckpoint\.(combat|ai)\s*=(?!=)", "a raw assignment to the checkpoint's gameplay / ai state"),
    (r"=\s*checkpoint\.(combat|ai)\s*;", "a raw copy of the checkpoint's gameplay / ai state"),
    (r"(?<![\w.>])(gameplay|ai_state)\s*=(?!=)\s*[\w*&(]", "a raw assignment to the live gameplay / ai state"),
    (r"\b(gameplay_t|ai_state_t)\s+\w+\s*=\s*(?![{\s]*0?\s*})", "a gameplay_t / ai_state_t initialised from another state"),
    (r"memcpy\(\s*&\s*\w+\s*,\s*&\s*(gameplay|ai_state|checkpoint\.combat|checkpoint\.ai)\b", "a memcpy of a gameplay / ai state"),
    (r"memcpy\(\s*&\s*(gameplay|ai_state|checkpoint\.combat|checkpoint\.ai)\s*,", "a memcpy into a gameplay / ai state"),
]


def code_lines(text):
    """The text with // and /* */ comments blanked (a comment may describe the old copies)."""
    text = re.sub(r"/\*.*?\*/", lambda m: re.sub(r"[^\n]", " ", m.group()), text, flags=re.S)
    return [re.sub(r"//.*", "", line) for line in text.split("\n")]


class NoRawCopies(unittest.TestCase):
    def test_no_raw_copy_of_the_pointer_backed_states(self):
        hits = []
        files = sorted(ROOT.glob("src/*.c")) + sorted(ROOT.glob("src/*.h")) + sorted(ROOT.glob("tests/*.c")) + sorted(ROOT.glob("tests/*.py"))
        for path in files:
            if path.name == Path(__file__).name:
                continue
            for n, line in enumerate(code_lines(path.read_text(encoding="utf-8", errors="replace")), 1):
                if path.suffix == ".py" and ";" not in line:   # a Python file: only its embedded C statements
                    continue
                for pattern, why in BANNED:
                    if re.search(pattern, line):
                        hits.append(f"{path.relative_to(ROOT)}:{n}: {why}: {line.strip()[:120]}")
        self.assertEqual([], hits)

    def test_the_patterns_catch_the_old_copies(self):
        old = ["checkpoint.combat=gameplay;checkpoint.doors=devices;", "gameplay=checkpoint.combat;devices=checkpoint.doors;", "*g=checkpoint.combat;",
               "    gameplay_t saved = game;", "memcpy(&reference, &gameplay, sizeof(reference));", "    checkpoint.ai=ai_state;", "ai_state=checkpoint.ai;"]
        for line in old:
            self.assertTrue(any(re.search(p, line) for p, _ in BANNED), line)
        for line in ["static gameplay_t gameplay;", "gameplay_t watched = {0};", "if(gameplay.player.dead) return;", "gameplay_copy(&checkpoint.combat,&gameplay)", "x == gameplay"]:
            self.assertFalse(any(re.search(p, line) for p, _ in BANNED), line)


class LevelWiring(unittest.TestCase):
    def setUp(self):
        self.level = (ROOT / "src/level.c").read_text(encoding="utf-8")

    def body(self, start):
        a = self.level.index(start)
        return self.level[a:self.level.index("\n}\n", a)]

    def test_checkpoint_save_and_restore_use_the_deep_copies(self):
        self.assertIn("if(gameplay_copy(&checkpoint.combat,&gameplay)<0 || ai_state_copy(&checkpoint.ai,&ai_state)<0)", self.body("static void save_checkpoint(void) {"))
        self.assertIn("if(gameplay_copy(&gameplay,&checkpoint.combat)<0 || ai_state_copy(&ai_state,&checkpoint.ai)<0) return -1;", self.body("static int restore_checkpoint(void) {"))
        build = self.body("static save_t *save_build(int won) {")
        self.assertIn("gameplay_copy(g,&checkpoint.combat)", build)   # gameplay_suspend_actor writes the records of its private copy
        self.assertIn("gameplay_release(g);free(g);", build)

    def test_sized_at_the_start_and_released_before_the_next_map(self):
        start = self.body("static int campaign_begin_state(unsigned difficulty) {")
        for call in ("gameplay_reserve(&gameplay,(campaign.spawn_count+31u)&~31u)<0) return -1;", "spawn_tables_reserve((campaign.spawn_count+31u)&~31u)<0) return -1;",
                     "if(ai_reset(&ai_state,&campaign,&ai_data)<0) return -1;", "if(gameplay_copy(&checkpoint.combat,&gameplay)<0 || ai_state_copy(&checkpoint.ai,&ai_state)<0) return -1;"):
            self.assertIn(call, start)
        self.assertLess(start.index("gameplay_init(&gameplay"), start.index("gameplay_reserve(&gameplay"))
        campaign = self.level[self.level.index("int level_campaign(int action"):]
        release = "gameplay_release(&gameplay);gameplay_release(&checkpoint.combat);ai_state_release(&ai_state);ai_state_release(&checkpoint.ai);spawn_tables_reserve(0);"
        self.assertLess(campaign.index(release), campaign.index("if(campaign_load(&campaign,map_file(package))<0) goto done;"))
        self.assertIn("if(ai_reset(&checkpoint.ai,&campaign,&ai_data)<0) return -1;", self.body("static int save_apply(const save_t *s) {"))
        self.assertNotIn("CAMPAIGN_MAX_SPAWNS][3]", self.level)          # campaign_spawn_pos is on the heap
        self.assertNotIn("chunk_key_t candidates[CAMPAIGN_MAX_SPAWNS]", self.level)   # and populate_actors' scratch


class RoundTrips(unittest.TestCase):
    def test_spawn_tables_test(self):
        gcc = shutil.which(os.environ.get("CC", "gcc"))
        if not gcc:
            self.skipTest("host gcc required")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "spawn_tables.exe"
            subprocess.run([gcc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
                            str(ROOT / "tests/spawn_tables_test.c"),
                            *[str(ROOT / "src" / n) for n in ("ai.c", "ai_nav.c", "anim.c", "campaign.c", "corpse.c", "gameplay.c", "weapon.c", "collision.c")],
                            str(ROOT / "third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(0, run.returncode, run.stdout + run.stderr)
        self.assertIn("passed", run.stdout)


# The resident bytes of the per-spawn tables (live + checkpoint), the old fixed layout against today's, from the built packages. Old: ai unit table 768 x 73 B x 2, record pool
# 768 x 32 B x 2, campaign_spawn_pos 768 x 12 B, the snapshot 17,192 B x 2, landing 1,536 B (populate_actors' 6.9 KB of candidates and seat marks were on the stack).
# Today: rows x 73 x 2 + rows x 32 x 2 + rows x 21 (heap scratch) + 22,232 x 2 + 2,432.
OLD = 768 * 73 * 2 + 768 * 32 * 2 + 768 * 12 + 17192 * 2 + 1536
DELTA = {"a10": -100384, "a30": -100384, "a50": 10496, "b30": -100384, "b40": -11680, "c40": 10496, "d20": -19072}


def rows(name):
    p = cc.read_package(ROOT / f"assets_build/{name}/campaign/{name}.dccp")
    n = len(p["spawns"])
    kinds = {s[7] for s in p["spawns"]}
    dynamic = {7, 8} <= kinds or any(i[0] == cc.OPS["event"] and i[1] == cc.EVENT["ai"] and i[4] == cc.AI_OPS["ai_spawn_actor"] for i in p["instructions"])
    if dynamic: n += min(24, cc.MAX_SPAWNS - n)   # campaign.c campaign_dynamic_enable
    return (n + 31) // 32 * 32


class RamPerMap(unittest.TestCase):
    def test_tables_against_the_old_fixed_layout(self):
        for name, delta in DELTA.items():
            if not (ROOT / f"assets_build/{name}/campaign/{name}.dccp").is_file():
                continue
            r = rows(name)
            new = r * 73 * 2 + r * 32 * 2 + r * 21 + 22232 * 2 + 2432
            self.assertEqual(delta, new - OLD, f"{name}: {r} rows")
        for name in ("a10", "a30", "b30", "b40", "d20"):
            self.assertLess(DELTA[name], 0, name)   # lower than before; a50 and c40 (736 rows) pay 10.3 KB (the lead accepted it)


if __name__ == "__main__":
    unittest.main()
