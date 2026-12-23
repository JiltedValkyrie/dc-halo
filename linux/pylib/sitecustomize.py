"""Python loads this at start in the build container (dc-halo.sh sets PYTHONPATH).

tools/assets/bake_ram.py reads the RAM size on Windows only. It is a bake source: any edit to it makes
every converted map out of date. So its ram_mb is replaced here, when bake_ram is imported.
"""
import importlib.machinery
import os
import sys

MODULE = "bake_ram"
MEMINFO = "/proc/meminfo"


def meminfo_mb(path=MEMINFO):
    """(total, free) RAM in MB, or None when it cannot be read."""
    try:
        with open(path, encoding="ascii") as f:
            kb = {name: int(rest.split()[0]) for name, rest in (line.split(":", 1) for line in f)}
        return kb["MemTotal"] >> 10, kb["MemAvailable"] >> 10
    except (OSError, ValueError, KeyError, IndexError):
        return None


def patch(module, path=MEMINFO):
    original = module.ram_mb
    module.ram_mb = lambda: meminfo_mb(path) or original()


class Finder:
    """Finds bake_ram the usual way, then patches it once it has loaded."""

    @staticmethod
    def find_spec(name, path=None, target=None):
        if name != MODULE:
            return None
        spec = importlib.machinery.PathFinder.find_spec(name, path, target)
        if spec is None or spec.loader is None:
            return spec
        load = spec.loader.exec_module

        def exec_module(module):
            load(module)
            patch(module)

        spec.loader.exec_module = exec_module
        return spec


if os.name != "nt":
    sys.meta_path.insert(0, Finder)
