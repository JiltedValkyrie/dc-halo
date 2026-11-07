"""Build the host-only native admission tool, not a Dreamcast image."""
from __future__ import annotations
import argparse
import os
from pathlib import Path
import shlex
import subprocess
import sys


def build(root: Path, output: Path, compiler: str | None = None) -> Path:
    if sys.platform == "win32":
        raise RuntimeError("Use WSL/Linux for this host POC; the Dreamcast build is separate.")
    cc = shlex.split(compiler or os.environ.get("CC", "cc"))
    if not cc:
        raise ValueError("CC is empty")
    sources = [root / "src/net/copyleft/opence_session.c", root / "src/net/copyleft/chupathingy_flow.c",
               root / "tools/net/chupathingy_host.c"]
    missing = [str(p.relative_to(root)) for p in sources if not p.is_file()]
    if missing:
        raise FileNotFoundError("Missing source: " + ", ".join(missing))
    output.mkdir(parents=True, exist_ok=True)
    suffix = ".dylib" if sys.platform == "darwin" else ".so"
    target = output / ("libchupathingy_poc" + suffix)
    # No shell, downloads, service starts, credentials, or repository writes.
    subprocess.run(cc + ["-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                        "-DDCE_CHUPATHINGY=1", "-fPIC", "-shared", "-I", str(root / "src/net"),
                        *map(str, sources), "-o", str(target)], check=True, timeout=120)
    return target


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--output", type=Path, default=Path("build/chupathingy-poc"))
    p.add_argument("--cc")
    a = p.parse_args()
    try:
        result = build(Path(__file__).resolve().parents[2], a.output.resolve(), a.cc)
    except (ValueError, OSError, RuntimeError, subprocess.SubprocessError) as exc:
        print(f"Build failed: {exc}", file=sys.stderr)
        return 1
    print(result)
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
