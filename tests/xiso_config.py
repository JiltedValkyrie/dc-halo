"""HALO_XISO / HALO2_XISO for the tests: the SAME reader the converters and the build use (tools/assets/halotags.py config(): the environment variable first, then
config/config.local, the file the launcher's setup writes and the game build needs), never a second parser. Missing: a unittest skip that names the key."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "assets"))
import halotags  # noqa: E402


REASON = "requires HALO_XISO (the Halo game disc image path in config/config.local): the launcher's Setup step asks for it"
REASON_2 = "requires HALO2_XISO (the Halo 2 disc image path in config/config.local): the launcher's Setup step asks for it"


def value(key="HALO_XISO"):
    """the configured path of `key`, or None"""
    return halotags.config().get(key) or None


def present(key="HALO_XISO"):
    """True when `key` is configured (the environment, then config/config.local). Import-safe: never raises, never exits, so a module can
    guard its classes with unittest.skipUnless(XISO, REASON) and still import on a machine without the disc."""
    return value(key) is not None


def require(key="HALO_XISO"):
    """the configured path of `key`, else unittest.SkipTest naming it (usable in setUpClass or a test; at import use present())"""
    got = value(key)
    if not got:
        raise unittest.SkipTest(REASON if key == "HALO_XISO" else REASON_2)
    return got


def load_map(name="a10"):
    """halotags.load_map(name) of the configured disc, or a skip naming the missing key"""
    require("HALO_XISO")
    try:
        return halotags.load_map(name)
    except halotags.MissingConfig as error:
        raise unittest.SkipTest(str(error)) from error
