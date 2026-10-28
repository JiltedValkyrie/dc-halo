#!/usr/bin/env python3
"""DEPRECATED shim, kept for one release (2026-10-27): a10 is built by tools/assets/build_map.py --map a10 (A10_STEPS, build_a10_map,
stage_a10_disc there). `build_a10.py ARGS` runs `build_map.py --map a10 ARGS` unchanged (--only, --stage-only, --bake-missing-cards,
--skip-audio, --skip-video, --force-audio). The names other scripts imported from here are build_map's. Remove after the next release."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_map  # noqa: E402
from build_map import (A10_STEPS as STEPS, A10_GROUPS as GROUPS, A10_PROFILE_STEPS as PROFILE_STEPS, run_a10_step as run,  # noqa: E402,F401
                       expand_steps, freeze_pin, pak_entries, model_entries, placement_models, cinematic_dependencies, audio_dependencies,
                       campaign_dependencies, graph_bytes, mover_bytes, object_mover_bytes, TIER_PAKS, GRAPH_SIBLINGS, MOVER_STRUCT_BYTES,
                       MOVER_SCRATCH_BYTES, MOVER_PART_BYTES, MOVER_OBJECT_CACHE_BYTES)


def main(argv):
    build_map.main(["--map", "a10", *argv])


if __name__ == "__main__":
    main(sys.argv[1:])
