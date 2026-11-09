"""Selected source cinematic clips, decoded offline and mapped to model nodes.

DCAP entries use (scene << 16) | model tag. Each entry is a normal DCN2 graph
whose node order matches the DCMD model, so the runtime uses an identity rig map.
Only clips actually requested by the compiled scripts are included.
"""
import copy
import json
import math
import struct

import numpy as np

import anim_lib as al
from convert_anims import bake_values
from convert_collision import read_pak
import halotags as ht


WORLD_RELATIVE_BIT = 1   # OpenCE models/model_animation_definitions.h:34 (after _animation_compressed_bit)


class Catalog:
    def __init__(self, root, map_name="a10"):
        self.root = root
        self.map_name = map_name   # whose tags (the model nodes) write() reads; the imported actor library is a10's (custom_models)
        self.tags = read_pak(root)
        self.graphs = {}
        self.requested = {}

    def graph(self, tag, decode=False):
        if tag not in self.graphs or (decode and not self.graphs[tag][2]):
            if tag not in self.tags:
                raise ValueError(f"cinematic graph {tag} absent from tags.pak")
            nodes, animations = al.load_antr(self.tags[tag][1], decode_compressed=decode)
            self.graphs[tag] = nodes, animations, decode
        return self.graphs[tag][:2]

    def request(self, scene, model, graph, name):
        _, animations = self.graph(graph)
        source = next((a for a in animations if a.name.lower() == name.lower()), None)
        if source is None or not source.frames:
            raise ValueError(f"cinematic animation missing: graph {graph}, {name!r}")
        clips = self.requested.setdefault((scene, model), [])
        key = graph, source.name
        if key not in clips:
            clips.append(key)
        return clips.index(key), source.frames

    def world_relative(self, graph, name):
        """#105: the clip's world relative flag (OpenCE model_animation_definitions.h:34 _animation_world_relative_bit = 1, objects.c:2677): node 0 is in world space."""
        _, animations = self.graph(graph)
        source = next((a for a in animations if a.name.lower() == name.lower()), None)
        return bool(source is not None and source.flags & (1 << WORLD_RELATIVE_BIT))

    def net_turn(self, graph, name, start=0):
        """#144 DEPARTURE (src/cinematic.h animation_turn): the clip's net node 0 turn about +z, radians, from frame `start` to its last frame (the rotation
        R_last R_start^T in the src/anim.c anim_mat_from convention); None for a world relative clip (#105: node 0 is in world space) or one with no rotations."""
        if self.world_relative(graph, name):
            return None
        _, animations = self.graph(graph, True)
        source = next((a for a in animations if a.name.lower() == name.lower()), None)
        if source is None or source.rot is None or not source.frames:
            return None
        def matrix(q):
            x, y, z, w = (float(v) for v in q)
            n2 = x * x + y * y + z * z + w * w
            s = 2.0 / n2 if n2 > 1e-12 else 0.0
            X, Y, Z = s * x, s * y, s * z
            wx, wy, wz, xx, xy, xz, yy, yz, zz = w * X, w * Y, w * Z, x * X, x * Y, x * Z, y * Y, y * Z, z * Z
            return np.array([(1 - (yy + zz), xy - wz, xz + wy), (xy + wz, 1 - (xx + zz), yz - wx), (xz - wy, yz + wx, 1 - (xx + yy))]).T
        d = matrix(source.rot[-1, 0]) @ matrix(source.rot[min(start, source.frames - 1), 0]).T
        return math.atan2(d[1, 0] - d[0, 1], d[0, 0] + d[1, 1])

    def write(self, path):
        source_map = ht.load_map(self.map_name)
        tags = {t.index: t for t in source_map.tags}
        rows, blobs, report = [], bytearray(), []
        import custom_models as custom
        library = custom.Library() if self.map_name == "a10" else None   # its tag numbers follow a10's retail tags
        for (scene, model), requests in sorted(self.requested.items()):
            donor = library.donor_of(model) if library and library.exists() else None   # an imported actor has the donor's nodes
            nodes = tags[donor if donor is not None else model].node["nodes"]
            hierarchy = [(n["name"], n["parent node index"]) for n in nodes]
            clips = []
            for graph, name in requests:
                source_nodes, animations = self.graph(graph, True)
                source = next(a for a in animations if a.name == name)
                if source.data is None:
                    raise ValueError(f"cinematic animation undecodable: {graph} {name}")
                source_by_name = {n: i for i, (n, _) in enumerate(source_nodes)}
                clip = copy.copy(source)
                clip.rot = np.empty((source.frames, len(nodes), 4), np.float32)
                clip.pos = np.empty((source.frames, len(nodes), 3), np.float32)
                for i, node in enumerate(nodes):
                    index = source_by_name.get(node["name"])
                    if index is None:
                        clip.rot[:, i] = node["default rotation"]
                        clip.pos[:, i] = node["default translation"]
                    else:
                        parent = node["parent node index"]
                        source_parent = source_nodes[index][1]
                        if parent >= 0 and source_parent >= 0 and nodes[parent]["name"] != source_nodes[source_parent][0]:
                            raise ValueError(f"cinematic skeleton parent mismatch: {model} {node['name']}")
                        clip.rot[:, i] = source.rot[:, index]
                        clip.pos[:, i] = source.pos[:, index]
                # Clip indices refer to this exact selected list; next-permutation
                # links are not a cinematic transition and must not redirect it.
                clip.next = -1
                clip.type = 0
                clip.loop = 0
                clips.append(clip)
            graph_blob, _, _ = bake_values(hierarchy, clips)
            while len(blobs) % 32:
                blobs.append(0)
            rows.append(((scene << 16) | model, len(blobs), len(graph_blob)))
            blobs.extend(graph_blob)
            report.append(dict(scene=scene, model=model, bytes=len(graph_blob),
                               clips=[dict(graph=g, name=n, index=i, frames=clips[i].frames)
                                      for i, (g, n) in enumerate(requests)]))
        start = (8 + len(rows) * 12 + 31) & ~31
        output = bytearray(struct.pack("<4sI", b"DCAP", len(rows)))
        for key, offset, size in rows:
            output.extend(struct.pack("<3I", key, start + offset, size))
        output.extend(bytes(start - len(output)))
        output.extend(blobs)
        path.write_bytes(output)
        path.with_suffix(".json").write_text(json.dumps(report, indent=2), encoding="utf-8")
        print(f"cinematic_anims.pak: {len(rows)} model/scene graphs, {len(output) / 1048576:.2f} MB")
