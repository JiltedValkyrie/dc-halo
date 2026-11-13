"""A child process of tests/test_build_lock.py: waits for the go file, then runs one scenario against the lock in ROOT and appends its result to the results file."""
import importlib.util
import os
import sys
import time
from pathlib import Path

lock_py, root, scenario, go, results, inside = sys.argv[1:7]
spec = importlib.util.spec_from_file_location("build_lock", lock_py)
bl = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bl)
while not Path(go).exists():
    time.sleep(0.005)
root = Path(root)
if scenario == "mutex":   # many rounds: take the lock, check nobody else is inside, leave
    bad = 0
    for _ in range(40):
        ok, _who = bl.acquire("child %d" % os.getpid(), root)
        if not ok:
            time.sleep(0.002)
            continue
        try:
            fd = os.open(inside, os.O_CREAT | os.O_EXCL | os.O_WRONLY)   # fails when another holder is inside at the same time
            os.close(fd)
            time.sleep(0.003)
            os.unlink(inside)
        except FileExistsError:
            bad += 1
        bl.release(root)
    with open(results + ".%d" % os.getpid(), "w") as f:
        f.write("bad %d\n" % bad)
else:   # "takeover": one try at a stale lock; the winner holds it until the parent says done
    ok, who = bl.acquire("child %d" % os.getpid(), root)
    with open(results + ".%d" % os.getpid(), "w") as f:
        f.write("ok\n" if ok else "no\n")
    if ok:
        while not Path(go + ".done").exists():
            time.sleep(0.01)
        bl.release(root)
