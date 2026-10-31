"""BSP hole hold (her boot of v0.5.0 b2, a10b: "Cutscene 1 (a10b) failed: Loading level geometry", the reload failed the same way).

Serial: `LOAD FAILED: /cd/a10/bsp/a10b.dcb: 3668920 bytes, no contiguous block for the BSP, free RAM 11370 KB`, HEAPWALK holes 3582 KB / 2384 KB / 421 KB / 416 KB: the best hole
3,667,968 B was 952 B short. The old placeholder asked for the BIGGEST BSP of the map (a10g 3,987,880 B), no hole was that big (`Out of memory ... diff 3989504`), so nothing was held and
campaign a10.dccp (140,400 B), dialogue_index.bin and cinematics.bin (89,176 B) were carved out of the one hole a10b needed.

The hold is now min(wanted, largest hole), taken at the top of every path that loads a BSP (level.c campaign_bsp_hold_early / _named). This test replays the heap with a small model of
dlmalloc's habit (a small request is carved from the most recently split / freed big hole, the "designated victim"), proves the old order loses by 952 B and the new one wins, and prints
the margin of every map's BSPs against that hole."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")

A10B = 3668920
HOLES = [3582 * 1024, 2384 * 1024, 421 * 1024, 416 * 1024]   # HEAPWALK, sizes in bytes (the first is 3,667,968)
SMALL = [140400, 4096, 89176, 18592, 37152]                    # a10.dccp, a small table, cinematics.bin, the bipmove caches (docs/plans/BSP_SWITCH_FRAGMENTATION.md)
ALIGN = 32


class Heap:
    """First-fit-by-recency model: a request takes the first hole (most recent first) that fits; the hole shrinks, the rest stays a hole."""

    def __init__(self, holes):
        self.holes = list(holes)
        self.live = {}

    def alloc(self, name, size):
        size = (size + 8 + ALIGN - 1) // ALIGN * ALIGN
        for i, h in enumerate(self.holes):
            if h >= size:
                self.holes[i] = h - size
                self.live[name] = (i, size)
                return True
        return False

    def free(self, name):
        i, size = self.live.pop(name)
        self.holes[i] += size

    def largest(self):
        return max(self.holes)


def hold_size(want, heap):
    hole = heap.largest()
    return min(want, hole & ~4095)


class Hold(unittest.TestCase):
    def smalls(self, heap):
        for i, size in enumerate(SMALL):
            heap.alloc(f"small{i}", size)

    def test_the_old_order_lost_by_952_bytes(self):
        heap = Heap(HOLES)
        self.assertEqual(HOLES[0], 3667968)
        self.assertEqual(A10B - HOLES[0] + 8, 960)   # 952 B short before the allocator's header and alignment
        if heap.largest() >= 3987880:
            heap.alloc("hold", 3987880)               # the old hold: the map's biggest BSP (a10g): no hole that big
        self.smalls(heap)
        self.assertFalse(heap.alloc("bsp", A10B))

    def test_the_new_hold_keeps_the_hole(self):
        heap = Heap([HOLES[0] + 100 * 1024] + HOLES[1:])   # the hole as it stood when the hold is taken (the freed gameplay BSP plus its neighbours)
        size = hold_size(A10B, heap)
        self.assertEqual(size, A10B)
        self.assertTrue(heap.alloc("hold", size))
        self.smalls(heap)                                  # the package, the dialogue index, cinematics.bin and the tables land outside the hold
        heap.free("hold")
        self.assertTrue(heap.alloc("bsp", A10B))

    def test_a_hole_that_cannot_hold_the_bsp_is_held_whole(self):
        heap = Heap(HOLES)
        size = hold_size(A10B, heap)
        self.assertEqual(size, (3582 * 1024) & ~4095)      # a partial hold: the best hole (to a page), so no small load carves it further
        self.assertTrue(heap.alloc("hold", size))
        self.smalls(heap)
        heap.free("hold")
        self.assertEqual(heap.largest(), 3582 * 1024)      # nothing was carved from it

    def test_wiring(self):
        self.assertRegex(LEVEL, r"static void campaign_bsp_hold_size\(size_t want\) \{")
        self.assertIn("const size_t size = want < hole ? want : hole & ~(size_t)4095u;", LEVEL)
        fresh = LEVEL[LEVEL.index("resource_peak_ram=resource_peak_vram=0;resource_peak_audio=0;"):]
        fresh = fresh[:fresh.index("campaign_load(&campaign")]
        self.assertIn("campaign_bsp_hold_early(map_current());", fresh)                 # before map_data_load / weapon_defs_load / campaign_load
        scene = LEVEL[LEVEL.index("voice_read=voice_write=0;voice_started=0;dialogue_stop();"):]
        self.assertLess(scene.index("campaign_bsp_hold_early(map_current());"), scene.index("cinematic_load(NULL)"))
        self.assertIn("if(!forced_status) campaign_bsp_hold_named(name);", LEVEL)
        self.assertIn("unload_assets();campaign_bsp_hold_named(bsp_name);", LEVEL)
        self.assertRegex(LEVEL, r"campaign_bsp_placeholder_free\(\);[^\n]*a scene that never reached its BSP load")

    def test_margin_report_of_every_map(self):
        rows = []
        for folder in sorted((ROOT / "assets_build").glob("*/bsp")):
            sizes = {p.stem: p.stat().st_size for p in folder.glob("*.dcb")}
            if sizes:
                name, biggest = max(sizes.items(), key=lambda kv: kv[1])
                rows.append((folder.parent.name, name, biggest, HOLES[0] - biggest))
        for m, b, size, margin in rows:
            print(f"  {m:4s} biggest BSP {b:12s} {size:9,d} B   margin vs the 3,582 KB hole of her serial: {margin:+10,d} B")
        self.assertTrue(rows or not (ROOT / "assets_build").exists())


class Holder:
    """The lifecycle of level.c's one `campaign_bsp_placeholder` pointer, with the two writers a fresh campaign start runs (campaign_bsp_hold_early at the top, campaign_bsp_placeholder_reserve
    after campaign_load). a10 x10 OOM at a10b (her b4 serial, 2026-10-30): HEAPWALK showed a 3,987,888 B block (= the biggest BSP a10g, 3,987,880 B, + header) in use beside the holes and HEAPLEAK
    +4443 KB at the level exit: the reserve overwrote the pointer without freeing, so the first hold was lost for the whole session."""

    def __init__(self, guarded):
        self.ptr, self.live, self.n, self.guarded = None, set(), 0, guarded

    def alloc(self):
        self.n += 1
        self.live.add(self.n)
        return self.n

    def hold_early(self):          # campaign_bsp_hold_size: only when no hold is in hand
        if self.ptr is None:
            self.ptr = self.alloc()

    def reserve(self):             # campaign_bsp_placeholder_reserve
        if self.guarded and self.ptr is not None:
            return
        self.ptr = self.alloc()    # the old code: a second memalign into the same pointer

    def free(self):                # campaign_bsp_placeholder_free (load_assets, right before the BSP memalign)
        self.live.discard(self.ptr)
        self.ptr = None


class FreshStartLeak(unittest.TestCase):
    def start(self, guarded):
        h = Holder(guarded)
        h.hold_early()    # level_campaign: before the package
        h.reserve()       # level_campaign: after campaign_load
        h.free()          # the first load_assets
        return h

    def test_the_old_order_leaked_the_first_hold(self):
        self.assertEqual(len(self.start(False).live), 1)   # 3.99 MB gone for the session: the block HEAPWALK showed beside the holes

    def test_the_guarded_reserve_leaks_nothing(self):
        self.assertEqual(len(self.start(True).live), 0)

    def test_wiring_one_writer_per_hold_and_the_guard_comes_first(self):
        i = LEVEL.index("static void campaign_bsp_placeholder_reserve(unsigned map) {")
        body = LEVEL[i:LEVEL.index("\n}\n", i)]
        self.assertTrue(body.split("\n")[1].strip().startswith("if (campaign_bsp_placeholder) return;"))   # the first statement: a hold in hand is never replaced
        self.assertEqual(LEVEL.count("campaign_bsp_placeholder = memalign("), 2)                           # the reserve and campaign_bsp_hold_size, both guarded
        j = LEVEL.index("static void campaign_bsp_hold_size(size_t want) {")
        self.assertIn("if (campaign_bsp_placeholder || !want) return;", LEVEL[j:j + 200])
        fresh = LEVEL[LEVEL.index("resource_peak_ram=resource_peak_vram=0;resource_peak_audio=0;"):]
        self.assertLess(fresh.index("campaign_bsp_hold_early(map_current());"), fresh.index("campaign_bsp_placeholder_reserve(map_current());"))


if __name__ == "__main__":
    unittest.main()
