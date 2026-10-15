"""Bake selected cinematic DCN2 clips into bounded, root-relative animated cards.

DCSP index keys: scene << 24 | clip << 16 | model. DCIA blobs contain a 32-byte
header (<4s4H5I), source-rate root quaternions/translations (7f), pose records
(source frame, half size, centre xyz: 5f), then a normal DCIM atlas. Atlas cells
are pose-major, view-minor. Root motion is removed before rasterizing limbs.
See docs/IMPOSTORS.md for OpenCE evidence and Dreamcast sampling compromises.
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


def main():
    import halotags as ht
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--map", default="a10")
    parser.add_argument("--preview", action="store_true")
    args = parser.parse_args()
    root = ht.ROOT / "assets_build" / args.map
    graphs = bi.read_anims(root / "campaign/cinematic_anims.pak")
    if not graphs:
        raise ValueError("build cinematics before scripted impostors")
    raw = (root / "models.pak").read_bytes()
    models = {tag: raw[off:off + size] for tag, off, size in
              struct.iter_unpack("<III", raw[8:8 + 12 * struct.unpack_from('<I', raw, 4)[0]])}
    source = ht.load_map(args.map)
    tint = cbm.tint_table(source)
    cache = root / "scripted_impostor_cache"
    cache.mkdir(exist_ok=True)
    # Invalidate on converter/renderer change as well as source graphs/models/textures.
    version = b"".join(p.read_bytes() for p in (Path(__file__), Path(bi.__file__), Path(cbm.__file__),
                                              Path(__file__).with_name("cinematic_markers.py")))
    version += (root / "bitmaps.pak").read_bytes()
    fingerprint = hashlib.sha256(version).digest()
    rows, report = [], []
    bi.SS = 2
    for key, graph in sorted(graphs.items()):
        scene, tag = key >> 16, key & 65535
        path = source.tags[tag].path
        if any(excluded in path for excluded in (*bi.EXCLUDE, *HEROES)):
            continue
        if scene > 255:
            raise ValueError("scene key overflow")
        model = bi.parse_dcmd(models[tag], cinematic=True)
        textures = bi.load_textures(source, model, tint)
        if not bi.drawn_pieces(model, textures):
            continue
        for clip in range(struct.unpack_from("<H", graph, 6)[0]):
            if clip > 255:
                raise ValueError("clip key overflow")
            packed_key = scene << 24 | clip << 16 | tag
            digest = hashlib.sha256(fingerprint + models[tag] + graph + struct.pack("<I", clip)).hexdigest()
            target = cache / f"{packed_key:08x}-{digest}.bin"
            info_path = target.with_suffix(".json")
            if target.exists() and info_path.exists() and (not args.preview or target.with_suffix('.png').exists()):
                blob, info = target.read_bytes(), json.loads(info_path.read_text())
            else:
                blob, image, info = bake_clip(model, textures, graph, clip, zlib.crc32(models[tag]),
                                              vehicle=path.startswith("vehicles\\"))
                target.write_bytes(blob)
                info_path.write_text(json.dumps(info))
                if args.preview:
                    image.save(target.with_suffix(".png"))
            rows.append((packed_key, blob))
            report.append(dict(scene=scene, model=tag, clip=clip, path=path, **info))
            print(f"scene {scene} model {tag} clip {clip}: {info}", flush=True)
    output = root / "campaign/scripted_impostors.pak"
    temporary = output.with_suffix(".tmp")
    temporary.write_bytes(b"DCSP" + bi.pack(rows)[4:])
    temporary.replace(output)
    output.with_suffix(".json").write_text(json.dumps(report, indent=2))
    print(f"{len(rows)} scripted cards, {output.stat().st_size / 1048576:.2f} MB", flush=True)


if __name__ == "__main__":
    main()
