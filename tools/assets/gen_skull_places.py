#!/usr/bin/env python3
"""tools/assets/skull_places.json -> src/skull_places.h (GitHub #33).

  python tools/assets/gen_skull_places.py [--check]

The json is the one source of the skull places; the header is generated, never hand edited. --check exits 1 when the header on disk differs
(tests/test_skull_places.py runs the same comparison). The map editor writes the json (tools/mapeditor/skulls.py) and then calls write()."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import export_skulls as E  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
HEADER = ROOT / "src" / "skull_places.h"

HEAD = """/* Where the found-skull pickups lie (GitHub #33; Halo: DCE DEPARTURE, addition: OpenCE retail has no skulls). One row a place, the final picks of the session skull table (scenario placements and
 * collision probes, none invented; Junior 2026-11-06); GENERATED from tools/assets/skull_places.json by tools/assets/gen_skull_places.py (do not edit; the map editor and tests/test_skull_places.py
 * keep the two equal). `bsp` is the index in the map's structure bsps (map.h map_bsp_name), the place only exists while that BSP is loaded. Only a skull the build ships (profile.h PRF_SKULL_SHIPPED)
 * spawns, and only while its found bit is clear. The pickup is a gameplay pickup of kind GP_PICKUP_SKULL (amount = skull + 1) with the id SKULL_PICKUP_ID: taken whole by walking into its reach, no drop
 * physics. Cost: %d x 20 B rodata. */
#ifndef DCE_SKULL_PLACES_H
#define DCE_SKULL_PLACES_H

#include <stdint.h>

typedef struct { char map[4]; uint8_t skull, bsp, pad[2]; float pos[3]; } skull_place_t;

#define SKULL_PLACE_COUNT %d
static const skull_place_t skull_places[SKULL_PLACE_COUNT] = {
"""
TAIL = """};

#define SKULL_PICKUP_ID(skull) (0x53000000u | (uint32_t)(skull))   /* the pickup_save id: the high byte 'S' keeps it clear of the placements' hashes and the drops' counters */
#define SKULL_SPAWN_REACH 3.5f   /* wu from the player (3D): the pickup is in the pool inside it (residency keeps pickups within 4 wu) */
#define SKULL_SEE_REACH 45.0f    /* wu: the marker is drawn inside it */

#endif
"""


def cfloat(v):
    text = repr(float(v))
    return (text if "." in text or "e" in text else text + ".0") + "f"


def render(skulls, places):
    rows = []
    for p in places:
        pos = ", ".join(cfloat(p[k]) for k in "xyz")
        note = str(p.get("note", "")).replace("*/", "* /")
        rows.append('    { "%s", %d, %d, { 0, 0 }, { %s } },%s' % (p["map"], skulls.index(p["skull"]), p["bsp"], pos, f"   /* {note} */" if note else ""))
    return HEAD % (len(places), len(places)) + "\n".join(rows) + "\n" + TAIL


def expected(path=E.PLACES):
    skulls, places = E.load(path)
    return render(skulls, places)


def write(path=E.PLACES, header=HEADER):
    text = expected(path)
    Path(header).write_text(text, encoding="utf-8", newline="\n")
    return text


def main(argv=None):
    check = "--check" in (argv if argv is not None else sys.argv[1:])
    text = expected()
    if check:
        disk = HEADER.read_text(encoding="utf-8").replace("\r\n", "\n") if HEADER.exists() else ""
        if disk != text:
            print("src/skull_places.h is not what gen_skull_places.py writes from skull_places.json")
            return 1
        return 0
    write()
    print(f"{HEADER.name}: {text.count(chr(10))} lines")
    return 0


if __name__ == "__main__":
    sys.exit(main())
