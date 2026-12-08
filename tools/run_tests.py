#!/usr/bin/env python3
"""The test suite in 4 shards at below-normal priority (AGENTS.md: 4 shards, so the machine stays usable; never one by one: 48 min serial).

    python tools/run_tests.py                 run every tests/test_*.py module: 4 shards at once, then the serial list, one summary
    python tools/run_tests.py --plan          print which module goes to which shard and stop
    python tools/run_tests.py --modules a b   only these test modules (still sharded)
    python tools/run_tests.py --out DIR       where the logs go (default build/test-logs, git-ignored)

Every worker is hidden (no console window, no error popup) and writes its own log: DIR/shard<i>.log, DIR/serial_<module>.log. Each shard gets its own TEMP folder under DIR, so
two shards never fight over a temp name or a locked DLL. tools/test_serial.txt lists the modules that must run alone (they fail only when the shards run together: F-SUITE-LOAD-ARTIFACT);
a shard that reports a MemoryError (or another out-of-memory sign, LOAD_SIGNS: also a host C exe whose input read / malloc came back NULL, crashed or timed out, F-SUITE-CEXE-RERUN) in a module has that module rerun alone, and the summary says so. Exit 0 only when nothing failed. No path is written here: the repo root is this file's
parent, the logs sit under --out.

The tree needs what the tests need: config/config.local, third_party/SH4DER-PVR (with its submodules), a git repository (test_no_local_paths reads git ls-files), the numpy Python, and KOS_BASE / HALO2_XISO
in the environment when those tests should run (unset they default to missing paths and skip)."""
import argparse
import os
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TESTS = ROOT / "tests"
SERIAL_LIST = ROOT / "tools" / "test_serial.txt"
SHARDS = 4   # her 2026-12-08: no more runs that fill every core
BELOW_NORMAL = 0x00004000 if os.name == "nt" else 0   # BELOW_NORMAL_PRIORITY_CLASS: the workers and every compiler they start yield to her programs
CREATE_NO_WINDOW = 0x08000000 if os.name == "nt" else 0   # hidden workers: no console window (tests/test_quiet_proc_322.py reads the name)


def discover(only=None):
    """Every tests/test_*.py module name (no .py), sorted; `only` narrows it (names with or without the .py)."""
    names = sorted(p.stem for p in TESTS.glob("test_*.py"))
    if only:
        wanted = {n[:-3] if n.endswith(".py") else n for n in only}
        missing = sorted(wanted - set(names))
        if missing:
            raise SystemExit("no such test module: " + ", ".join(missing))
        names = [n for n in names if n in wanted]
    return names


def serial_modules(path=SERIAL_LIST):
    """tools/test_serial.txt: one module a line, '#' starts a comment (the reason goes there)."""
    if not path.exists():
        return []
    out = []
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.split("#", 1)[0].strip()
        if line:
            out.append(line[:-3] if line.endswith(".py") else line)
    return out


def plan(modules, serial, shards=SHARDS, weight=None):
    """([module list per shard], [serial modules present]): the sharded modules by file size, biggest first onto the lightest shard (LPT), so the shards end about together and the
    split is the same on every run. A module in `serial` is left out of the shards."""
    weight = weight or (lambda m: (TESTS / (m + ".py")).stat().st_size)
    alone = [m for m in modules if m in serial]
    rest = sorted((m for m in modules if m not in serial), key=lambda m: (-weight(m), m))
    out, load = [[] for _ in range(shards)], [0] * shards
    for m in rest:
        i = min(range(shards), key=lambda k: (load[k], k))
        out[i].append(m)
        load[i] += weight(m)
    return [sorted(s) for s in out], alone


def worker_env(tmp):
    env = dict(os.environ)
    tmp.mkdir(parents=True, exist_ok=True)
    env["TEMP"] = env["TMP"] = str(tmp)
    env["QT_QPA_PLATFORM"] = "offscreen"
    env["PYTHONPATH"] = os.pathsep.join([str(ROOT), str(TESTS)])   # os.pathsep: Windows Python ignores ':'
    gcc = Path(env.get("MSYS2_ROOT", "C:/msys64")) / "mingw64" / "bin"
    if os.name == "nt" and gcc.is_dir():   # MinGW gcc first; msys usr/bin is NOT put before Git (its git prints /d/... paths)
        env["PATH"] = str(gcc) + os.pathsep + env.get("PATH", "")
    return env


def start(modules, log, tmp):
    """One hidden unittest worker over `modules`; stdout and stderr go to `log`."""
    handle = open(log, "wb")
    argv = [sys.executable, "-B", "-m", "unittest", *["tests." + m for m in modules]]
    proc = subprocess.Popen(argv, cwd=ROOT, env=worker_env(tmp), stdout=handle, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, creationflags=CREATE_NO_WINDOW | BELOW_NORMAL)
    return proc, handle


def finish(proc, handle):
    code = proc.wait()
    handle.close()
    return code


FAIL_LINE = re.compile(r"^(FAIL|ERROR): (\S+) \(([\w.]+)\)", re.M)


RAN_LINE = re.compile(r"^Ran (\d+) tests? in ", re.M)
SKIP_LINE = re.compile(r"^(?:OK|FAILED) \(.*?skipped=(\d+)", re.M)


def counts(log_text):
    """(tests run, tests skipped) from a unittest log: a skip is not a pass, so the summary says how many there were (a corpus test without its baked data skips)."""
    return sum(int(n) for n in RAN_LINE.findall(log_text)), sum(int(n) for n in SKIP_LINE.findall(log_text))


def failures(log_text):
    """[(kind, test, 'tests.module.Class.method')] from a unittest log."""
    return [(k, t, q) for k, t, q in FAIL_LINE.findall(log_text)]


# What a failing block says when the machine, not the code, ran short (several shards at once): Python's MemoryError, the Windows allocator, and a host gcc killed for memory.
# F-SUITE-CEXE-RERUN (Lead 2026-12-02, b29 suite: test_door_collision "FAIL: pak read", its slurp NULL on the 3.5 MB models.pak, alone OK in 4.9 s): a host C exe prints its
# own read / malloc failure, crashes on a NULL (Windows 0xC0000005 = 3221225477) or hits its subprocess timeout. A real bug fails alone too, so the rerun only costs time.
LOAD_SIGNS = ("MemoryError", "VirtualAlloc failed", "VirtualProtect failed", "out of memory allocating", "internal compiler error",
              "TimeoutExpired", "FAIL: pak read", "cannot read", "not read", "short read", "read failed", "3221225477", "0xC0000005")


def memory_error_modules(log_text):
    """Modules whose failure block names a MemoryError or another out-of-memory sign (LOAD_SIGNS): they are rerun alone, and pass or fail there on their own."""
    out = set()
    for block in re.split(r"^={70}$", log_text, flags=re.M):
        if any(s in block for s in LOAD_SIGNS):
            m = FAIL_LINE.search(block)
            if m and m.group(3).startswith("tests."):
                out.add(m.group(3).split(".")[1])
    return sorted(out)


def run_serial(modules, out, label):
    bad = []
    for m in modules:
        log = out / f"serial_{m}.log"
        proc, handle = start([m], log, out / "tmp_serial")
        code = finish(proc, handle)
        ran, skipped = counts(log.read_text(encoding="utf-8", errors="replace"))
        print(f"  {label} {m}: {'ok' if code == 0 else 'FAILED'}, {ran} ran, {skipped} skipped  ({log.name})", flush=True)
        if code:
            bad.append(m)
    return bad


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--plan", action="store_true", help="print the shard plan and stop")
    ap.add_argument("--modules", nargs="*", help="only these test modules")
    ap.add_argument("--out", default=str(ROOT / "build" / "test-logs"), help="log folder")
    ap.add_argument("--shards", type=int, default=SHARDS)
    args = ap.parse_args(argv)
    modules = discover(args.modules)
    serial = serial_modules()
    shards, alone = plan(modules, serial, args.shards)
    if args.plan:
        for i, s in enumerate(shards):
            print(f"shard{i}: {len(s)} modules")
            for m in s:
                print("   ", m)
        print(f"serial: {', '.join(alone) or 'none'}")
        return 0
    sys.path.insert(0, str(ROOT))
    from tests import host_cc   # stdlib only; the same compiler lookup the tests use
    if not host_cc.default_cc():
        print("note: " + host_cc.NO_COMPILER_REASON + " (the C harness tests skip with that reason)", flush=True)
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    started = time.time()
    workers = [start(s, out / f"shard{i}.log", out / f"tmp{i}") for i, s in enumerate(shards) if s]
    print(f"{len(workers)} shards running, {len(alone)} serial module(s) after them; logs in {out}", flush=True)
    codes = [finish(p, h) for p, h in workers]
    failed, rerun = [], []
    ran_total = skipped_total = 0
    for i, s in enumerate(shards):
        if not s:
            continue
        text = (out / f"shard{i}.log").read_text(encoding="utf-8", errors="replace")
        bad = failures(text)
        rerun += memory_error_modules(text)
        ran, skipped = counts(text)
        ran_total += ran
        skipped_total += skipped
        print(f"shard{i}: {len(s)} modules, {len(bad)} failing test(s), exit {codes[len([x for x in shards[:i] if x])]}, {ran} ran, {skipped} skipped", flush=True)
        failed += [(i, k, q) for k, _t, q in bad]
    again = sorted(set(rerun))
    if again:
        print("out of memory / host exe load sign in the shards, rerun alone: " + ", ".join(again), flush=True)
    bad_alone = run_serial(alone, out, "serial") + run_serial(again, out, "rerun")
    rerun_ok = {m for m in again if m not in bad_alone}
    real = [f for f in failed if f[2].split(".")[1] not in rerun_ok]   # a load-sign module that passes alone is not a failure
    for i, k, q in real:
        print(f"  {k}: {q}  (shard{i})")
    print(f"done in {time.time() - started:.0f} s: {len(real)} failing test(s) in the shards, serial failures: {', '.join(bad_alone) or 'none'}")
    print(f"shards ran {ran_total} tests, {skipped_total} SKIPPED (a skip is not a pass: see the reasons in the shard logs; serial modules print their own counts above)", flush=True)
    return 1 if real or bad_alone else 0


if __name__ == "__main__":
    sys.exit(main())
