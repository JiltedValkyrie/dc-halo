"""The MULTIPLAYER net code on a PC in one command: builds tools/net_pc/net_demo.c with the host gcc, starts a host and a guest on localhost (two processes,
real UDP on ports 5150 / 5151), prints both logs and exits 0 when both sides pass. No Dreamcast, no game data needed.

Run from the repo root:
    python tools/net_pc/net_demo.py                 5 s of play
    python tools/net_pc/net_demo.py --seconds 10 --loss 5     10 s, 5 % of every send dropped
Windows: the MinGW gcc (MSYS2 mingw64) must come first on PATH; it links Winsock and the multimedia timer (-lws2_32 -lwinmm). Linux / macOS: any gcc or clang."""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def build(out_dir):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        sys.exit("net_demo: no host C compiler (gcc) on PATH")
    exe = Path(out_dir) / ("net_demo.exe" if os.name == "nt" else "net_demo")
    cmd = [cc, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
           str(ROOT / "tools/net_pc/net_demo.c"), str(ROOT / "tools/net_pc/net_udp_pc.c"), "-o", str(exe)]
    if os.name == "nt":
        cmd += ["-lws2_32", "-lwinmm"]
    else:
        cmd.append("-lm")
    if subprocess.run(cmd).returncode != 0:
        sys.exit("net_demo: the demo did not compile (gcc output above)")
    return exe


def pump(name, proc, lines):
    for line in proc.stdout:
        line = line.rstrip()
        lines.append(line)
        print(f"[{name}] {line}", flush=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--seconds", type=int, default=5, help="how long the guest plays once joined")
    ap.add_argument("--loss", type=int, default=0, help="percent of sends dropped on both sides")
    args = ap.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        exe = build(tmp)
        env = dict(os.environ, NET_DEMO_LOSS=str(args.loss))
        logs = {"host": [], "guest": []}
        host = subprocess.Popen([str(exe), "host", str(args.seconds)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env=env)
        threads = [threading.Thread(target=pump, args=("host", host, logs["host"]))]
        threads[0].start()
        time.sleep(0.5)   # the host binds 5150 first
        guest = subprocess.Popen([str(exe), "join", "127.0.0.1", str(args.seconds)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env=env)
        threads.append(threading.Thread(target=pump, args=("guest", guest, logs["guest"])))
        threads[1].start()
        limit = args.seconds + 30
        timed_out = False
        try:
            rc_guest = guest.wait(timeout=limit)
            rc_host = host.wait(timeout=limit)
        except subprocess.TimeoutExpired:
            timed_out = True
        finally:   # also on Ctrl-C: no process outlives the launcher, and none holds the exe when the temp folder goes
            for proc in (host, guest):
                if proc.poll() is None:
                    proc.kill()
                proc.wait()
            for t in threads:
                t.join()
        if timed_out:
            sys.exit("net_demo: timed out")
    ok = rc_host == 0 and rc_guest == 0
    print(f"net_demo: {'PASS' if ok else 'FAIL'} (host exit {rc_host}, guest exit {rc_guest})")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
