"""The player's shot goes where the reticle is (src/aim_line.h; OpenCE game/aim_assist.c player_aim_projectile :542-638, items/weapons.c trigger_create_projectiles
:2405-2481, units/units.c unit_adjust_projectile_ray :4974-5012, camera/director.c director_camera_deterministic :1071, camera/following_camera.c
following_camera_deterministic :152-189; docs/archive/feature/HUD.md "Where the shot goes").

* tests/aim_line_test.c on the host: the reticle is the camera's forward in every video mode (640x480, 320x240, AA 2X, WIDE 16:10 / 16:9, the 16:9 squeeze), and from a known
  camera the trace point and the shot direction meet at every range for first person, FIREFIGHT third person, a Warthog passenger and the Warthog gunner (the real b40 mount
  when assets_build/b40/weapons.bin is built), and gameplay_player_aim_point skips the player's own vehicle.
* The wiring and the projection formulas the C test copies are pinned here."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8").replace("\r\n", "\n")


LEVEL = read("src/level.c")


def function(name, text=LEVEL):
    m = re.search(r"\n(?:static )?[^\n;]*\b" + name + r"\([^;{]*\)\s*\{", text)
    assert m, name
    depth, i = 0, text.index("{", m.end() - 1)
    for j in range(i, len(text)):
        depth += {"{": 1, "}": -1}.get(text[j], 0)
        if depth == 0:
            return text[m.start():j + 1]
    raise AssertionError(name)


class HostTests(unittest.TestCase):
    def test_aim_line_on_the_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc or not (ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include").exists():
            self.skipTest("needs a host gcc and third_party/SH4DER-PVR/third_party/sh4zam")
        b40 = ROOT / "assets_build/b40/weapons.bin"
        for flags in ([], ["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"]):
            with tempfile.TemporaryDirectory() as tmp:
                exe = Path(tmp) / "aim_line_test.exe"
                subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *flags, "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"),
                                "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/aim_line_test.c"),
                                *[str(ROOT / "src" / s) for s in ("aim.c", "gameplay.c", "weapon.c", "collision.c", "vehweapon.c")], "-lm", "-o", str(exe)], check=True)
                run = subprocess.run([str(exe)] + ([str(b40)] if b40.exists() else []), capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout[-3000:] + run.stderr)
            self.assertIn("aim_line_test: ok", run.stdout)
            if b40.exists():
                self.assertIn("gunner  25.0 wu: along the barrel", run.stdout)


class WiringTests(unittest.TestCase):
    def test_the_header_is_opence_and_sh4zam(self):
        h = read("src/aim_line.h")
        for cite in ("aim_assist.c player_aim_projectile :542-638", "unit_adjust_projectile_ray :4974-5002", "director_camera_deterministic", "following_camera.c :152-189",
                     "pin_normal_to_cone3d", "fast_normals_interpolate", "projectiles.c :541", "#define AIM_LINE_LENGTH 128.0f"):
            self.assertIn(cite, h, cite)
        self.assertIsNone(re.search(r"\b(sinf|cosf|sqrtf|atan2f|asinf|acosf|powf|fabsf)\(", h))   # AGENTS.md: SH4ZAM first
        self.assertIn("aim_line_converge(origin, dir, collision_point, target ? target->position : NULL, target ? target->autoaim : 0.0f, p->deviation_angle, out);",
                      function("aim_projectile", read("src/aim.c")))   # one implementation of :611-625

    def test_the_reticle_is_the_middle_of_the_picture(self):
        """The formulas tests/aim_line_test.c copies: the world's projection centre and scale, the HUD's mapping and the centre anchor of a crosshair."""
        consts = function("screen_consts")
        for needle in ("scr_cx = scr_mid;", "scr_cy = 240.0f * rscale;", "scr_sx = focal * xsq * rscale_x;", "scr_sy = focal * rscale;"):
            self.assertIn(needle, consts, needle)
        target = function("video_setup_target")
        for needle in ("hud_scale = rscale;", "rscale_x = rscale * fsaa_x;", "hud_scale_x = hud_scale * fsaa_x;", "hud_off = scr_off;", "scr_mid = 320.0f * rscale_x + scr_off;"):
            self.assertIn(needle, target, needle)
        self.assertIn("hud_set_aspect(xsq);", function("video_apply_options"))
        self.assertIn("void hud_set_aspect(float squeeze) { aspect=squeeze;hud_game_set_aspect(squeeze); }", read("src/hud.c"))
        hud = read("src/hud_game.c")
        self.assertIn("o.x[i] = (shz_lerpf(320.0f, px, squeeze)) * hud_scale_x + hud_off;", hud)
        self.assertIn("o.y[i] = py * hud_scale;", hud)
        layout = read("src/hud_layout.c")
        self.assertIn("px = HUD_WIDTH / 2 + (float)ox;", layout)
        self.assertIn("default: b[0] = w * -0.5f; b[1] = h * -0.5f; b[2] = w * 0.5f; b[3] = h * 0.5f; break;", layout)
        self.assertIn("dr.corner = HUD_ANCHOR_CENTER;", function("hud_crosshairs_draw", layout))

    def test_the_view_ray(self):
        ray = function("player_view_ray")
        self.assertIn("if (player_vehicle >= 0 && vehicle_view_position(pos)) return 1;", ray)   # seated: following_camera_deterministic + observer_postcheck
        self.assertIn("ff_tp_offset(offset);", ray)                                              # FIREFIGHT third person: this frame's aim
        self.assertIn("shz_vec3_init(ff_tp_cam.pos[0], ff_tp_cam.pos[1], ff_tp_cam.pos[2])", ray)   # the shoulder camera plus this frame's offset
        self.assertIn("full[0] = p.x; full[1] = p.y; full[2] = p.z;", ray)
        self.assertIn("ff_tp_socket_blend(full);", ray)                                          # zoomed: the weapon's firing socket, the same blend as the picture's camera
        self.assertIn("fftp_cam_blend(pos, full, ff_tp_pull);", ray)   # pos = cam + (full - cam) * ff_tp_pull (shz_vec3_lerp)
        self.assertIn("ff_tp_offset(offset);", function("chase_camera_frame"))                   # the picture's camera uses the same offset
        self.assertIn("ff_tp_socket_blend(pos);", function("chase_camera_frame"))
        self.assertIn("ff_tp_pull = k;", function("chase_camera_frame"))

    def test_the_gunner(self):
        conv = function("vehicle_gun_player_converge")
        for needle in ("aim_parameters(aw, -1, &ap)", "player_view_ray(view);", "aim_line_segment(view, dir, v->com, start, end);",
                       "gameplay_player_aim_point(&gameplay, start, end, &combat_world, a->point);", "a->deviation = ap.deviation_angle;"):
            self.assertIn(needle, conv, needle)
        frame = function("vehicle_guns_frame")
        self.assertIn("if (player) { dce_memset(&gun_aim, 0, sizeof(gun_aim)); gun_aim.resolve = vehicle_gun_player_converge; gun_aim.user = v; f.player = &gun_aim; }", frame)
        self.assertNotIn("vehicle_gun_player_converge(v, m, &f)", frame)   # no trace on a frame where no round fires (lead review item 4)
        vw = read("src/vehweapon.c")
        self.assertIn("if (!a->asked) { a->asked = 1; a->ok = (uint8_t)(a->resolve && a->resolve(a) != 0); }", vw)
        self.assertIn("if (a->ok) aim_line_converge(origin, out, a->point, a->has_target ? a->target : NULL, a->level, a->deviation, out);", vw)
        tags = read("src/aim_tags.c")
        self.assertIn("weapon_def_any(WPN_TYPES + k)", tags)   # the vehicle guns' weap tags: their aim assist block (the Warthog gun's 10 degree cone)

    def test_the_unit_origin(self):
        """aim_assist.c:608-614 measures the trace's start from the unit's object.position: the biped's origin (the sole), the seat marker, the vehicle's centre of mass."""
        unit = function("player_unit_origin")
        self.assertIn("out[k] = cam[k] - v->up[k] * VEHICLE_SEAT_EYE;", unit)
        self.assertIn("out[2] = cam[2] - coll_eye_offset(campaign_mode ? player_head : COLL_HEAD) - COLL_RADIUS;", unit)
        self.assertIn("aim_line_segment(o, aim_fwd, unit, start, end);", function("ff_tp_aim"))
        self.assertNotIn("aim_line_segment(view, aim_fwd, cam, start, end);", LEVEL)   # the eye is not the unit
        self.assertIn("aim_line_segment(view, aim_fwd, unit, start, end);", LEVEL)    # the seated passenger

    def test_the_seat_and_the_own_vehicle(self):
        self.assertIn("if (slot == -1) return player_vehicle >= 0 && player_vehicle < VEHICLE_MAX ? player_vehicle : -1;", function("vc_seat_of"))
        g = read("src/gameplay.c")
        self.assertIn("return vehicle_ops->seat_of(world->user, owner);", function("shooter_vehicle", g))
        hit = function("find_hit", g)
        self.assertIn("vehicle_ops->seat_of(world->user, i) == skip_vehicle) continue;   /* a rider of the shooter's vehicle */", hit)   # collisions.c:1693-1775
        self.assertIn("vehicle_ops->ray(world->user, from, dir, hit->dist, radius, skip_vehicle, &d, n);", hit)
        self.assertIn("find_hit(g, p->owner, p->ignore, (int)p->skip_vehicle - 1, p->pos, step.to, d->collision_radius, world, 1, 1, &hit);", g)   # projectiles.c:543-544: kept
        self.assertIn("const int skip_vehicle = shooter_vehicle(world, owner);   /* once per round, at its creation (projectiles.c:543-544) */", g)
        self.assertIn("gameplay_fire_projectile_from(&gameplay,t->projectile_def,origin,dir,-1,", function("fire_player_shot"))   # dir: the eye's, or (third person) the hands' aim at the eye's hit
        self.assertIn("gameplay_fire_projectile_from(&gameplay, s[i].projectile_def, s[i].origin, s[i].dir, owner, target, &combat_world);", function("vehicle_gun_shots"))
        self.assertIn("vehicle_camera_command(&vehicle_defs, v, player_seat, &vehicle_cam_marker[v->type][player_seat], pitch, &cmd);", function("player_seat_camera"))

if __name__ == "__main__":
    unittest.main()
