"""The invader tag definitions (third_party/invader/src/tag/hek/definition/*.json): the class schema every halotags reader (tools/assets/halotags.py) parses with.

A fresh clone has none until the launcher's Build step (tools/fresh_deps.py --ensure clones them: a network fetch, so no test does it). Without them a reader raises
KeyError on the first class name it looks up. A module that needs the schema calls require() before its first reader, so it skips with the reason, named."""
import unittest
from pathlib import Path

DEFS = Path(__file__).resolve().parents[1] / "third_party" / "invader" / "src" / "tag" / "hek" / "definition"
REASON = "requires third_party/invader definitions: run tools/fresh_deps.py --ensure (the launcher Build step does)"


def present():
    """True when the definition files are on disk (the same folder halotags.DEFS reads)."""
    return DEFS.is_dir() and any(DEFS.glob("*.json"))


def require():
    """unittest.SkipTest(REASON) unless the definitions are present; call at import, before the first schema reader."""
    if not present():
        raise unittest.SkipTest(REASON)
