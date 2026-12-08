"""BSP vertex-pipeline differential harness: proves a change to src/level.c's BSP path emits the SAME TA stream (pixel identical).

What it does
  1. Splits an OLD and a NEW level.c text into top-level items (tests/bsp_stream_funcs/cextract.py: brace matching, by name, not fixed text)
     and extracts, by dependency closure, everything the BSP vertex path needs: draw_chunk, xform_chunk, strip_put/strip_end, emit,
     ta_vertex, clip_emit, back_facing, outcode_k, pack_rgb, chunk_argb/oargb, the XF_* modes, screen_consts, near/far/frustum globals,
     build_chunk_order + chunk_in_view, prim_world ... (the closure follows every identifier; names the shim defines are not followed).
  2. Compiles each with tests/bsp_stream_test.c (the driver) + tests/bsp_stream_funcs/shim.h (KOS/PVR stubs; pvr_dr_target/commit/prim hash
     or dump every 32 byte TA word) and real SH4ZAM (SW backend), host gcc.
  3. The driver loads the REAL converted BSPs (assets_build/<map>/bsp/<name>.dcb/.dcv/.dco/.dcn), draws N seeded random frames through the
     same sequence render_world runs for the BSP (build_chunk_order, opaque list, translucent list incl. water/surf rows, detail pass with
     ab / 2ab / bump layers) over random poses (inside clusters and inside chunk boxes), yaw/pitch, fov (70 deg and zooms), widescreen xsq 0.75,
     near 0.0117..0.2, far 12..2048, brightness 1 / 0.6 / 1.3, lighting on/off, flashlight floor and beam, fog on/off, 320 or 640 wide,
     and small vertex budgets (the budget cuts a chunk short).
  4. This script compares OLD and NEW per frame and phase: byte count and a 128 bit hash of the stream must be identical, and so must
     frame_vertices / frame_triangles / verts_left (gameplay state). frame_transforms and prof_clip_emit may differ (they are cost counters;
     --strict-counters makes them fail too). On a difference it dumps both frames and prints the first differing vertex. Exit code 1.
  5. --vertex-only: for a NEW that legitimately drops chunks (the own-box cull of build_chunk_order, PERF_NOTES 2026-10-21) compare only the
     vertex words (flags >> 29 == 7): a dropped chunk loses its polygon header, so the all-words stream and the chunk_order length differ
     by design. Everything else stays: vertex bytes and hash, frame_vertices / triangles / verts_left, and the flashlight counters
     (lumn / lum: the cull skips chunks within the flashlight's sample reach so the auto-flashlight sees the same samples). The driver makes
     what a chunk draws independent of the chunks before it (bump value and surf slide from the chunk index, not from k / rndf()) and
     shim.h swaps qsort for a stable sort in both builds (equal box distances would otherwise come out in another order once chunks drop).

Usage (run from the repo root, Windows: PATH must have python and mingw64's gcc)
  PATH="/c/Program Files/Python312:/c/msys64/mingw64/bin:$PATH" python tests/test_bsp_stream.py                 # git HEAD level.c vs src/level.c
  python tests/test_bsp_stream.py --old git:HEAD --new src/level.c --frames 300 --maps a10a,a30_a,b30a --seed 7
  python tests/test_bsp_stream.py --old git:HEAD --new git:HEAD                                                  # determinism proof
  python tests/test_bsp_stream.py --bench                                                                        # also host timing (label: host x86)
  python tests/test_bsp_stream.py --old git:2027d933 --vertex-only                                                  # pre-merge pin vs working tree
  PATH=... PYTHONPATH=tests python -m unittest test_bsp_stream                                                   # OLD vs OLD, HEAD vs working tree, 2027d933 vs working tree
Knobs
  --old / --new SRC        a level.c path, or git:<rev> (git show <rev>:src/level.c). Default git:HEAD and src/level.c.
  --maps a,b               BSP names under assets_build/*/bsp (default a10a,a30_a,b30a; skipped when the file is not there)
  --frames N --seed N      frames per map, RNG seed (frame i uses (seed, i) alone, so --first N re-draws one frame)
  --extra n1,n2            more names to extract besides the built-in seeds (a new static helper the closure cannot see, e.g. one only the
                           NEW render_world calls). Env BSP_STREAM_EXTRA does the same.
  --skip n1,n2             names the closure must not follow (treat as provided: add a stub for them in shim.h or --hook)
  --markers BEGIN,END      also extract every item between two marker comments in level.c (default '/* BSP_STREAM_BEGIN */,/* BSP_STREAM_END */').
                           Put new BSP-path code between them and it is always compiled in.
  --hook FILE.h            a C file included by the driver defining  static void hook_setup(void)  (after the BSP is loaded: allocate the
                           buffers NEW keeps besides xf / xf_out / xf_argb)  and  static void hook_frame(void)  (every frame, after the camera
                           and screen_consts, before build_chunk_order: per-frame prepasses NEW's render_world runs)
  --cflags "..."           extra gcc flags (default: -O2 -ffp-contract=off, no fast-math: any reassociation shows up)
  --fast-math              compile with -ffast-math like the SH4 build
  --keep DIR               keep the generated C and executables there
  --bench [REPS]           time build_chunk_order + draw loop OLD vs NEW on the host (us per transformed / submitted vertex; host x86, relative only)
  --only MASK              phases to draw: 1 opaque, 2 translucent, 4 detail (default 7)
When the extractor says a name is missing or the compile fails on a name: add a stub to tests/bsp_stream_funcs/shim.h (names defined there are
never extracted) or pass --extra / a marker pair. The built-in seeds are DRIVER_SEEDS below."""
import argparse
import concurrent.futures
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests" / "bsp_stream_funcs"))
import cextract

DRIVER_SEEDS = """draw_chunk build_chunk_order screen_consts prim_world strip_end water_row surf_row chunk_in_view
bsp_wound bsp_strips counts offsets materials chunks vertices indices chunk_owner chunk_cone chunk_group_first group_box xf xf_out xf_argb
chunk_order chunk_order_count chunk_key_t portal_rects_on cam yaw pitch focal xsq near_z frame_far_z rscale rscale_x frustum_x frustum_y
view_mat flash_beam_sq flash_sample_sq visible vis_bits vis_pvs_bits frame_transforms frame_vertices frame_triangles prof_clip_emit
prof_cone_skipped strip_open detail_mode detail_offset_n bump_parameters detail_scroll_u detail_scroll_v detail_xf_chunk glass_tint_on
world_env_mode surf_xf_chunk surf_u surf_v si_mode lm_uv_mode dyn_lights_on chunk_flash_d draw_alpha draw_kind brightness use_lighting
flash space_engine_ready space_engine_shader engine_gain fx_time fog_on prim_mod_cmd light_frame verts_left detail_su detail_sv detail_fade_p world_env WATER_ROW SURF_ROW KIND_MULTIPLY XF_STRIDE
bsp_world_env bsp_chunk bsp_vertex bsp_material""".split()
DEFAULT_MARKERS = ("/* BSP_STREAM_BEGIN */", "/* BSP_STREAM_END */")
DEFAULT_MAPS = ("a10a", "a30_a", "b30a")
# The pinned reference for the BSP vertex merge (45ce0f25: bsp_xform.h, chunk_strips, own-box cull): the last commit before it. It never moves:
# the unittest compares THIS level.c with the working tree, so the merge stays proven vertex word identical whatever HEAD is.
PRE_MERGE_REV = "2027d933"
# The flashlight look of the pin's time (the tag's cone and reach, strength 0.85, white): test_pre_merge_pin_matches_working_tree builds with it.
PRE_LOOK_FLASHLIGHT = ("-DFLASHLIGHT_RADIUS=6.0f", "-DFLASHLIGHT_COS2_OUTER=0.50f", "-DFLASHLIGHT_COS2_INNER=0.883f", "-DFLASHLIGHT_STRENGTH=0.85f",
                       "-DFLASHLIGHT_TINT_G=1.0f", "-DFLASHLIGHT_TINT_B=1.0f")
HOST_PATH = ["/c/Program Files/Python312", "/c/msys64/mingw64/bin"]


def find_cc():
    cc = os.environ.get("CC")
    if cc and shutil.which(cc):
        return shutil.which(cc)
    for d in ("C:/msys64/mingw64/bin", ):
        p = Path(d) / "gcc.exe"
        if p.exists():
            return str(p)
    return shutil.which("gcc")


def read_level(spec):
    """spec: a path, or git:<rev> for 'git show <rev>:src/level.c'."""
    if spec.startswith("git:"):
        out = subprocess.run(["git", "show", spec[4:] + ":src/level.c"], cwd=ROOT, capture_output=True, check=True).stdout
        return out.decode("utf8", "replace")
    return Path(spec if os.path.isabs(spec) else ROOT / spec).read_text(encoding="utf8", errors="replace")


class ExtractError(Exception):
    pass


def extract(level_text, extra=(), skip=(), markers=DEFAULT_MARKERS):
    level_text = cextract.multiplayer_branch(cextract.poc_branch(level_text))   # campaign, crossplay OFF
    ix = cextract.Index(level_text)
    shim = cextract.Index((ROOT / "tests/bsp_stream_funcs/shim.h").read_text())
    provided = set(shim.by_name)
    # NEW level.c may pull the chunk transform from src/bsp_xform.h: the part includes it and its names count as provided
    uses_xform_h = '#include "bsp_xform.h"' in level_text
    if uses_xform_h:
        hdr = [l for l in (ROOT / "src/bsp_xform.h").read_text(encoding="utf8").splitlines()
               if not l.startswith(("#ifndef BSP_XFORM_H", "#define BSP_XFORM_H", "#include")) and l.strip() != "#endif"]
        provided |= set(cextract.Index(chr(10).join(hdr)).by_name)
    # seeds that only exist in some versions of level.c (strip_end/strip_open were removed by chunk_strips)
    optional = {"strip_end", "strip_open"}
    seeds = [s for s in DRIVER_SEEDS if s not in optional or s in ix.by_name] + [e for e in extra if e]
    marked = ix.between_markers(*markers) if markers and markers[0] in level_text else []
    items, missing, trail = ix.closure(seeds, provided=provided, skip=skip, extra_items=marked)
    if missing:
        raise ExtractError("names the driver / --extra need are not defined in this level.c: %s (renamed? use --extra, a stub in shim.h or edit DRIVER_SEEDS)" % ", ".join(missing))
    text = "/* generated by tests/test_bsp_stream.py: %d items of level.c */\n" % len(items)
    if uses_xform_h:
        text += '#include "bsp_xform.h"\n'
    if '#include "chunkvis.h"' in level_text:   # the chunk visibility sidecar type (chunkvis_t) level.c statics use
        text += '#include "chunkvis.h"\n'
    if '#include "level_opt.h"' in level_text:   # LEVEL_HOT / LEVEL_DISPLAY (#157): level.c draw functions carry them
        text += '#include "level_opt.h"\n'
    if '#include "bsp_vpack.h"' in level_text:   # F-BSP-VPACK (#138): the packed vertex type level.c's chunk scratch uses
        text += '#include "bsp_vpack.h"\n'
    if "strip_end" not in ix.by_name:
        text += "#define NO_STRIP_END 1\n"
    text += "\n".join(it.text for it in items if it.text.strip()) + "\n"
    names = sorted({n for it in items for n in it.names})
    return text, names


def build(level_text, workdir, tag, extra=(), skip=(), markers=DEFAULT_MARKERS, hook=None, cflags=(), fast_math=False):
    cc = find_cc()
    if not cc:
        raise ExtractError("no host C compiler")
    part, names = extract(level_text, extra, skip, markers)
    part_path = Path(workdir) / ("level_part_%s.h" % tag)
    part_path.write_text(part)
    exe = Path(workdir) / ("bsp_stream_%s.exe" % tag)
    flags = ["-std=gnu17", "-O2", "-w"]
    flags += ["-ffast-math"] if fast_math else ["-ffp-contract=off"]
    cmd = [cc, *flags, *cflags, "-I" + str(ROOT / "src"), "-I" + str(ROOT / "tests"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/kosmaths/include"),
           "-I" + str(ROOT / "third_party/SH4DER-PVR/include"), # flashlight.h: sh4der_torch.h (#275 TORCH; sh4der_core.h takes sh4dow_dc.h)
           '-DLEVEL_PART="%s"' % part_path.as_posix()]
    if hook:
        cmd.append('-DHOOK_FILE="%s"' % Path(hook).resolve().as_posix())
    cmd += [str(ROOT / "tests/bsp_stream_test.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_complex_sw.c"),
            str(ROOT / "src/flashlight.c"),   # flashlight_look (F-FLASH-TUNE): the beam term's reach and cone live there now
            "-lm", "-o", str(exe)]
    env = dict(os.environ)
    env["PATH"] = os.pathsep.join([str(Path(cc).parent), env.get("PATH", "")])
    run = subprocess.run(cmd, capture_output=True, text=True, env=env)
    if run.returncode:
        err = run.stderr if len(run.stderr) <= 6000 else run.stderr[:3000] + "\n[... %d chars ...]\n" % (len(run.stderr) - 6000) + run.stderr[-3000:]   # the FIRST error is the cause, the last ones a cascade
        raise ExtractError("compile of %s failed (generated part: %s)\n%s" % (tag, part_path, err))
    return exe, part_path, names


class FilterPins(unittest.TestCase):
    """The branch filters (cextract.poc_branch + multiplayer_branch) must leave the campaign text of level.c: no MP section, balanced #if. Compiler-free."""

    @staticmethod
    def depth(text):
        d = lowest = 0
        for line in cextract.blank(text).splitlines():
            m = re.match(r"\s*#\s*(if|ifdef|ifndef|endif)\b", line)
            if m:
                d += -1 if m.group(1) == "endif" else 1
                lowest = min(lowest, d)
        return d, lowest

    def test_poc_block_without_a_baseline_is_dropped_whole(self):
        src = ("#if DCE_X && DCE_POC /* POC-ONLY BEGIN */\nonly_poc();\n#endif /* POC-ONLY END */\n"
               "#if DCE_Y /* POC-ONLY BEGIN */\npoc_side();\n#else /* POC-ONLY BASELINE */\nbase_side();\n#endif /* POC-ONLY END */\n")
        off, on = cextract.poc_branch(src), cextract.poc_branch(src, True)
        self.assertEqual((len(off), len(on)), (len(src), len(src)))   # offsets and line numbers kept
        self.assertEqual(off.count("\n"), src.count("\n"))
        self.assertNotIn("only_poc", off)
        self.assertNotIn("poc_side", off)
        self.assertIn("base_side", off)
        self.assertIn("only_poc", on)
        self.assertIn("poc_side", on)
        self.assertNotIn("base_side", on)

    def test_working_tree_level_filters_to_the_campaign_text(self):
        text = (ROOT / "src/level.c").read_text(encoding="utf8", errors="replace")
        pb = cextract.poc_branch(text)
        self.assertEqual(self.depth(pb), (0, 0), "poc_branch left the #if/#endif unbalanced: a POC-ONLY block lost its markers")
        out = cextract.multiplayer_branch(pb)
        self.assertEqual(self.depth(out)[0], 0)
        # an MP-only function body (the whole MP section is guarded by DCE_MULTIPLAYER) must be gone, or the closure follows it into all of level.c
        self.assertNotIn("static void mp_items_resolve(", out)


def bsp_base(name):
    for d in sorted((ROOT / "assets_build").glob("*/bsp")):
        if (d / (name + ".dcb")).exists():
            return str(d / name)
    return None


def run_exe(exe, base, args):
    run = subprocess.run([str(exe), base, *map(str, args)], capture_output=True, text=True, timeout=900)
    if run.returncode:
        raise ExtractError("%s failed (%d): %s" % (exe.name, run.returncode, run.stderr[-500:]))
    return run.stdout


def parse_frames(out):
    frames, cur, header = {}, None, ""
    for line in out.splitlines():
        if line.startswith("B "):
            header = line
        elif line.startswith("F "):
            idx = int(line.split()[1])
            cur = {"cfg": line, "P": [], "S": []}
            frames[idx] = cur
        elif line.startswith("P "):
            cur["P"].append(line.split()[2:])   # [bytes, hash of all words, vertex word bytes, hash of the vertex words]
        elif line.startswith("S "):
            cur["S"].append(dict(kv.split("=") for kv in line.split()[2:]))
    return header, frames


def decode(unit):
    flags, x, y, z, u, v, argb, oargb = struct.unpack("<I5fII", unit)
    kind = {0xe0000000: "vtx", 0xf0000000: "vtx-EOL"}.get(flags, "hdr?")
    return "%s flags=%08x xyz=(%.4f %.4f %.4f) uv=(%.5f %.5f) argb=%08x oargb=%08x" % (kind, flags, x, y, z, u, v, argb, oargb)


def vertex_words(data):
    """The 32 byte units of a dumped stream that are vertices (flags >> 29 == 7), in order."""
    return b"".join(data[i:i + 32] for i in range(0, len(data) - 31, 32) if struct.unpack_from("<I", data, i)[0] >> 29 == 7)


def first_difference(exe_old, exe_new, base, seed, idx, workdir, phase_lens_old, phase_lens_new, vertex_only=False):
    a, b = Path(workdir) / "dump_old.bin", Path(workdir) / "dump_new.bin"
    run_exe(exe_old, base, ["--seed", seed, "--first", idx, "--frames", 1, "--dump-frame", idx, a])
    run_exe(exe_new, base, ["--seed", seed, "--first", idx, "--frames", 1, "--dump-frame", idx, b])
    da, db = a.read_bytes(), b.read_bytes()
    if vertex_only:
        da, db = vertex_words(da), vertex_words(db)
    n = min(len(da), len(db)) // 32
    bounds = [0]
    for ln in phase_lens_old:
        bounds.append(bounds[-1] + int(ln) // 32)
    for i in range(n):
        if da[i * 32:i * 32 + 32] != db[i * 32:i * 32 + 32]:
            phase = max(p for p in range(3) if bounds[p] <= i)
            return "first differing 32 B word #%d (phase %d, word %d of that phase)\n    OLD %s\n    NEW %s\n    (OLD stream %d words, NEW %d words)" % (
                i, phase, i - bounds[phase], decode(da[i * 32:i * 32 + 32]), decode(db[i * 32:i * 32 + 32]), len(da) // 32, len(db) // 32)
    if len(da) == len(db):
        return "the TA streams are identical (only the counters differ)"
    return "streams equal over the shorter length; OLD %d words, NEW %d words" % (len(da) // 32, len(db) // 32)


def compare(exe_old, exe_new, base, out_old, out_new, seed, workdir, strict_counters=False, show=3, vertex_only=False):
    h_old, f_old = parse_frames(out_old)
    h_new, f_new = parse_frames(out_new)
    report, bad = [], 0
    totals = {"frames": len(f_old), "bytes": 0, "xf_old": 0, "xf_new": 0, "vtx": 0}
    if set(f_old) != set(f_new):
        return ["frame sets differ: OLD %d frames, NEW %d frames" % (len(f_old), len(f_new))], totals
    for idx in sorted(f_old):
        fo, fn = f_old[idx], f_new[idx]
        why = []
        for p in range(3):
            if vertex_only:   # [2:4] = vertex word bytes and hash: polygon headers of dropped chunks are not part of the comparison
                if fo["P"][p][2:4] != fn["P"][p][2:4]:
                    why.append("phase %d vertex words: OLD %s B %s  NEW %s B %s" % (p, fo["P"][p][2], fo["P"][p][3][:12], fn["P"][p][2], fn["P"][p][3][:12]))
            elif fo["P"][p][:2] != fn["P"][p][:2]:
                why.append("phase %d stream: OLD %s B %s  NEW %s B %s" % (p, fo["P"][p][0], fo["P"][p][1][:12], fn["P"][p][0], fn["P"][p][1][:12]))
        for p in range(3):
            so, sn = fo["S"][p], fn["S"][p]
            # the chunk list is shorter by design when chunks are dropped ('order'); the flashlight samples (lumn / lum) must still agree
            keys = ["vtx", "tri", "left", "lumn", "lum"] + ([] if vertex_only else ["order"]) + (["xf", "clip"] if strict_counters else [])
            diff = [k for k in keys if so[k] != sn[k]]
            if diff:
                why.append("phase %d counters %s: OLD %s NEW %s" % (p, ",".join(diff), {k: so[k] for k in diff}, {k: sn[k] for k in diff}))
        totals["bytes"] += sum(int(x[2] if vertex_only else x[0]) for x in fo["P"])
        totals["xf_old"] += int(fo["S"][2]["xf"])
        totals["xf_new"] += int(fn["S"][2]["xf"])
        totals["vtx"] += int(fo["S"][2]["vtx"])
        if why:
            bad += 1
            if bad <= show:
                lines = ["frame %d DIFFERS: %s" % (idx, "; ".join(why)), "    " + fo["cfg"]]
                try:
                    lines.append("    " + first_difference(exe_old, exe_new, base, seed, idx, workdir, [x[2 if vertex_only else 0] for x in fo["P"]],
                                                              [x[2 if vertex_only else 0] for x in fn["P"]], vertex_only))
                except Exception as e:  # pragma: no cover
                    lines.append("    (dump failed: %s)" % e)
                report += lines
    if bad:
        report.insert(0, "%d of %d frames differ (showing %d)" % (bad, len(f_old), min(bad, show)))
    return report, totals


def run_maps(old_text, new_text, maps, frames, seed, extra=(), skip=(), markers=DEFAULT_MARKERS, hook=None, cflags=(), fast_math=False,
             strict_counters=False, bench=0, keep=None, log=print, vertex_only=False):
    """Returns (ok, lines). Builds OLD and NEW once, then runs every map in parallel."""
    ctx = tempfile.TemporaryDirectory() if not keep else None
    work = Path(keep) if keep else Path(ctx.name)
    work.mkdir(parents=True, exist_ok=True)
    lines, ok = [], True
    try:
        with concurrent.futures.ThreadPoolExecutor(2) as pool:
            fo = pool.submit(build, old_text, work, "old", extra, skip, markers, hook, cflags, fast_math)
            fn = pool.submit(build, new_text, work, "new", extra, skip, markers, hook, cflags, fast_math)
            exe_old, part_old, names_old = fo.result()
            exe_new, part_new, names_new = fn.result()
        lines.append("extracted %d names OLD, %d NEW (generated: %s, %s)" % (len(names_old), len(names_new), part_old.name, part_new.name))
        added = sorted(set(names_new) - set(names_old))
        if added:
            lines.append("names only in NEW: " + ", ".join(added))
        todo = [(m, bsp_base(m)) for m in maps]
        todo = [(m, b) for m, b in todo if b]
        if not todo:
            return True, lines + ["no BSP data under assets_build/*/bsp for %s: skipped" % ",".join(maps)]
        args = ["--seed", seed, "--frames", frames]
        with concurrent.futures.ThreadPoolExecutor(8) as pool:
            jobs = {(m, w): pool.submit(run_exe, exe, b, args) for m, b in todo for w, exe in (("old", exe_old), ("new", exe_new))}
            for m, b in todo:
                out_old, out_new = jobs[(m, "old")].result(), jobs[(m, "new")].result()
                if " chunks=0 " in out_old.partition("\n")[0] or " chunks=0 " in out_new.partition("\n")[0]:
                    if m == "d40_space" and " chunks=0 " in out_old.partition("\n")[0] and " chunks=0 " in out_new.partition("\n")[0]:
                        lines.append("%s: no chunks (the set the space shots fly through, built without surfaces): nothing on the vertex path, skipped" % m)
                        continue
                    ok = False   # only d40_space is built without surfaces: a zero-chunk set anywhere else is a converter bug
                    lines.append("%s: no chunks (only d40_space may have none)" % m)
                    continue
                report, totals = compare(exe_old, exe_new, b, out_old, out_new, seed, work, strict_counters, vertex_only=vertex_only)
                head = parse_frames(out_old)[0]
                if report:
                    ok = False
                    lines.append("%s: MISMATCH" % m)
                    lines += ["  " + r for r in report]
                else:
                    lines.append("%s: identical, %d frames, %.1f MB of %s, %d submitted vertices; transformed vertices OLD %d NEW %d (%s)" % (
                        m, totals["frames"], totals["bytes"] / 1e6, "vertex words" if vertex_only else "TA words", totals["vtx"], totals["xf_old"], totals["xf_new"], head.split(" ", 2)[2] if head else ""))
        if bench:
            get = lambda s, k: float(re.search(k + r"=([0-9.]+)", s).group(1))
            for m, b in todo:
                best = {"old": None, "new": None}
                for rnd in range(3):   # alternate OLD / NEW so a slow patch of the machine hits both; keep the fastest of each
                    for w, exe in (("old", exe_old), ("new", exe_new)):
                        out = run_exe(exe, b, ["--seed", seed, "--frames", min(frames, 150), "--bench", bench])
                        line = next(l for l in out.splitlines() if l.startswith("BENCH"))
                        if best[w] is None or get(line, "draw_us") < get(best[w], "draw_us"):
                            best[w] = line
                lines.append("%s bench OLD: %s" % (m, best["old"]))
                lines.append("%s bench NEW: %s" % (m, best["new"]))
                lines.append("%s bench NEW/OLD: draw %.3fx  order %.3fx  (label: host x86, relative only; OLD vs OLD noise is about +-3%%)" % (
                    m, get(best["new"], "draw_us") / max(get(best["old"], "draw_us"), 1e-9), get(best["new"], "order_us") / max(get(best["old"], "order_us"), 1e-9)))
    finally:
        if ctx:
            ctx.cleanup()
    return ok, lines


class BspStreamTests(unittest.TestCase):
    def setUp(self):
        if not find_cc():
            self.skipTest("host compiler unavailable")
        if not any(bsp_base(m) for m in DEFAULT_MAPS):
            self.skipTest("assets_build BSPs unavailable")

    def test_old_vs_old_is_deterministic(self):
        try:
            text = read_level("git:HEAD")
        except Exception:
            self.skipTest("no git HEAD level.c")
        ok, lines = run_maps(text, text, DEFAULT_MAPS, 40, 3, strict_counters=True)
        self.assertTrue(ok, "\n".join(lines))
        self.assertTrue(any("identical" in l for l in lines), "\n".join(lines))

    def test_working_tree_matches_head(self):
        try:
            old = read_level("git:HEAD")
        except Exception:
            self.skipTest("no git HEAD level.c")
        ok, lines = run_maps(old, read_level("src/level.c"), DEFAULT_MAPS, 120, 5)
        self.assertTrue(ok, "\n".join(lines))

    def test_pre_merge_pin_matches_working_tree(self):
        """OLD = level.c of PRE_MERGE_REV (before the BSP vertex merge), NEW = the working tree, a10a / a30_a / b30a, 100 random frames each:
        the same vertex words (flags >> 29 == 7), vertex / triangle / budget counters and flashlight sample counters (lumn, lum). The own-box
        cull drops chunks, so polygon headers and the chunk list length are not compared (see --vertex-only in the docs above)."""
        try:
            old = read_level("git:" + PRE_MERGE_REV)
        except Exception:
            self.skipTest("no git commit %s (shallow clone?)" % PRE_MERGE_REV)
        t0 = time.time()
        os.environ["BSP_STREAM_NO_WATER"] = "1"   # XF_WATER changed by intent after the pin (docs/archive/campaign/MAPS.md Water, 2026-10-22): the merge proof draws no water rows
        try:
            # the beam look changed by intent after the pin (F-FLASH-LOOK fffec036, F-FLASH-TUNE 2cc81ecf: DEPARTURE rows): both sides build with the
            # pre-look values (flashlight.h #ifndef), so everything else in the vertex words stays proven identical
            # the clip fan's zero-area guard came after the pin on purpose (#439 RT audit, 2026-11-18: a triangle with no area is a LINE on a real PVR): NEW is read without that one
            # line, so the merge stays proven word identical; the guard has its own tests (test_water_clip_alpha, test_model_no_area)
            new, dropped = re.subn(r"^[ \t]*if \(!sh4der_tri_area_ok\([^\n]*\) continue;[ \t]*\r?\n", "", read_level("src/level.c"), flags=re.M)
            self.assertEqual(dropped, 1, "clip_emit's zero-area guard line moved: update this pin")
            ok, lines = run_maps(old, new, DEFAULT_MAPS, 100, 5, vertex_only=True, cflags=PRE_LOOK_FLASHLIGHT)
        finally:
            del os.environ["BSP_STREAM_NO_WATER"]
        self.assertTrue(ok, "\n".join(lines))
        self.assertEqual(sum("identical, 100 frames" in l for l in lines), sum(1 for m in DEFAULT_MAPS if bsp_base(m)), "\n".join(lines))
        self.assertLess(time.time() - t0, 60.0, "the pinned comparison must stay a quick unit test")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0], formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--old", default="git:HEAD")
    ap.add_argument("--new", default="src/level.c")
    ap.add_argument("--maps", default=",".join(DEFAULT_MAPS))
    ap.add_argument("--frames", type=int, default=300)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--extra", default=os.environ.get("BSP_STREAM_EXTRA", ""))
    ap.add_argument("--skip", default="")
    ap.add_argument("--markers", default=",".join(DEFAULT_MARKERS))
    ap.add_argument("--hook")
    ap.add_argument("--cflags", default="")
    ap.add_argument("--fast-math", action="store_true")
    ap.add_argument("--strict-counters", action="store_true")
    ap.add_argument("--vertex-only", action="store_true", help="compare the vertex words only (flags>>29==7) and not 'order': NEW drops chunks on purpose")
    ap.add_argument("--keep")
    ap.add_argument("--bench", nargs="?", const=20, type=int, default=0)
    a = ap.parse_args(argv)
    try:
        old, new = read_level(a.old), read_level(a.new)
        markers = tuple(x for x in a.markers.split(",")) if a.markers else None
        ok, lines = run_maps(old, new, a.maps.split(","), a.frames, a.seed, a.extra.split(","), a.skip.split(","), markers, a.hook,
                             a.cflags.split(), a.fast_math, a.strict_counters, a.bench, a.keep, vertex_only=a.vertex_only)
    except ExtractError as e:
        print("HARNESS ERROR:", e)
        return 2
    print("\n".join(lines))
    print("RESULT:", "IDENTICAL" if ok else "DIFFERENT")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
