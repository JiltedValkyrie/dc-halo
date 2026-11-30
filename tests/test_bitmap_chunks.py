"""#315 sharding 2: convert_bitmaps' tag loop in --chunks processes gives the single loop's pak byte for byte (convert_all / add_entries)."""
import io
import json
import os
import pickle
import sys
import time
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_bitmaps as cb  # noqa: E402


class Tag:
    def __init__(self, index):
        self.index, self.path = index, f"bitmaps\\t{index}"


def fake_one(m, t, kind, preview, out):
    ents = [(t.index, bi, bytes([t.index & 255]) * (t.index * 7 % 45 + bi), 8, 8, 8, 0, 1, 2, 1) for bi in range(t.index % 3)]
    return {"tag": t.index, "name": t.path}, ents


def layout(rows_ents):
    rows, blobs = [], bytearray()
    for _, ents in rows_ents:
        cb.add_entries(rows, blobs, ents)
    return rows, bytes(blobs)


import bake_ram  # noqa: E402

REAL_RAM_MB = bake_ram.ram_mb   # before setUp's fixed 64 GB PC


class ChunkTests(unittest.TestCase):
    def setUp(self):   # a PC with 64 GB, 60 free, and a scratch slot folder: the chunk tests below do not depend on this machine's RAM
        import tempfile
        self.tmp = tempfile.TemporaryDirectory()
        for patch in (mock.patch.object(bake_ram, "SLOT_DIR", Path(self.tmp.name)), mock.patch.object(bake_ram, "ram_mb", return_value=(65536, 60000))):
            patch.start()
            self.addCleanup(patch.stop)
        self.addCleanup(self.tmp.cleanup)

    def test_the_single_loop_keeps_the_old_layout(self):
        rows, blobs = [], bytearray()
        cb.add_entries(rows, blobs, [(5, 0, b"abc", 1, 1, 1, 0, 1, 0, 1), (5, 1, b"de", 1, 1, 1, 0, 1, 0, 1)])
        self.assertEqual([r[2] for r in rows], [0, 32])   # each blob at the next 32 byte boundary, as before
        self.assertEqual(bytes(blobs), b"abc" + bytes(29) + b"de")

    def test_chunks_merge_back_in_tag_order(self):
        tags = [Tag(i) for i in range(1, 23)]
        with mock.patch.object(cb, "convert_one", fake_one):
            single = list(cb.convert_all(None, tags, "campaign", False, None, [], 1))
            children = []

            class Kid:   # a child of convert_all: run_chunk's pickle for its "--chunk K/N"
                def __init__(self, argv, **kw):
                    spec = argv[argv.index(cb.CHUNK_ARG) + 1]
                    buf = io.BytesIO()
                    cb.run_chunk(None, tags, "campaign", False, None, spec, buf)
                    self.stdout, self.returncode = io.BytesIO(buf.getvalue()), 0
                    children.append(argv)

                def wait(self):
                    return 0

                def poll(self):
                    return 0

            with mock.patch("subprocess.Popen", Kid):
                chunked = list(cb.convert_all(None, tags, "campaign", False, None, ["--map", "c40", "--chunks", "4"], 4))
        self.assertEqual(chunked, single)
        self.assertEqual(layout(chunked), layout(single))
        self.assertEqual(len(children), 4)   # this process only waits: chunk 0 is a child too
        self.assertTrue(all("--chunks" not in a and a[-2:] == [cb.CHUNK_ARG, f"{k}/4"] for k, a in enumerate(children)))

    def test_a_failed_child_stops_the_others_and_the_bake(self):
        kids = []

        class Kid:
            def __init__(self, argv, **kw):
                self.k = int(argv[-1].split("/")[0])
                self.stdout, self.returncode, self.killed = io.BytesIO(pickle.dumps([])), 3 if self.k == 0 else None, False
                kids.append(self)

            def wait(self):
                return self.returncode

            def poll(self):
                return self.returncode

            def kill(self):
                self.killed, self.returncode = True, -9

        with mock.patch.object(cb, "convert_one", fake_one), mock.patch("subprocess.Popen", Kid):
            with self.assertRaises(RuntimeError):
                list(cb.convert_all(None, [Tag(i) for i in range(6)], "campaign", False, None, [], 3))
        self.assertEqual([k.killed for k in kids], [False, True, True])   # chunk 0 failed: 1 and 2 are stopped, nothing merged

    def test_the_thread_budget_caps_every_chunk(self):
        # #314: chunks x threads each <= this process's share (1 thread a chunk at least); the children see the wider BAKE_WIDTH
        import bake_limits
        seen = []
        tags = [Tag(i) for i in range(40)]

        class Kid:
            def __init__(self, argv, env=None, **kw):
                seen.append(env)
                buf = io.BytesIO()
                cb.run_chunk(None, tags, "campaign", False, None, argv[-1], buf)
                self.stdout, self.returncode = io.BytesIO(buf.getvalue()), 0

            def wait(self):
                return 0

            def poll(self):
                return 0

        for budget, width, chunks in ((30, 1, 30), (30, 1, 8), (30, 4, 7), (6, 1, 4)):
            seen.clear()
            with mock.patch.object(cb, "convert_one", fake_one), mock.patch("subprocess.Popen", Kid), \
                 mock.patch.object(bake_limits, "budget", return_value=budget), mock.patch.dict("os.environ", {bake_limits.WIDTH_VAR: str(width)}):
                share = bake_limits.worker_threads()
                list(cb.convert_all(None, tags, "campaign", False, None, [], chunks))
            self.assertEqual(len(seen), chunks)
            for env in seen:
                for var in bake_limits.THREAD_VARS:
                    self.assertLessEqual(int(env[var]) * chunks, max(share, chunks), (budget, width, chunks))
                self.assertEqual(env[bake_limits.WIDTH_VAR], str(width * chunks))

    def test_auto_is_the_share_of_the_budget(self):
        import bake_limits
        with mock.patch.object(bake_limits, "budget", return_value=30), mock.patch.dict("os.environ", {bake_limits.WIDTH_VAR: "22"}):
            self.assertEqual(cb.chunk_count(["--chunks", "auto"]), 1)   # a fresh clone bakes 22 maps side by side: one process a map, as before
        with mock.patch.object(bake_limits, "budget", return_value=30), mock.patch.dict("os.environ", {bake_limits.WIDTH_VAR: "1"}):
            self.assertEqual(cb.chunk_count(["--chunks", "auto"]), cb.CHUNK_MAX)   # RAM: each process holds the map (c40: 8 = 5.0 GB)
        with mock.patch.object(bake_limits, "budget", return_value=30), mock.patch.dict("os.environ", {bake_limits.WIDTH_VAR: "6"}):
            self.assertEqual(cb.chunk_count(["--chunks", "auto"]), 5)

    def test_the_pak_is_written_whole(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "bitmaps.pak"
            path.write_bytes(b"old")
            real = Path.write_bytes

            def half(self, data):   # the disk fills half way through the new pak
                real(self, data[:1])
                raise OSError("disk full")

            with mock.patch("pathlib.Path.write_bytes", half), self.assertRaises(OSError):
                cb.write_whole(path, b"new pak")
            self.assertEqual(path.read_bytes(), b"old")   # the old pak, whole
            cb.write_whole(path, b"new pak")
            self.assertEqual(path.read_bytes(), b"new pak")
            self.assertFalse((Path(d) / "bitmaps.pak.part").exists())

    def test_the_per_chunk_estimate_is_the_measured_one(self):
        # c40: 8 chunks + parent 5037 MB (560 each); d40 5817 MB / 9 = 650 MB: the estimate is not below the largest measured chunk
        self.assertGreaterEqual(cb.CHUNK_RAM_MB, 650)

    def test_ram_caps_auto_and_an_explicit_count_alike(self):
        tags = [Tag(i) for i in range(40)]
        counts = []

        class Kid:
            def __init__(self, argv, **kw):
                counts.append(int(argv[-1].split("/")[1]))
                buf = io.BytesIO()
                cb.run_chunk(None, tags, "campaign", False, None, argv[-1], buf)
                self.stdout, self.returncode = io.BytesIO(buf.getvalue()), 0

            def wait(self):
                return 0

            def poll(self):
                return 0

        for free, want, expect in ((60000, 30, 30), (16384 - 6000, 8, 8), (2048 + 700 * 3 + 10, 8, 3), (2048 + 699, 8, 1), (1000, 30, 1)):
            counts.clear()
            with mock.patch.object(cb, "convert_one", fake_one), mock.patch("subprocess.Popen", Kid), mock.patch.object(bake_ram, "ram_mb", return_value=(65536, free)):
                rows = list(cb.convert_all(None, tags, "campaign", False, None, ["--chunks", str(want)], want))
            self.assertEqual(len(rows), 40)
            self.assertEqual(len(counts), expect if expect > 1 else 0, (free, want))   # 1: the single loop, no child
            self.assertEqual(list(Path(bake_ram.SLOT_DIR).glob("slot*")), [])   # every slot handed back

    def test_chunk_processes_across_maps_stay_inside_the_capacity(self):
        # 16 GB PC: capacity (16384 - 2048) // 700 = 20 processes for ALL maps; three maps each wanting 8 get 8 + 8 + 4, the next gets none (its single loop)
        a, b, c, d = (bake_ram.Slots(self.tmp.name) for _ in range(4))
        cap = bake_ram.capacity(cb.CHUNK_RAM_MB, 16384)
        self.assertEqual(cap, 20)
        self.assertEqual([x.take(8, cap) for x in (a, b, c, d)], [8, 8, 4, 0])
        a.release()
        self.assertEqual(d.take(8, cap), 8)
        for x in (b, c, d):
            x.release()
        self.assertEqual(list(Path(self.tmp.name).glob("slot*")), [])

    def slot(self, k=0):
        return Path(self.tmp.name, f"slot{k}")

    def dead_record(self, **extra):
        return json.dumps({"pid": 999999999, "pstart": None, "token": "dead" + str(len(extra)), **extra})

    def test_a_dead_owners_slot_is_taken_over(self):
        self.slot().write_text(self.dead_record())   # no such process
        s = bake_ram.Slots(self.tmp.name)
        self.assertEqual(s.take(1, 1), 1)
        self.assertEqual(json.loads(self.slot().read_text())["pid"], os.getpid())
        self.assertEqual(sorted(p.name for p in Path(self.tmp.name).iterdir()), ["slot0"])   # no temp / stale leftovers
        s.release()
        self.assertEqual(list(Path(self.tmp.name).iterdir()), [])
        mine = bake_ram.Slots(self.tmp.name)
        mine.take(1, 1)   # a live owner (this process): not taken
        self.assertEqual(bake_ram.Slots(self.tmp.name).take(1, 1), 0)
        mine.release()

    def test_race_1_an_empty_slot_file_of_a_dead_creator_is_taken_over_once_old_enough(self):
        self.slot().write_text("")   # a creator died between create and write (old versions / a crash)
        self.assertEqual(bake_ram.Slots(self.tmp.name).take(1, 1), 0)   # just made: its creator may still be writing
        old = time.time() - bake_ram.ORPHAN_SECS - 5
        os.utime(self.slot(), (old, old))
        s = bake_ram.Slots(self.tmp.name)
        self.assertEqual(s.take(1, 1), 1)   # the capacity does not leak
        s.release()

    def test_race_2_two_takers_of_one_dead_owner_never_share_the_slot(self):
        import threading
        for round_ in range(30):
            self.slot().write_text(self.dead_record())
            racers = [bake_ram.Slots(self.tmp.name) for _ in range(6)]
            got = []
            gate = threading.Barrier(len(racers))

            def go(s):
                gate.wait()
                got.append(s.take(1, 1))

            threads = [threading.Thread(target=go, args=(s,)) for s in racers]
            for th in threads:
                th.start()
            for th in threads:
                th.join()
            self.assertEqual(sum(got), 1, (round_, got))   # exactly one slot holder
            for s in racers:
                s.release()
            self.assertEqual(list(Path(self.tmp.name).iterdir()), [], round_)

    def test_race_2b_a_fresh_slot_caught_by_a_stale_takeover_is_put_back(self):
        # B read the dead record (token S), but A took the slot over and published a live one before B's rename: B must link A's slot back and leave it
        a = bake_ram.Slots(self.tmp.name)
        self.assertEqual(a.take(1, 1), 1)
        live = bake_ram.bl._parse(self.slot())
        b = bake_ram.Slots(self.tmp.name)
        stale = {"pid": 999999999, "pstart": None, "token": "stale"}
        self.assertFalse(b._take_over(self.slot(), stale))
        self.assertEqual(bake_ram.bl._parse(self.slot())["token"], live["token"])   # A's slot is still there, whole
        self.assertEqual(sorted(p.name for p in Path(self.tmp.name).iterdir()), ["slot0"])
        a.release()

    def test_race_4_a_slow_removal_between_read_and_unlink_still_gives_one_holder(self):
        import threading
        real = bake_ram._remove
        for _ in range(8):
            self.slot().write_text(self.dead_record())
            racers = [bake_ram.Slots(self.tmp.name) for _ in range(4)]
            got = []
            gate = threading.Barrier(len(racers))

            def slow(path):
                if Path(path).name == "slot0":
                    time.sleep(0.05)   # a racer stalls between its read and its unlink
                real(path)

            def go(s):
                gate.wait()
                got.append(s.take(1, 1))

            with mock.patch.object(bake_ram, "_remove", slow):
                ts = [threading.Thread(target=go, args=(s,)) for s in racers]
                [t.start() for t in ts]
                [t.join() for t in ts]
            self.assertEqual(sum(got), 1, got)
            owner = [s for s in racers if s.held][0]
            self.assertEqual(bake_ram.bl._parse(self.slot())["token"], owner.held[0][1])   # the file is the holder's, whole
            for s in racers:
                s.release()
            self.assertEqual(list(Path(self.tmp.name).iterdir()), [])

    def test_race_5_breaking_a_live_lock_puts_it_back_and_a_stale_one_goes_to_one_breaker(self):
        import threading
        b = bake_ram.Slots(self.tmp.name)
        lock = self.slot().with_name("slot0.lock")
        lock.write_text("")
        self.assertFalse(b._break(lock))   # fresh: a live holder's, put back
        self.assertTrue(lock.exists())
        self.assertIsNone(b._lock(self.slot(), wait=0.1))   # and still held
        old = time.time() - bake_ram.LOCK_SECS - 1
        os.utime(lock, (old, old))
        won = []
        gate = threading.Barrier(6)

        def go():
            gate.wait()
            won.append(bake_ram.Slots._break(lock))

        ts = [threading.Thread(target=go) for _ in range(6)]
        [t.start() for t in ts]
        [t.join() for t in ts]
        self.assertEqual(sum(won), 1, won)
        self.assertEqual(list(Path(self.tmp.name).iterdir()), [])   # no lock, no .broken copy

    def test_race_3_a_reused_pid_does_not_keep_a_dead_slot_alive(self):
        # a live pid (this process) whose recorded start time is not the live process's: the bake that wrote it is gone
        now = time.time() - 100
        self.slot().write_text(json.dumps({"pid": os.getpid(), "pstart": now - 3600, "token": "old"}))
        with mock.patch.object(bake_ram.bl, "pid_start", return_value=now):
            s = bake_ram.Slots(self.tmp.name)
            self.assertEqual(s.take(1, 1), 1)
            s.release()
            self.slot().write_text(json.dumps({"pid": os.getpid(), "pstart": now, "token": "same"}))   # the same process: live, kept
            self.assertEqual(bake_ram.Slots(self.tmp.name).take(1, 1), 0)

    def test_a_crash_is_not_out_of_memory(self):
        self.assertNotIn(0xC0000005, cb.OOM_EXITS)   # an access violation: retried at half the count it would hide a bug
        self.assertIn(0xC0000017, cb.OOM_EXITS)

    def test_unreadable_ram_falls_back_to_the_named_small_pc(self):
        with mock.patch("os.name", "posix"):
            self.assertEqual(REAL_RAM_MB(), (bake_ram.FALLBACK_TOTAL_MB, bake_ram.FALLBACK_FREE_MB))
        self.assertEqual(bake_ram.afford(cb.CHUNK_RAM_MB, bake_ram.FALLBACK_FREE_MB), 1)   # a PC we cannot read gets one process, no children

    def test_out_of_memory_reruns_the_map_at_half_the_count_down_to_the_single_loop(self):
        tags = [Tag(i) for i in range(40)]
        runs = []

        class Kid:   # chunk counts above 4 die of MemoryError; 8 -> 4 works
            def __init__(self, argv, stderr=None, **kw):
                n = int(argv[-1].split("/")[1])
                runs.append(n)
                self.ok = n <= 4
                if not self.ok:
                    stderr.write(b"Traceback ...\nMemoryError\n")
                buf = io.BytesIO()
                if self.ok:
                    cb.run_chunk(None, tags, "campaign", False, None, argv[-1], buf)
                self.stdout, self.returncode = io.BytesIO(buf.getvalue()), 0 if self.ok else 1

            def wait(self):
                return self.returncode

            def poll(self):
                return self.returncode

            def kill(self):
                pass

        with mock.patch.object(cb, "convert_one", fake_one), mock.patch("subprocess.Popen", Kid):
            rows = list(cb.convert_all(None, tags, "campaign", False, None, ["--chunks", "16"], 16))
        self.assertEqual([r[0]["tag"] for r in rows], list(range(40)))
        self.assertEqual(sorted(set(runs)), [4, 8, 16])
        self.assertEqual(list(Path(self.tmp.name).glob("slot*")), [])
        # a kill exit code (no stderr text) is the same
        runs.clear()

        class Killed(Kid):
            def __init__(self, argv, stderr=None, **kw):
                n = int(argv[-1].split("/")[1])
                runs.append(n)
                self.stdout, self.returncode = io.BytesIO(b""), 3221225495 if n > 1 else 0

        with mock.patch.object(cb, "convert_one", fake_one), mock.patch("subprocess.Popen", Killed):
            rows = list(cb.convert_all(None, tags, "campaign", False, None, ["--chunks", "4"], 4))   # 4 -> 2 -> single loop in this process
        self.assertEqual(len(rows), 40)
        self.assertEqual(sorted(set(runs)), [2, 4])

    def test_this_pc_reads_its_ram(self):
        total, free = REAL_RAM_MB()   # Windows: GlobalMemoryStatusEx; elsewhere the named fallback (also a valid pair)
        self.assertGreater(total, 0)
        self.assertGreaterEqual(total, free)

    def test_chunk_count(self):
        self.assertEqual(cb.chunk_count(["--map", "a10"]), 1)
        self.assertEqual(cb.chunk_count(["--chunks", "3"]), 3)
        with mock.patch("bake_limits.worker_threads", return_value=5):
            self.assertEqual(cb.chunk_count(["--chunks", "auto"]), 5)


if __name__ == "__main__":
    unittest.main()
