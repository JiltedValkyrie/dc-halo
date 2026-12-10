#!/usr/bin/env python3
"""A Halo 2 weapon's first person animations, baked for the Dreamcast first person view of a multiplayer map.

  python tools/assets/h2_fp_anims.py <halo 2 map> [weapon kind and name, default rifle battle_rifle]     (prints the clip sizes and a round-trip check)

What the game needs (src/level.c load_viewmodel, src/fp_weapon.c): one animation graph per weapon (a 'DCN2' blob, tools/assets/convert_anims.py) with the clips in
fixed slots, a map that ties the gun model's nodes to graph nodes, and a map that ties the shared Chief's hands (characters\\cyborg\\fp\\fp, 37 nodes) to the same
graph. The weapon's three pieces live in anims.pak under three keys (tools/assets/fp_rigs.py): the graph under 0x80000000 | its id, the gun map under the gun model's
tag, the hands map under 0x40000000 | the gun model's tag.

Why no retargeting. Halo 2's first person arm rig is the same rig as the Dreamcast hands: 37 nodes in the same order with the same parents, and the bind pose of every
node lands on the same position (checked by bind_check(): the largest difference is 0). So every clip transfers node for node. Two differences are handled here:
Halo 2's quaternions are the plain ones where the game stores the conjugate (src/anim.c anim_mat_from), and a quaternion and its negative are the same turn but the
game blends clips linearly, so each node keeps one sign (the one closest to its bind turn, the identity for an overlay) and stays continuous inside a clip.

The graph has 41 nodes: the 37 arm nodes, then the weapon's own nodes (gun, magazine, ophandle, safety for the battle rifle). Halo 2's camera_control node is dropped.
The gun model's nodes are named after the weapon's world model, whose bind pose is the bind of the weapon nodes here (gun at the origin, the others at fixed offsets).

Clips kept (the slot numbers are src/anim.h ANIM_SLOT_*): idle 0, moving 3 (overlay), overlays 4 (the 9 look and move overlays), reload empty 7, reload full 8, ready
10, put away 11, melee 13, primary fire 2 (the first fire variant). Left out: the other fire variants, posing, sprint, throw grenade (the game has no slot for sprint, and
the grenade throw is not played with a first person arm clip in multiplayer)."""
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_anims  # noqa: E402
import h2_codecs  # noqa: E402
import h2_cortana_anims as ca  # noqa: E402
import h2_weapon  # noqa: E402
import h2map  # noqa: E402

FP_ARMS = "objects\\characters\\masterchief\\fp\\fp"
HAND_NODES = h2_weapon.HAND_NODES
SLOTS = {   # first person weapon animation slot -> the Halo 2 clip
    0: "first_person:idle", 2: "first_person:fire_1:var1", 3: "first_person:moving", 4: "first_person:overlays", 7: "first_person:reload_empty",
    8: "first_person:reload_full", 10: "first_person:ready", 11: "first_person:put_away", 13: "first_person:melee_strike_1",
}
CONJUGATE = np.array([-1.0, -1.0, -1.0, 1.0])


def graph_nodes(mp: h2map.H2Map, graph: str) -> tuple:
    """-> (names, parents) of the graph's nodes without camera_control (it is the last node and nothing hangs from it)."""
    o = mp.tag_offset("jmad", graph)
    n, no = mp.block(o, 0x0C)
    names = [mp.sid(mp.u32(no + 32 * k)) for k in range(n)]
    parents = [struct.unpack_from("<h", mp.m, no + 32 * k + 8)[0] for k in range(n)]   # node row: name sid, then next sibling, first child, parent (s16 each)
    keep = [k for k, name in enumerate(names) if name != h2_weapon.NO_NODE]
    assert keep == list(range(len(keep))), "camera_control is not the last node"
    return [names[k] for k in keep], [parents[k] for k in keep]


def render_model_binds(mp: h2map.H2Map, tag: str) -> tuple:
    """a render model's node names, parents and local bind (plain quaternions xyzw, translations)"""
    o = mp.tag_offset("mode", tag)
    n, no = mp.block(o, 0x48)
    names, parents, rot, pos = [], [], [], []
    for k in range(n):
        b = no + 0x60 * k
        names.append(mp.sid(mp.u32(b)))
        parents.append(struct.unpack_from("<h", mp.m, b + 4)[0])
        pos.append(struct.unpack_from("<3f", mp.m, b + 0xC))
        rot.append(struct.unpack_from("<4f", mp.m, b + 0x18))
    return names, parents, np.array(rot, np.float64), np.array(pos, np.float64)


def bind_check(mp: h2map.H2Map, ce_hand_bind_world: np.ndarray) -> float:
    """the largest distance between a Halo 2 arm node's bind position and the Dreamcast hands' (both worlds, shape (37, 3)); 0.0 means the rigs are the same."""
    names, parents, rot, pos = render_model_binds(mp, FP_ARMS)
    wr, wp = ca.fk(parents, ca.quat_to_mat(rot)[None], pos[None])
    return float(np.abs(wp[0][:HAND_NODES] - ce_hand_bind_world).max())


def same_turn(q: np.ndarray, ref: np.ndarray) -> np.ndarray:
    """q (F, 4) with each frame the sign closest to ref, then continuous from frame to frame (the same turns, one sign)."""
    q = q * np.where((q @ ref) < 0, -1.0, 1.0)[:, None]
    for f in range(1, len(q)):
        if q[f] @ q[f - 1] < 0:
            q[f] = -q[f]
    return q


class Baker:
    """One weapon: reads the graph and the world model's bind once, bakes the clips."""

    def __init__(self, mp: h2map.H2Map, kind: str, name: str, model_tag: str):
        self.mp = mp
        self.graph = h2_weapon.FP_GRAPH.format(kind=kind, name=name)
        self.names, self.parents = graph_nodes(mp, self.graph)
        self.count = len(self.names)
        hand_names, _, hand_rot, hand_pos = render_model_binds(mp, FP_ARMS)
        if hand_names != self.names[:HAND_NODES]:
            raise ValueError(f"{self.graph}: the arm nodes are not the Halo 2 first person arm rig's")
        w_names, w_parents, w_rot, w_pos = render_model_binds(mp, model_tag)
        self.model_names = w_names
        self.bind_rot = np.zeros((self.count, 4))
        self.bind_pos = np.zeros((self.count, 3))
        self.bind_rot[:HAND_NODES], self.bind_pos[:HAND_NODES] = hand_rot, hand_pos
        self.bind_rot[HAND_NODES:, 3] = 1.0
        for i, n in enumerate(w_names):   # a weapon node the world model has: its bind (the gun itself is placed by the clips)
            g = self.names.index(n) if n in self.names else None
            if g is not None and g >= HAND_NODES:
                self.bind_rot[g], self.bind_pos[g] = w_rot[i], w_pos[i]
        missing = [n for n in w_names if n not in self.names]
        if missing:
            raise ValueError(f"{model_tag}: nodes {missing} are not in {self.graph}")
        self.decoded = {}

    def clip(self, name: str) -> dict:
        if name.endswith(":var1") and not any(a["name"] == name for a in h2_codecs.elements(self.mp, self.graph)):   # #530: a graph with one fire clip names it without the variant (the SMG's first_person:fire_1)
            name = name[:-len(":var1")]
        if name not in self.decoded:
            self.decoded[name] = h2_codecs.decode(self.mp, self.graph, name)
        return self.decoded[name]

    def tracks(self, name: str, fallback: dict | None = None) -> tuple:
        """-> (rot (F, N, 4) in the game's store, pos (F, N, 3), animated rot flags, animated pos flags)"""
        c = self.clip(name)
        F = c["frames"]
        rot = np.repeat(self.bind_rot[None], F, 0)
        pos = np.repeat(self.bind_pos[None], F, 0)
        if fallback is not None:   # a weapon node this clip does not move stays where the clip the weapon rests in puts it
            for n in range(HAND_NODES, self.count):
                if n not in c["rot"] and n in fallback["rot"]:
                    rot[:, n] = fallback["rot"][n][0]
                if n not in c["pos"] and n in fallback["pos"]:
                    pos[:, n] = fallback["pos"][n][0]
        rflags = np.zeros(self.count, bool)
        pflags = np.zeros(self.count, bool)
        for n, v in c["rot"].items():
            if n < self.count:
                rot[:, n], rflags[n] = v, True
        for n, v in c["pos"].items():
            if n < self.count:
                pos[:, n], pflags[n] = v, True
        rot = rot / np.linalg.norm(rot, axis=2, keepdims=True)   # the decoded 16-bit quaternions are unit to about 1e-5; the game blends them as they are
        overlay = c["type"] == 1
        ref_identity = np.array([0.0, 0.0, 0.0, 1.0])
        out = np.zeros_like(rot)
        for n in range(self.count):
            ref = ref_identity if overlay else (self.bind_rot[n] if self.bind_rot[n] @ self.bind_rot[n] > 0 else ref_identity)
            out[:, n] = same_turn(rot[:, n] * CONJUGATE, ref * CONJUGATE)
        return out, pos, rflags, pflags

    def bake(self) -> tuple:
        """-> (DCN2 blob, the slot table, report rows)"""
        idle = self.clip(SLOTS[0])
        clips, rows, slots = [], [], [-1] * convert_anims.SLOTS
        tracks = []
        for slot, cname in SLOTS.items():
            c = self.clip(cname)
            rot, pos, rflags, pflags = self.tracks(cname, idle)
            twin = next((i for i, (r, p, t) in enumerate(tracks) if t == c["type"] and r.shape == rot.shape and np.array_equal(r, rot)
                         and np.abs(p - pos).max() < 1e-5), None)   # Halo 2's reload full and reload empty are one clip to 1e-7: stored once
            tracks.append((rot, pos, c["type"]))
            if twin is not None:
                slots[slot] = slots[list(SLOTS)[twin]]
                continue
            k = ca.Clip(cname.split(":", 1)[1].replace(":", " "), rot, pos, loop=c["loop"])
            k.type = c["type"]
            k.rot_flags, k.pos_flags = rflags, pflags
            slots[slot] = len(clips)
            clips.append(k)
        nodes = list(zip(self.names, self.parents))
        blob, count, _ = convert_anims.bake_values(nodes, clips, slots, tag_flags=True)
        for i, k in enumerate(clips):
            rows.append(dict(slot=[s for s, v in enumerate(slots) if v == i][0], name=k.name, frames=k.frames, type=k.type))
        return blob, slots, rows

    def gun_map(self) -> bytes:
        """the DCAR rows' map: each node of the weapon's world model -> its graph node"""
        return bytes(self.names.index(n) for n in self.model_names)

    def hands_map(self) -> bytes:
        """the shared hands (37 nodes, the same order as the arm rig) -> graph nodes 0..36"""
        return bytes(range(HAND_NODES))


def dcar(antr_tag: int, mapping: bytes) -> bytes:
    raw = struct.pack("<4sIHH", b"DCAR", antr_tag, len(mapping), 0) + mapping
    return raw + b"\0" * (-len(raw) % 4)


def read_clip(blob: bytes, clip: int) -> tuple:
    """one baked clip -> (rotations (F, N, 4), translations (F, N, 3), node flags), the game's data layout (convert_anims.bake_values)"""
    g = ca.read_graph(blob)
    c = g["clips"][clip]
    nn, off = g["nodes"], c["offset"]
    flags = blob[off:off + nn]
    d = off + (-(-nn // 4) * 4)
    rot0 = np.array([struct.unpack_from("<4h", blob, d + 20 * n) for n in range(nn)], np.float64) / 32767.0
    pos0 = np.array([struct.unpack_from("<3f", blob, d + 20 * n + 8) for n in range(nn)], np.float64)
    d += 20 * nn
    rot = np.tile(rot0[None], (c["frames"], 1, 1))
    pos = np.tile(pos0[None], (c["frames"], 1, 1))
    for f in range(c["frames"]):
        for n in range(nn):
            if flags[n] & 1:
                rot[f, n] = np.array(struct.unpack_from("<4h", blob, d), np.float64) / 32767.0
                d += 8
            if flags[n] & 2:
                pos[f, n] = struct.unpack_from("<3f", blob, d)
                d += 12
    return rot, pos, flags


def verify(blob: bytes, baker: Baker, slots: list) -> list:
    """every baked clip read back against Halo 2's own values: the worst turn (degrees) and shift (world units) of any node, and, for the base clips, how far the
    gun node ends up from where Halo 2's arm chain puts it (forward kinematics of both, in the game's frame)."""
    out = []
    for slot, cname in SLOTS.items():
        rot, pos, flags = read_clip(blob, slots[slot])
        want_rot, want_pos, rflags, pflags = baker.tracks(cname, baker.clip(SLOTS[0]))
        if baker.clip(cname)["type"] == 1:   # an overlay keeps only the nodes the clip moves: the rest is not applied
            keep = rflags
        else:
            keep = np.ones(baker.count, bool)
        dots = np.abs(np.einsum("fnc,fnc->fn", rot / np.linalg.norm(rot, axis=2, keepdims=True), want_rot))[:, keep]   # the 16-bit store is unit to 2e-5: compare the turn
        turn = float(np.degrees(2 * np.arccos(np.clip(dots.min(), 0, 1))))
        shift = float(np.abs(pos - want_pos)[:, np.array(pflags if baker.clip(cname)["type"] == 1 else np.ones(baker.count, bool))].max()) if pflags.any() or baker.clip(cname)["type"] == 0 else 0.0
        row = dict(slot=slot, clip=cname, turn_deg=round(turn, 3), shift=round(shift, 6))
        if baker.clip(cname)["type"] == 0:
            wr, wp = ca.fk(baker.parents, ca.quat_to_mat(rot * CONJUGATE), pos)
            er, ep = ca.fk(baker.parents, ca.quat_to_mat(want_rot * CONJUGATE), want_pos)
            row["gun_world_shift"] = round(float(np.abs(wp[:, HAND_NODES] - ep[:, HAND_NODES]).max()), 6)
        out.append(row)
    return out


GRAPH_KEY, ARMS_KEY = 0x80000000, 0x40000000   # anims.pak keys (tools/assets/fp_rigs.py): the graph, and the hands' map over the gun model's tag


def pak_rows(mp: h2map.H2Map, kind: str, name: str, fp_model_tag: int, antr_tag: int) -> tuple:
    """-> ({anims.pak key: blob}, the ticks of the first person slots (frame counts, src/weapon.h WFP_*), the melee clip's frame count). Three rows: the graph, the gun's node map under the gun
    model's tag, the hands' node map under ARMS_KEY | the gun model's tag."""
    b = Baker(mp, kind, name, f"objects\\weapons\\{kind}\\{name}\\{name}")
    blob, slots, rows = b.bake()
    frames = {r["slot"]: r["frames"] for r in rows}
    for slot, clip in enumerate(slots):   # a slot that shares a clip (reload full = reload empty) has the same frame count
        if clip >= 0 and slot not in frames:
            frames[slot] = next(r["frames"] for r in rows if slots[r["slot"]] == clip)
    melee_ticks = frames.get(13, 0)   # the melee swing's frame count (slot 13)
    ticks = [0] * 12   # WFP_RELOAD_EMPTY, RELOAD_FULL, OVERHEATED, READY, PUT_AWAY, OVERCHARGED, ...: items/weapons.h slots 7, 8, 9, 10, 11, 12, ...
    for wfp, slot in ((0, 7), (1, 8), (3, 10), (4, 11)):
        ticks[wfp] = frames.get(slot, 0)
    return {GRAPH_KEY | antr_tag: blob, fp_model_tag: dcar(antr_tag, b.gun_map()), ARMS_KEY | fp_model_tag: dcar(antr_tag, b.hands_map())}, ticks, melee_ticks


def add_rows(archive: bytes, rows: dict) -> bytes:
    """an anims.pak ('DCAP' | count | {key, offset, size} | blobs, 32 B aligned) with `rows` added; a row of the same key is replaced, every other stays byte for byte"""
    if archive[:4] != b"DCAP":
        raise ValueError("not a DCAP animation archive")
    count, = struct.unpack_from("<I", archive, 4)
    have = [struct.unpack_from("<III", archive, 8 + 12 * i) for i in range(count)]
    blobs = [(k, archive[o:o + n]) for k, o, n in have if k not in rows] + sorted(rows.items())
    head = (8 + 12 * len(blobs) + 31) & ~31
    out, table = bytearray(), []
    for k, blob in blobs:
        out += b"\0" * (-(head + len(out)) % 32)
        table.append((k, head + len(out), len(blob)))
        out += blob
    pak = bytearray(b"DCAP" + struct.pack("<I", len(table)) + b"".join(struct.pack("<III", *r) for r in table))
    return bytes(pak + b"\0" * (head - len(pak)) + out)


def main(argv):
    if not argv:
        print(__doc__)
        return 2
    mp = h2map.H2Map(argv[0])
    kind, name = (argv[1], argv[2]) if len(argv) > 2 else ("rifle", "battle_rifle")
    b = Baker(mp, kind, name, f"objects\\weapons\\{kind}\\{name}\\{name}")
    blob, slots, rows = b.bake()
    print(f"{b.graph}: {b.count} nodes, graph {len(blob)} B, gun map {b.model_names} -> {list(b.gun_map())}")
    sizes = convert_anims.baked_clip_bytes(blob)
    for v in verify(blob, b, slots):
        print(f"  slot {v['slot']:2} {v['clip']:30} clip {slots[v['slot']]}, {sizes[slots[v['slot']]]:6} B, worst turn {v['turn_deg']} deg, shift {v['shift']}"
              + (f", gun world shift {v['gun_world_shift']}" if "gun_world_shift" in v else ""))
    print(f"  hands map {list(b.hands_map())[:4]}... ({HAND_NODES} nodes), DCAR rows {len(dcar(0, b.gun_map()))} + {len(dcar(0, b.hands_map()))} B")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
