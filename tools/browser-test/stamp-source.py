#!/usr/bin/env python3
"""Run before each site deploy: public/source.json names the commit the page's "Source and licences" link opens.

The GPL source must be reachable, so this refuses a dirty tree, and that commit must be pushed before the deploy. Not tracked by git."""
import json
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent


def main():
    git = lambda *a: subprocess.run(["git", "-C", str(HERE), *a], capture_output=True, text=True, check=True).stdout.strip()
    if git("status", "--porcelain", "--", "."):
        sys.exit("stamp-source: tools/browser-test has uncommitted changes: commit and push first")
    commit = git("rev-parse", "HEAD")
    (HERE / "public/source.json").write_text(json.dumps({"commit": commit}) + "\n", encoding="ascii")
    print(f"source.json: {commit}. Push it before deploying.")


if __name__ == "__main__":
    main()
