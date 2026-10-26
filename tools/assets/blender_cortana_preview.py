"""Blender side-by-side check of the Halo 2 Cortana retarget (runs INSIDE Blender; h2_cortana.py writes its input).

  Blender: Scripting > Run, or through the Blender MCP:  exec(open(r"<repo>/tools/assets/blender_cortana_preview.py").read())

Builds collection "Cortana Retarget" (replaced on every run; nothing else in the scene is touched):
  H1_Rig + H1_Cortana       the retail Halo 1 Cortana and its bind skeleton, at y = 0 (she faces +x)
  H2_Rig + H2_Cortana       the Halo 2 Cortana retargeted onto the same H1 skeleton (the package's mesh and skin), at y = +OFFSET
  H2_Source                 the Halo 2 mesh as authored (its own bind pose), scaled by the body scale, at y = -OFFSET
  Balanced_Rig + H2_Balanced, Performance_Rig + H2_Performance   the OBJECT DETAIL tiers on the same skeleton, at y = +2, +3 OFFSET
Both rigs play one action: frame 1 is the bind pose, then every H1 clip back to back (timeline markers name them), so a pose that
looks wrong on the right but fine on the left is a retarget problem. Halo units are left as they are (Z up, metres = world units).
"""
import os

import bpy
import numpy as np
from mathutils import Matrix

# the dc-halo checkout: DC_HALO_ROOT, else two folders up from this file (Blender --python sets __file__; an exec() over MCP passes it or sets DC_HALO_ROOT)
REPO = os.environ.get("DC_HALO_ROOT") or os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(globals().get("__file__") or os.sys.exit("set DC_HALO_ROOT to the dc-halo checkout")))))
DATA = os.path.join(REPO, "export", "h2", "cortana")
COLLECTION = "Cortana Retarget"
OFFSET = 0.12
GAP = 10   # frames between clips


def collection():
    old = bpy.data.collections.get(COLLECTION)
    if old:
        for ob in list(old.objects):
            data = ob.data
            bpy.data.objects.remove(ob, do_unlink=True)
            if data is not None and data.users == 0:
                (bpy.data.meshes if isinstance(data, bpy.types.Mesh) else bpy.data.armatures).remove(data)
        bpy.data.collections.remove(old)
    col = bpy.data.collections.new(COLLECTION)
    bpy.context.scene.collection.children.link(col)
    return col


def material(name, image=None, rgb=(0.45, 0.6, 1.0)):
    mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    emit = nt.nodes.new("ShaderNodeEmission")
    emit.inputs["Strength"].default_value = 1.5
    nt.links.new(emit.outputs[0], out.inputs[0])
    if image:
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = bpy.data.images.load(image, check_existing=True)
        nt.links.new(tex.outputs["Color"], emit.inputs["Color"])
    else:
        emit.inputs["Color"].default_value = (*rgb, 1.0)
    mat.diffuse_color = (*rgb, 1.0)
    return mat


def rig(col, name, d, x):
    arm = bpy.data.armatures.new(name)
    ob = bpy.data.objects.new(name, arm)
    col.objects.link(ob)
    ob.location.y = x
    ob.show_in_front = True
    arm.display_type = "STICK"
    bpy.context.view_layer.objects.active = ob
    for o in bpy.context.selected_objects:
        o.select_set(False)
    ob.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    names, parents, bind = list(d["h1_names"]), list(d["h1_parents"]), d["h1_bind"]
    bones = []
    for i, n in enumerate(names):
        eb = arm.edit_bones.new(n)
        head = bind[i, :3, 3]
        kids = [j for j, p in enumerate(parents) if p == i]
        length = max(0.004, min((np.linalg.norm(bind[j, :3, 3] - head) for j in kids), default=0.008))
        eb.head = head
        eb.tail = head + bind[i, :3, 0] * length      # Halo bones run along their x axis
        eb.align_roll(bind[i, :3, 2])
        if parents[i] >= 0:
            eb.parent = bones[parents[i]]
        bones.append(eb)
    bpy.ops.object.mode_set(mode="OBJECT")
    return ob


def mesh(col, name, pos, tris, uv, x, mat, armature=None, names=None, n0=None, n1=None, w=None):
    me = bpy.data.meshes.new(name)
    me.from_pydata([tuple(p) for p in pos], [], [tuple(t) for t in tris])
    layer = me.uv_layers.new(name="UVMap")
    corner = np.asarray(tris).reshape(-1)
    layer.data.foreach_set("uv", np.c_[uv[corner, 0], 1.0 - uv[corner, 1]].reshape(-1).astype(np.float32))
    me.materials.append(mat)
    ob = bpy.data.objects.new(name, me)
    col.objects.link(ob)
    ob.location.y = x
    if armature is not None:
        groups = [ob.vertex_groups.new(name=n) for n in names]
        for i in range(len(pos)):
            groups[int(n0[i])].add([i], float(w[i]), "ADD")
            if w[i] < 0.9999 and int(n1[i]) != int(n0[i]):
                groups[int(n1[i])].add([i], float(1.0 - w[i]), "ADD")
        ob.parent = armature
        ob.location.y = 0.0
        mod = ob.modifiers.new("Armature", "ARMATURE")
        mod.object = armature
    return ob


def action(d, rigs):
    """One action for both rigs: frame 1 bind pose, then each clip; -> [(name, first frame, frames)]."""
    from bpy_extras import anim_utils
    names, parents, bind = list(d["h1_names"]), list(d["h1_parents"]), d["h1_bind"]
    worlds = [bind]   # frame 1: bind
    timeline, frame = [], 1 + GAP
    start = 0
    for name, count in zip(d["clip_names"], d["clip_frames"]):
        timeline.append((str(name), frame, int(count)))
        worlds.append(d["clip_worlds"][start:start + count])
        start += count
        frame += int(count) + GAP
    arm = rigs[0].data
    rest = {b.name: np.array(b.matrix_local) for b in arm.bones}
    frames = [1] + [f + k for _n, f, c in timeline for k in range(c)]
    W = np.concatenate([bind[None]] + worlds[1:])                       # (F, nodes, 4, 4) posed node worlds
    P = np.einsum("fnij,njk->fnik", W, np.linalg.inv(bind))             # skin deform per node
    act = bpy.data.actions.new("H1 Cortana clips")
    for ob in rigs:
        ob.animation_data_create()
        ob.animation_data.action = act
        for pb in ob.pose.bones:
            pb.rotation_mode = "QUATERNION"
    ob = rigs[0]
    for pb in ob.pose.bones:
        for path in ("location", "rotation_quaternion", "scale"):
            pb.keyframe_insert(path, frame=1)
    bag = anim_utils.action_get_channelbag_for_slot(act, ob.animation_data.action_slot)
    for i, n in enumerate(names):
        L = rest[n]
        posed = np.einsum("fij,jk->fik", P[:, i], L)                   # armature space pose matrix
        if parents[i] >= 0:
            Lp = rest[names[parents[i]]]
            posed_p = np.einsum("fij,jk->fik", P[:, parents[i]], Lp)
            basis = np.linalg.inv(np.linalg.inv(Lp) @ L)[None] @ np.linalg.inv(posed_p) @ posed
        else:
            basis = np.linalg.inv(L)[None] @ posed
        locs, quats = [], []
        for m in basis:
            loc, rot, _sc = Matrix(m.tolist()).decompose()
            if quats and np.dot(quats[-1], rot[:]) < 0:
                rot.negate()
            locs.append(loc[:])
            quats.append(rot[:])
        values = {"location": np.array(locs), "rotation_quaternion": np.array(quats), "scale": np.ones((len(frames), 3))}
        for fc in bag.fcurves:
            if fc.data_path != f'pose.bones["{n}"].{fc.data_path.rsplit(".", 1)[-1]}':
                continue
            prop = fc.data_path.rsplit(".", 1)[-1]
            col = values[prop][:, fc.array_index]
            fc.keyframe_points.clear()
            fc.keyframe_points.add(len(frames))
            fc.keyframe_points.foreach_set("co", np.c_[frames, col].reshape(-1).astype(np.float32))
            for kp in fc.keyframe_points:
                kp.interpolation = "LINEAR"
            fc.update()
    for ob in rigs[1:]:
        ob.animation_data.action_slot = rigs[0].animation_data.action_slot
    scene = bpy.context.scene
    scene.timeline_markers.clear()
    scene.timeline_markers.new("bind pose", frame=1)
    for name, f, _c in timeline:
        scene.timeline_markers.new(name, frame=f)
    scene.frame_start, scene.frame_end = 1, frames[-1]
    scene.render.fps = 30
    return timeline


def build():
    d = np.load(os.path.join(DATA, "preview.npz"))
    col = collection()
    h1_rig = rig(col, "H1_Rig", d, 0.0)
    h2_rig = rig(col, "H2_Rig", d, OFFSET)
    names = list(d["h1_names"])
    mesh(col, "H1_Cortana", d["h1_pos"], d["h1_tris"], d["h1_uv"], 0.0, material("H1 Cortana", rgb=(0.35, 0.55, 1.0)),
         h1_rig, names, d["h1_n0"], d["h1_n1"], d["h1_w"])
    mesh(col, "H2_Cortana", d["h2_pos"], d["h2_tris"], d["h2_uv"], 0.0, material("H2 Cortana", os.path.join(DATA, "cortana_h2.png")),
         h2_rig, names, d["h2_n0"], d["h2_n1"], d["h2_w"])
    body = np.ptp(d["h2_pos"][:, 2]) / np.ptp(d["h2_src_pos"][:, 2])
    mesh(col, "H2_Source", d["h2_src_pos"] * body, d["h2_tris"], d["h2_uv"], -OFFSET,
         material("H2 Cortana", os.path.join(DATA, "cortana_h2.png")))
    rigs = [h1_rig, h2_rig]
    for k, tier in enumerate(("balanced", "performance")):
        if f"{tier}_pos" not in d:
            continue
        tr = rig(col, f"{tier.title()}_Rig", d, OFFSET * (2 + k))
        mesh(col, f"H2_{tier.title()}", d[f"{tier}_pos"], d[f"{tier}_tris"], d[f"{tier}_uv"], 0.0,
             material("H2 Cortana", os.path.join(DATA, "cortana_h2.png")), tr, names, d[f"{tier}_n0"], d[f"{tier}_n1"], d[f"{tier}_w"])
        rigs.append(tr)
    timeline = action(d, rigs)
    bpy.context.scene.frame_set(1)
    return {"objects": [o.name for o in col.objects], "clips": timeline, "frames": bpy.context.scene.frame_end}


result = build()
