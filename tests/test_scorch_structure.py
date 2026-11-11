"""Scorches land only on structure (and media): OpenCE effects.c:1727 decal_new -> decals.c:2305-2329 collision_test_vector with the structure and media
flags only, never an object. A bullet or blast on a door panel, a machine or placed scenery leaves no scorch (a50 brig doors: it hung in the air when
the door opened). The rule and its probe are src/scorch_probe.h (host built and run here with src/devices.c); level.c cannot be built on the host, so
its wiring is pinned as source text.
Run: python -m unittest tests.test_scorch_structure"""
import os
import shutil
import subprocess
import tempfile
import unittest
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc")) or (r"C:\msys64\mingw64\bin\gcc.exe" if Path(r"C:\msys64\mingw64\bin\gcc.exe").exists() else None)
CFLAGS = ["-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/sh4zam/include"), "-I" + str(ROOT / "third_party/sh4der-core/include"), "-I" + str(ROOT / "third_party/sh4dow-dc/include")]


def _body(src, start, end):
    i = src.index(start)
    return src[i:src.index(end, i + len(start))]


class Wiring(unittest.TestCase):
    def setUp(self):
        self.level = (ROOT / "src/level.c").read_text(encoding="utf8")

    def test_every_world_scorch_site_uses_the_structure_probe(self):
        level = self.level
        self.assertIn('#include "scorch_probe.h"', level)
        if "fx_needle_detonate(" in level:   # the needle patch (not in HEAD): a needle that goes off alone
            self.assertIn("if(kind==GP_EVENT_EXPLOSION && target[0]<=0.0f) {", level)
            self.assertIn("fx_needle_detonate_r(&fx_pool,pos,normal,target[0]<0.0f || !fx_scorch_on_structure(pos,into) ? 0.0f : needle_decal_radius(id,pos));", level)   # F-DECAL-SIZES: the tag's scorch size
        self.assertIn("fx_blast(pos,into,target[0]>0 ? target[0] : 2.5f);", level)   # a blast: along the packed direction (BlastDirection), the scorch ON the structure (F-DECAL-SURFACE, F-DECAL-CENTRE)
        self.assertIn("if(radius>0.0f) fx_blast(pos,NULL,radius);", level)              # a script's effect: straight down, no flat scorch at the flag
        blast = _body(level, "static void fx_blast(const float pos[3], const float into[3], float radius) {", "\n}\n")
        self.assertIn("const int hit = fx_scorch_surface(pos, into, SCORCH_BLAST_REACH_WU, at, sn);", blast)
        self.assertIn("fx_explosion_at(&fx_pool, pos, radius, NULL, sn);", blast)
        self.assertIn("scorch_fit(at, sn, rot, want, blast_fit_hover, NULL, hovers, &failed)", blast)
        self.assertIn("if (got > 0.0f) fx_decal_rot(&fx_pool, at, sn, got, rot);", blast)
        self.assertLess(blast.index("fx_decal_angle(&fx_pool)"), blast.index("fx_explosion_at("))   # the rotation drawn first, as fx_decal drew it before the fireball
        surface = _body(level, "static int fx_scorch_surface(const float pos[3], const float into[3], float reach, float at[3], float n[3]) {", "\n}\n")
        self.assertIn("coll_trace_structure(a, b, 0.0f, &w);", surface)   # structure only: a blast's ray passes props, panels and hulls (OpenCE decals.c:2305-2313)
        self.assertNotIn("objcoll_trace", surface)
        self.assertNotIn("devices_trace", surface)
        self.assertIn("coll_trace_structure(a, b, 0.0f, &t)", _body(level, "static int blast_fit_hover(", "\n}\n"))
        self.assertIn("if(shot.hit_world) fx_impact_r(&fx_pool,shot.point,shot.normal,fx_scorch_on_structure(shot.point,dirs[i]) ? bullet_decal_radius(t->projectile_def,shot.material,shot.point) : 0.0f);", level)   # the player's hitscan (F-DECAL-SIZES: the struck material's decal size)
        self.assertIn("if (shot.hit_world) fx_impact_r(&fx_pool, shot.point, shot.normal, fx_scorch_on_structure(shot.point, s[i].dir) ? bullet_decal_radius(s[i].projectile_def, shot.material, shot.point) : 0.0f);", level)   # a vehicle gun
        self.assertIn("fx_impact_ex(&fx_pool, im->pos, im->normal, fx_scorch_on_structure(im->pos, fire_dir));", level)   # the free view
        self.assertNotIn("!fx_on_vehicle_hull(", level)        # the hull test lives inside the probe now
        self.assertNotIn("fx_impact(&fx_pool,", level)         # the scorching wrapper is not used on a world trace
        self.assertNotIn("fx_impact(&fx_pool, ", level)

    def test_the_probe_meets_hulls_panels_and_scenery(self):
        fn = _body(self.level, "static int fx_scorch_probe(const float pos[3], const float into[3], float ahead, float at[3], float n_out[3], int *hit) {", "static int vc_damage(")
        self.assertIn("if (fx_on_vehicle_hull(pos)) return 0;", fn)
        self.assertIn("scorch_probe_segment_reach(pos, into ? into : down, ahead, a, b);", fn)
        self.assertIn("coll_trace(a, b, 0.0f, &w);", fn)                     # BSP + scenery hook
        self.assertIn("objcoll_trace(a, b, 0.0f, &o)", fn)                    # placed scenery alone
        self.assertIn("devices_trace(&devices, a, b, 0.0f, n)", fn)           # door / machine panels
        self.assertIn("scorch_on_structure_tie(w.fraction, device, object, 0.01f / (SCORCH_PROBE_BACK_WU + ahead));", fn)
        self.assertIn("scorch_snap_point(a, b, w.fraction, at)", fn)          # the blast's decal point on the world surface (F-DECAL-SURFACE)
        self.assertIn("return fx_scorch_probe(pos, into, SCORCH_PROBE_AHEAD_WU, NULL, NULL, NULL);", self.level)   # the bullet and needle classifier: the 4 wu probe, unchanged
        # the probe's traces count as physics, bracketed like world_trace_n: enter FP_PHYSICS before the traces, restore the saved job after them
        enter = fn.index("const unsigned job = frame_profile_enter(&frame_profile, FP_PHYSICS, timer_us_gettime64());")
        leave = fn.index("frame_profile_enter(&frame_profile, job, timer_us_gettime64());")
        for trace in ("coll_trace(a, b", "objcoll_trace(a, b", "devices_trace(&devices, a, b"):
            self.assertTrue(enter < fn.index(trace) < leave, trace)

    def test_no_scorch_on_a_weapon_or_pickup(self):   # #38 (her a10 b1 report): a dropped / placed weapon is a gameplay pickup, in none of the scorch traces
        probe = _body(self.level, "static int fx_scorch_probe(const float pos[3], const float into[3], float ahead, float at[3], float n_out[3], int *hit) {", "static int vc_damage(")
        surface = _body(self.level, "static int fx_scorch_surface(const float pos[3], const float into[3], float reach, float at[3], float n[3]) {", "\n}\n")
        for fn in (probe, surface):
            self.assertNotIn("pickup", fn)
            self.assertNotIn("gameplay.pickups", fn)
        # every impact decal of the world goes through the structure probe or is off (0): no site scorches a prop, a panel or a pickup by itself
        calls = re.findall(r"fx_impact_(?:ex|r)\(&fx_pool,\s*[^;]*;", self.level)   # fx_impact_r: the tag's decal size (F-DECAL-SIZES)
        self.assertEqual(len(calls), 8, calls)   # includes both native crossplay source branches
        for call in calls:
            self.assertTrue("fx_scorch_on_structure(" in call or call.rstrip(";").rstrip(")").replace(" ", "").endswith(",0"), call)

    def test_probe_reach_and_sh4zam(self):
        h = (ROOT / "src/scorch_probe.h").read_text(encoding="utf8")
        self.assertIn("#define SCORCH_PROBE_AHEAD_WU 4.0f", h)   # margin over the plain box's 1 wu early stop on a 1000 wu hitscan
        seg = _body(h, "static inline void scorch_probe_segment_reach(", "static inline int scorch_on_structure(")
        for fn in ("shz_vec3_normalize_or(", "shz_vec3_sub(", "shz_vec3_add(", "shz_vec3_scale("):
            self.assertIn(fn, seg)                                 # AGENTS.md: SH4ZAM first for math
        self.assertNotIn("for (int k", seg)

    def test_the_header_cites_opence(self):
        h = (ROOT / "src/scorch_probe.h").read_text(encoding="utf8")
        self.assertIn("decals.c:2273 decal_new", h)
        self.assertIn(":2305-2313 collision_test_vector", h)
        self.assertIn("#define SCORCH_BLAST_REACH_WU 1.0f", h)   # the effe tags' decal velocity, every blast with a decal (Parity)
        self.assertIn("effects.c:1707-1727", h)
        self.assertIn("projectiles.c:1356-1357", h)


class BlastDirection(unittest.TestCase):
    """A blast probes into the surface its projectile struck (a rocket on a door face high above the floor, a plasma grenade stuck on a door side), not
    straight down. gameplay.c carries the direction in GP_EVENT_EXPLOSION target[1..2] (scorch_dir_pack); 0 0 = down. tests/gameplay_test.c pins the
    event (rocket on a wall, plasma grenade stuck on a wall, frag at rest, super combine in a unit); scorch_probe_test.c the packing and the panel."""

    def setUp(self):
        self.level = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.gp = (ROOT / "src/gameplay.c").read_text(encoding="utf8")
        self.gph = (ROOT / "src/gameplay.h").read_text(encoding="utf8")

    def test_gameplay_packs_the_struck_surface(self):
        gp = self.gp
        self.assertIn('#include "scorch_probe.h"', gp)
        self.assertIn("for (int k = 0; k < 3; k++) p->into[k] = hit->kind == HIT_BODY ? 0.0f : -hit->normal[k];", _body(gp, "static void collide(", "/* One tick of one projectile"))
        det = _body(gp, "static void detonate(", "/* projectile_collision :1501")
        self.assertIn("float info[3] = { cutoff, 0.0f, 0.0f };\n        if (parent == GP_TARGET_NONE) scorch_dir_pack(p->into, info + 1);", det)
        self.assertIn("float info[3] = { parent != GP_TARGET_NONE ? -1.0f : 0.0f, 0.0f, 0.0f };", det)   # the needle pop: -1 stuck to a unit, else its packed direction
        self.assertIn("if (parent == GP_TARGET_NONE) scorch_dir_pack(p->into, info + 1);", det)
        helper = _body(gp, "static void detach_destroyed_needles(gameplay_t *g, int unit) {", "\n}\n")
        self.assertIn("memset(p->into, 0, sizeof(p->into));", helper)   # attach_off shares it: a detached needle has no struck surface
        self.assertIn("float attach_off[3];", self.gph)
        self.assertIn("float into[3];", self.gph)
        self.assertIn("target[1..2] = the direction into the surface it last struck, packed by scorch_dir_pack", self.gph)

    def test_level_unpacks_it_for_the_probe(self):
        level = self.level
        self.assertIn("float into[3];scorch_dir_unpack(target+1,into);", level)
        self.assertIn("fx_blast(pos,into,target[0]>0 ? target[0] : 2.5f);", level)
        self.assertNotIn("fx_blast(pos,NULL,target", level)   # a projectile's blast probes along the packed direction, never an unknown one
        self.assertIn("if(kind==GP_EVENT_EXPLOSION && target[0]<=0.0f) {", level)   # a needle has no cutoff; an area blast's packed direction is not a flag

    def test_the_packing_is_in_the_probe_header(self):
        h = (ROOT / "src/scorch_probe.h").read_text(encoding="utf8")
        self.assertIn("static inline void scorch_dir_pack(const float d[3], float out[2]) {", h)
        self.assertIn("static inline void scorch_dir_unpack(const float in[2], float d[3]) {", h)
        self.assertIn("projectiles.c:1356-1364", h)
        self.assertIn("SH4ZAM has no octahedral map: hand-written", h)
        self.assertIn("shz_vec3_normalize_or(", _body(h, "static inline void scorch_dir_unpack(", "/* 1: the scorch lands."))


class ActorBullets(unittest.TestCase):
    """An actor's round (GP_EVENT_PROJECTILE_IMPACT, WPN_RENDER_BULLET) scorches the structure as the player's does: OpenCE effects.c:1727 decal_new runs
    whoever fired. Into the surface (-normal); none on a body (bit 13) or water (bit 14, decals.c:637). The cost gates stay: 25 wu from the camera, 4 a frame."""

    def setUp(self):
        self.fn = _body((ROOT / "src/level.c").read_text(encoding="utf8"), "static void projectile_impact_fx(uint32_t id,const float pos[3],const float normal[3]) {", "\n}\n")

    def test_the_bullet_uses_the_structure_probe(self):
        bullet = _body(self.fn, "} else if(d->render_class==WPN_RENDER_BULLET) {", "} else if(d->render_class==WPN_RENDER_MODEL")
        self.assertIn("const float into[3]={-normal[0],-normal[1],-normal[2]};", bullet)
        self.assertIn("fx_impact_r(&fx_pool,pos,normal,(id>>13&3u) || !fx_scorch_on_structure(pos,into) ? 0.0f : bullet_decal_radius(id&8191u,id>>15&63u,pos));", bullet)   # F-DECAL-SIZES: bits 15-20 the material
        self.assertIn("frame_count++;", bullet)

    def test_the_gates_come_first(self):
        fn = self.fn
        gate = fn.index("if(shz_mag_sqr3f(dx,dy,dz)>25.0f*25.0f || frame_count>=4) return;")
        self.assertLess(gate, fn.index("fx_scorch_on_structure("))
        self.assertEqual(fn.count("fx_scorch_on_structure("), 1)   # the bullet only: bolts keep fx_plasma_impact, the needle on the world no scorch
        self.assertIn("fx_plasma_impact(&fx_pool,pos,normal,", fn)

    def test_gameplay_marks_water(self):
        gp = (ROOT / "src/gameplay.c").read_text(encoding="utf8")
        self.assertIn("p->def | (hit_unit ? 1u << 13 : 0u) | (hit->kind == HIT_MEDIA ? 1u << 14 : 0u)", gp)
        self.assertIn("weapon_projectile(id&8191u)", self.fn)   # bit 14 stays out of the definition index

    def test_the_decal_ring_recycles(self):
        fx = (ROOT / "src/fx.c").read_text(encoding="utf8")
        self.assertIn("static const unsigned decal_cap_by_quality[FX_DECAL_QUALITY_COUNT] = { 24, 64, 128 };", fx)
        dec = _body(fx, "void fx_decal_rot(fx_t *fx, const float pos[3], const float normal[3], float radius, float rot) {", "\n}\n")
        self.assertIn("fx->decal_next = (fx->decal_next + 1) % cap;", dec)   # a ring: many rounds recycle the oldest, never overflow


@unittest.skipUnless(CC, "host compiler unavailable")
class HostC(unittest.TestCase):
    def test_probe_against_a_door_panel(self):
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / ("scorch_probe_test" + (".exe" if os.name == "nt" else ""))
            env = dict(os.environ, PATH=str(Path(CC).parent) + os.pathsep + os.environ.get("PATH", ""))
            subprocess.run([CC, *CFLAGS, str(ROOT / "tests/scorch_probe_test.c"), str(ROOT / "src/devices.c"), "-lm", "-o", str(exe)], check=True, cwd=ROOT, env=env)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("scorch probe test passed", run.stdout)

    def test_the_blast_scorch_lies_on_the_surface(self):
        """tests/scorch_snap_test.c: floor within 1 wu -> on the floor, beside a wall -> on the wall, open air -> none, the old fx_explosion_ex entry unchanged."""
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / ("scorch_snap_test" + (".exe" if os.name == "nt" else ""))
            env = dict(os.environ, PATH=str(Path(CC).parent) + os.pathsep + os.environ.get("PATH", ""))
            subprocess.run([CC, *CFLAGS, str(ROOT / "tests/scorch_snap_test.c"), str(ROOT / "src/fx.c"), "-lm", "-o", str(exe)], check=True, cwd=ROOT, env=env)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("scorch snap test passed", run.stdout)


if __name__ == "__main__":
    unittest.main()
