"""The spawn tables sized at load (lead decision A', 2026-10-22; docs/archive/campaign/CAMPAIGN_RUNTIME.md "Spawn tables sized at load").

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
SH4ZAM = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam"))
sys.path.insert(0, str(ROOT / "tools/assets"))
import convert_campaign as cc

TYPES = ("gameplay_t", "ai_state_t")
# The two deep copies restore their pointers; spawn_tables_test.c deliberately tests aliases.
# mp_guest_test.c takes one byte-comparison oracle snapshot, never a restorable runtime state.
ALLOWED = {("src/gameplay.c", "memcpy(dst, src, sizeof(*dst))"), ("src/ai.c", "memcpy(dst, src, sizeof(*dst))"),
           ("tests/spawn_tables_test.c", "memcpy(&raw, &live, sizeof(raw))"), ("tests/spawn_tables_test.c", "memcpy(&alias, &s, sizeof(alias))"),
           ("tests/mp_guest_test.c", "expected=gameplay")}


def strip_comments(text):
    """The text with // and /* */ comments blanked (a comment may describe the old copies)."""
    text = re.sub(r"/\*.*?\*/", lambda m: re.sub(r"[^\n]", " ", m.group()), text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def declared(text):
    """The names this file declares as a gameplay_t / ai_state_t value (variables, statics, struct members) and as pointers to one."""
    values, pointers = set(), set()
    for m in re.finditer(r"\b(?:gameplay_t|ai_state_t)\s+([^;(){}=]+?)\s*(?:[;=)])", text):
        for k, part in enumerate(m.group(1).split(",")):
            part = part.strip()
            typed = re.match(r"(?:const\s+)?(?:gameplay_t|ai_state_t)\s+(.*)", part)
            if typed: part = typed.group(1).strip()          # "gameplay_t *y" of a parameter list
            elif k and not re.fullmatch(r"\*?\s*\w+(\[[^\]]*\])?", part): continue   # "int x": another type's parameter
            if not re.fullmatch(r"\*?\s*\w+(\[[^\]]*\])?", part): continue
            (pointers if part.startswith("*") else values).add(part.lstrip("* ").split("[")[0].strip())
    return values, pointers


def scopes(code):
    """(the text outside every function, [each top level brace block]): names declared in a block only count inside it (two functions may both say `first`)."""
    outside, blocks, depth, start, last = [], [], 0, 0, 0
    for i, ch in enumerate(code):
        if ch == "{":
            if depth == 0: outside.append(code[last:i]); start = i
            depth += 1
        elif ch == "}" and depth:
            depth -= 1
            if depth == 0: blocks.append(code[start:i + 1]); last = i + 1
    outside.append(code[last:])
    return " ".join(outside), blocks


def statement_copies(rel, text, values, pointers):
    names = {v.split(".")[-1] for v in values}
    hits = []
    for statement in re.split(r"[;{}]", text):
        s = " ".join(statement.split())
        if not s: continue
        if any(rel == a and s.replace(" ", "") == b.replace(" ", "") for a, b in ALLOWED): continue
        if re.search(r"\b(?:gameplay_t|ai_state_t)\s+\w+\s*=\s*(?![{\s]*0?\s*}?$)[\w*&(]", s):
            hits.append(s); continue
        m = re.fullmatch(r"(?:.*[,(]\s*)?(\*?\s*[\w.\->\[\]]+)\s*=\s*(\*?\s*&?\s*[\w.\->\[\]]+)\s*\)?", s)
        if m:
            lhs, rhs = m.group(1).replace(" ", ""), m.group(2).replace(" ", "")
            whole_l = (lhs.startswith("*") and lhs[1:] in pointers) or lhs in values
            whole_r = (rhs.startswith("*") and rhs[1:] in pointers) or rhs in values
            if whole_l and whole_r:
                hits.append(s); continue
        for m in re.finditer(r"\bmem(?:cpy|move)\s*\(\s*([^,]+),\s*([^,]+),", s):
            for raw in m.groups():
                a = re.sub(r"\(\s*(?:const\s+)?\w+\s*\*\s*\)|\s", "", raw)
                if (a.startswith("&") and a[1:] in values) or (not a.startswith("&") and a.lstrip("*") in pointers):
                    hits.append(s); break
    return hits


def raw_copies(rel, text):
    """Whole statements (split on `;`, so a statement over several lines is one) that copy a gameplay_t / ai_state_t by value: `x = y` where both sides are such a value (a variable,
    a static, a member that holds one: checkpoint.combat) or `*p` of a pointer to one; a declaration initialised from another state; a memcpy / memmove whose source or
    destination is one (&value, or a pointer to one). Names are scoped: the file's globals everywhere, a function's own declarations inside it."""
    code = strip_comments(text)
    outside, blocks = scopes(code)
    gv, gp = declared(outside)
    for member in re.findall(r"\b(?:gameplay_t|ai_state_t)\s+(\w+)\s*;", outside):   # a struct member (checkpoint.combat): the struct's name is not known here, any path ending in it
        gv.add(member)
    gv |= {"checkpoint.combat", "checkpoint.ai"}
    hits = statement_copies(rel, outside, gv, gp)
    for block in blocks:
        lv, lp = declared(block)
        sig = gv | lv
        hits += statement_copies(rel, block, sig | {p for p in sig if "." not in p}, gp | lp)
    return hits


class NoRawCopies(unittest.TestCase):
    def test_no_raw_copy_of_the_pointer_backed_states(self):
        hits = []
        files = [p for pattern in ("src/*.c", "src/*.h", "tests/*.c", "tests/*.h", "tests/*.py", "tools/**/*.py") for p in sorted(ROOT.glob(pattern))]
        for path in files:
            if path.name == Path(__file__).name:
                continue
            text = path.read_text(encoding="utf-8", errors="replace")
            if not any(t in text for t in TYPES) and "checkpoint." not in text:
                continue
            rel = path.relative_to(ROOT).as_posix()
            hits += [f"{rel}: {s[:140]}" for s in raw_copies(rel, text)]
        self.assertEqual([], hits)

    def test_the_scanner_catches_the_old_copies(self):
        old = ["static gameplay_t gameplay; static struct { gameplay_t combat; } checkpoint; void f(void) { checkpoint.combat=gameplay; }",
               "static gameplay_t gameplay; static struct { gameplay_t combat; } checkpoint; void f(void) { gameplay=checkpoint.combat; }",
               "static struct { gameplay_t combat; } checkpoint; void f(void) { gameplay_t *g=malloc(9); *g=checkpoint.combat; }",
               "static gameplay_t game; void f(void) { gameplay_t saved = game; }",
               "static gameplay_t game; void f(void) { static gameplay_t one; one = game; }",
               "static gameplay_t game, reference; void f(void) { memcpy(&reference, &game, sizeof(reference)); }",
               "static ai_state_t ai_state; static struct { ai_state_t ai; } checkpoint; void f(void) { checkpoint.ai =\n    ai_state; }",
               "static ai_state_t a, b; void f(void) { memmove((void *)&a, &b, sizeof(a)); }",
               "void f(gameplay_t *x, gameplay_t *y) { *x = *y; }"]
        for text in old:
            self.assertTrue(raw_copies("tests/x.c", text), text)
        fine = ["static gameplay_t gameplay; void f(void) { if(gameplay.player.dead) return; gameplay.rng = 3; }",
                "static gameplay_t watched = {0}; void f(void) { gameplay_copy(&watched, &gameplay); }",
                "static struct { gameplay_t combat; } checkpoint; void f(void) { checkpoint.combat.rng = 1; x = checkpoint.combat.rng; }"]
        for text in fine:
            self.assertFalse(raw_copies("tests/x.c", text), text)

    def test_oracle_exception_stays_exact_and_never_applies_to_runtime(self):
        oracle = "static gameplay_t gameplay, expected; void f(void) { expected=gameplay; }"
        self.assertFalse(raw_copies("tests/mp_guest_test.c", oracle))
        for rel in ("src/mp_guest_test.c", "src/level.c", "tests/another_test.c"):
            self.assertTrue(raw_copies(rel, oracle), rel)
        for statement in ("gameplay=expected", "memcpy(&expected,&gameplay,sizeof expected)", "gameplay_t another=gameplay"):
            self.assertTrue(raw_copies("tests/mp_guest_test.c", oracle.replace("expected=gameplay", statement)), statement)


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
        self.assertLess(start.index("gameplay_reserve(&gameplay"), start.index("gameplay_init(&gameplay"))   # the pool first: gameplay_init keeps it, no default pool made and freed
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
            subprocess.run([gcc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-include", str(ROOT / "tests/fail_alloc.h"),
                            "-I", str(ROOT / "src"), "-I", str(SH4ZAM / "include"),
                            str(ROOT / "tests/spawn_tables_test.c"),
                            *[str(ROOT / "src" / n) for n in ("ai.c", "ai_nav.c", "anim.c", "campaign.c", "corpse.c", "gameplay.c", "weapon.c", "collision.c")],
                            str(SH4ZAM / "source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(0, run.returncode, run.stdout + run.stderr)
        self.assertIn("passed", run.stdout)


# The resident bytes of the per-spawn tables (live + checkpoint), the old fixed layout against today's, from the built packages. Old: ai unit table 768 x 73 B x 2, record pool
# 768 x 32 B x 2, campaign_spawn_pos 768 x 12 B, the snapshot 17,192 B x 2, landing 1,536 B (populate_actors' 6.9 KB of candidates and seat marks were on the stack).
# Today: rows x 73 x 2 + rows x 32 x 2 + rows x 21 (heap scratch) + 22,232 x 2 + 2,432.
OLD = 768 * 73 * 2 + 768 * 32 * 2 + 768 * 12 + 17192 * 2 + 1536
DELTA = {"a10": -98648, "a30": -98648, "a50": -39512, "b30": -98648, "b40": -9944, "c10": 137896, "c20": 49192, "c40": 34408, "d20": -9944, "d40": 78760}   # the per-difficulty squads (encounters.c:2205): rows per map changed, the snapshot is 1280 rows; + 8 B for the two snapshots' activating object (F103a); + 256 B for their begin_random run masks (#359, 128 B each)


def rows(name):
    p = cc.read_package(ROOT / f"assets_build/{name}/campaign/{name}.dccp")
    n = len(p["spawns"])
    kinds = {s[7] for s in p["spawns"]}
    dynamic = {7, 8} <= kinds or any(i[0] == cc.OPS["event"] and i[1] == cc.EVENT["ai"] and i[4] == cc.AI_OPS["ai_spawn_actor"] for i in p["instructions"])
    if dynamic: n += min(24, cc.MAX_SPAWNS - n)   # campaign.c campaign_dynamic_enable
    return (n + 31) // 32 * 32


class RamPerMap(unittest.TestCase):
    def test_tables_against_the_old_fixed_layout(self):
        missing = []
        for name, delta in DELTA.items():
            if not (ROOT / f"assets_build/{name}/campaign/{name}.dccp").is_file():
                missing.append(name)
                continue
            r = rows(name)
            new = r * 73 * 2 + r * 32 * 2 + r * 21 + 23100 * 2 + 2432
            self.assertEqual(delta, new - OLD, f"{name}: {r} rows")
        for name in ("a10", "a30", "a50", "b30", "b40", "d20"):
            self.assertLess(DELTA[name], 0, name)   # lower than the fixed layout; c10, c20, c40, d40 pay for their rows (per-difficulty squads)
        if missing:   # a clean checkout has no assets_build: say which maps went unchecked instead of passing quietly
            self.skipTest(f"packages not built, RAM not checked for: {', '.join(missing)}")


if __name__ == "__main__":
    unittest.main()
