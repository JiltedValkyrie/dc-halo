#!/usr/bin/env python3
"""Build OpenCE's own collision code into a host executable that produces golden vectors for src/bipmove.c.

  python tests/oracle/opence_oracle.py build [--out DIR]              compile -> DIR/opence_oracle.exe (prints the path)
  python tests/oracle/opence_oracle.py run TABLES.oceb CASES.txt      build if needed, run the cases (see opence_oracle_main.c for the case format)

What is compiled (all text comes from the OpenCE tree, nothing is retyped):
  physics/collision_features.c            included whole
  physics/collision_bsp.c                 collision_bsp_test_sphere and what it calls, copied by function name (brace matching)
  physics/collisions.c                    collision_move_point, collision_move_pill, collision_get_features_in_sphere, collision_fix_pill, clip helpers
  math/real_math.c                        perpendicular2d, fast_vector_intersects_sphere, line_from_planes3d, point_from_planes3d
  units/bipeds.c                          biped_update_physics (+ struct biped_physics, flags) when it can be extracted
  headers                                 cseries.h, real_math.h, tag_groups.h, collision_*.h, bsp3d.h ... as they are, except tag_groups.h whose one
                                          pointer size assert (a 32 bit build is assumed there) is removed in a copy placed first on the include path.
Stubbed in opence_oracle_main.c: object clusters and the object feature pass (the oracle is the level BSP only, like src/bipmove.c), logging, asserts, the
biped definition accessors.

The OpenCE tree is outside this repository: OPENCE_SOURCE (environment or config/config.local, read by tests/opence_path.py; no default). Without it, or without a gcc
that targets a 32 bit `long` (MinGW-w64 does; LP64 hosts are probed with `gcc -m32`, which needs 32 bit libc), tests skip.
The host probe does not remove OpenCE's layout assertions; a supported compiler must still build the actual reference code.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from opence_path import UNAVAILABLE, opence_source  # noqa: E402

OPENCE = opence_source()   # None when OPENCE_SOURCE is not set or not on this machine

PREFIX = r'''/* force-included: OpenCE's cseries.h is written for MSVC / a 32 bit target; this lets it compile with MinGW-w64 gcc (long stays 4 bytes there). */
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <float.h>
#include <stddef.h>
#undef LONG_MAX
#undef LONG_MIN
#undef SHORT_MAX
#undef SHORT_MIN
#undef CHAR_MAX
#undef CHAR_MIN
#define strnlen cs_decl_strnlen
#define strupr cs_decl_strupr
#define strlwr cs_decl_strlwr
#define strnupr cs_decl_strnupr
#define strnlwr cs_decl_strnlwr
#define random opence_random
#define NON_MATCHING 1
#define __inline static __inline__
#define _inline static __inline__
struct collision_bsp; struct collision_surface; struct bsp3d; struct bsp2d_reference; struct tag_block;
struct collision_bsp_test_sphere_result; struct collision_bsp_test_vector_result; struct collision_feature_list; struct collision_plane;
'''


def strip_comments_and_strings(text):
    """Same length text with comment and string bodies blanked (so braces inside them are not counted)."""
    out = list(text)
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            for k in range(i, j):
                if out[k] != "\n":
                    out[k] = " "
            i = j
        elif text.startswith("//", i):
            j = text.find("\n", i)
            j = n if j < 0 else j
            for k in range(i, j):
                out[k] = " "
            i = j
        elif c in "\"'":
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == "\\" else 1
            for k in range(i + 1, min(j, n)):
                out[k] = " "
            i = j + 1
        else:
            i += 1
    return "".join(out)


def match_close(clean, open_index, open_ch, close_ch):
    depth = 0
    for i in range(open_index, len(clean)):
        if clean[i] == open_ch:
            depth += 1
        elif clean[i] == close_ch:
            depth -= 1
            if depth == 0:
                return i
    raise ValueError("unbalanced")


def extract_function(text, clean, name):
    """(start, end) of the definition of function `name` (declarations are skipped): from the start of its first line to the closing brace."""
    for m in re.finditer(r"^(?:static\s+)?(?:[A-Za-z_][\w ]*?[\s\*]+)" + re.escape(name) + r"\s*\(", clean, re.M):
        p = clean.index("(", m.start() + len(m.group(0)) - 1)
        close = match_close(clean, p, "(", ")")
        k = close + 1
        while clean[k].isspace():
            k += 1
        if clean[k] == "{":
            end = match_close(clean, k, "{", "}")
            return m.start(), end + 1
    raise ValueError(f"function {name} not found")


def extract_block(text, clean, anchor_regex):
    """From the match of anchor_regex through its closing '};'."""
    m = re.search(anchor_regex, clean, re.M)
    if not m:
        raise ValueError(f"block {anchor_regex} not found")
    k = clean.index("{", m.start())
    end = match_close(clean, k, "{", "}")
    while clean[end] != ";":
        end += 1
    return m.start(), end + 1


def pieces(path, functions=(), blocks=(), lines=()):
    text = path.read_text(encoding="latin-1")
    clean = strip_comments_and_strings(text)
    got = []
    for name in functions:
        s, e = extract_function(text, clean, name)
        got.append((s, text[s:e]))
    for rx in blocks:
        s, e = extract_block(text, clean, rx)
        got.append((s, text[s:e]))
    for rx in lines:
        m = re.search(rx, text, re.M)
        if not m:
            raise ValueError(f"line {rx} not found")
        got.append((m.start(), m.group(0)))
    got.sort()
    return "\n\n".join(t for _, t in got) + "\n"


def generate(out, src):
    inc = out / "inc"
    (inc / "tag_files").mkdir(parents=True, exist_ok=True)
    # OpenCE uses MSVC's spelling. Keep the reference untouched; include_next
    # also avoids this shim finding itself on case-insensitive MinGW hosts.
    (inc / "StdDef.h").write_text("#include_next <stddef.h>\n")
    (out / "prefix.h").write_text(PREFIX)
    tg = (src / "tag_files/tag_groups.h").read_text(encoding="latin-1")
    tg2 = re.sub(r"typedef char tag_reference_definition_size_assert\[\s*sizeof\(struct tag_reference_definition\) == 0xC \? 1 : -1\];", "", tg)
    (inc / "tag_files/tag_groups.h").write_text(tg2, encoding="latin-1")

    protos = ("static void add_feature(long *count, long *indices, long index);\n"
              "static void collision_surface_test_sphere(struct test_sphere_data *data, long surface_index);\n"
              "static void bsp2d_test_sphere_recursive(struct test_sphere_data *data, long child_index, short depth);\n"
              "static void bsp3d_test_sphere_recursive(struct test_sphere_data *data, long node_index, short depth);\n")
    (out / "opence_collision_bsp.inc").write_text(
        "static struct { struct { long long QuadPart; } sphere, vector; } collision_bsp_usage_times;\n"
        "enum { MAXIMUM_BSP3D_DEPTH = 128 };\n"
        "enum collision_surface_flags { _collision_surface_two_sided_bit, _collision_surface_invisible_bit, _collision_surface_climbable_bit, _collision_surface_breakable_bit };\n"
        "struct test_sphere_data;\n" + protos +
        pieces(src / "physics/collision_bsp.c",
               functions=("collision_surface_edge_ring_continues", "collision_bsp_valid_surface_index", "collision_surface_polygon", "collision_bsp_test_sphere",
                          "collision_bsp3d_enter_node", "collision_bsp2d_enter_node", "collision_bsp_valid_leaf", "add_feature", "collision_surface_test_sphere",
                          "bsp2d_test_sphere_recursive", "bsp3d_test_sphere_recursive"),
               blocks=(r"^struct test_sphere_data\s*\{", r"^struct collision_leaf\s*\{", r"^struct bsp2d_reference\s*\{"),
               lines=(r"^static boolean warned_about_collision_surface_edges;", r"^static boolean warned_about_collision_surface_index;",
                      r"^static boolean warned_about_collision_bsp_nodes;", r"^static boolean warned_about_collision_bsp2d_nodes;",
                      r"^static boolean warned_about_collision_leaf;")))
    (out / "opence_usage.inc").write_text(
        "static struct { struct { long long QuadPart; } features; } collision_usage_times;\n" +
        pieces(src / "physics/collision_usage.h", blocks=(r"^enum\s*\{\s*_collision_user_unknown", r"^enum\s*\{\s*_collision_function_vector_structure",
                                                         r"^enum\s*\{\s*MAXIMUM_COLLISION_USER_STACK_DEPTH")) +
        pieces(src / "physics/breakable_surfaces.h", blocks=(r"^enum\s*\{\s*MAXIMUM_BREAKABLE_SURFACES_PER_MAP",)))
    (out / "opence_collision_flags.inc").write_text(
        pieces(src / "physics/collisions.h", blocks=(r"^enum\s*\{\s*_collision_test_front_facing_surfaces_bit",)) +
        pieces(src / "physics/collisions.c", lines=(r"(?s)^#define COLLISION_POINT_FROM_LINE3D.*?while \(0\)",)))
    (out / "opence_projection.inc").write_text(pieces(src / "math/real_math.c", lines=(r"(?s)^short const global_projection3d_mappings\[3\]\[2\]\[2\] =.*?\n\};",)))
    (out / "opence_math.inc").write_text(
        pieces(src / "math/real_math.c", functions=("perpendicular2d", "fast_vector_intersects_sphere", "point_from_planes3d", "line_from_planes3d")))
    (out / "opence_features_c.inc").write_text(f'#include "{(src / "physics/collision_features.c").as_posix()}"\n')
    bsp3d_point = pieces(src / "physics/bsp3d.c", functions=("bsp3d_test_point",), lines=(r"^static boolean warned_about_bsp3d_nodes;",))
    (out / "opence_collisions.inc").write_text(
        "static struct bsp3d *global_bsp3d_get(void) { return &global_collision_bsp_get()->bsp3d; }\n"
        "static boolean object_test_point(long object_index, unsigned long flags, real_point3d const *point, long ignore_object_index) { return 0; }\n"
        "static void collision_fix_pill_nudge_collision(unsigned long flags, real_point3d const *point, real_vector3d const *vector, long ignore_object_index, struct collision_plane *collision);\n"
        + bsp3d_point +
        pieces(src / "physics/collisions.c",
               functions=("clip_position_to_plane", "clip_velocity_to_plane", "clip_position_to_line", "clip_velocity_to_line", "collision_move_point",
                          "collision_move_pill", "collision_get_features_in_sphere", "collision_test_point", "collision_fix_pill", "collision_fix_pill_nudge_collision")))
    (out / "opence_bipeds.inc").write_text(
        pieces(src / "units/biped_definitions.h", blocks=(r"^enum\s*\{\s*_biped_turns_without_animating_bit",)) +
        pieces(src / "physics/physics.c", lines=(r"^real global_gravity = [0-9.f]+;", r"(?s)^real_plane3d depths_of_hell =.*?\n\};")) +
        pieces(src / "units/bipeds.c", functions=("biped_build_flying_axes", "biped_update_physics"),
               blocks=(r"^enum\s*\{\s*_biped_physics_in_airborne_bit", r"^enum\s*\{\s*_biped_physics_out_airborne_bit", r"^struct biped_physics\s*\{")))
    cases = HERE / "opence_physics.inc"
    (out / "opence_cases.inc").write_text(cases.read_text() if cases.exists() else "static void run_physics(const char *args) { (void)args; }\n")


def find_gcc():
    gcc = shutil.which(os.environ.get("CC", "gcc"))
    return gcc


def host_flags(gcc, out):
    """Require OpenCE's 32-bit long ABI before compiling the reference code."""
    macros = subprocess.run([gcc, "-dM", "-E", "-x", "c", "-"], input="", capture_output=True, text=True)
    if macros.returncode:
        raise RuntimeError("OpenCE oracle cannot query the host gcc ABI")
    flags = [] if re.search(r"^#define __SIZEOF_LONG__ 4$", macros.stdout, re.M) else ["-m32"]
    probe = subprocess.run([gcc, *flags, "-x", "c", "-", "-lm", "-o", str(out / "abi_probe.exe")],
                           input='#include <stdlib.h>\n#include <math.h>\n_Static_assert(sizeof(long) == 4, "OpenCE requires 32-bit long");\nint main(void) { return 0; }\n',
                           capture_output=True, text=True)
    if probe.returncode:
        detail = next((line.strip() for line in probe.stderr.splitlines() if "error:" in line or "cannot find" in line),
                      "host compile/link probe failed")
        raise RuntimeError("OpenCE oracle requires a 32-bit-long gcc/libc toolchain: " + detail)
    return flags


def build(out=None, quiet=False):
    """Compile and return the executable path; raises RuntimeError when the OpenCE tree or a compiler is missing."""
    if OPENCE is None:
        raise RuntimeError(UNAVAILABLE)
    if not (OPENCE / "physics/collision_features.c").exists():
        raise RuntimeError(f"OpenCE source not found at {OPENCE} (set OPENCE_SOURCE)")
    gcc = find_gcc()
    if not gcc:
        raise RuntimeError("no gcc")
    out = Path(out or tempfile.mkdtemp(prefix="opence_oracle_"))
    out.mkdir(parents=True, exist_ok=True)
    flags = host_flags(gcc, out)
    generate(out, OPENCE)
    for f in ("opence_oracle_main.c",):
        shutil.copy(HERE / f, out / f)
    exe = out / "opence_oracle.exe"
    cmd = [gcc, *flags, "-std=gnu11", "-O1", "-w", "-include", str(out / "prefix.h"), "-I" + str(out / "inc"), "-I" + str(out),
           "-I" + str(OPENCE), "-I" + str(OPENCE / "cseries"), "-I" + str(OPENCE / "physics"), "-I" + str(OPENCE / "math"), "-I" + str(OPENCE / "tag_files"),
           "-I" + str(OPENCE / "objects"), "-I" + str(OPENCE / "structures"), str(out / "opence_oracle_main.c"), "-lm", "-o", str(exe)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        raise RuntimeError("compile failed:\n" + r.stdout[-3000:] + r.stderr[-6000:])
    if not quiet:
        print(exe)
    return exe


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("command", choices=("build", "run"))
    ap.add_argument("args", nargs="*")
    ap.add_argument("--out")
    a = ap.parse_args()
    exe = build(a.out, quiet=a.command == "run")
    if a.command == "run":
        sys.stdout.write(subprocess.run([str(exe)] + a.args, capture_output=True, text=True).stdout)


if __name__ == "__main__":
    main()
