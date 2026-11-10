"""Prepare the optional native oracles of the net tests, in one command, from the pinned OpenCE objects. No network, no package install.

    python -m tools.net.prepare_test_oracles [--output build/test-oracles]

Writes under --output (default: the repo's git-ignored build/):
  servers.js            the pinned OpenCE JS verifier (git blob of the pinned revision; the test checks its SHA-256)
  ref/opence_reference.exe   the upstream discovery codec oracle (tools.net.build_opence_reference; 32-bit)
  env.txt, env.ps1      the environment lines that switch the six tests on
Prints the same lines. OPENCE_SOURCE comes from the environment or config/config.local (tests/opence_path.py).
Windows: the 32-bit build uses the Visual Studio LLVM clang with the x86 environment through a small wrapper that drops Zig's
`-target x86-windows-gnu`; elsewhere CC (default clang) is used as the tool's own docs say.
Still skipped, her files: test_opence_content private export (OPENCE_CONTENT_MAP / _ASSETS / _DEFS).
"""
import argparse
import hashlib
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from tests.opence_path import config_value  # noqa: E402
from tools.net.opence_discovery import OPENCE_REVISION  # noqa: E402

VERIFIER_PATH = "port/web/site/servers.js"
VERIFIER_SHA256 = "68faf3849294b53eaf29369be2a3a1fb6e17fb0721480a0d739e383b6a0fd7f7"   # tests/test_directory_response.py pins the same


def extract_verifier(source, output):
    root = subprocess.run(["git", "-c", f"safe.directory={Path(source).resolve().as_posix()}", "-C", str(source), "rev-parse", "--show-toplevel"],
                          check=True, capture_output=True, text=True).stdout.strip()
    data = subprocess.run(["git", "-c", f"safe.directory={root}", "-C", root, "show", f"{OPENCE_REVISION}:{VERIFIER_PATH}"],
                          check=True, capture_output=True).stdout
    if hashlib.sha256(data).hexdigest() != VERIFIER_SHA256:
        raise SystemExit("pinned verifier hash mismatch: the checkout does not carry the pinned revision")
    target = output / "servers.js"
    target.write_bytes(data)
    return target


def windows_wrapper(output):
    """(wrapper .cmd, environment dict) for a 32-bit clang from the installed Visual Studio, or (None, None)."""
    from tests import host_cc
    clang, devcmd = host_cc._visual_studio_clang()
    if not clang:
        return None, None
    dump = subprocess.run(f'"{devcmd}" -arch=x86 -host_arch=x64 >nul && set', shell=True, capture_output=True, text=True).stdout
    env = dict(line.split("=", 1) for line in dump.splitlines() if "=" in line)
    script, cmd = output / "ref_cc.py", output / "ref-cc.cmd"
    script.write_text(
        "import subprocess, sys\n"
        "a, out, i = sys.argv[1:], [], 0\n"
        "while i < len(a):\n"
        "    if a[i] == '-target':\n"
        "        i += 2\n"
        "        continue\n"
        "    out.append(a[i]); i += 1\n"
        f"r = subprocess.run([{clang!r}] + out + ['-Wno-everything', '-D_CRT_SECURE_NO_WARNINGS'], capture_output=True, text=True)\n"
        "sys.stderr.write(r.stdout + r.stderr)\n"
        "sys.exit(r.returncode)\n", encoding="utf-8")
    cmd.write_text(f'@"{sys.executable}" "{script}" %*\r\n', encoding="utf-8")
    return str(cmd), env


def build_reference(source, output):
    ref = output / "ref"
    ref.mkdir(parents=True, exist_ok=True)
    cc, env = os.environ.get("CC", "clang"), dict(os.environ)
    if os.name == "nt":
        cc, extra = windows_wrapper(output)
        if not cc:
            raise SystemExit("no 32-bit capable clang found (Visual Studio LLVM tools or Zig); the upstream oracle is not built")
        env.update(extra)
    subprocess.run([sys.executable, "-m", "tools.net.build_opence_reference", "--source", str(source), "--cc", cc, "--output", str(ref)],
                   check=True, cwd=ROOT, env=env, capture_output=True, text=True, timeout=600)
    exe = ref / ("opence_reference.exe" if os.name == "nt" else "opence_reference")
    if not exe.is_file():
        raise SystemExit("oracle build finished without " + str(exe))
    return exe


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--output", default=str(ROOT / "build" / "test-oracles"))
    args = parser.parse_args(argv)
    source = config_value("OPENCE_SOURCE")
    if not source or not Path(source).is_dir():
        raise SystemExit("set OPENCE_SOURCE (environment or config/config.local)")
    output = Path(args.output).resolve()
    output.mkdir(parents=True, exist_ok=True)
    verifier = extract_verifier(source, output)
    lines = [("DIRECTORY_REFERENCE_VERIFIER", verifier.as_posix()), ("OPENCE_CODEC_SANITIZE", "1")]
    node = shutil.which("node")
    if node is None:
        print("node is not on PATH: the two JS verifier tests stay skipped (set NODE)", file=sys.stderr)
    else:
        lines.append(("NODE", Path(node).as_posix()))
    try:
        lines.insert(1, ("OPENCE_REFERENCE_EXE", build_reference(source, output).as_posix()))
    except (SystemExit, subprocess.CalledProcessError, subprocess.TimeoutExpired) as exc:
        detail = exc.stderr[-400:] if isinstance(exc, subprocess.CalledProcessError) and exc.stderr else exc
        print("upstream oracle not built (3 tests stay skipped):", detail, file=sys.stderr)
    (output / "env.txt").write_text("".join(f"{k}={v}\n" for k, v in lines), encoding="utf-8")
    (output / "env.ps1").write_text("".join(f"$env:{k} = '{v}'\n" for k, v in lines), encoding="utf-8")
    for k, v in lines:
        print(f"{k}={v}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
