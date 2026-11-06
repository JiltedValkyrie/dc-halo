"""Run focused native POC checks; never start a game, fetch assets or claim play."""
from __future__ import annotations
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[2]
MODULES = (
    "test_chupathingy_probe", "test_opence_authority",
    "test_opence_prediction", "test_opence_reports", "test_opence_distributed",
)

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--report", type=Path, required=True)
    parser.add_argument("--workers", type=int, default=4, choices=range(1, 11))
    args = parser.parse_args()
    if not shutil.which(os.environ.get("CC", "gcc")):
        parser.error("a host C compiler is required; skipped C checks are not a pass")
    args.report.parent.mkdir(parents=True, exist_ok=True)
    logs = args.report.parent / "host-test-logs"
    logs.mkdir(exist_ok=True)
    env = dict(os.environ, PYTHONPATH=str(ROOT))
    def run(module: str) -> dict:
        start = time.monotonic()
        try:
            result = subprocess.run([sys.executable, "-m", "unittest", "-v", "tests." + module],
                cwd=ROOT, env=env, capture_output=True, text=True, timeout=240)
            text, code = result.stdout + result.stderr, result.returncode
        except subprocess.TimeoutExpired:
            text, code = "Timed out; this module is NOT qualified.\n", 124
        (logs / (module + ".log")).write_text(text, encoding="utf-8")
        count = re.search(r"Ran (\d+) tests?", text)
        skipped = len(re.findall(r"\.\.\. skipped ", text))
        print(module, "PASS" if code == 0 else "FAIL", "skipped=" + str(skipped), flush=True)
        return {"module": module, "exit_code": code, "tests": int(count[1]) if count else 0,
                "skipped": skipped, "seconds": round(time.monotonic() - start, 3)}
    with ThreadPoolExecutor(max_workers=args.workers) as pool:
        results = list(pool.map(run, MODULES))
    report = {"scope": "host fixtures, not a rendered game or real-host acceptance",
              "gameplay_accepted": False, "target_qualified": False, "modules": results}
    args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return int(any(item["exit_code"] for item in results))

if __name__ == "__main__":
    raise SystemExit(main())
