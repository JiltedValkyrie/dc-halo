"""a10 (The Pillar of Autumn) as a campaign map: the module of the generic compiler (vehicles spec D1).

Moved out of convert_campaign.py unchanged (phase P-A2, gate: byte-identical a10.dccp, objects.bin, ai.bin, cameras.bin, runtime_audit.json):
the THREADS list, the cheat entry points, the hand-built opening and bridge tracks, the BSP file names and the stage gates.
"""
NAME = "a10"
PLAYABLE = True
STRICT = True   # an unsupported REQUIRED operation fails the conversion (it must not deadlock a mission)
INLINE_CONVERSATIONS = True   # DEPARTURE: ai_conversation blocks its thread here (her approved a10 timing, F78/F82 frozen); OpenCE does not (ai_script.c:2794)
SCRIPT_SFX_LOOPS = (r"sound\sfx\weapons\plasma rifle\charging",)   # #363: tutorial_hud_shield's zapper hum (game_sound.c:758): the plasma pistol charge loop, already resident (play block "wpncharge")
CHAIR_SEATS = True   # #365: bridge_flavor's vehicle_load_magic of the crew into the bridge chairs (units.c vehicle_scripting_load_magic): CAMP_ACTOR_SEAT, src/level.c chair_seats_frame
CINEMATIC_MUSIC_CARRY = ("x10_music04", "x20_music_4")   # F-CINE-MUSIC-WAKE (Scholar 2026-11-05): the only x10 / x20 / x30 cues that outlast their scene (8.3 s / 12.3 s); OpenCE plays them on into the level (MUSIC value[0] = 1); x30 none
FLAGS = 1       # src/campaign.h CAMPAIGN_FLAG_A10_STAGES: the cryo and bridge stages hold BSP switches
# the three movies (build_cinematics.py): scene 0 x10 starts in a10_space (BSP 7), 1 x20 on the bridge (a10b, 1), 2 x30 in a10g (6); OpenCE wraps
# each in cinematic_skip_start. These rows are OpenCE's; the Dreamcast stitch of x20 (the handover below baked onto the end of x20's timeline, "merge",
# no second scene load, DEPARTURE: docs/CAMPAIGN_PRESENTATION.md "Keyes handover merged into x20") is a10's cutscene patch, tools/assets/cs_patch/a10.json,
# laid over them by campaign_maps.cinematic_scenes; the separate handover scene stays for the START-skipped x20, which OpenCE follows with it
CINEMATIC_SCENES = (("x10", "x10", {"bsp": 7, "skippable": True}), ("x20", "x20", {"bsp": 1, "skippable": True}), ("x30", "x30", {"bsp": 6, "skippable": True}),
                    # the in-level handover after x20 (docs/CUTSCENE_CENSUS.md C2): outside the skip window, the unit's camera at chief_basea10
                    ("x20_handover", "cinematic_x20", {"bsp": 1, "tail": "cinematic_skip_stop", "player_camera": "chief_basea10"}))
SKIPPED_STATICS = {}
strict_starts = True
SCOPE = "Dreamcast gameplay adaptation of full a10, not complete HSC emulation"

THREADS = (
    ("mission_bsp", 1), ("mission_cryo_explosion", 1), ("mission_containment_1", 1),
    ("mission_crossfire", 1), ("tutorial_first_contact", 1),
    ("mission_shoot", 2), ("mission_cafeteria", 2), ("mission_airlock_1", 2),
    ("mission_flank", 2), ("mission_loop", 2), ("mission_airlock_2", 2),
    ("mission_knot", 2), ("mission_stairs", 2), ("mission_containment_2", 2),
    ("mission_lifepod_1", 2), ("mission_tunnel", 2), ("cryo_search", 2),
    ("mission_boom", 2), ("mission_final", 2),
    ("test_looking_cycle_center", 0), ("test_looking_cycle_left", 0), ("test_looking_cycle_right", 0), ("test_looking_cycle_up", 0),
    ("test_looking_cycle_down", 0), ("test_looking_cycle", 0), ("test_looking_choose_cycle", 0),   # the tutorial's look test (continuous, run from the start)
    ("tutorial_moving_jump", 1), ("tutorial_moving_crouch", 1), ("tutorial_ladder", 1),   # hint scripts of the tutorial (auto-start)
    ("test_melee", 2), ("tutorial_light", 2), ("tutorial_weapon", 2),
    ("flavor_intercom", 1), ("flavor_rumble", 1), ("bridge_flavor_cycle", 1), ("lifepod_1_blasts", 2),   # continuous ship life
    ("music_a10", 1), ("music_a10_01", 1), ("music_a10_03", 1), ("music_a10_04", 1),
    ("music_a10_05", 1), ("music_a10_06", 1), ("music_a10_07", 1),
)
# Level select (src/campaign.c sections): the volume that the section's mission thread waits on first, the scenario cheat flag whose facing the
# section keeps, and the BSP that has floor inside the volume (probed against bsp/*.dcc: the tunnel's trigger is in a10e, its cheat flag in a10f).
# The start sits in that volume, so the segment's first trigger fires on load (docs/CAMPAIGN_RUNTIME.md). Not the cheat flag itself:
# those developer teleports lie 4 to 23 wu past the trigger. A switch volume (bsp1,2, bsp5,6) is entered in its destination BSP, where it does not switch.
SECTION_TRIGGERS = {1: ("bridge_trigger_1", "cheat_bridge_flag", 1), 2: ("bsp1,2", "cheat_airlock_1_flag", 2), 3: ("lifepod_1_trigger_1", "cheat_lifepod_1_flag", 4),
                    4: ("tunnel_trigger_close", "cheat_tunnel_flag_1", 4), 5: ("bsp5,6", "cheat_final_flag", 6)}
CHEAT_BSP = {"cheat_bridge_flag": 1, "cheat_airlock_1_flag": 2, "cheat_lifepod_1_flag": 4, "cheat_tunnel_flag_1": 5, "cheat_final_flag": 6}
LIMITATIONS = [
    "The tutorial and fast_setup run as scripted. Cryotube unit_open renders the source stand opening clip and unit_exit_vehicle renders the Chief's CT-driver exit clip at the tube driver marker; the tube stays render-only because a10 has no vehicle simulation here. OpenCE's cryotube graph has no closing clip, so unit_close returns to bind pose",
    "NPC arrival volume tests are real (F98, 2026-10-31: live actor body centres)",
    "AI: simplified navigation (cluster and portal A*), no vehicles, Flood or Sentinels, no cover or flee behaviour (docs/CAMPAIGN_RUNTIME.md)",
    "Squads use deterministic starting locations and maximum listed difficulty count",
    "Generic door extent; collision/render integration must use actual model where available",
    "Conversation variant 1 chosen deterministically; actors do not run to the player and their speech does not interrupt",
    "Recorded unit-control animations of the cutscenes: bipeds walk the simulated root motion, vehicles hold a pose (docs/CAMPAIGN_PRESENTATION.md)",
    "Bridge cinematic uses original entry gates and post-scene teleport; captain staging delegated",
    "Final battle retains original volume groups, enemy waits/timeouts and end trigger timeout",
]


def bsp_names(pack, scn):
    return [f"a10{chr(97 + bsp)}" for bsp in range(7)]   # a10a..a10g


def threads(inventory, scripts):
    return THREADS


def start_override(inventory, bsp, position, yaw):
    """The scenario's player start of BSP 0 lies 1 wu beside the cryotube (-55.43, 0.80) and the Chief stood there, outside the pod. OpenCE:
    mission_a10's opening calls `unit_enter_vehicle player0 cryotube_1 "CT-driver"` (units.c unit_scripting_enter_vehicle :4799), which seats the
    unit in the CT-driver seat. The seated unit's first person eye is the seat's CAMERA marker (units.c unit_get_camera_position: parent object
    position, then `parent_seat->camera.marker_name` when the vehicle has one; first_person_camera.c first_person_camera_for_unit_and_vector :159:
    position, no seat flag so the vehicle's forward). The CT-driver seat names marker `camera` (tag `levels\\a10\\devices\\cryotube\\cryotube`).
    The start is the feet point under that eye: the eye is COLL_EYE_STAND (0.62 wu, src/collision.h) above the feet (teleport: cam = pos +
    COLL_RADIUS + coll_eye_offset(standing)). The `driver` marker is the Chief's own origin (the render path, level.c sync_cryo_choreography),
    not the eye: using it put the eye 0.43 wu off the tube's centre line (the marker is 0.15 wu aft and 0.21 wu below the camera). Markers are
    model-node space: node 0 of the tube turns it -90 degrees about x (the port's quaternion convention, anim.c anim_mat_from), so the tube's
    model y is its up axis here; model_point applies each node's default transform up to the root. The tube's yaw is applied; pitch and roll are
    0 in the scenario. The unit keeps the start's facing (the scenario's own facing, 0.43 degrees off the tube's forward)."""
    if bsp != 0:
        return position, yaw
    import sys
    from pathlib import Path
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
    import math
    import halotags as ht
    names = inventory["object names"]
    index = next((i for i, n in enumerate(names) if n["name"] == "cryotube_1" and n["object type"] == "vehicle"), None)
    if index is None:
        return position, yaw
    tube = inventory["vehicles"][names[index]["object index"]]
    tags = {t.index: t for t in ht.load_map("a10").tags}
    vehicle = tags[inventory["vehicle palette"][tube["type"]]["name"]["tag_index"] & 0xFFFF].node
    model = vehicle["model"].tag.node
    seat = next((s for s in vehicle["seats"] if s["label"].lower() == "ct-driver"), None)
    camera = seat["camera marker name"] if seat is not None else ""
    marker = next((i for mk in model["markers"] if camera and mk["name"] == camera for i in mk["instances"]), None)
    if marker is None:
        return position, yaw
    local = model_point(model, marker["node index"], list(marker["translation"]))
    c, s = math.cos(tube["rotation"][0]), math.sin(tube["rotation"][0])
    eye = 0.62   # COLL_EYE_STAND (src/collision.h): the eye above the feet point
    return [tube["position"][0] + local[0] * c - local[1] * s, tube["position"][1] + local[0] * s + local[1] * c, tube["position"][2] + local[2] - eye], yaw


def model_point(model, node, p):
    """A point in a node's frame -> the model root frame: each node's default transform up to the root, the port's convention (src/anim.c
    anim_mat_from, OpenCE matrix4x3_rotation_from_quaternion): forward, left and up are the rows, p' = p . rows + default translation."""
    while node is not None and 0 <= node < len(model["nodes"]):
        nd = model["nodes"][node]
        x, y, z, w = nd["default rotation"]
        n2 = x * x + y * y + z * z + w * w
        k = 2.0 / n2 if n2 > 1e-12 else 0.0
        xs, ys, zs = k * x, k * y, k * z
        xx, xy, xz, yy, yz, zz = x * xs, x * ys, x * zs, y * ys, y * zs, z * zs
        wx, wy, wz = w * xs, w * ys, w * zs
        rows = ((1 - (yy + zz), xy - wz, xz + wy), (xy + wz, 1 - (xx + zz), yz - wx), (xz - wy, yz + wx, 1 - (xx + yy)))
        t = nd["default translation"]
        p = [p[0] * rows[0][i] + p[1] * rows[1][i] + p[2] * rows[2][i] + t[i] for i in range(3)]
        node = nd["parent node index"]
    return p


def point_bsp(name):
    """BSP of the hand-placed cutscene flags: the scene points sit in BSP 1, the developer teleports in their mission's BSP."""
    return 1 if name in ("chief_basea10", "player1_playona10") else CHEAT_BSP.get(name)


def startup_tracks(c, k, start_point):
    """The hand-built tracks of a10: dc_opening (the cryo start) and dc_bridge (the bridge scene). Moved unchanged from Compiler.build;
    `c` is the Compiler, `k` the convert_campaign module (constants)."""
    def opening():
        c.event("movie", 0)
        c.event("teleport", start_point)
        # Scenario encounters without 'not initially created' exist before waking missions.
        for index,encounter in enumerate(c.inv["encounters"]):
            if not encounter["flags"]&1: c.event("spawn",index)
        c.wake_script("x10_post")            # mission_a10: the first wake after the cinematic; x10_post object_creates the doors and props the scenario does not place automatically (objects.c object_new_from_scenario skips them at load)
        c.event("screen", 0, 4, 0xffffff)    # mission_a10: fade_out 1 1 1 0, the screen is white until the setup fades in
        # mission_a10: Normal wakes tutorial_setup, any other difficulty fast_setup; both are dormant scripts that become tracks
        start=len(c.pred);c.token("difficulty");c.token("const",value=1);c.token("=")
        branch=c.emit("branch",start,3)
        c.wake_script("tutorial_setup")
        jump=c.emit("jump")
        c.code[branch][3]=len(c.code)
        c.wake_script("fast_setup")
        c.code[jump][1]=len(c.code)
        start=len(c.pred);c.token("global",c.globals["mark_fast_setup"]);c.token("global",c.globals["mark_tutorial_setup"]);c.token("or")
        c.emit("wait", start, 3, value=-1)   # (sleep_until (or $mark_fast_setup $mark_tutorial_setup) 1)
        c.set_constant(k.STAGE_GLOBAL, 1)
        c.set_constant(c.globals["global_intercom"], 1)   # main_setup (waked by mission_a10): the announcements and the hull rumble start
        c.set_constant(c.globals["global_rumble"], 1)
        c.event("objective", 26)
        c.event("checkpoint")
    c.track("dc_opening", 0, opening)
    # Preserve bridge entry, 2-second staging, and leave-or-approach predicate.
    def bridge():
        c.wait_volume("bridge_trigger_1")
        c.set_constant(c.globals["play_music_a10_01"], 0)   # mission_bridge: the first set after the volume wait ends the cryo music (music_a10_01 stops its loop) before game_save and cinematic_x20
        c.set_constant(c.globals["test_bridge_active"], 1)   # mission_bridge: the crew go about their business while the player is here
        c.event("checkpoint")
        c.statement(c.roots["bridge_flavor"]["root"])
        c.wait_volume("bridge_all")
        start = len(c.pred); c.token("const", value=60)
        c.emit("delay", start, 1)
        start = len(c.pred)
        c.token("volume", c.volumes["bridge_trigger_3"])
        c.token("volume", c.volumes["bridge_all"]); c.token("not"); c.token("or")
        c.emit("wait", start, 4, value=-1)
        c.set_constant(c.globals["mark_bridge_cutscene_start"], 1)
        c.set_constant(c.globals["test_bridge_active"], 0)
        c.event("checkpoint", 0, k.SAVE_AUX["game_save_totally_unsafe"])   # cinematic_skip_start: the save before the bridge scene
        c.movie_settle()
        c.event("movie", 1)
        points = c.inv["cutscene flags"]
        c.event("teleport", next(i for i,p in enumerate(points) if p["name"]=="chief_basea10"))
        c.event("movie", [row[0] for row in CINEMATIC_SCENES].index("x20_handover"))   # cinematic_x20 after the skip window: Keyes hands the Chief the pistol (docs/CUTSCENE_CENSUS.md C2), not skippable
        c.set_constant(c.globals["mark_bridge_cutscene"], 1)
        c.set_constant(c.globals["play_music_a10_03"], 1)
        c.set_constant(k.STAGE_GLOBAL, 2)
        for dormant in ("flavor_boarding", "flavor_watchit", "title_escape"):   # mission_a10's wakes after the bridge scene; x20 wakes the escape title
            c.wake_script(dormant)
        for name in ("crossfire", "crossfire_anti", "fetch"):
            c.event("erase", next(i for i,e in enumerate(c.inv["encounters"]) if e["name"]==name))
        c.event("objective", 27)
        c.event("checkpoint")
    c.track("dc_bridge", 1, bridge)
