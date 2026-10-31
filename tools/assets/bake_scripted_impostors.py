"""Bake selected cinematic DCN2 clips into bounded, root-relative animated cards.

DCSP index keys: scene << 24 | clip << 16 | model. DCIA blobs contain a 32-byte
header (<4s4H5I), source-rate root quaternions/translations (7f), pose records
(source frame, half size, centre xyz: 5f), then a normal DCIM atlas. Atlas cells
are pose-major, view-minor. Root motion is removed before rasterizing limbs.
See docs/archive/graphics/IMPOSTORS.md for OpenCE evidence and Dreamcast sampling compromises.

  python tools/assets/bake_scripted_impostors.py [--map a10] [--assets DIR] [--preview] [--only-model TAG[,TAG]]
      [--scene x10,x30] [--include-heroes] [--prune-cache] [--json-progress]

Cached clips always join the pack (so it follows the CURRENT cinematic graphs), heroes included; clips that miss the cache
are baked only when selected by --only-model/--scene. Heroes (captain, cyborg) are BAKED only with --include-heroes: the
flag gates baking, never packing. A clip that is neither cached nor selected keeps its card from the existing pack when that
card's graph/model CRCs still match (logged as "reused"); otherwise it is left out and logged. The retail map and textures
are read lazily, on the first cache miss. --prune-cache drops cache files no current clip can reuse.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import struct
import zlib

import numpy as np
from PIL import Image

import bake_impostors as bi
import convert_bitmaps as cbm
from cinematic_markers import quaternion

HEADER = struct.Struct("<4s4H5I")
MAX_POSES = 32
POSE_HZ = 6
CELL = 32
GRID = 16
SIDE = CELL * GRID
# Eight azimuths. Elevation remains a mesh-fallback condition at runtime.
VIEWS = []
for i in range(8):
    angle = i * math.tau / 8
    direction = np.array([math.cos(angle), math.sin(angle), 0.0])
    VIEWS.append((direction, np.array([-direction[1], direction[0], 0.0]), np.array([0., 0., 1.])))
HEROES = ("characters\\captain\\", "characters\\cyborg\\")
HERE_ROOT = Path(__file__).resolve().parents[2]


def decode_clip(graph, clip):
    """Exact quantized DCN2 frames used by anim_orient_base, before interpolation."""
    if graph[:4] != b"DCN2":
        raise ValueError("not DCN2")
    nodes, clips = struct.unpack_from("<HH", graph, 4)
    if not 0 <= clip < clips or not 0 < nodes <= 64:
        raise ValueError("invalid clip or nodes")
    parents = struct.unpack_from(f"<{nodes}h", graph, 64)
    table = 64 + ((nodes * 2 + 3) & ~3)
    name, frames, loop, nxt, kind, offset = struct.unpack_from("<32sHHhHI", graph, table + clip * 48)
    if not frames or kind != 0 or any(p >= n for n, p in enumerate(parents)):
        raise ValueError("invalid base animation")
    flags = graph[offset:offset + nodes]
    defaults = offset + ((nodes + 3) & ~3)
    cursor = defaults + nodes * 20
    rotations = np.empty((frames, nodes, 4))
    positions = np.empty((frames, nodes, 3))
    for frame in range(frames):
        for node in range(nodes):
            rotations[frame, node] = np.array(struct.unpack_from("<4h", graph, defaults + node * 20)) / 32767.0
            positions[frame, node] = struct.unpack_from("<3f", graph, defaults + node * 20 + 8)
            if flags[node] & 1:
                rotations[frame, node] = np.array(struct.unpack_from("<4h", graph, cursor)) / 32767.0
                cursor += 8
            if flags[node] & 2:
                positions[frame, node] = struct.unpack_from("<3f", graph, cursor)
                cursor += 12
    return name.split(b"\0")[0].decode("latin-1"), parents, rotations, positions


def root_basis(model):
    # Halo biped roots use permuted axes. Keep the bind orientation in the atlas
    # so its yaw ring surrounds an upright body, not the skeleton's sideways axes.
    return bi.mat_from(model["nodes"][0][4:8], (0, 0, 0))


def root_track(model, rotations, positions):
    inverse_basis = root_basis(model).T
    return np.array([(*quaternion(bi.mat_from(q, (0, 0, 0)) @ inverse_basis), *p)
                     for q, p in zip(rotations[:, 0], positions[:, 0])])


def root_relative_pose(model, parents, rotations, positions):
    world = []
    for n, parent in enumerate(parents):
        local = bi.mat_from(rotations[n], positions[n])
        world.append(world[parent] @ local if parent >= 0 else local)
    inverse_root = root_basis(model) @ np.linalg.inv(world[0])
    relative = [inverse_root @ matrix for matrix in world]
    posed = dict(model, p=model["p"].copy(), n=model["n"].copy())
    bi.skin_pose(posed, relative, range(len(parents)))
    return posed


def bake_clip(model, textures, graph, clip, model_crc=0, vehicle=False):
    name, parents, rotations, positions = decode_clip(graph, clip)
    if len(parents) != len(model["nodes"]):
        raise ValueError("cinematic graph/model node mismatch")
    frames = len(rotations)
    views = bi.views() if vehicle else VIEWS
    count = min(MAX_POSES, GRID * GRID // len(views),
                max(2 if frames > 1 else 1, math.floor((frames - 1) * POSE_HZ / 30) + 1))
    times = np.unique(np.rint(np.linspace(0, frames - 1, count)).astype(int))
    used = np.unique(np.concatenate([idx.ravel() for _, idx in bi.drawn_pieces(model, textures)]))
    atlas = np.zeros((SIDE, SIDE, 4), np.uint8)
    records = []
    for sample, frame in enumerate(times):
        posed = root_relative_pose(model, parents, rotations[frame], positions[frame])
        points = posed["p"][used]
        centre = (points.min(0) + points.max(0)) / 2
        reach = float(np.linalg.norm(points - centre, axis=1).max())
        half = max(reach, .01) * CELL / (CELL - 2 * bi.GUTTER)
        records.append((float(frame), half, *centre))
        for view, axes in enumerate(views):
            cell = sample * len(views) + view
            y, x = cell // GRID * CELL, cell % GRID * CELL
            atlas[y:y + CELL, x:x + CELL] = bi.render_view(posed, textures, axes, CELL, centre, half)
    if not atlas[..., 3].any():
        raise ValueError(f"empty scripted atlas: {name}")
    image = Image.fromarray(bi.bleed(atlas))
    levels = cbm.mip_chain(image, SIDE)
    texture = cbm.vq_encode([cbm.pack_pixels(np.asarray(lv), cbm.FMT_1555) for lv in levels], cbm.FMT_1555)
    roots = root_track(model, rotations, positions).astype("<f4").tobytes()
    poses = np.asarray(records, dtype="<f4").tobytes()
    roots_at = HEADER.size
    poses_at = roots_at + len(roots)
    atlas_at = (poses_at + len(poses) + 31) & ~31
    table = b"".join(bi.CEL.pack(*d, *r, *u) for d, r, u in views)
    tex_at = (bi.HEADER.size + len(table) + 31) & ~31
    atlas_header = bi.HEADER.pack(b"DCIM", 1, len(views), SIDE, GRID, cbm.FMT_1555,
                                cbm.F_TWIDDLE | cbm.F_VQ | cbm.F_MIPS, len(levels), 0,
                                records[0][1], model["radius"], 0., *records[0][2:], tex_at, len(texture))
    blob = HEADER.pack(b"DCIA", 1, frames, len(times), len(views), atlas_at, roots_at, poses_at,
                       zlib.crc32(graph), model_crc) + roots + poses
    blob += bytes(atlas_at - len(blob)) + atlas_header + table
    blob += bytes(atlas_at + tex_at - len(blob)) + texture
    return blob, image, dict(name=name, frames=frames, poses=len(times), views=len(views), bytes=len(blob),
                            pose_hz=round((len(times) - 1) * 30 / max(1, frames - 1), 3))


CLI_MARK = b"# ---" + b" command line"


def render_source(path):
    """A module's source up to its command-line section: option parsing never invalidates baked clips."""
    data = Path(path).read_bytes()
    cut = data.find(CLI_MARK)
    return data if cut < 0 else data[:cut]


# --- command line (not part of the cache fingerprint: only code above this line can change a baked clip) ---


def cache_fingerprint(root):
    """Invalidate on converter/renderer change as well as source graphs/models/textures."""
    version = b"".join(render_source(p) for p in (Path(__file__), Path(bi.__file__), Path(cbm.__file__),
                                                Path(__file__).with_name("cinematic_markers.py"),
                                                Path(__file__).with_name("cortana_card.py")))
    version += (Path(root) / "bitmaps.pak").read_bytes()
    return hashlib.sha256(version).digest()


def clip_digest(fingerprint, model_blob, graph, clip):
    return hashlib.sha256(fingerprint + model_blob + graph + struct.pack("<I", clip)).hexdigest()


def existing_pack(path):
    """{packed key: blob} of an existing DCSP pack; {} when it is missing or unreadable."""
    try:
        data = Path(path).read_bytes()
        if data[:4] != b"DCSP":
            return {}
        return {key: data[off:off + size] for key, off, size in
                struct.iter_unpack("<III", data[8:8 + 12 * struct.unpack_from("<I", data, 4)[0]])
                if off + size <= len(data)}
    except (OSError, struct.error):
        return {}


def pack_matches(blob, graph, model):
    """True when a packed DCIA card was baked from exactly this cinematic graph and model."""
    if len(blob) < HEADER.size:
        return False
    head = HEADER.unpack_from(blob)
    return head[0] == b"DCIA" and head[8] == zlib.crc32(graph) and head[9] == zlib.crc32(model)


def reused_info(blob, previous):
    head = HEADER.unpack_from(blob)
    info = dict(name="", frames=head[2], poses=head[3], views=head[4], bytes=len(blob))
    if previous:
        info.update({k: v for k, v in previous.items() if k not in ("scene", "model", "clip", "path")})
    info["bytes"] = len(blob)
    return info


def parse_scenes(text):
    """'x10,x30' / '0,2' -> {0, 2}."""
    names = ("x10", "x20", "x30")
    out = set()
    for part in (text or "").split(","):
        part = part.strip()
        if part:
            out.add(names.index(part) if part in names else int(part))
    return out


def main(argv=None):
    """Run the bake; bake_impostors.SS (lowered for scripted cards) is restored for in-process callers."""
    saved = bi.SS
    try:
        return _main(argv)
    finally:
        bi.SS = saved


def _main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--map", default="a10")
    parser.add_argument("--assets", type=Path, help="asset root (default assets_build/<map>)")
    parser.add_argument("--preview", action="store_true")
    parser.add_argument("--only-model", help="comma-separated model tags to bake; other clips join the pack only if already cached")
    parser.add_argument("--scene", help="comma-separated scenes to bake (x10,x20,x30 or 0,1,2)")
    parser.add_argument("--include-heroes", action="store_true",
                        help="allow BAKING captain/cyborg clips (needed for them to be cards in cutscenes); "
                             "already cached hero clips join the pack with or without it")
    parser.add_argument("--prune-cache", action="store_true", help="delete cache files no current graph/model/clip can reuse")
    parser.add_argument("--json-progress", action="store_true",
                        help="one JSON object per line on stdout (stage, model, clip, done, total, status); log text on stderr")
    args = parser.parse_args(argv)
    from cutscene_baking import Progress
    progress = Progress(args.json_progress)
    root = args.assets or HERE_ROOT / "assets_build" / args.map
    only = {int(t) for t in args.only_model.split(",") if t.strip()} if args.only_model else None
    scenes = parse_scenes(args.scene) or None
    graphs = bi.read_anims(root / "campaign/cinematic_anims.pak")
    if not graphs:
        raise ValueError("build cinematics before scripted impostors")
    raw = (root / "models.pak").read_bytes()
    models = {tag: raw[off:off + size] for tag, off, size in
              struct.iter_unpack("<III", raw[8:8 + 12 * struct.unpack_from('<I', raw, 4)[0]])}
    # Model paths come from models.json, so a run where every clip is cached never needs the retail map or the textures.
    names = {int(r["tag"]): r["name"] for r in json.loads((root / "models.json").read_text(encoding="utf-8"))}
    cache = root / "scripted_impostor_cache"
    cache.mkdir(exist_ok=True)
    fingerprint = cache_fingerprint(root)
    bi.SS = 2

    def excluded(path):
        return any(e in path for e in bi.EXCLUDE)

    def hero_blocked(path):   # may be packed from the cache, never baked, without --include-heroes
        return not args.include_heroes and any(h in path for h in HEROES)

    old_pack = existing_pack(root / "campaign/scripted_impostors.pak")
    try:
        old_report = {(r["scene"], r["model"], r["clip"]): r
                      for r in json.loads((root / "campaign/scripted_impostors.json").read_text())}
    except (OSError, ValueError, KeyError, TypeError):
        old_report = {}

    def selected(scene, tag):
        return (only is None or tag in only) and (scenes is None or scene in scenes)

    # Every clip of every graph is planned: cached ones always join the pack (so it matches the CURRENT graphs),
    # uncached ones are baked only when selected.
    plan, live = [], set()
    for key, graph in sorted(graphs.items()):
        scene, tag = key >> 16, key & 65535
        if scene > 255:
            raise ValueError("scene key overflow")
        path = names.get(tag, "")
        for clip in range(struct.unpack_from("<H", graph, 6)[0]):
            if clip > 255:
                raise ValueError("clip key overflow")
            digest = clip_digest(fingerprint, models[tag], graph, clip)
            packed_key = scene << 24 | clip << 16 | tag
            target = cache / f"{packed_key:08x}-{digest}.bin"
            live.add(target.stem)
            if excluded(path):
                continue
            plan.append((scene, tag, clip, path, packed_key, target, graph, hero_blocked(path)))
    total = sum(1 for scene, tag, _c, _p, _k, _t, _g, blocked in plan if selected(scene, tag) and not blocked)
    state = {"source": None, "tint": None}

    def source():   # the retail map is only opened on the first cache miss
        if state["source"] is None:
            import halotags as ht
            try:
                state["source"] = ht.load_map(args.map)
            except (OSError, SystemExit) as e:   # halotags/xiso exit on an unset image and open() fails on a bad path
                raise SystemExit(f"cannot read the retail map for model textures ({e}): mount it or fix HALO_XISO "
                                 "in config/config.local") from e
            state["tint"] = cbm.tint_table(state["source"])
        return state["source"], state["tint"]

    rows, report, done = [], [], 0
    textures_for = {}
    reused, omitted = 0, []
    for scene, tag, clip, path, packed_key, target, graph, blocked in plan:
        info_path, skip_path = target.with_suffix(".json"), target.with_suffix(".skip")
        want = selected(scene, tag) and not blocked
        if skip_path.exists():
            if want:
                done += 1
                progress.emit("scripted", model=tag, clip=clip, done=done, total=total, status="skipped", scene=scene)
            continue
        hit = target.exists() and info_path.exists() and (not (args.preview and want) or target.with_suffix(".png").exists())
        if hit:
            blob, info = target.read_bytes(), json.loads(info_path.read_text())
            status = "cached"
        elif not want:
            # Not cached and not to be baked now: keep the card the existing pack already holds for it, if that card
            # still belongs to this graph and model. (It may predate the current renderer; that beats dropping the clip.)
            blob = old_pack.get(packed_key)
            if blob is None or not pack_matches(blob, graph, models[tag]):
                if blob is not None or not blocked:
                    omitted.append(f"{scene}:{tag}:{clip}")
                continue
            info = reused_info(blob, old_report.get((scene, tag, clip)))
            status = "reused"
            reused += 1
        else:
            progress.emit("scripted", model=tag, clip=clip, done=done, total=total, status="baking", scene=scene)
            if path == "characters\\cortana\\cortana":   # one additive 256 px front view per pose (cortana_card.py)
                import cortana_card
                if tag not in textures_for:
                    model = bi.parse_dcmd(models[tag], cinematic=True)
                    textures_for[tag] = (model, cortana_card.load_textures(root, model))
                model, textures = textures_for[tag]
                blob, image, info = cortana_card.clip_card(model, textures, graph, clip, zlib.crc32(models[tag]))
                target.write_bytes(blob)
                info_path.write_text(json.dumps(info))
                if args.preview:
                    image.save(target.with_suffix(".png"))
                rows.append((packed_key, blob))
                report.append(dict(scene=scene, model=tag, clip=clip, path=path, **info))
                done += 1
                progress.emit("scripted", model=tag, clip=clip, done=done, total=total, status="baked", scene=scene, bytes=len(blob))
                progress.log(f"scene {scene} model {tag} clip {clip}: baked {info}")
                continue
            src, tint = source()
            if tag not in textures_for:
                model = bi.parse_dcmd(models[tag], cinematic=True)
                textures_for[tag] = (model, bi.load_textures(src, model, tint))
            model, textures = textures_for[tag]
            if not bi.drawn_pieces(model, textures):
                skip_path.write_text("no opaque textured surface\n")   # the next run skips it without loading textures
                done += 1
                progress.emit("scripted", model=tag, clip=clip, done=done, total=total, status="skipped", scene=scene)
                continue
            blob, image, info = bake_clip(model, textures, graph, clip, zlib.crc32(models[tag]),
                                          vehicle=path.startswith("vehicles\\"))
            target.write_bytes(blob)
            info_path.write_text(json.dumps(info))
            if args.preview:
                image.save(target.with_suffix(".png"))
            status = "baked"
        rows.append((packed_key, blob))
        report.append(dict(scene=scene, model=tag, clip=clip, path=path, **info))
        if want:
            done += 1
            progress.emit("scripted", model=tag, clip=clip, done=done, total=total, status=status, scene=scene,
                          bytes=len(blob))
        progress.log(f"scene {scene} model {tag} clip {clip}: {status} {info}")
    if omitted:
        progress.log(f"WARNING: {len(omitted)} clips are neither cached for the current renderer nor in the existing pack, "
                     f"so they are not in the new pack (run a full profile-bake): " + ", ".join(omitted[:20])
                     + (" ..." if len(omitted) > 20 else ""))
    output = root / "campaign/scripted_impostors.pak"
    temporary = output.with_suffix(".tmp")
    temporary.write_bytes(b"DCSP" + bi.pack(rows)[4:])
    temporary.replace(output)
    output.with_suffix(".json").write_text(json.dumps(report, indent=2))
    pruned = 0
    if args.prune_cache:
        for entry in cache.iterdir():
            if entry.suffix in (".bin", ".json", ".png", ".skip") and entry.stem not in live:
                entry.unlink()
                pruned += 1
    progress.log(f"{len(rows)} scripted cards ({reused} reused from the previous pack), {output.stat().st_size / 1048576:.2f} MB"
                 + (f", pruned {pruned} stale cache files" if args.prune_cache else ""))
    progress.emit("done", done=done, total=total, status="ok", cards=len(rows), pruned=pruned)


if __name__ == "__main__":
    main()
