"""tools/build_lock.py: the one build lock the launcher's full build and the map editor's Bake cards share (#316 / #317). A live holder is named, a dead one is taken over,
only the holder removes it. Plus the wiring pins: the launcher (controller start_build, cmd_build) and the editor's BakeRunner take and give it."""
import importlib.util
import json
import os
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("build_lock", ROOT / "tools" / "build_lock.py")
bl = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bl)


def read(p):
    return (ROOT / p).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class Lock(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()

    def test_acquire_release_and_the_file(self):
        ok, who = bl.acquire("the launcher BUILD page", self.root)
        self.assertEqual((ok, who), (True, ""))
        data = json.loads(bl.lock_path(self.root).read_text(encoding="utf-8"))
        self.assertEqual((data["pid"], data["owner"]), (os.getpid(), "the launcher BUILD page"))
        self.assertTrue(bl.release(self.root))
        self.assertFalse(bl.lock_path(self.root).exists())
        self.assertFalse(bl.release(self.root))   # nothing to give back

    def test_this_process_cannot_take_it_twice(self):
        self.assertTrue(bl.acquire("a", self.root)[0])
        ok, who = bl.acquire("b", self.root)
        self.assertFalse(ok)
        self.assertIn("a (pid", who)

    def test_a_live_other_holder_is_named_and_refuses(self):
        child = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(60)"], creationflags=0x08000000 if os.name == "nt" else 0)
        try:
            bl.lock_path(self.root).parent.mkdir(parents=True)
            bl.lock_path(self.root).write_text(json.dumps({"pid": child.pid, "owner": "the map editor's bake", "started": int(time.time()), "token": "t"}), encoding="utf-8")
            ok, who = bl.acquire("the launcher BUILD page", self.root)
            self.assertFalse(ok)
            self.assertIn("the map editor's bake (pid %d, since " % child.pid, who)
            self.assertEqual(bl.holder(self.root), who)
            self.assertFalse(bl.release(self.root))   # not ours: left alone
            self.assertTrue(bl.lock_path(self.root).exists())
        finally:
            child.kill()
            child.wait()

    def test_a_dead_holder_is_taken_over(self):
        child = subprocess.Popen([sys.executable, "-c", "pass"], creationflags=0x08000000 if os.name == "nt" else 0)
        child.wait()
        bl.lock_path(self.root).parent.mkdir(parents=True)
        bl.lock_path(self.root).write_text(json.dumps({"pid": child.pid, "owner": "a crashed build", "started": 1, "token": "t"}), encoding="utf-8")
        self.assertIsNone(bl.holder(self.root))
        self.assertEqual(bl.acquire("the launcher BUILD page", self.root), (True, ""))
        self.assertEqual(json.loads(bl.lock_path(self.root).read_text(encoding="utf-8"))["pid"], os.getpid())

    def test_an_unreadable_lock_is_taken_over(self):
        bl.lock_path(self.root).parent.mkdir(parents=True)
        bl.lock_path(self.root).write_text("not json", encoding="utf-8")
        self.assertEqual(bl.acquire("x", self.root), (True, ""))


def run_children(root, scenario, count, tmp, release_after=None):
    """`count` child processes started together (they wait for a go file); their result lines."""
    go, results, inside = str(tmp / "go"), tmp / "results.txt", str(tmp / "inside")
    procs = [subprocess.Popen([sys.executable, str(ROOT / "tests" / "lock_race_child.py"), str(ROOT / "tools" / "build_lock.py"), str(root), scenario, go, str(results), inside],
                              creationflags=0x08000000 if os.name == "nt" else 0) for _ in range(count)]
    time.sleep(0.8)   # all of them are in their wait loop
    Path(go).write_text("go", encoding="utf-8")
    if release_after:
        deadline = time.time() + 20
        while time.time() < deadline and len(lines_of(results)) < count:
            time.sleep(0.05)
        time.sleep(release_after)
        Path(go + ".done").write_text("x", encoding="utf-8")
    for p in procs:
        p.wait(timeout=60)
    return lines_of(results)


def lines_of(results):
    """The result lines of every child (one file each: concurrent appends to one file can lose a line)."""
    return [line for p in sorted(results.parent.glob(results.name + ".*")) for line in p.read_text().splitlines()]


class Races(unittest.TestCase):
    """The two real races Parity found (2026-11-12), driven with real processes."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name) / "repo"
        self.root.mkdir()
        self.scratch = Path(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()

    def test_nobody_ever_sees_a_half_written_lock_so_two_never_hold_it(self):
        # the old code made the file empty, then wrote it: a second process read "empty", called it unreadable, deleted the LIVE lock and took its own
        lines = run_children(self.root, "mutex", 6, self.scratch)
        self.assertEqual(len(lines), 6, lines)
        self.assertEqual(sorted(set(lines)), ["bad 0"], lines)   # no child ever found another child inside the lock

    def test_two_processes_taking_over_one_stale_lock_make_one_holder(self):
        dead = subprocess.Popen([sys.executable, "-c", "pass"], creationflags=0x08000000 if os.name == "nt" else 0)
        dead.wait()
        bl.lock_path(self.root).parent.mkdir(parents=True)
        bl.lock_path(self.root).write_text(json.dumps({"pid": dead.pid, "owner": "a crashed build", "started": 1, "token": "stale"}), encoding="utf-8")
        lines = run_children(self.root, "takeover", 8, self.scratch, release_after=0.3)
        self.assertEqual(sorted(lines).count("ok"), 1, lines)   # exactly one winner, the other seven refused while it held the lock
        self.assertEqual(sorted(lines).count("no"), 7, lines)
        self.assertFalse(bl.lock_path(self.root).exists())      # and the winner gave it back
        self.assertEqual([p.name for p in bl.lock_path(self.root).parent.iterdir()], [])   # no temp or .stale file left behind

    def test_a_reader_never_sees_the_lock_empty_or_half_written(self):
        # the old acquire made the file with O_EXCL and wrote the JSON after: a tight reader saw an EMPTY lock thousands of times in 4000 rounds (measured), which the old code read as
        # "unreadable" and deleted. Now the content is complete the moment the name exists.
        (self.root / "build").mkdir(parents=True)
        code = ("import importlib.util, sys\nfrom pathlib import Path\nspec = importlib.util.spec_from_file_location('b', sys.argv[1])\nm = importlib.util.module_from_spec(spec)\nspec.loader.exec_module(m)\n"
                "for _ in range(1500):\n    ok, _who = m.acquire('c', Path(sys.argv[2]))\n    if ok:\n        m.release(Path(sys.argv[2]))\n")
        child = subprocess.Popen([sys.executable, "-c", code, str(ROOT / "tools" / "build_lock.py"), str(self.root)], creationflags=0x08000000 if os.name == "nt" else 0)
        seen = empty = 0
        lock = bl.lock_path(self.root)
        while child.poll() is None:
            try:
                text = lock.read_text(encoding="utf-8")
            except OSError:
                continue
            seen += 1
            try:
                json.loads(text)
            except ValueError:   # empty or cut short
                empty += 1
        self.assertGreater(seen, 0)
        self.assertEqual(empty, 0)

    def test_a_slower_racer_does_not_delete_the_fresh_lock_of_the_faster_one(self):
        # the interleaving of Parity's (b): A and B both decided the same stale lock is stale; A took it over and holds a FRESH lock; B's takeover then reaches the file. The old
        # unlink removed A's fresh lock and B took its own: two holders. Now B's rename finds a token that is not the stale one, puts A's lock back and refuses.
        import threading
        dead = subprocess.Popen([sys.executable, "-c", "pass"], creationflags=0x08000000 if os.name == "nt" else 0)
        dead.wait()
        (self.root / "build").mkdir(parents=True)
        bl.lock_path(self.root).write_text(json.dumps({"pid": dead.pid, "owner": "a crashed build", "started": 1, "token": "stale"}), encoding="utf-8")
        a_done, b_at_rename, results = threading.Event(), threading.Event(), {}
        real_replace = os.replace

        def replace(src, dst, *a, **k):
            if threading.get_ident() != a_thread[0] and not b_at_rename.is_set():
                b_at_rename.set()
                self.assertTrue(a_done.wait(10))   # B reaches its takeover only after A holds the lock
            return real_replace(src, dst, *a, **k)

        a_thread = [None]

        def racer(name, wait_for=None):
            if name == "A":
                a_thread[0] = threading.get_ident()
            if wait_for:
                wait_for.wait(10)
            results[name] = bl.acquire(name, self.root)
            if name == "A":
                a_done.set()

        with mock.patch.object(bl.os, "replace", replace):
            b = threading.Thread(target=racer, args=("B",))
            b.start()
            self.assertTrue(b_at_rename.wait(10))   # B has read the stale lock and stands in front of the rename
            racer("A")                                # A takes the stale lock over completely
            b.join(15)
        self.assertEqual(results["A"], (True, ""))
        self.assertFalse(results["B"][0])             # B refused: it did not take A's lock
        held = bl._parse(bl.lock_path(self.root))
        self.assertIsNotNone(held)
        self.assertEqual(held["owner"], "A")          # A's fresh lock is still there, whole
        self.assertEqual([p.name for p in bl.lock_path(self.root).parent.iterdir()], ["build.lock"])


class Reuse(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.addCleanup(self.tmp.cleanup)

    @unittest.skipUnless(os.name == "nt", "process start times are read on Windows")
    def test_a_reused_pid_does_not_keep_a_dead_builds_lock(self):
        child = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(60)"], creationflags=0x08000000)
        try:
            real = bl.pid_start(child.pid)
            self.assertIsNotNone(real)
            bl.lock_path(self.root).parent.mkdir(parents=True)
            old = {"pid": child.pid, "owner": "a build long gone", "started": 1, "token": "t", "pstart": real - 3600}   # the build that wrote it started an hour before this process
            bl.lock_path(self.root).write_text(json.dumps(old), encoding="utf-8")
            self.assertFalse(bl.is_live(old))
            self.assertIsNone(bl.holder(self.root))
            self.assertEqual(bl.acquire("the launcher BUILD page", self.root), (True, ""))
            bl.release(self.root)
            self.assertTrue(bl.is_live(dict(old, pstart=real)))   # the same pid with the right start time is a live holder
        finally:
            child.kill()
            child.wait()

    def test_the_refusal_names_the_file_to_delete(self):
        child = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(60)"], creationflags=0x08000000 if os.name == "nt" else 0)
        try:
            bl.lock_path(self.root).parent.mkdir(parents=True)
            bl.lock_path(self.root).write_text(json.dumps({"pid": child.pid, "owner": "x", "started": int(time.time()), "token": "t", "pstart": bl.pid_start(child.pid)}), encoding="utf-8")
            ok, who = bl.acquire("y", self.root)
            self.assertFalse(ok)
            self.assertIn("delete " + str(bl.lock_path(self.root)), who)
        finally:
            child.kill()
            child.wait()


class Token(unittest.TestCase):
    """Parity's residual (2026-11-12): A renames B's fresh lock away, a third racer C publishes, A's restore fails, and B (already told True) would build beside C. "One holder" is
    detected, not prevented (bounded to one step): every step boundary and the release check that build/build.lock still carries OUR token."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.addCleanup(self.tmp.cleanup)

    def steal(self, owner="C"):
        """Another racer's lock under our name, the way a lost takeover leaves it."""
        bl.lock_path(self.root).write_text(json.dumps({"pid": os.getpid() + 4, "owner": owner, "started": int(time.time()), "token": "another", "pstart": None}), encoding="utf-8")

    def test_the_holder_is_not_lost_while_the_token_matches(self):
        self.assertIsNone(bl.lost(self.root))              # nothing taken yet: nothing to lose
        self.assertTrue(bl.acquire("B", self.root)[0])
        self.assertIsNone(bl.lost(self.root))
        self.assertTrue(bl.release(self.root))
        self.assertIsNone(bl.lost(self.root))

    def test_a_lock_that_carries_another_token_stops_the_build_and_names_it(self):
        self.assertTrue(bl.acquire("B", self.root)[0])
        bl.lock_path(self.root).unlink()                   # A renamed B's lock away ...
        self.steal("C")                                    # ... and C published its own
        text = bl.lost(self.root)
        self.assertIn("no longer carries this build's token", text)
        self.assertIn("C (pid", text)                      # who holds it now
        self.assertFalse(bl.release(self.root))            # B does not remove C's lock
        self.assertEqual(bl._parse(bl.lock_path(self.root))["owner"], "C")
        self.assertIsNone(bl.lost(self.root))              # the token is dropped with the release: nothing more to report

    def test_release_never_deletes_the_lock_a_takeover_just_made(self):
        # the old release read the token and then unlinked: a takeover landing between those two lines deleted the NEW holder's lock. Now the file is renamed first and its token read
        # back: C's lock, caught by our rename, is linked back whole and release reports False.
        self.assertTrue(bl.acquire("B", self.root)[0])
        real_replace = os.replace

        def takeover_then_replace(src, dst, *a, **k):
            bl.lock_path(self.root).write_text(json.dumps({"pid": os.getpid() + 4, "owner": "C", "started": int(time.time()), "token": "another", "pstart": None}), encoding="utf-8")
            return real_replace(src, dst, *a, **k)

        with mock.patch.object(bl.os, "replace", takeover_then_replace):
            self.assertFalse(bl.release(self.root))
        held = bl._parse(bl.lock_path(self.root))
        self.assertIsNotNone(held)
        self.assertEqual(held["owner"], "C")                                                    # C's lock is still there, whole
        self.assertEqual([p.name for p in bl.lock_path(self.root).parent.iterdir()], ["build.lock"])   # and no .release file is left

    def test_release_of_our_own_lock_leaves_nothing_behind(self):
        self.assertTrue(bl.acquire("B", self.root)[0])
        self.assertTrue(bl.release(self.root))
        self.assertEqual([p.name for p in bl.lock_path(self.root).parent.iterdir()], [])
        self.assertFalse(bl.release(self.root))   # nothing held any more

    def test_a_vanished_lock_file_is_lost_too(self):
        self.assertTrue(bl.acquire("B", self.root)[0])
        bl.lock_path(self.root).unlink()
        self.assertIn("there is no lock file now", bl.lost(self.root))

    def test_the_launchers_step_loop_stops_before_a_step_when_the_lock_is_lost(self):
        spec2 = importlib.util.spec_from_file_location("launcher_for_lock_test", ROOT / "launcher" / "launcher.py")
        launcher = importlib.util.module_from_spec(spec2)
        sys.modules[spec2.name] = launcher
        spec2.loader.exec_module(launcher)
        ran, said = [], []
        popen = lambda *a, **k: ran.append(a) or None
        code = launcher.run_streaming([("bake", ["x"]), ("disc", ["y"])], {}, said.append, popen=popen, guard=lambda: "build/build.lock no longer carries this build's token")
        self.assertEqual(code, 1)
        self.assertEqual(ran, [])                           # no step started
        self.assertIn("Build stopped: build/build.lock no longer carries", "".join(said))
        # the guard is asked after the last step too: a build that lost the lock does not say "finished"
        said.clear()
        answers = iter([None, "lost now"])
        launcher_step = launcher._run_step
        launcher._run_step = lambda *a, **k: 0
        try:
            code = launcher.run_streaming([("only", ["x"])], {}, said.append, guard=lambda: next(answers))
        finally:
            launcher._run_step = launcher_step
        self.assertEqual(code, 1)
        self.assertNotIn("Build finished", "".join(said))


class Wiring(unittest.TestCase):
    def test_the_launcher_and_the_editor_use_the_same_lock(self):
        launcher, controller, bake = read("launcher/launcher.py"), read("launcher/controller.py"), read("tools/mapeditor/bake.py")
        self.assertIn('ROOT / "tools" / "build_lock.py"', launcher)
        self.assertIn("def acquire_build_lock(owner):", launcher)
        self.assertIn("def release_build_lock():", launcher)
        self.assertIn('acquire_build_lock("launcher build")', launcher)      # the terminal build
        self.assertIn("finally:\n        release_build_lock()", launcher)
        self.assertIn('L.acquire_build_lock("the launcher BUILD page")', controller)
        self.assertIn('guard=getattr(L, "build_lock_problem", None)', controller)   # every step boundary of the BUILD page asks whether the lock is still ours
        self.assertIn("L.release_build_lock()", controller)
        self.assertLess(controller.index("L.acquire_build_lock("), controller.index("self.building = True"))
        self.assertIn('acquire("the map editor\'s bake", ROOT)', bake)
        self.assertIn("_build_lock_module().release(ROOT)", bake)
        self.assertLess(bake.index("def _finish"), bake.index("_build_lock_module().release(ROOT)"))   # released where a bake ends, ok or not


if __name__ == "__main__":
    unittest.main()
