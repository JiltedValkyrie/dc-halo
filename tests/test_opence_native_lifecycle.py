"""Host regression for native object/actor ownership, using current source bodies.

Run with ``python3 tests/test_opence_native_lifecycle.py``. No Dreamcast SDK or
asset package is required. The fixture extracts the real constructor,
populate_actors, allocator, native tick, resolver and destructor; only peripheral
asset/AI/vehicle/projectile/cosmetic services are mocked in the C companion.
This is an ownership regression, not proof of an emulated or hardware match.
"""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "cc"))


def block_end(source, opening):
    """Find a C block's closing brace, ignoring comments and quoted braces."""
    depth, state, quote, i = 0, "code", "", opening
    while i < len(source):
        ch, pair = source[i], source[i:i + 2]
        if state == "line":
            if ch == "\n":
                state = "code"
        elif state == "comment":
            if pair == "*/":
                state, i = "code", i + 1
        elif state == "quote":
            if ch == "\\":
                i += 1
            elif ch == quote:
                state = "code"
        elif pair == "//":
            state, i = "line", i + 1
        elif pair == "/*":
            state, i = "comment", i + 1
        elif ch in "\"'":
            state, quote = "quote", ch
        elif ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                return i + 1
        i += 1
    raise ValueError("unterminated C block")


def source_function(source, name):
    match = re.search(
        r"^(?:static\s+)?(?:inline\s+)?[\w][\w \t*]*?\b"
        + re.escape(name) + r"\s*\([^;{}]*\)\s*\{", source, re.M)
    if not match:
        raise ValueError("production function not found: " + name)
    return match.start(), block_end(source, source.index("{", match.start()))


def write_production_slice(destination):
    paths = ("src/gameplay.c", "src/campaign.c", "src/level.c",
             "src/net/opence_world.c", "src/net/opence_level_tick.inc")
    sources = {path: (ROOT / path).read_text() for path in paths}
    pieces = ["/* Generated from this checkout; function bodies are unchanged. */\n"]

    def append(path, start, end):
        source = sources[path]
        line = source.count("\n", 0, start) + 1
        pieces.append(f'\n#line {line} "{path}"\n{source[start:end]}\n')

    def function(path, name):
        append(path, *source_function(sources[path], name))

    # gameplay_spawn's small kind table is private to gameplay.c.
    source = sources["src/gameplay.c"]
    match = re.search(r"^typedef struct \{[^\n]*\} kind_def_t;", source, re.M)
    if not match:
        raise ValueError("production kind_def_t not found")
    append("src/gameplay.c", match.start(), source_function(source, "kind_def")[1])
    for name in ("finite_float", "valid_pos", "actor_max_body_health", "remember",
                 "perception_forget", "gameplay_suspend_actor", "gameplay_forget_actor",
                 "gameplay_spawn", "gameplay_set_waypoints", "gameplay_actor_death_done",
                 "gameplay_native_forget_body", "gameplay_update_native_tick"):
        function("src/gameplay.c", name)
    for name in ("bit_get", "bit_set", "campaign_package_spawns", "campaign_set_dead",
                 "campaign_spawn_start_pos", "campaign_spawn_alive", "campaign_synth_unit"):
        function("src/campaign.c", name)
    # F-BSP-CHUNKS (level.c): populate_actors skips a unit whose point is outside the resident half (bsp_chunk_has_point reads the half's state and cluster_at).
    # One-line declarations, copied in front of their first user.
    for pattern in (r"^typedef struct \{[^\n]*\} bsp_chunk_def_t;", r"^static const bsp_chunk_def_t bsp_chunk_a30 = [^\n]*;", r"^static int bsp_chunk_cur;[^\n]*"):
        match = re.search(pattern, sources["src/level.c"], re.M)
        if not match:
            raise ValueError("production F-BSP-CHUNKS declaration not found: " + pattern)
        append("src/level.c", match.start(), match.end())
    # cluster_at (the BSP's cluster boxes) stays out of this slice: bsp_chunk_has_point returns before it while no half is armed, and nothing here arms one (bsp_chunk_cur stays 0)
    pieces.append("static int cluster_at(const float p[3]) { (void)p; return -1; }   /* not reached: see the note above */\n")
    function("src/level.c", "bsp_chunk_has_point")
    function("src/level.c", "populate_actors")
    function("src/level.c", "mp_native_slot")
    # The baseline has no helper. Its actual constructor remains buildable and
    # fails the ownership checks; the test never inserts or emulates the fix.
    if re.search(r"^static void mp_native_pin_owned_corpses\(", sources["src/level.c"], re.M):
        function("src/level.c", "mp_native_pin_owned_corpses")
    # The spawn clears a reused row through level.c's wrapper (far cache, then gameplay record).
    function("src/level.c", "forget_actor")
    # B-5 / B-20 (review #239): the reclaim choice is its own helper, extracted with the spawn that calls it.
    function("src/level.c", "reclaim_actor")
    function("src/level.c", "mp_native_spawn_biped")
    function("src/level.c", "mp_native_flag_slot")   # #542: the destroy of a bound CTF flag asks its team slot
    function("src/level.c", "mp_native_destroy")
    function("src/net/opence_world.c", "opence_world_find")
    function("src/level.c", "mp_native_resolve")
    # The report/hit lookups live in an include of level.c; they must skip retired and placeholder bindings too.
    reports = (ROOT / "src/net/opence_level_reports.inc").read_text()
    for name in ("mp_native_body", "mp_native_report_current"):
        start, end = source_function(reports, name)
        pieces.append(f'\n#line {reports.count(chr(10), 0, start) + 1} "src/net/opence_level_reports.inc"\n{reports[start:end]}\n')
    source = sources["src/net/opence_level_tick.inc"]
    match = re.search(r"for\s*\(unsigned qd\s*=\s*0;qd\s*<\s*GP_MAX_ACTORS;qd\+\+\)\s*\{", source)
    if not match:
        raise ValueError("native frame-start corpse clamp not found")
    pieces.append("\nstatic void frame_start_clamp(void) {\n")
    append("src/net/opence_level_tick.inc", match.start(),
           block_end(source, source.index("{", match.start())))
    pieces.append("}\n")
    destination.write_text("".join(pieces))


class NativeLifecycle(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not CC:
            raise unittest.SkipTest("needs a host C compiler")
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        build = Path(cls.tmp.name)
        write_production_slice(build / "native_lifecycle_source.inc")
        cls.exe = build / "native-lifecycle"
        subprocess.run([
            CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror",
            "-DDCE_MULTIPLAYER=1", "-DDCE_OPENCE=1", "-DDCE_CHUPATHINGY_POC=1",
            "-isystem", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "src"), "-I", str(build),
            str(ROOT / "tests/opence_native_lifecycle_test.c"), "-lm", "-o", str(cls.exe),
        ], check=True, capture_output=True, text=True, timeout=60)

    def run_case(self, name):
        result = subprocess.run([str(self.exe), name], capture_output=True,
                                text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        print(result.stdout.strip())

    def test_delayed_old_delete_preserves_new_life(self):
        self.run_case("ownership")

    def test_local_pose_sentinel_preserves_owned_slot(self):
        self.run_case("local-pose")

    def test_retired_binding_is_not_a_body_or_a_current_report(self):
        self.run_case("retired-lookups")

    def test_retired_body_can_release_its_slot(self):
        self.run_case("retired")

    def test_unowned_corpse_remains_reclaimable(self):
        self.run_case("unowned")

    def test_full_pool_explicitly_retires_old_binding(self):
        self.run_case("full-pool")

    def test_dropped_binding_never_resolves_authority(self):
        self.run_case("resolve")


class NativeTagNames(unittest.TestCase):
    """Perf review S2 (2026-11-09): a native match drops the tag names after its last by-name lookup, and nothing later reads one."""

    LOOKUPS = ("named_tag(", "asset_tag_name(", "asset_tag_class(", "pickup_sounds_find(", "find_tag(")

    def test_names_drop_after_the_native_loads_last_lookup(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        start = level.index("static int mp_native_wait_loaded(void) {")
        body = level[start:level.index("\n}\n", start)]   # POC #if branches split its braces: the body ends at the brace in column 0
        meta, drop = body.index("mp_native_load_metadata(r)"), body.index("asset_tag_names_drop(tag_name_runtime)")
        self.assertLess(meta, drop)
        self.assertIn("if (!dbg_upfails && !(dbg_bits & MENU_DBG_KEEPNAMES)) {", body[meta:drop])   # DEBUG KEEP TAG NAMES / UPFAILS still keep them
        for word in self.LOOKUPS:
            self.assertNotIn(word, body[drop:], word)
        # the metadata loader holds the native load's by-name lookups; it runs before the drop (above)
        mstart = level.index("static int mp_native_load_metadata(mp_run_t *r) {")
        self.assertIn('named_tag("gtam","globals\\\\globals")', level[mstart:level.index("\n}\n", mstart)])

    def test_native_runtime_never_reads_a_name(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        # every mp_native_* definition (both sides of a POC #if), to its closing brace at column 0
        defs = list(re.finditer(r"^static [\w *]*?\b(mp_native_\w+)\s*\([^;{}]*\)\s*\{", level, re.M))
        self.assertGreater(len(defs), 20)
        for match in defs:
            if match.group(1) in ("mp_native_load_metadata", "mp_native_wait_loaded"):
                continue
            body = level[match.start():level.index("\n}\n", match.start())]
            for word in self.LOOKUPS:
                self.assertNotIn(word, body, match.group(1) + ": " + word)
        for inc in sorted((ROOT / "src/net").glob("opence_level_*.inc")):
            text = inc.read_text(encoding="utf-8")
            for word in self.LOOKUPS:
                self.assertNotIn(word, text, inc.name + ": " + word)


class LoneStart(unittest.TestCase):
    """L4 (#495): a native match waits for EVERY roster player's pose, not players 0 and 1, so one player on a dedicated server can start."""

    def test_wait_loaded_counts_the_roster(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        start = level.index("static int mp_native_all_posed(const opence_player_state_t *p) {")
        helper = level[start:level.index("\n}\n", start)]
        self.assertIn("for (unsigned i=0;i<p->count;i++) if (!(p->player[i].valid&OPENCE_PLAYER_POSE)) return 0;", helper)
        self.assertIn("if (!p->count) return 0;", helper)
        wait = level[level.index("static int mp_native_wait_loaded(void) {"):]
        wait = wait[:wait.index("\n}\n")]
        self.assertIn("mp_native_all_posed(players)", wait)
        self.assertNotIn("players->player[1].valid", wait)


if __name__ == "__main__":
    unittest.main()
