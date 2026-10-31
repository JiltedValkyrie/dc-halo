"""GAMEPLAY FIRST (a30a, the 99.9 % heap map; her 'movement completely reverted'): the OpenCE mover was off, so pm_tags = 0 (the old jump and speeds, no stun scaling).
The player body's 1 MiB hole (campaign_body_placeholder_reserve, held from the package load on) is an ADDITION's reservation sitting in the heap while the mover loads. It now yields:
a mover that fails to load hands the hole back and tries once more (campaign_additions_yield), and the numbers are printed first so a boot can read why."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
KB = 1024
A30_A_DCM = 374508       # assets_build/a30/bsp/a30_a.dcm (the .dcm the mover reads whole)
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
    def mover(self, heap, body_held):
        """level.c: amove_load, and on a miss with the body's hole held: yield and once more."""
        if heap.alloc(A30_A_DCM):
            return "on"
        if body_held:
            heap.release(BODY_HOLE)
            return "on after the hole went back" if heap.alloc(A30_A_DCM) else "off"
        return "off"

    def test_a_99_9_percent_heap_with_the_hole_held_lost_the_mover(self):
        free = [300 * KB, 150 * KB]            # a30_a after the BSP and the essentials: the free chunks (the 1 MiB hole is held, so it is not here)
        self.assertEqual(Heap(free).alloc(A30_A_DCM), False)   # the old order: off, the old mover

    def test_the_hole_going_back_keeps_the_mover(self):
        self.assertEqual(self.mover(Heap([300 * KB, 150 * KB]), True), "on after the hole went back")

    def test_nothing_to_give_back_is_still_an_honest_failure(self):
        self.assertEqual(self.mover(Heap([300 * KB]), False), "off")

    def test_a_roomy_heap_never_touches_the_hole(self):
        self.assertEqual(self.mover(Heap([2000 * KB]), True), "on")


class Wiring(unittest.TestCase):
    def test_the_yield_helper(self):
        helper = LEVEL[LEVEL.index("static int campaign_additions_yield(const char *for_what) {"):]
        helper = helper[:helper.index("\n}\n")]
        self.assertIn("if (!campaign_body_placeholder_held()) return 0;", helper)
        self.assertIn("campaign_body_placeholder_free();", helper)
        self.assertIn('printf("RAM PRIORITY: the player body\'s hole goes back for %s', helper)

    def test_the_mover_prints_the_numbers_then_retries_once_after_the_yield(self):
        block = LEVEL[LEVEL.index('printf("MOVER: %s: free RAM %lu KB, largest hole %lu KB'):]
        block = block[:block.index('load_phase("mover");')]
        self.assertLess(block.index("MOVER:"), block.index('LOAD_FILE("mover dcm", amove_load(path));'))
        self.assertIn('if (!amove_on() && campaign_additions_yield("the OpenCE mover")) LOAD_FILE("mover dcm", amove_load(path));', block)
        self.assertEqual(block.count('LOAD_FILE("mover dcm", amove_load(path))'), 2)   # the first attempt and the one retry, never a loop

    def test_the_mover_still_loads_before_the_additions(self):
        # the order of load_assets (her rule: our additions degrade, the mover never): coll -> mover -> models -> lamp bake -> cross quads
        load = LEVEL[LEVEL.index("static int load_assets(const char *name) {"):]
        mover = load.index('LOAD_FILE("mover dcm", amove_load(path));')
        self.assertLess(mover, load.index("if (load_models(name) < 0)"))
        self.assertLess(mover, load.index("LOAD_FILE(\"lamp bake (cpu)\", lamp_bake_apply());"))
        self.assertLess(mover, load.index("xfar_load_cross_quads();"))

    def test_the_bsp_still_wins_over_the_hole(self):
        self.assertRegex(LEVEL, r"if \(!bsp && campaign_body_placeholder_held\(\)\) \{")   # the older yield, for the BSP (tests/test_body_placeholder.py)


if __name__ == "__main__":
    unittest.main()
