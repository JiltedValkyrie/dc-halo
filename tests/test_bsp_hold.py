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
SMALL = [140400, 4096, 89176, 20640, 28448]                    # a10.dccp, a small table, cinematics.bin, the bipmove caches (docs/archive/bug/BSP_SWITCH_FRAGMENTATION.md)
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
        self.assertIn("if(!forced_status) {", LEVEL)
        hold = LEVEL[LEVEL.index("F-C40-LOAD: the shrunk tag-name table"):]
        hold = hold[:hold.index("level_view(name,controls,video,1)")]
        self.assertLess(hold.index("if(asset_tag_names_dropped()) asset_tagindex_close();"), hold.index("campaign_bsp_hold_named(bsp_half(name));"))   # F-C40-LOAD: the shrunk name table goes back BEFORE the hold, not under it
        self.assertIn("unload_assets();SWAP_CRUMB(\"2 hold next BSP\",bsp_name);campaign_bsp_hold_named(bsp_name);", LEVEL)
        self.assertRegex(LEVEL, r"campaign_bsp_level_end\(\);[^\n]*a scene that never reached its BSP load")   # an arena stays, a plain hold goes back

    def test_margin_report_of_every_map(self):
        rows = []
        for folder in sorted((ROOT / "assets_build").glob("*/bsp")):
            sizes = {p.stem: p.stat().st_size for p in folder.glob("*.dcb")}
            if sizes:
                name, biggest = max(sizes.items(), key=lambda kv: kv[1])
                rows.append((folder.parent.name, name, biggest, HOLES[0] - biggest))
        if not rows:
            self.skipTest("no built BSP .dcb files for the margin report")
        for m, b, size, margin in rows:
            print(f"  {m:4s} biggest BSP {b:12s} {size:9,d} B   margin vs the 3,582 KB hole of her serial: {margin:+10,d} B")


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
        self.assertEqual(LEVEL.count("campaign_bsp_placeholder = memalign("), 3)                           # the reserve, and campaign_bsp_hold_size (its exact-size try and its page-rounded one), all guarded
        j = LEVEL.index("static void campaign_bsp_hold_size(size_t want) {")
        self.assertIn("if (!want) return;\n    if (campaign_bsp_placeholder) {", LEVEL[j:j + 300])   # a hold in hand is never replaced (but an arena too small for the BSP: BSP ARENA)
        fresh = LEVEL[LEVEL.index("resource_peak_ram=resource_peak_vram=0;resource_peak_audio=0;"):]
        self.assertLess(fresh.index("campaign_bsp_hold_early(map_current());"), fresh.index("campaign_bsp_placeholder_reserve(map_current());"))


# ---- her b6 boot (2026-10-30): x20 end -> level a10b, "Campaign failure: Level a10b failed: Loading level geometry" ----
# HEAPWALK hole 0 at 8c97dd58 ran to the 204,944 B DCTI block at 8ccfd918: 3,668,928 B = exactly the freed scene BSP block (a10b.dcb 3,668,920 B + the 8 B header). heap_probe_largest steps in 4 KB, so it read 895 steps
# = 3,665,920, the hold took that ("BSP hold: 3665920 of the wanted 3668920 bytes"), the 3,000 B remainder was carved by the small loads that followed, and the freed hold could no longer give memalign(3,668,920).
HOLE_EXACT = 0x8ccfd918 - 0x8c97dd58
TINY = [96, 480, 1500]   # small requests that follow the hold (a tag row, a name, a table): dlmalloc serves them from the last remainder, the 3,000 B beside the hold


def chunk(n):
    return (n + 4 + 7) & ~7   # dlmalloc 2.7: request + 4 B overhead rounded to 8 (a 3,668,920 B request is exactly the 3,668,928 B chunk)


def probe_largest(free_chunk, step=4096):
    """heap_probe_largest over a heap whose largest free chunk is free_chunk: the largest multiple of step that malloc takes."""
    fits = lambda n: chunk(n) <= free_chunk
    lo, top = 0, free_chunk // step
    while lo < top:
        mid = lo + (top - lo + 1) // 2
        if fits(mid * step):
            lo = mid
        else:
            top = mid - 1
    return lo * step


class Region:
    """The hole's address range: lowest-address first fit, free intervals coalesce (what decides whether the freed hold is one block again)."""

    def __init__(self, size):
        self.free_list, self.used = [(0, size)], {}

    def alloc(self, name, size):
        c = chunk(size)
        for i, (start, length) in enumerate(self.free_list):
            if length >= c:
                self.used[name] = (start, c)
                self.free_list[i:i + 1] = [(start + c, length - c)] if length > c else []
                return True
        return False   # it lands in another hole of the heap

    def release(self, name):
        start, c = self.used.pop(name)
        self.free_list = sorted(self.free_list + [(start, c)])
        merged = []
        for a, n in self.free_list:
            if merged and merged[-1][0] + merged[-1][1] == a:
                merged[-1] = (merged[-1][0], merged[-1][1] + n)
            else:
                merged.append((a, n))
        self.free_list = merged

    def largest(self):
        return max((n for _, n in self.free_list), default=0)


def hold_old(want, probe):
    return min(want, probe & ~4095)


def hold_new(want, probe):   # level.c campaign_bsp_hold_size
    size = min(want, probe & ~4095)
    return want if size < want and want - size < 4096 else size


class ProbeGranularity(unittest.TestCase):
    def replay(self, hold):
        r = Region(HOLE_EXACT)
        probe = probe_largest(HOLE_EXACT)
        size = hold(A10B, probe)
        self.assertTrue(r.alloc("hold", size))
        for i, n in enumerate(TINY):
            r.alloc(f"tiny{i}", n)    # the small loads after the hold
        r.release("hold")             # load_assets: campaign_bsp_placeholder_free
        return r.alloc("bsp", A10B)

    def test_the_hole_is_exactly_the_bsps_block(self):
        self.assertEqual(HOLE_EXACT, A10B + 8)
        self.assertEqual(chunk(A10B), HOLE_EXACT)
        self.assertEqual(HOLE_EXACT // 1024, 3582)   # the HEAPWALK row

    def test_the_probe_reads_one_page_step_short(self):
        self.assertEqual(probe_largest(HOLE_EXACT), 3665920)   # the serial's "BSP hold: 3665920 of the wanted 3668920"
        self.assertEqual(A10B - 3665920, 3000)

    def test_the_old_hold_lost_the_bsp(self):
        self.assertFalse(self.replay(hold_old))

    def test_the_exact_try_keeps_it(self):
        self.assertEqual(hold_new(A10B, probe_largest(HOLE_EXACT)), A10B)
        self.assertTrue(self.replay(hold_new))

    def test_a_hole_more_than_a_step_short_is_still_a_partial_hold(self):
        probe = probe_largest(chunk(A10B) - 8192)
        self.assertEqual(hold_new(A10B, probe), probe & ~4095)   # the exact try is only for the last step

    def test_a_roomy_hole_is_unchanged(self):
        self.assertEqual(hold_new(A10B, probe_largest(HOLE_EXACT + 100 * 1024)), A10B)

    def test_wiring(self):
        i = LEVEL.index("static void campaign_bsp_hold_size(size_t want) {")
        body = LEVEL[i:LEVEL.index("\n}\n", i)]
        self.assertIn("if (size < want && want - size < 4096u) {", body)
        self.assertLess(body.index("memalign(32, want)"), body.index("if (!size) return;"))   # the exact try comes before the page-rounded hold
        self.assertLess(body.index("memalign(32, want)"), body.index("memalign(32, size)"))
        self.assertIn("if (campaign_bsp_placeholder) { campaign_bsp_placeholder_size = want; return; }", body[body.index("memalign(32, want)"):])   # a successful exact hold is the hold: nothing is allocated twice


# ---- BSP ARENA (her b7 / b8 boot, a10d -> a10e: "BSP hold: 3502080 of the wanted 3663552 bytes (the largest hole)", 161 KB short; free RAM 11,249 KB; holes 3420 / 1887 / 1356 / 1337 KB separated by 24 B, 456 B,
# 464 B, 27,152 B (8c82acd8), 10,792 B (DCBK 8c5d5d20) and 41,160 B (DCTI 8c488368) blocks that live on after the level they were made in; HEAPLEAK +416 / +709 / +601 KB a level) ----
KB = 1024
A10 = {"a10a": 2781992, "a10b": 3668920, "a10c": 2772224, "a10d": 2502496, "a10e": 3663552, "a10f": 3840096, "a10g": 3987880, "x10hangar": 1405104, "a10_space": 570000}
ARENA_WASTE_MAX = 1536 * KB


def arena_takes(cap, n):   # level.c campaign_bsp_arena_take
    return cap >= n and cap - n <= ARENA_WASTE_MAX


class BspArena(unittest.TestCase):
    def test_the_hole_that_failed(self):
        holes = [3420 * KB, 1887 * KB, 1356 * KB, 1337 * KB]
        self.assertGreater(A10["a10e"], holes[0])                       # no hole holds a10e: 161 KB short, the serial's row
        self.assertEqual(A10["a10e"] - holes[0], 3663552 - 3502080)
        self.assertGreater(sum(holes), 2 * A10["a10e"])                 # 8 MB free, none of it in one piece
        self.assertFalse(Heap(holes).alloc("bsp", A10["a10e"]))         # the old path: hold, free, memalign over this hole list
        clean = Heap([11700 * KB])                                       # the campaign start: HEAPFRAG says the largest hole is 11.7 MB
        self.assertTrue(clean.alloc("arena", 3987880))                  # the arena is taken there, once; no later BSP load asks the heap for anything

    def test_the_arena_carries_every_gameplay_bsp_of_a10(self):
        cap = max(A10[k] for k in A10 if k.startswith("a10") and k != "a10_space")   # the biggest BSP of the map (a10g, 3,987,880 B): the hold at the campaign start
        self.assertEqual(cap, 3987880)
        for name in ("a10a", "a10b", "a10c", "a10d", "a10e", "a10f", "a10g"):
            self.assertTrue(arena_takes(cap, A10[name]), name)           # no memalign, no hole to find: the failing a10d -> a10e step included
        self.assertTrue(arena_takes(cap, A10["a10e"]) and cap - A10["a10e"] < 400 * KB)

    def test_the_small_scene_bsps_do_not_pay_the_waste(self):
        cap = 3987880
        self.assertFalse(arena_takes(cap, A10["x10hangar"]))             # 2.5 MB of waste in a scene that loads dozens of actors: the old memalign path
        self.assertFalse(arena_takes(cap, A10["a10_space"]))

    def test_a_bigger_bsp_than_the_arena_goes_the_old_way(self):
        self.assertFalse(arena_takes(3 * 1024 * KB, A10["a10e"]))        # a partial hold at the campaign start: hold_size takes it back and holds again, load_assets falls back

    def test_worst_waste_per_a10_gameplay_level(self):
        waste = {k: 3987880 - A10[k] for k in ("a10a", "a10b", "a10c", "a10d", "a10e", "a10f", "a10g")}
        self.assertEqual(max(waste, key=waste.get), "a10d")
        self.assertLess(waste["a10d"], ARENA_WASTE_MAX)                   # a10d: 1.42 MB reserved beyond its own BSP
        self.assertLess(sum(1 for w in waste.values() if w > 1024 * KB), 4)

    def test_x10_swap_switch_keeps_both_paths(self):
        """#436: X10_SWAP_SEPARATE picks the old per-swap loading screen and arena rule for the a10 x10 movie (0 = the F-X10-OPENING-HOLDS chain); both paths stay compiled."""
        self.assertIn("#define X10_SWAP_SEPARATE 0", LEVEL)   # the chain again (her 2026-11-18 order); 1 = loading screen only, 3 = also the arena give-back; both stay compiled
        self.assertIn("#define BSP_ARENA_WASTE_OLD (1536u * 1024u)", LEVEL)
        self.assertIn("x10_swap=(uint8_t)(map_current()==MAP_A10 && scene==0 ? X10_SWAP_SEPARATE & 3 : 0);", LEVEL)   # x10 only: scene 0 of a10
        self.assertIn("if(!(x10_swap&1u)) loading_set_hold_fill(1,frame->fade_argb);", LEVEL)   # the chain keeps its held colour when the bit is 0
        take = LEVEL[LEVEL.index("static void *campaign_bsp_arena_take(size_t n) {"):]
        take = take[:take.index("\n}\n")]
        self.assertIn("(x10_swap & 2u) && campaign_bsp_placeholder_size >= n && campaign_bsp_placeholder_size - n > BSP_ARENA_WASTE_OLD", take)
        self.assertIn("campaign_bsp_placeholder_free();", take[take.index("BSP_ARENA_WASTE_OLD"):])   # old rule: the arena goes back
        self.assertIn("BSP_ARENA_MAP(map_current()) && campaign_bsp_placeholder_size >= n && campaign_bsp_placeholder_size - n <= BSP_ARENA_WASTE(map_current())", take)   # the chain's rule is still there
        scene = LEVEL[LEVEL.index("static int play_campaign_scene(unsigned scene,const video_t *video) {"):]
        scene = scene[:scene.index("\n}\n")]
        self.assertNotIn("loading_set_crumb", scene)
        self.assertNotIn("loading_show_now", scene)
        shown = scene.index('loading_show("Drawing first scene frame",bsp_name)')
        ended = scene.index("loading_set_hold_fill(0,0);\n            uint64_t resumed")
        self.assertLess(shown, ended)   # still under the fill
        self.assertEqual(scene.count("Drawing first scene frame"), 1)
        for step in ("1 unload old set", "2 hold next BSP", "3 load set", "7 swap done, models next"):
            self.assertIn('SWAP_CRUMB("' + step + '",bsp_name)', scene)   # the serial row and crash-page crumb stay

    def test_wiring(self):
        self.assertIn("#define BSP_ARENA 1", LEVEL)
        self.assertIn("#define BSP_ARENA_MAPS ((1u << MAP_A10) | (1u << MAP_C20) | (1u << MAP_D40))", LEVEL)   # a10, c20 (F-C20-LOAD) and d40 (F-D40C-LOAD): a50's RAM (F68, the arms) is not touched
        self.assertIn("#define BSP_ARENA_WASTE_MAX (3500u * 1024u)", LEVEL)
        load = LEVEL[LEVEL.index("    void *arena = campaign_bsp_arena_take((size_t)n);"):]
        load = load[:load.index("if (!bsp && campaign_body_placeholder_held())")]
        self.assertIn("bsp = arena; bsp_in_arena = 1;", load)
        self.assertIn("same_path = !strcmp(arena_bsp_path, path), same_sum = same_path && !(x10_swap & 2u) && arena_sum(bsp, (size_t)n) == arena_bsp_sum", load)   # same BSP, block unchanged: not read again (the x10 old path reads again, #436)
        self.assertLess(load.index("campaign_bsp_arena_take"), load.index("bsp = campaign_bsp_hold_take((size_t)n);"))   # the plain hold only when no arena
        unload = LEVEL[LEVEL.index("static void unload_bsp(void) {"):]
        unload = unload[:unload.index("\n}\n")]
        self.assertIn("if (!bsp_in_arena) free(bsp);", unload)             # the arena survives the unload
        self.assertIn("bsp_in_arena = 0;", unload)
        take = LEVEL[LEVEL.index("static void *campaign_bsp_arena_take(size_t n) {"):]
        take = take[:take.index("\n}\n")]
        self.assertIn("campaign_bsp_placeholder_size >= n && campaign_bsp_placeholder_size - n <= BSP_ARENA_WASTE(map_current())", take)
        self.assertIn("return NULL;   /* the plain hold stays for campaign_bsp_hold_take */", take)   # a BSP that may not use the arena: campaign_bsp_hold_take decides
        named = LEVEL[LEVEL.index("static void campaign_bsp_hold_named(const char *bsp_name) {"):]
        named = named[:named.index("\n}\n")]
        self.assertIn("if (BSP_ARENA_MAP(map_current())) { campaign_bsp_hold_early(map_current()); return; }", named)   # an arena map holds its biggest BSP every time
        self.assertIn("static void campaign_bsp_level_end(void) {\n    if (!BSP_ARENA_MAP(map_current())) campaign_bsp_placeholder_free();\n}", LEVEL)

    def test_the_arena_goes_back_at_the_maps_end_and_the_map_change(self):
        done = LEVEL[LEVEL.index("done:\n    theatre_scene=-1;\n    free(loaded);"):]
        done = done[:done.index("campaign_body_placeholder_free();")]
        self.assertIn("campaign_bsp_placeholder_free();", done)             # every exit of the campaign
        change = LEVEL[LEVEL.index("campaign_bsp_placeholder_free();   /* BSP ARENA: the next map's BSPs"):]
        self.assertLess(change.index("campaign_bsp_placeholder_free();"), change.index("level_set_map(map_current()+1u)"))

    def test_the_bsp_takes_the_held_block(self):
        """#125 (her b7, a50_exterior -> a50_muster: LOAD SHORT 1,016 B under a 3,580,920 B hold): freeing an exact hold for memalign(32, n) asks n + 32 + MINSIZE
        (KOS koslib malloc.c:4965), so the BSP takes the held block itself, shrunk with realloc (never moves when it shrinks: malloc.c:4736, split at :4829)."""
        take = LEVEL[LEVEL.index("static void *campaign_bsp_hold_take(size_t n) {"):]
        take = take[:take.index("\n}\n")]
        self.assertIn("if (!held || campaign_bsp_placeholder_size < n) { campaign_bsp_placeholder_free(); return NULL; }", take)   # a too small hold goes back, as before
        self.assertLess(take.index("campaign_bsp_placeholder = NULL;"), take.index("campaign_bsp_placeholder_free();   /* the hold's size"))   # handed over, then reset: nothing freed
        self.assertIn("void *p = realloc(held, n);\n    if (p == held) return p;", take)
        self.assertIn("free(p ? p : held);", take)   # a moved block (never on a shrink) would lose the 32 B alignment: the plain memalign
        load = LEVEL[LEVEL.index("    void *arena = campaign_bsp_arena_take((size_t)n);"):]
        self.assertIn("        bsp = campaign_bsp_hold_take((size_t)n);", load)
        self.assertIn("if (!bsp) bsp = memalign(32, (size_t)n);", load)

    def test_the_size_is_recorded_at_every_hold(self):
        self.assertEqual(LEVEL.count("campaign_bsp_placeholder_size = "), 5)   # the reserve, the exact hold, the page-rounded hold, the free and the d40 shrink (#393): all keep it in step


D40 = {"d40a": 2132624, "d40b": 3462872, "d40c": 3506320, "d40d": 2634776, "d40e": 3281680, "d40f": 2781248, "d40g": 1391360, "d40h": 3062088, "d40_terrain": 673840, "d40_space": 160}


def d40_waste_max():
    return int(re.search(r"#define BSP_ARENA_WASTE_MAX_D40 \((\d+)u \* 1024u\)", LEVEL).group(1)) * KB


class D40Arena(unittest.TestCase):
    """F-D40C-LOAD: her v0.62 b1 boot, d40b -> d40c failed ('BSP hold: 3497984 of the wanted 3506320 bytes', 11,375 KB free, the biggest hole 3,417 KB)."""

    def test_the_hole_that_failed(self):
        self.assertGreater(D40["d40c"], 3497984)                          # the hold took the biggest hole, 8,336 B short
        self.assertFalse(Heap([3417 * KB, 2985 * KB, 1616 * KB, 1024 * KB]).alloc("bsp", D40["d40c"]))
        self.assertTrue(Heap([6540 * KB]).alloc("arena", D40["d40c"]))  # the map start (her log: d40a LOADRAM largest 6,540 KB): the arena is taken there, once

    def test_the_arena_carries_every_gameplay_bsp_of_d40(self):
        cap = max(D40.values())
        self.assertEqual(cap, D40["d40c"])
        for name in ("d40a", "d40b", "d40c", "d40d", "d40e", "d40f", "d40g", "d40h", "d40_terrain"):
            self.assertTrue(cap >= D40[name] and cap - D40[name] <= d40_waste_max(), name)
        self.assertGreater(cap - D40["d40_space"], d40_waste_max())         # x70's empty set gives it back (the map's end), its scene keeps the RAM

    def test_waste_caps(self):
        self.assertIn("#define BSP_ARENA_WASTE_MAX (3500u * 1024u)", LEVEL)            # a10 unchanged
        self.assertIn("#define BSP_ARENA_WASTE_MAX_D40 (2900u * 1024u)", LEVEL)
        self.assertIn("#define BSP_ARENA_WASTE(m) ((m) == MAP_D40 ? BSP_ARENA_WASTE_MAX_D40 : BSP_ARENA_WASTE_MAX)", LEVEL)
        self.assertEqual(d40_waste_max(), 2900 * KB)

    def test_a_failed_bsp_block_retries_once_and_says_how_short(self):
        load = LEVEL[LEVEL.index("static int load_assets(const char *name) {"):]
        load = load[:load.index("    fclose(f);\n    if (bsp_kept)")]
        self.assertLess(load.index("campaign_body_placeholder_free();\n        bsp = memalign"), load.index("if (!bsp && ft_ring_yield())"))
        self.assertLess(load.index("if (!bsp && ft_ring_yield())"), load.index('printf("LOAD SHORT: %s needs %ld B; %s\\n", path, n, frag);'))
        self.assertLess(load.index("LOAD SHORT"), load.index("LOAD FAILED"))
        self.assertIn("#define ft_ring_yield() 0", LEVEL)                               # a QUIET compile has no ring: no retry, the row stays
        # #289: bodymesh.bin (kept across BSP switches) is the last step: it goes back, retries, and load_assets reloads it after the BSP
        self.assertLess(load.index("if (!bsp && ft_ring_yield())"), load.index("if (!bsp && body_meshes_data) {"))
        self.assertLess(load.index("if (!bsp && body_meshes_data) {"), load.index("LOAD SHORT"))
        step = load[load.index("if (!bsp && body_meshes_data) {"):load.index("LOAD SHORT")]
        self.assertIn("body_mesh_unload();\n        bsp = memalign(32, (size_t)n);", step)
        full = LEVEL[LEVEL.index("static int load_assets(const char *name) {"):]
        self.assertLess(full.index("if (!bsp && body_meshes_data) {"), full.index("if (!body_meshes_data && weapon_defs_loaded()) body_mesh_load_map();"))

    def test_heapnew_rows(self):
        self.assertIn('heap_new_row("skull pickup");', LEVEL)
        self.assertIn('heap_new_row("swap exit");', LEVEL)
        after = LEVEL[LEVEL.index('printf("HEAP after load: free %lu KB'):]
        self.assertLess(after.index("heap_new_mark();"), 400)
        self.assertIn("#define HEAP_NEW_LINES 16u", LEVEL)
        self.assertIn("#define heap_new_row(where) ((void)0)", LEVEL)                  # release: no code

    def test_map_id(self):
        maps = (ROOT / "src" / "map.c").read_text(encoding="utf-8", errors="replace")
        names = re.findall(r'^    \{ "(\w+)", "', maps, re.M)
        self.assertEqual(names.index("d40"), 9)
        self.assertIn("#define MAP_D40 9", (ROOT / "src" / "map.h").read_text(encoding="utf-8"))


C20 = {"c20_1": 2733424, "c20_2": 3298848, "c20_3": 3501528, "c20_4": 2582976}


class C20Arena(unittest.TestCase):
    """F-C20-LOAD (#8): her 11-05 b3 log, 'COULD NOT LOAD LEVEL c20_3' after long play; the Library's BSPs share one block taken at the map start."""

    def test_the_arena_carries_every_bsp_of_c20(self):
        cap = max(C20.values())
        self.assertEqual(cap, C20["c20_3"])
        for name, n in C20.items():
            self.assertTrue(cap >= n and cap - n <= 3500 * KB, name)   # BSP_ARENA_WASTE_MAX: no c20 BSP gives the arena back, a scene included
        self.assertLess(cap - C20["c20_4"], 900 * KB)                    # the worst reserve beyond the BSP in use

    def test_parity_rows(self):
        # PARITYTEST only (SERIAL_VERBOSE): the retry's full reload at its start and right before its BSP block; the release image has none
        self.assertIn('if (status == 5) { heap_frag_row("retry full reload");heap_retry_rows=1; }', LEVEL)   # the death retry (status 5)
        self.assertEqual(2, LEVEL.count('heap_frag_row("retry full reload");heap_retry_rows=1;'))   # and the resident fallback
        self.assertIn('    if (heap_retry_rows) { heap_frag_row("retry bsp block"); heap_retry_rows = 0; }', LEVEL)
        load = LEVEL[LEVEL.index("static int load_assets(const char *name) {"):]
        self.assertLess(load.index('heap_frag_row("retry bsp block")'), load.index("campaign_bsp_arena_take((size_t)n)"))
        self.assertIn('heap_census_row("load failed");', load)
        self.assertIn('if (serial_verbose) { heap_walk_row(); heap_census_row("bsp hold short"); heap_class_row("bsp hold short"); }', LEVEL)

    def test_the_sizes_are_the_built_ones(self):
        bsp = ROOT / "assets_build" / "c20" / "bsp"
        if not (bsp / "c20_3.dcb").exists():
            self.skipTest("c20 not built")
        for name, n in C20.items():
            self.assertEqual((bsp / f"{name}.dcb").stat().st_size, n, name)

    def test_map_id(self):
        maps = (ROOT / "src" / "map.c").read_text(encoding="utf-8", errors="replace")
        names = re.findall(r'^    \{ "(\w+)", "', maps, re.M)
        self.assertEqual(names.index("c20"), 6)
        self.assertIn("#define MAP_C20 6", (ROOT / "src" / "map.h").read_text(encoding="utf-8"))
        self.assertEqual(4, len(re.search(r'\{ "c20", "THE LIBRARY", 2, 0, 4, \{([^}]*)\}', maps).group(1).split(",")))   # scenes have no BSP of their own


if __name__ == "__main__":
    unittest.main()
