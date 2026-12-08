"""Scripted atlas poses must reconstruct the source skeleton, including root turns."""
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest
import zlib

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
sys.path.insert(0, str(ROOT / "tests"))   # tests/ siblings import each other by module name
import bake_impostors as bi
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import bake_scripted_impostors as scripted   # noqa: E402
else:
    scripted = None
if INVADER:
    from convert_anims import bake_values   # noqa: E402
else:
    bake_values = None
from test_impostors import cube_model


def moving_fixture():
    model = cube_model()
    model["nodes"] = [(-1, 0, 0, 0, .5, .5, .5, .5), (0, 0, 0, 1, 0, 0, 0, 1)]
    model["verts"]["n0"] = np.where(model["p"][:, 2] > .5, 1, 0)
    model["verts"]["n1"] = 255
    model["verts"]["w"] = 32767
    rotation = np.zeros((3, 2, 4)); rotation[..., 3] = 1
    rotation[1, 0] = (0, 0, np.sqrt(.5), np.sqrt(.5))
    rotation[2, 0] = (0, 0, 1, 0)
    position = np.zeros((3, 2, 3)); position[:, 1, 2] = 1
    position[:, 0, 0] = [0, 2, 4]
    position[:, 1, 0] = [0, .5, 1]
    clip = SimpleNamespace(name="scripted root and limb", data=True, frames=3, rot=rotation, pos=position,
                           loop=0, next=-1, type=0)
    graph, _, _ = bake_values([("root", -1), ("limb", 0)], [clip])
    return model, graph


@unittest.skipUnless(INVADER, invader_defs.REASON)
class ScriptedTests(unittest.TestCase):
    def test_renderer_vehicle_default_mesh_and_missing_actor_clip_policy(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        source = (ROOT / "src/level.c").read_text()
        choice = re.search(r"impostor_choice_t choice = \{.*?\n        \};", source, re.S).group()
        self.assertNotIn("prop_requires_card", source)   # no name rule makes a vehicle (or a prop) a card any more
        policy = "\n".join(re.search(rf"^static [^\n]*\b{name}\(.*?^\}}", source, re.S | re.M).group()
                           for name in ("placement_may_card", "placement_reach", "placement_motion"))
        cull_unit = re.search(r"^#define CULL_UNIT .*$", source, re.M).group()
        # the fixture's model_t / placement_t are the fields the copied policy reads, not level.c's whole structs: positional initializers stop at them
        fixture = '#include <string.h>\n#pragma GCC diagnostic ignored "-Wmissing-field-initializers"\n' + r'''
#include <assert.h>
#include <math.h>
#include <sh4zam/shz_sh4zam.h>
#include "impostor.h"
#define MODEL_FAR 40.0f
#define CARD_FAR 88.0f
static const impostor_detail_t *object_detail = &impostor_detail_levels[IMPOSTOR_DETAIL_LEVELS - 1];   /* VIDEO MORE: high */
#define OBJECT_VERTEX_BUDGET 1000u
#define CINEMA_WORLD_RESERVE 300u   /* level.c: the list vertices a cutscene character leaves for the world */
static int g_rep, g_card_any;   /* placement representation; g_card_any: non-vehicles own an atlas too (a vehicle model always has one here) */
typedef struct motion_card { struct motion_card *next; unsigned clip; struct { struct { int cels; } atlas; } motion; unsigned char lazy; } motion_card_t;
typedef struct { int distant,hero,has_opaque,card_only,character; void *card_mem; motion_card_t *motion_cards; int machine; struct motion_card *motion_slot_owner; } model_t;
typedef struct { int cinema_anim,movie_star,non_speaking,representation; struct { int anim; float t; } anim; unsigned cull; int actor; int kind; int vehicle; } placement_t;
static float far_gameplay = 90.0f;   /* level.c: map_far x draw_scale */
static int firefight_mode;   /* level.c: OUTPOST / FIREFIGHT run (the copied choice's list_full reads it, abdcc61); 0: the campaign */
static int ff_lowest_tier(const placement_t *pl) { (void)pl; return firefight_mode; }   /* level.c: an arena prop, pickup or parked vehicle (the copied choice's list_full reads it); none here */
static int placement_shooter(const placement_t *pl) { (void)pl; return 0; }
static int placement_enemy(const placement_t *pl) { (void)pl; return 0; }
static int far_scenery(const placement_t *pl) { (void)pl; return 0; }
/* level.c object_reach_rule (OBJECT DISTANCE) is tested on its own below; placement_reach only asks it: a gameplay vehicle is the far clip, the rest has no rule */
static float object_reach_rule(const model_t *m, const placement_t *pl, int *fades) { (void)m; *fades = 0; return pl->vehicle ? far_gameplay : 0.0f; }
typedef struct { float m[12]; } anim_mat_t;
static int cinema_mode, samples;
static float cam[3];
#define impostor_motion_sample(m, t, s) (samples++)
static void anim_mat_from(const float *r, const float *t, anim_mat_t *o) { (void)r; (void)t; (void)o; }
static void card_root_transform(const placement_t *pl, const anim_mat_t *root, const float *centre, float *out, float *basis) {
    (void)pl; (void)root; (void)centre;
    for (int i = 0; i < 3; i++) out[i] = 0;
    for (int i = 0; i < 9; i++) basis[i] = i % 4 == 0;
}
''' + cull_unit + '\n' + policy + r'''
static int select_card(int cinema_mode, int loading_bsp, int vehicle, int scripted,
                       int animated_atlas, int static_atlas, int hero, int movie_star, float distance) {
    model_t model = {0,hero,1,static_atlas!=0,0,static_atlas>0&&(vehicle||g_card_any)?(void*)1:0,0}, *m=&model;
    placement_t placement = {scripted,movie_star,0,g_rep,{0,0},0,-1}, *pl=&placement;
    void *motion=animated_atlas&&placement_may_card(m,pl)?(void*)1:0;   /* level.c placement_motion: a Card placement's clip */
    int translucent=0,posed=scripted,lod_pressure=0,posed_device=0;   /* posed_device: level.c draw_models, a machine off its bind pose */
    int halo_lod_far=0;   /* level.c draw_models: a Halo LOD model (the Chief) below its OpenCE far cutoff; this fixture has no Chief (the copied initializer reads it) */
    struct { unsigned i; } placement_order[1]={{0}}; const int k=0, near_ally=-1;   /* level.c draw_models: #429, the nearest ally keeps its near mesh; none in this fixture */
    int floor_near=0;   /* level.c draw_models: a character inside its near floor (character_floor); this fixture's models have no far head */
    const impostor_detail_t *const od = object_detail;   /* level.c draw_models: object_detail_of(m->cortana), #404; this fixture has no Cortana */
    (void)loading_bsp;
    int reach_fades; float object_reach_wu = object_reach_rule(m, pl, &reach_fades); (void)reach_fades;   /* level.c draw_models: the choice reads it for beyond_mesh */
    unsigned verts_left=2000,floor=0,start=2000,admit=0;   /* admit: level.c placement_kept, a placement not dropped last frame */
    float dist2=distance*distance,size=100000;
''' + choice + r'''
    return impostor_choose(&choice);
}
int main(void) {
    cinema_mode = 1;   /* placement_may_card / model_card_requested are 0 outside a cutscene since 2026-10-29 (her ruling: no automatic cards in gameplay) */
    /* A vehicle on Default is a mesh like every other model, with or without a resident atlas or clips: cutscene hangar
     * vehicles and gameplay vehicles alike (OpenCE render_object_list draws them as meshes; no more hide). */
    assert(select_card(1,8,1,0,0,1,0,0,1)==IMPOSTOR_DRAW_NEAR);   /* parked hangar vehicle */
    assert(select_card(1,8,1,1,1,1,0,0,1)==IMPOSTOR_DRAW_NEAR);   /* scripted vehicle with clips */
    assert(select_card(1,8,1,1,0,1,0,0,1)==IMPOSTOR_DRAW_NEAR);   /* scripted vehicle missing a clip */
    assert(select_card(1,8,0,1,0,1,0,0,20)==IMPOSTOR_DRAW_NEAR);
    assert(select_card(1,8,0,1,1,1,0,0,20)==IMPOSTOR_DRAW_NEAR);
    assert(select_card(1,8,0,1,1,1,0,0,14)==IMPOSTOR_DRAW_NEAR);
    assert(select_card(1,8,0,0,0,1,0,0,1)==IMPOSTOR_DRAW_NEAR);
    assert(select_card(1,8,0,1,1,1,1,0,20)==IMPOSTOR_DRAW_NEAR);
    assert(select_card(0,0,0,0,0,1,0,0,16)==IMPOSTOR_DRAW_NEAR);
    assert(select_card(0,0,1,0,0,1,0,0,1)==IMPOSTOR_DRAW_NEAR);   /* gameplay vehicle, atlas resident */
    assert(select_card(0,0,1,0,0,0,0,0,1)==IMPOSTOR_DRAW_NEAR);   /* gameplay vehicle, no atlas: the mesh, not hidden */
    assert(select_card(1,8,1,1,0,0,0,0,20)==IMPOSTOR_DRAW_NEAR);
    assert(select_card(1,0,1,0,0,1,0,0,1)==IMPOSTOR_DRAW_NEAR);
    assert(select_card(1,3,0,1,1,1,0,0,1)==IMPOSTOR_DRAW_NEAR);
    assert(select_card(1,3,0,0,0,0,0,0,20)==IMPOSTOR_DRAW_NEAR);
    assert(select_card(1,3,0,0,0,0,0,0,14)==IMPOSTOR_DRAW_NEAR);
    assert(select_card(1,3,0,0,0,-1,0,0,1)==IMPOSTOR_DRAW_NEAR); /* marine never uses atlas */
    assert(select_card(1,3,0,1,1,1,0,1,20)==IMPOSTOR_DRAW_NEAR);
    /* Per-placement representation: .pl byte 29 in gameplay, REPRESENTATION in cutscenes (props with an atlas). */
    g_card_any=1;
    /* Default is the mesh rules even when a sibling placement of the model made its atlas resident (one Card placement
     * must not turn the model's unmarked placements into cards); only a rep 2 placement may be a card, vehicles included. */
    assert(select_card(0,0,0,0,0,1,0,0,20)==IMPOSTOR_DRAW_NEAR);
    assert(select_card(0,0,0,0,0,1,0,0,50)==IMPOSTOR_DRAW_NONE);   /* past the mesh range: culled, not carded */
    assert(select_card(0,0,0,0,0,1,0,0,200)==IMPOSTOR_DRAW_NONE);
    g_rep=1;
    assert(select_card(0,0,0,0,0,1,0,0,20)==IMPOSTOR_DRAW_NEAR);   /* mesh override: the mesh, whatever the distance */
    assert(select_card(0,0,1,0,0,1,0,0,20)==IMPOSTOR_DRAW_NEAR);   /* a vehicle set to Model is a mesh */
    assert(select_card(1,8,0,0,0,1,0,0,20)==IMPOSTOR_DRAW_NEAR);   /* cutscene mesh actor */
    assert(select_card(0,0,0,0,0,1,0,0,50)==IMPOSTOR_DRAW_NONE);   /* mesh placement beyond the mesh range */
    g_rep=2;
    assert(select_card(0,0,0,0,0,1,0,0,50)==IMPOSTOR_DRAW_CARD);   /* card placement of the same model: a card out there */
    assert(select_card(0,0,0,0,0,1,0,0,1)==IMPOSTOR_DRAW_CARD);    /* card override, even close */
    assert(select_card(1,8,0,0,0,1,0,0,1)==IMPOSTOR_DRAW_CARD);    /* cutscene card actor (not locked) */
    assert(select_card(1,8,0,0,0,0,0,0,1)==IMPOSTOR_DRAW_NONE);    /* unmet request, before the model degrades */
    assert(select_card(0,0,1,0,0,1,0,0,1)==IMPOSTOR_DRAW_CARD);    /* a vehicle set to Card: a card like any model */
    assert(select_card(1,8,1,1,1,1,0,0,1)==IMPOSTOR_DRAW_CARD);    /* cutscene vehicle card actor with its clip */
    assert(select_card(0,0,1,0,0,0,0,0,1)==IMPOSTOR_DRAW_NONE);    /* vehicle Card without atlas, before it degrades */
    g_rep=0; g_card_any=0;                                         /* resolve_card_requests cleared it: mesh again */
    assert(select_card(1,8,0,0,0,0,0,0,1)==IMPOSTOR_DRAW_NEAR);
    assert(select_card(0,0,1,0,0,0,0,0,1)==IMPOSTOR_DRAW_NEAR);    /* the degraded vehicle: its mesh */
    assert(select_card(0,0,0,0,0,0,0,0,20)==IMPOSTOR_DRAW_NEAR);
    {   /* which placements are card-capable, how far they reach, and which pay for a card pose */
        int one;
        model_t veh = {0,0,1,0,0,&one,0,0}, prop = {0,0,1,0,0,&one,0,0}, bare = {0,0,1,0,0,0,0,0};   /* veh: a vehicle model with its atlas */
        placement_t d = {0,0,0,0,{0,0},0,-1}, mesh = {0,0,0,1,{0,0},0,-1}, card = {0,0,0,2,{0,0},0,-1}, near = {0,0,0,2,{0,0},55,-1};
        assert(!placement_may_card(&veh, &d) && placement_may_card(&veh, &card) && placement_may_card(&prop, &card));   /* Default: a mesh */
        assert(!placement_may_card(&veh, &mesh));   /* a vehicle placement set to Model is a mesh */
        assert(!placement_may_card(&prop, &d) && !placement_may_card(&prop, &mesh));
        assert(placement_reach(&veh, &d, 0) == MODEL_FAR && placement_reach(&veh, &card, 0) == CARD_FAR);
        assert(placement_reach(&prop, &card, 0) == CARD_FAR);
        assert(placement_reach(&prop, &d, 0) == MODEL_FAR && placement_reach(&prop, &mesh, 0) == MODEL_FAR);
        assert(placement_reach(&prop, &card, 1) == MODEL_FAR && placement_reach(&bare, &card, 0) == MODEL_FAR);
        assert(fabsf(placement_reach(&veh, &near, 0) - 5.5f) < 1e-4f);   /* a .pl draw distance overrides both ranges */
        /* P-B3: a gameplay vehicle (placement.vehicle, a model with the vehicle/card flags cleared by vehicle_models_load) is a mesh out to the far plane and never a card */
        model_t gvm = {0,0,1,0,0,0,0,0};
        placement_t gv = {0,0,0,1,{0,0},0,-1,0,1}, gv_far = {0,0,0,1,{0,0},55,-1,0,1};
        assert(!placement_may_card(&gvm, &gv) && placement_reach(&gvm, &gv, 0) == far_gameplay && placement_reach(&gvm, &gv, 1) == far_gameplay);
        assert(placement_reach(&gvm, &gv_far, 0) == far_gameplay);   /* its .pl draw distance does not apply: the pixel cutoffs (vehicle_lod) do the culling */
        motion_card_t clip = {0, 0, {{8}}, 0};
        prop.motion_cards = &clip; veh.motion_cards = &clip; cinema_mode = 1;
        placement_t actor_default = {1,0,0,0,{0,0},0,-1}, actor_card = {1,0,0,2,{0,0},0,-1};
        float centre[3], basis[9]; impostor_sample_t sample;
        assert(!placement_motion(&prop, &actor_default, &sample, centre, basis) && samples == 0);   /* mesh twin: no work */
        assert(placement_motion(&prop, &actor_card, &sample, centre, basis) == &clip && samples == 1);
        assert(!placement_motion(&veh, &actor_default, &sample, centre, basis) && samples == 1);   /* vehicle on Default: mesh */
        assert(placement_motion(&veh, &actor_card, &sample, centre, basis) == &clip && samples == 2);
    }
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as folder:
            c = Path(folder) / "card_policy.c"
            exe = Path(folder) / "card_policy.exe"
            c.write_text(fixture)
            subprocess.run([cc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(c), str(ROOT / "src/impostor.c"), "-o", str(exe), "-lm"], check=True)
            subprocess.run([str(exe)], check=True)

    def test_root_relative_skin_reconstructs_source_and_moves_limb(self):
        model, graph = moving_fixture()
        _, parents, rotations, positions = scripted.decode_clip(graph, 0)
        first = None
        for frame in range(3):
            relative = scripted.root_relative_pose(model, parents, rotations[frame], positions[frame])
            root = bi.mat_from(rotations[frame, 0], positions[frame, 0])
            limb = root @ bi.mat_from(rotations[frame, 1], positions[frame, 1])
            expected = dict(model, p=model["p"].copy(), n=model["n"].copy())
            bi.skin_pose(expected, [root, limb], [0, 1])
            delta = root @ scripted.root_basis(model).T
            reconstructed = (delta @ np.c_[relative["p"], np.ones(len(relative["p"]))].T).T[:, :3]
            np.testing.assert_allclose(reconstructed, expected["p"], atol=1e-6)
            if first is None:
                first = relative["p"].copy()
            else:
                self.assertGreater(np.max(np.abs(first - relative["p"])), .1)
        np.testing.assert_allclose(positions[:, 0, 0], [0, 2, 4])

    def test_motion_blob_contains_full_root_track_and_different_limb_images(self):
        model, graph = moving_fixture()
        texture = np.full((4, 4, 4), 255.)
        blob, image, info = scripted.bake_clip(model, {7: texture}, graph, 0)
        magic, version, frames, poses, views, atlas, roots, samples, crc, _ = scripted.HEADER.unpack_from(blob)
        self.assertEqual((magic, version, frames, poses, views), (b"DCIA", 1, 3, 2, 8))
        self.assertEqual(crc, zlib.crc32(graph))
        np.testing.assert_allclose(np.frombuffer(blob, '<f4', 21, roots).reshape(3, 7)[:, 4], [0, 2, 4])
        records = np.frombuffer(blob, '<f4', poses * 5, samples).reshape(poses, 5)
        np.testing.assert_allclose(records[:, 0], [0, 2])
        self.assertEqual(atlas % 32, 0)
        self.assertEqual(blob[atlas:atlas+4], b"DCIM")
        pixels = np.asarray(image)
        self.assertFalse(np.array_equal(pixels[:32, :32], pixels[:32, 256:288]))
        self.assertGreater(info["bytes"], 89000)

    def test_produced_clips_match_graph_and_endpoint(self):
        path = ROOT / "assets_build/a10/campaign/scripted_impostors.pak"
        if not path.exists():
            self.skipTest("real scripted bake absent")
        data = path.read_bytes()
        graphs = bi.read_anims(path.with_name("cinematic_anims.pak"))
        raw = (ROOT / "assets_build/a10/models.pak").read_bytes()
        models = {tag: raw[off:off + size] for tag, off, size in
                  struct.iter_unpack('<III', raw[8:8 + 12 * struct.unpack_from('<I', raw, 4)[0]])}
        rows = bi.read_pak(b"DCIP" + data[4:])
        self.assertTrue(rows)
        for key, blob in rows:
            scene, clip, tag = key >> 24, (key >> 16) & 255, key & 65535
            graph = graphs[scene << 16 | tag]
            _, _, rotations, positions = scripted.decode_clip(graph, clip)
            _, _, frames, count, _, atlas, roots, samples, crc, model_crc = scripted.HEADER.unpack_from(blob)
            self.assertEqual(crc, zlib.crc32(graph))
            self.assertEqual(frames, len(rotations))
            baked = np.frombuffer(blob, '<f4', frames * 7, roots).reshape(frames, 7)
            self.assertEqual(model_crc, zlib.crc32(models[tag]))
            model = bi.parse_dcmd(models[tag], cinematic=True)
            inverse_basis = scripted.root_basis(model).T
            for frame in range(frames):
                actual = bi.mat_from(baked[frame, :4], baked[frame, 4:])
                expected = bi.mat_from(rotations[frame, 0], positions[frame, 0]) @ inverse_basis
                np.testing.assert_allclose(actual, expected, atol=2e-6)
            np.testing.assert_allclose(baked[:, 4:], positions[:, 0], atol=1e-7)
            records = np.frombuffer(blob, '<f4', count * 5, samples).reshape(count, 5)
            self.assertEqual(records[0, 0], 0)
            self.assertEqual(records[-1, 0], frames - 1)
            self.assertLessEqual(count, scripted.MAX_POSES)


if __name__ == "__main__":
    unittest.main()
