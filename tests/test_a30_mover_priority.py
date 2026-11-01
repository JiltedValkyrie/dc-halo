"""GAMEPLAY FIRST (F84, a30a, the 99.9 % heap map; her 'movement completely reverted'): the OpenCE mover was off, so pm_tags = 0 (the old jump and speeds, no stun scaling).
The player body's 1 MiB hole (campaign_body_placeholder_reserve, held from the package load on) is an ADDITION's reservation sitting in the heap while the mover loads. It yields:
a mover that fails to load FOR RAM hands the hole back and tries once more (load_mover, campaign_additions_yield). The real cause on her boot is not proven: read the MOVER and RAM PRIORITY serial rows.
The Priority class below is a SKETCH of that rule on a toy heap, not a test of level.c: the pins that guard the real code are in Wiring."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
MOVER_C = (ROOT / "src" / "actor_mover.c").read_text(encoding="utf-8")
MOVER_H = (ROOT / "src" / "actor_mover.h").read_text(encoding="utf-8")
KB = 1024
A30_A_DCM = 374508       # a snapshot of the shipped size of assets_build/a30/bsp/a30_a.dcm (the .dcm the mover reads whole), not a derived value
BODY_HOLE = 1024 * KB    # level.c PLAYER_BODY_HOLE


class Heap:
    """Free chunks only; a held block is not free. alloc takes the first chunk that fits."""

    def __init__(self, chunks):
        self.chunks = list(chunks)

    def alloc(self, n):
        for i, c in enumerate(self.chunks):
            if c >= n:
                self.chunks[i] = c - n
                return True
        return False

    def release(self, n):
        self.chunks.append(n)


class Priority(unittest.TestCase):
    """SKETCH of load_mover on a toy heap (the model restates the rule; it cannot catch a regression in level.c)."""

    def mover(self, heap, body_held, failure="ram"):
        if failure != "ram":
            return "off"                       # disabled / stale .dcm / no collision BSP: the hole is not given back for nothing
        if heap.alloc(A30_A_DCM):
            return "on"
        if body_held:
            heap.release(BODY_HOLE)
            return "on after the hole went back" if heap.alloc(A30_A_DCM) else "off"
        return "off"

    def test_a_99_9_percent_heap_with_the_hole_held_lost_the_mover(self):
        self.assertEqual(Heap([300 * KB, 150 * KB]).alloc(A30_A_DCM), False)   # the old order: off, the old mover

    def test_the_hole_going_back_keeps_the_mover(self):
        self.assertEqual(self.mover(Heap([300 * KB, 150 * KB]), True), "on after the hole went back")

    def test_nothing_to_give_back_is_still_an_honest_failure(self):
        self.assertEqual(self.mover(Heap([300 * KB]), False), "off")

    def test_a_roomy_heap_never_touches_the_hole(self):
        self.assertEqual(self.mover(Heap([2000 * KB]), True), "on")

    def test_a_non_ram_failure_keeps_the_hole(self):
        heap = Heap([300 * KB])
        self.assertEqual(self.mover(heap, True, failure="stale"), "off")
        self.assertEqual(heap.chunks, [300 * KB])


class Wiring(unittest.TestCase):
    def test_the_yield_helper(self):
        helper = LEVEL[LEVEL.index("static int campaign_additions_yield(const char *for_what) {"):]
        helper = helper[:helper.index("\n}\n")]
        self.assertIn("if (!campaign_body_placeholder_held()) return 0;", helper)
        self.assertIn("campaign_body_placeholder_free();", helper)
        self.assertIn('printf("RAM PRIORITY: the player body\'s hole goes back for %s', helper)

    def test_only_a_ram_failure_gives_the_hole_back(self):
        self.assertIn("#define AMOVE_LOAD_NO_RAM (-2)", MOVER_H)
        fn = MOVER_C[MOVER_C.index("int amove_load(const char *dcm_path) {"):]
        fn = fn[:fn.index("\n}\n")]
        self.assertIn("rc = AMOVE_LOAD_NO_RAM;\n            goto fail;", fn)                    # the RAM gate
        self.assertIn("if ((n > 64 && !M.blob) || !M.bsp) { rc = AMOVE_LOAD_NO_RAM; goto fail; }", fn)   # an allocation failure (a tiny .dcm allocates no blob: not a RAM failure)
        self.assertIn("if (!M.enabled) return -1;", fn)                                       # disabled: -1, no yield
        self.assertEqual(fn.count("rc = AMOVE_LOAD_NO_RAM"), 2)                               # no other failure claims to be a RAM one
        self.assertIn("    return rc;", fn)
        loader = LEVEL[LEVEL.index("static void load_mover(const char *path) {"):]
        loader = loader[:loader.index("\n}\n")]
        self.assertIn('LOAD_FILE("mover dcm", rc = amove_load(path));', loader)
        self.assertIn('if (rc != AMOVE_LOAD_NO_RAM || !campaign_additions_yield("the OpenCE mover")) break;', loader)
        self.assertIn("attempt < 2", loader)                                                   # the first attempt and one retry, never a loop

    def test_the_mover_prints_the_numbers_then_loads_once(self):
        block = LEVEL[LEVEL.index('printf("MOVER: %s: free RAM %lu KB, largest hole %lu KB'):]
        block = block[:block.index('load_phase("mover");')]
        self.assertLess(block.index("MOVER:"), block.index("load_mover(path);"))
        self.assertEqual(block.count("load_mover(path);"), 1)
        self.assertEqual(LEVEL.count('LOAD_FILE("mover dcm"'), 1)           # the one place that loads the mover
        self.assertIn("const size_t free_ram = sys_free_ram();", LEVEL)        # read once, not twice a load

    def test_the_mover_still_loads_before_the_additions(self):
        # the order of load_assets (her rule: our additions degrade, the mover never): coll -> mover -> models -> lamp bake -> cross quads
        load = LEVEL[LEVEL.index("static int load_assets(const char *name) {"):]
        mover = load.index("load_mover(path);")
        self.assertLess(mover, load.index("if (load_models(name) < 0)"))
        self.assertLess(mover, load.index("LOAD_FILE(\"lamp bake (cpu)\", lamp_bake_apply());"))
        self.assertLess(mover, load.index("xfar_load_cross_quads();"))

    def test_the_bsp_still_wins_over_the_hole(self):
        self.assertRegex(LEVEL, r"if \(!bsp && campaign_body_placeholder_held\(\)\) \{")   # the older yield, for the BSP (tests/test_body_placeholder.py)


if __name__ == "__main__":
    unittest.main()
