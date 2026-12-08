"""One camera for every draw pass (F-VIEW-SHAKE, 2026-11-05). level.c keeps two sets of view axes: right_axis / up_axis / fwd_axis are the camera the frame DRAWS (set_camera: the player
effect's shake included, the axes view_mat holds), aim_right / aim_up / aim_fwd are the same camera WITHOUT the shake (aim, fire, walk, collision rays, the audio listener). OpenCE has one
shaken camera for every draw (main/main.c:1161-1220 set_window_camera_values; sky render/render_sky.c:216-278; first person weapon first_person_weapons.c:1161; HUD markers
interface/hud.c:925) and the listener takes the observer (sound/sound_manager.c:3882-3883 and 3945-3952: the listener matrix from observer_get_camera, camera/observer.c:395, which carries no shake; main/main.c:1186-1199 shakes only the render camera). Source pins: the number of reader lines of each set in each function is listed below, so a new reader
fails until it is classified on purpose. The scanner matches braces (comments, strings and preprocessor lines do not count), so a function with a signature over several lines is its own function."""
from pathlib import Path
from functools import lru_cache
import re
import unittest
from bsp_stream_funcs.cextract import poc_branch, multiplayer_branch

LEVEL = (Path(__file__).resolve().parents[1] / "src/level.c").read_text(encoding="utf-8", errors="replace")

# reader lines of right_axis / up_axis / fwd_axis (the shaken camera) per function: draw passes only
SHAKEN = {
    "balanced_note": 1, "dir_to_camera": 3, "draw_flashlight_aim": 2, "draw_flood_pop": 4, "draw_fx": 6, "draw_lens_flares": 3, "draw_models": 7, "draw_ocean_water": 3, "og_sun_draw": 2, "draw_nebula_flare": 3, "draw_part": 1, "draw_plasma_floor": 1,
    "draw_space_planets": 1, "draw_sun": 4, "draw_viewmodel": 1, "draw_weapon_effects": 3, "emit_card": 3, "enemy_ship_fog": 1, "firefight_hits_draw": 1,
    "firefight_pickup_tags_draw": 1, "firefight_seals_draw": 1, "firefight_tags_draw": 1, "firefight_wave_plate_draw": 1, "gallery_key_marker_draw": 1,
    "gallery_model_pass": 1, "gsky_draw": 2, "gsky_fade_draw": 1, "head_ss_prepare": 2, "mp_cloth_draw": 1, "mp_hill_draw": 1, "mp_level_net_row": 1, "mp_markers_draw": 1, "numeric_entry": 2, "placed_decals_draw": 1, "skull_hand_at": 4, "skull_hand_place": 4, "sky_layer": 1, "to_camera": 3,
    "sh4der_fx_hook": 2, "view_to_world": 1, "viewmodel_place": 3, "weapon_effect_position": 3, "xfar_draw_in": 2,
}
# reader lines of aim_right / aim_up / aim_fwd (the unshaken camera) per function: aim, fire, walk, collision rays, the audio listener, occlusion rays, cut detection
AIM = {
    "ambient_frame": 1, "att_part": 1, "campaign_step": 1, "control_near_rows": 6, "control_offer_update": 1, "device_sound": 1, "drop_weapon": 2, "ff_tp_aim": 2, "firefight_player_body": 1,
    "firefight_spawn_spot": 2, "flashlight_aim_update": 1, "level_view": 20, "mp_deathvox_play": 1, "mp_target_step": 1, "player_died": 1, "player_hand_muzzle": 1,
    "player_melee_blow": 1, "script_camera_set_dead": 1, "scripted_effect": 1, "skull_drop": 2, "cam_cut_since": 2, "sun_ray_clear": 1, "vehicle_seated_input": 3, "vehicle_sound_frame": 1,
    "voice_clip_play": 1, "voice_frame": 1, "world_sound": 1,   # #191: the impulse's pan and fade (spatial_gains) hear the unshaken listener, as world_sound does
    "mp_lift_hum_tick": 1, "mp_pos_cue": 1,   # #499: the lift hum and the teleporter cue hear the unshaken listener (their ears), as world_sound does
}
# statements that read a shaken axis together with cam (or a value taken from cam) and not view_eye: the ACCEPTED depth dots of tier, LOD, sort, fog and cull decisions (tracker F-VIEW-SHAKE)
DEPTH_ON_CAM = {
    "balanced_note": 1, "draw_models": 4, "enemy_ship_fog": 1, "firefight_seals_draw": 1, "gallery_model_pass": 1, "mp_cloth_draw": 1, "mp_hill_draw": 1, "mp_level_net_row": 1, "placed_decals_draw": 1,   # #379: pd_pick(pd.rows, pd.count, cam, fwd_axis, ...): the nearest-48 pick by a depth dot, a cull / sort decision; the quads project through to_camera (view_mat, the shaken eye)
}
# reader lines of cam (the player's eye) in the draw passes above: distance, LOD, tier, cull and ray tests, which a shake must not move   # draw_models 11: #108 big_scene centre distance (LOD, a distance read)
# draw_viewmodel 4: F-LIGHT-MODES lamp_fill_object(cam, 0.25f, &fp_lit): the centre of the held gun's lamp fill reach (a distance test against the lamps, no projection)
CAM_IN_DRAW = {
    "balanced_note": 1, "draw_lens_flares": 1, "draw_models": 11, "draw_plasma_floor": 1, "draw_viewmodel": 4, "draw_weapon_effects": 2, "enemy_ship_fog": 1,
    "firefight_pickup_tags_draw": 2, "firefight_seals_draw": 2, "firefight_tags_draw": 1, "firefight_wave_plate_draw": 1, "gallery_model_pass": 1, "mp_cloth_draw": 1,
    "mp_markers_draw": 1, "mp_hill_draw": 1, "mp_level_net_row": 4, "placed_decals_draw": 1,   # #379: pd_pick(..., cam, ...) the nearest-48 distance / depth pick; the quads project through to_camera
}


def blank_literals(text):
    """text with comments, string and character literals replaced by spaces (newlines kept), so braces and names inside them never count."""
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c == "/" and i + 1 < n and text[i + 1] == "*":
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("".join("\n" if ch == "\n" else " " for ch in text[i:j]))
            i = j
        elif c == "/" and i + 1 < n and text[i + 1] == "/":
            j = text.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i))
            i = j
        elif c == '"' or c == "'":
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == "\\" else 1
            j = min(j + 1, n)
            out.append("".join("\n" if ch == "\n" else " " for ch in text[i:j]))
            i = j
        else:
            out.append(c)
            i += 1
    return "".join(out)


def _function_of_each_line(text):
    """{line number: function name} for every line inside a top level function body (signature lines of several lines included from the first line of the header)."""
    clean = blank_literals(text)
    lines = clean.split("\n")
    # preprocessor lines (and their continuations) never take part in the brace structure
    skip = [False] * len(lines)
    k = 0
    while k < len(lines):
        if lines[k].lstrip().startswith("#"):
            while True:
                skip[k] = True
                if not lines[k].rstrip().endswith("\\") or k + 1 >= len(lines):
                    break
                k += 1
        k += 1
    owner = {}
    depth = 0
    header = ""
    header_first = None
    name = None
    start = None
    for number, line in enumerate(lines, 1):
        if skip[number - 1]:
            continue
        for ch in line:
            if depth == 0:
                if ch == "{":
                    h = header.strip()
                    name = None
                    if h.endswith(")"):
                        close = len(h) - 1
                        level = 0
                        while close >= 0:
                            if h[close] == ")":
                                level += 1
                            elif h[close] == "(":
                                level -= 1
                                if level == 0:
                                    break
                            close -= 1
                        m = re.search(r"([A-Za-z_]\w*)\s*$", h[:close])
                        name = m.group(1) if m else None
                    start = header_first if header_first is not None else number
                    depth = 1
                    header = ""
                    header_first = None
                    continue
                if ch in ";}":
                    header = ""
                    header_first = None
                    continue
                if not ch.isspace() and header_first is None:
                    header_first = number
                if header_first is not None:
                    header += ch
            else:
                if ch == "{":
                    depth += 1
                elif ch == "}":
                    depth -= 1
                    if depth == 0:
                        if name:
                            for ln in range(start, number + 1):
                                owner[ln] = name
                        name = None
        if depth == 0 and header_first is not None and header.strip() == "":
            header_first = None
        if depth == 0 and header_first is not None:
            header += "\n"
    return owner


def mp_ff_release(text):
    """text with the release side of each `#if defined(DCE_MP_FF) && DCE_MP_FF` guard (the PARITYTEST-only FIREFIGHT switch, mk/mp.mk MP_FF): the
    guarded lines up to its #else, or to its #endif when it has none, are blanked, and so is its #endif. Line numbers are kept. ff_hosts opens its
    table in both branches and closes it once after the #endif, which would otherwise swallow every following function."""
    lines = text.split("\n")
    k = 0
    while k < len(lines):
        if not re.match(r"\s*#\s*if\s+defined\(DCE_MP_FF\)\s*&&\s*DCE_MP_FF\b", lines[k]):
            k += 1
            continue
        depth, j, cut = 0, k + 1, None
        while j < len(lines):
            d = re.match(r"\s*#\s*(if|ifdef|ifndef|else|elif|endif)\b", lines[j])
            if d and d.group(1) in ("if", "ifdef", "ifndef"):
                depth += 1
            elif d and d.group(1) == "endif":
                if depth == 0:
                    break
                depth -= 1
            elif d and depth == 0 and cut is None:   # #else (or #elif) of this guard: the release side starts after it
                cut = j
            j += 1
        for m in list(range(k, (cut if cut is not None else j) + 1)) + [j]:
            if m < len(lines):
                lines[m] = ""
        k = j + 1
    return "\n".join(lines)


@lru_cache(maxsize=4)
def function_of_each_line(text):
    # Inspect BOTH marked crossplay branches. Mutually exclusive opening braces
    # must not swallow every following function in the unpreprocessed source.
    owner = {}
    text = mp_ff_release(text)
    for mp in (False, True):
        for native in (False, True):
            branch = multiplayer_branch(poc_branch(text, native), mp)
            for line, name in _function_of_each_line(branch).items():
                # One shared implementation has conditional campaign/MP names.
                owner[line] = "level_view" if name == "level_view_match" else name
    return owner


def readers(text, names):
    """{function name or None: [line numbers]} of the lines whose code (comments and strings blanked) holds one of the names."""
    pattern = re.compile(r"\b(%s)\b" % "|".join(names))
    owner = function_of_each_line(text)
    found = {}
    for number, line in enumerate(blank_literals(text).split("\n"), 1):
        if pattern.search(line):
            found.setdefault(owner.get(number), []).append(number)
    return found


AX = re.compile(r"\b(right_axis|up_axis|fwd_axis)\b")


def mixed_statements(text):
    """{function: [first line of each statement]} for the statements that read a shaken axis together with cam (or a value assigned from cam earlier in the function) and not view_eye."""
    clean = blank_literals(text).split("\n")
    owner = function_of_each_line(text)
    spans = {}
    for number in range(1, len(clean) + 1):
        fn = owner.get(number)
        if fn:
            spans.setdefault(fn, []).append(number)
    found = {}
    for fn, numbers in spans.items():
        stmts = []   # (first line, text)
        cur, first = "", None
        for number in numbers:
            for ch_index, ch in enumerate(clean[number - 1] + "\n"):
                if first is None and not ch.isspace():
                    first = number
                cur += ch
                if ch in ";{}":
                    if cur.strip():
                        stmts.append((first or number, cur))
                    cur, first = "", None
        if cur.strip():
            stmts.append((first or numbers[-1], cur))
        derived = set()
        for line_no, st in stmts:
            if AX.search(st) and (re.search(r"\bcam\b", st) or any(re.search(r"\b%s\b" % d, st) for d in derived)) and "view_eye" not in st:
                found.setdefault(fn, []).append(line_no)
            if re.search(r"\bcam\b", st):
                for m in re.finditer(r"(\w+)\s*=\s*[^,;]*?\bcam\b", st):
                    derived.add(m.group(1))
    return found


def reader_counts(text, names):
    found = readers(text, names)
    found.pop("set_camera", None)
    declaration = found.pop(None, [])
    return {name: len(lines) for name, lines in sorted(found.items())}, declaration


def inject(text, signature, line):
    """text with `line` as the first statement of the function whose definition starts with `signature` (its opening brace may sit lines below)."""
    start = text.index(signature)
    brace = text.index("{", start)
    return text[:brace + 1] + "\n    " + line + text[brace + 1:]


class ViewAxesSplit(unittest.TestCase):
    def test_shaken_axes_are_read_only_by_the_listed_draw_passes(self):
        counts, declaration = reader_counts(LEVEL, ["right_axis", "up_axis", "fwd_axis"])
        self.assertEqual(1, len(declaration))
        self.assertEqual(SHAKEN, counts, "a new reader of the shaken axes: classify it in SHAKEN (draws) or use aim_* (aim, collision, audio)")

    def test_aim_axes_are_read_only_by_the_listed_aim_collision_and_audio_functions(self):
        counts, declaration = reader_counts(LEVEL, ["aim_right", "aim_up", "aim_fwd"])
        self.assertEqual(1, len(declaration))
        self.assertEqual(AIM, counts, "a new reader of the unshaken axes: a draw pass reads the shaken ones")
        self.assertEqual(set(), set(SHAKEN) & set(AIM))
        self.assertGreaterEqual(sum(AIM.values()), 40)

    def test_set_camera_keeps_the_unshaken_set_and_publishes_the_shaken_one(self):
        start = LEVEL.index("static void set_camera(void) {")
        body = LEVEL[start:LEVEL.index("\n}\n", start)]
        keep = body.index("memcpy(aim_right, right_axis")
        self.assertLess(body.index("right_axis[0] = sy;"), keep)          # built first
        self.assertLess(keep, body.index("shz_vec3_t vr = "))              # kept before the shake rotates anything
        shaken = body.index("right_axis[0] = vr.x;")
        self.assertLess(body.index("vf = f; vu = u; vr = shz_vec3_neg(l);"), shaken)
        self.assertLess(shaken, body.index("float *e = view_mat.elem;"))  # and view_mat takes the same vr / vu / vf

    def test_the_shake_seed_is_the_game_tick_not_the_wall_clock(self):
        # OpenCE rolls the shake once per game tick (effects/player_effects.c:893-908): a campaign frame seeds from gameplay.tick, a cutscene frame from the scene tick
        start = LEVEL.index("static void set_camera(void) {")
        body = LEVEL[start:LEVEL.index("\n}\n", start)]
        seed = body[body.index("uint32_t seed ="):]
        seed = seed[:seed.index("\n")]
        self.assertIn("cine_shake_tick", seed)
        self.assertIn("gameplay.tick", seed)
        self.assertRegex(LEVEL, r"cine_shake_tick=frame->elapsed>0\.0f\?\(uint32_t\)\(frame->elapsed\*30\.0f\):0u;")


class ScannerSeesWhatItShould(unittest.TestCase):
    """The pins above are only as good as the scanner: these mutants of level.c must each be caught."""
    SHAKEN_NAMES = ["right_axis", "up_axis", "fwd_axis"]

    def test_braces_in_comments_strings_and_macros_do_not_end_a_function(self):
        text = ("#define OPEN_BRACE {\nstatic void a(int x,\n              int y) {   /* } */\n    char c = '}'; const char *s = \"}{\";\n    if (x) { y++; }\n    fwd_axis[0] = 0;\n}\n"
                "static void b(void) {\n    right_axis[0] = 0;\n}\n")
        found = readers(text, self.SHAKEN_NAMES)
        self.assertEqual({"a": [6], "b": [9]}, found)

    def test_a_read_in_a_function_with_a_signature_over_several_lines_is_its_own(self):
        for signature in ("static int body_start(", "static int emit_card(", "static void sky_layer(", "static void gallery_frame("):
            mutant = inject(LEVEL, signature, "float leak = fwd_axis[0];")
            name = signature.split()[2].rstrip("(")
            found = readers(mutant, self.SHAKEN_NAMES)
            self.assertIn(name, found, signature)
            counts, _ = reader_counts(mutant, self.SHAKEN_NAMES)
            if name in SHAKEN:
                self.assertEqual(SHAKEN[name] + 1, counts[name])
            else:
                self.assertNotIn(name, SHAKEN)
            self.assertNotEqual(SHAKEN, counts, "%s: the new read must fail the pin" % name)

    def test_a_shaken_read_in_level_view_is_caught(self):
        mutant = inject(LEVEL, "int level_view(", "float leak = right_axis[0];")
        counts, _ = reader_counts(mutant, self.SHAKEN_NAMES)
        self.assertIn("level_view", counts)
        self.assertNotEqual(SHAKEN, counts)

    def test_an_aim_read_in_a_draw_pass_is_caught(self):
        mutant = inject(LEVEL, "static void draw_fx(", "float leak = aim_fwd[0];")
        counts, _ = reader_counts(mutant, ["aim_right", "aim_up", "aim_fwd"])
        self.assertIn("draw_fx", counts)
        self.assertNotEqual(AIM, counts)

    def test_an_extra_aim_read_in_level_view_is_counted(self):
        mutant = inject(LEVEL, "int level_view(", "float leak = aim_fwd[0];")
        counts, _ = reader_counts(mutant, ["aim_right", "aim_up", "aim_fwd"])
        self.assertEqual(AIM["level_view"] + 1, counts["level_view"])
        self.assertNotEqual(AIM, counts)


class ShakenEye(unittest.TestCase):
    """F-VIEW-SHAKE D2: a pass that turns a point into view space (or back) with the shaken axes takes the matching eye, view_eye (cam plus the translation shake, the eye view_mat holds).
    A mix of the shaken axes with the unshaken cam is off by the shake translation (a floor, a card or a HUD marker would slide off the BSP). Distance, LOD, tier, cull and ray tests keep cam."""
    def test_cam_reads_left_in_the_draw_passes_are_the_listed_decisions(self):
        counts, _ = reader_counts(LEVEL, ["cam"])
        found = {name: counts[name] for name in SHAKEN if name in counts}
        self.assertEqual(CAM_IN_DRAW, found, "a new cam read in a draw pass: view_eye if it projects with the axes, else list it in CAM_IN_DRAW")

    def test_no_projection_mixes_cam_with_the_shaken_axes(self):
        # a statement that reads a shaken axis together with cam, or with a value taken from cam earlier in the function (draw_models' dx, dy, dz), and no view_eye, is a mixed projection
        counts = {name: len(lines) for name, lines in sorted(mixed_statements(LEVEL).items())}
        self.assertEqual(DEPTH_ON_CAM, counts, "cam and the shaken axes in one statement: view_eye if it projects to the screen, else list the depth dot in DEPTH_ON_CAM")

    def test_the_old_draw_models_cull_shape_is_caught(self):
        fixed = "shz_vec3_init(dx + (cam[0] - view_eye[0]), dy + (cam[1] - view_eye[1]), dz + (cam[2] - view_eye[2])),"
        self.assertEqual(1, LEVEL.count(fixed))
        mutant = LEVEL.replace(fixed, "shz_vec3_init(dx, dy, dz),")
        counts = {name: len(lines) for name, lines in sorted(mixed_statements(mutant).items())}
        self.assertEqual(DEPTH_ON_CAM["draw_models"] + 1, counts["draw_models"])
        self.assertNotEqual(DEPTH_ON_CAM, counts)

    def test_a_new_mix_in_a_draw_pass_is_caught(self):
        mutant = inject(LEVEL, "static void draw_fx(", "float leak = (fx_leak[0] - cam[0]) * right_axis[0];")
        counts = {name: len(lines) for name, lines in sorted(mixed_statements(mutant).items())}
        self.assertEqual(DEPTH_ON_CAM.get("draw_fx", 0) + 1, counts["draw_fx"])

    def test_the_projecting_passes_use_view_eye(self):
        for needle in ("static void to_camera(const float p[3], float out[3]) {\n    float dx = p[0] - view_eye[0]",
                       "out[a] = shz_fmaf(v[2], fwd_axis[a], shz_fmaf(v[1], up_axis[a], shz_fmaf(v[0], right_axis[a], view_eye[a])))",
                       "pl->pos[i] = view_eye[i];\n        pl->r[i * 3 + 0] = fwd_axis[i];",
                       "memcpy(f.eye, view_eye, sizeof(f.eye));",
                       "fhit_arrows(&ff.hits, view_eye, right_axis, fwd_axis, a)",
                       "memcpy(unit_pos[units], view_eye, sizeof(unit_pos[units]));",
                       "shz_vec3_t offset = shz_vec3_sub(shz_vec3_init(view_eye[0], view_eye[1], view_eye[2]),   /* the cell"):
            self.assertIn(needle, LEVEL)
        self.assertEqual(4, LEVEL.count("memcpy(v.cam, view_eye, sizeof(v.cam));"))
        self.assertEqual(1, LEVEL.count("memcpy(v.cam, cam, sizeof(v.cam));"))   # ambient_frame: the audio listener keeps the unshaken eye
        self.assertLess(LEVEL.index("static void ambient_frame(float dt) {"), LEVEL.index("memcpy(v.cam, cam, sizeof(v.cam));"))

    def test_set_camera_publishes_the_shaken_eye_after_the_shake(self):
        start = LEVEL.index("static void set_camera(void) {")
        body = LEVEL[start:LEVEL.index("\n}\n", start)]
        self.assertLess(body.index("eye = shz_vec3_add(eye, eye_shift);"), body.index("view_eye[0] = eye.x;"))
        self.assertLess(body.index("view_eye[0] = eye.x;"), body.index("float *e = view_mat.elem;"))

    def test_a_new_cam_read_in_a_draw_pass_is_caught(self):
        mutant = inject(LEVEL, "static void draw_fx(", "float leak = cam[0];")
        counts, _ = reader_counts(mutant, ["cam"])
        self.assertNotEqual(CAM_IN_DRAW, {name: counts[name] for name in SHAKEN if name in counts})


if __name__ == "__main__":
    unittest.main()
