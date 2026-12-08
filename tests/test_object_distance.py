"""OBJECT DISTANCE (VIDEO WORLD tab): the reach rules of src/level.c, compiled and run on the host, and their wiring.

The rules are the Dreamcast departure written up in docs/PERF_NOTES.md (OpenCE has no object draw distance); these tests pin what the README promises:
props, vehicles and allied / neutral bipeds draw to the slider (capped by the far clip) and fade over the last 15%, the exemptions keep the far clip,
enemies keep MODEL_FAR, doors / panels / light fixtures take the slider (a doorway door keeps MODEL_FAR), pickups twice MODEL_FAR up to 50 wu, all fading over the last 15%."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")


def function(name):
    """the definition (not a forward declaration): the signature line ends in `{` (a comment may follow), up to the closing brace in column 0"""
    return re.search(rf"^static [^\n(]*\b{name}\([^\n]*\)\s*\{{[^\n]*\n.*?^\}}", LEVEL, re.S | re.M).group()


FIXTURE = r'''
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#define GP_MAX_ACTORS 32
#define VEHICLE_MAX_SEATS 4
#define MODEL_FAR model_far
static float model_far = 12.0f, pickup_far_static = 12.0f;   /* level.c: model_far moves with DYNAMIC, pickup_far_static is the menu's */
#define CARD_FAR 70.0f
#define FF_PROP_REACH 200.0f
typedef struct { int distant; void *card_mem; int enemy_ship; int bridge_always; int xfar_self; void *xquad, *xfar; int beam_emitter; int character; uint32_t beam_far; } model_t;   /* xfar_self: level.c XFAR, a light prop on its own mesh; beam_emitter: #171; character: xfar_on skips a character (its m->xfar is its SUPER XFAR mesh, 731de0c7 #265) */
typedef struct { int kind, cinema_anim, cull, actor, corpse, vehicle, seated, representation, bot, portal_door, device; } placement_t;
#define DEVICE_NAMES 4
typedef struct { int valid, bound; float bound_radius; } device_t;   /* #105 B big_machine: the OpenCE bounding sphere devices_bind kept */
static struct { device_t dev[DEVICE_NAMES]; } devices;
enum { MAP_A10, MAP_C20 };
static int current_map = MAP_C20, cinema_devices;
static int map_current(void) { return current_map; }
typedef struct { unsigned faction; } gameplay_actor_t;
static struct { gameplay_actor_t actors[GP_MAX_ACTORS]; } gameplay;
typedef struct { int8_t driver, gunner; uint8_t rider[VEHICLE_MAX_SEATS], rider_actor[VEHICLE_MAX_SEATS]; } vehicle_t;
static struct { vehicle_t v[4]; } vehicles;
static int cinema_mode, player_vehicle = -1, shooter[GP_MAX_ACTORS], firefight_mode;
static int far_props_on = 1;   /* FAR PROPS (level.c): on, so the reach rules under test see the XFAR forms */
static float far_gameplay = 72.0f, object_far, map_far = 90.0f;
static uint8_t actor_vehicle[GP_MAX_ACTORS];
static int actor_shooter(int a) { return a >= 0 && shooter[a]; }
static int faction_hostile_to_player(unsigned f) { return f == 1; }   /* faction 1: Covenant */
static int placement_may_card(const model_t *m, const placement_t *pl) { (void)m; return pl->representation == 2; }
#define XFAR_WU 50.0f
#define XFAR_HANDOFF_FADE 0.05f   /* #513 level.c: the mesh-to-XFAR crossfade band */
static unsigned dbg_bits;   /* level.c DEBUG COMPARE (dev images): off here */
#define MENU_DBG_ROCKS_OFF 32u
#define MENU_DBG_QUADS_OFF 64u
#define CULL_UNIT 0.1f
'''

MAIN = r'''
static int near(float a, float b) { return fabsf(a - b) < 1e-3f; }
int main(void) {
    model_t m = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, sky = {1, 0, 0, 0, 0, 0, 0, 0, 0, 0}, ship = {0, 0, 1, 0, 0, 0, 0, 0, 0, 0};
    int fades;
    placement_t prop = {0}, seat = {0}, veh = {0}, ally = {0}, enemy = {0}, rider = {0};
    seat.seated = 1;
    veh.vehicle = 1; veh.actor = -1;
    prop.actor = -1;
    seat.actor = -1;
    ally.actor = 3; gameplay.actors[3].faction = 0;
    enemy.actor = 4; gameplay.actors[4].faction = 1;
    rider.actor = 5; gameplay.actors[5].faction = 1;

    /* the slider, capped by the far clip; 0 is the far clip */
    object_far = 36.0f;  assert(near(object_reach(), 36.0f));
    object_far = 0.0f;   assert(near(object_reach(), 72.0f));
    object_far = 200.0f; assert(near(object_reach(), 72.0f));
    far_gameplay = 43.2f; object_far = 55.0f; assert(near(object_reach(), 43.2f));   /* a30 Performance: 60% of 72 */
    far_gameplay = 72.0f; object_far = 36.0f;

    /* Far scenery: complementary handoff, a fixed 50 wu (152 m) reach, world clip capped, never past 50 wu of OBJECT DISTANCE.
     * Exercise both directions: alpha depends on distance, never travel history. */
    object_far = 16.0f;
    assert(near(xfar_reach(), 50.0f));
    assert(near(xfar_alpha(13.6f * 13.6f), 0.0f));
    assert(near(xfar_alpha(14.8f * 14.8f), 0.0f));   /* #513: the band is the last 5 %, 15.2 .. 16 */
    assert(near(xfar_alpha(15.6f * 15.6f), 0.5f));
    assert(near(handoff_fade(object_reach(), 15.6f * 15.6f) + xfar_alpha(15.6f * 15.6f), 1.0f));
    assert(near(xfar_alpha(16.0f * 16.0f), 1.0f));
    assert(near(xfar_alpha(24.0f * 24.0f), 1.0f));
    assert(near(xfar_alpha(46.25f * 46.25f), 0.5f));
    assert(near(xfar_alpha(50.0f * 50.0f), 0.0f));
    object_far = 36.0f; far_gameplay = 43.2f;
    assert(near(xfar_reach(), 43.2f));
    object_far = 55.0f; far_gameplay = 72.0f;   /* past XFAR_WU: no far form */
    assert(object_reach() >= xfar_reach());
    object_far = 36.0f; far_gameplay = 72.0f;

    /* the fade: opaque to 85% of the reach, alpha 0 at the reach */
    assert(near(reach_fade(36.0f, 30.0f * 30.0f), 1.0f));
    assert(near(reach_fade(36.0f, 36.0f * 36.0f), 0.0f));
    assert(near(reach_fade(36.0f, 40.0f * 40.0f), 0.0f));
    assert(near(reach_fade(36.0f, 33.3f * 33.3f), 0.5f));

    /* props: the slider and the fade; not the seated Chief, not a cutscene; a .pl cull is its own reach, faded (2026-10-27) */
    assert(far_scenery(&prop) && !far_scenery(&seat));
    assert(near(object_reach_rule(&m, &prop, &fades), 36.0f) && fades);
    m.xfar_self = 1;
    assert(near(object_reach_rule(&m, &prop, &fades), 50.0f) && fades);
    m.xfar_self = 0;
    placement_t culled = prop; culled.cull = 55;
    assert(near(object_reach_rule(&m, &culled, &fades), 5.5f) && fades);
    assert(near(placement_reach(&m, &culled, 0), 5.5f));
    assert(near(placement_reach(&m, &prop, 0), 36.0f));
    assert(object_reach_rule(&sky, &prop, &fades) == 0.0f);
    cinema_mode = 1; assert(object_reach_rule(&m, &prop, &fades) == 0.0f && !fades); cinema_mode = 0;

    /* vehicles: the slider and the fade, unless the player is aboard or a shooter crews it */
    vehicles.v[0].driver = vehicles.v[0].gunner = -1;   /* empty seats (0 is the player) */
    assert(near(object_reach_rule(&m, &veh, &fades), 36.0f) && fades);
    player_vehicle = 0;
    assert(near(object_reach_rule(&m, &veh, &fades), 72.0f) && !fades);   /* ridden */
    player_vehicle = -1;
    vehicles.v[0].gunner = 0;
    assert(near(object_reach_rule(&m, &veh, &fades), 72.0f) && !fades);   /* the player is its gunner */
    vehicles.v[0].gunner = -1;
    vehicles.v[0].driver = 6;                                              /* actor slot 5 drives */
    assert(near(object_reach_rule(&m, &veh, &fades), 36.0f) && fades);    /* a calm driver */
    shooter[5] = 1;
    assert(near(object_reach_rule(&m, &veh, &fades), 72.0f) && !fades);   /* an attacking driver: not culled */
    shooter[5] = 0;
    vehicles.v[0].driver = -1;
    vehicles.v[0].rider[1] = 2; vehicles.v[0].rider_actor[1] = 4;          /* actor slot 3 rides */
    assert(near(object_reach_rule(&m, &veh, &fades), 36.0f) && fades);
    shooter[3] = 1;
    assert(near(object_reach_rule(&m, &veh, &fades), 72.0f) && !fades);   /* a shooting passenger */
    shooter[3] = 0;
    vehicles.v[0].rider[1] = 1;
    assert(near(object_reach_rule(&m, &veh, &fades), 72.0f) && !fades);   /* the player rides along */
    vehicles.v[0].rider[1] = 0;
    assert(near(placement_reach(&m, &veh, 0), 36.0f) && near(placement_reach(&m, &veh, 1), 36.0f));

    /* FIREFIGHT (Halo: DCE DEPARTURE, level.c object_reach_rule): a shooting crew does not exempt a vehicle (it is inside the arena and fades like a prop), only the player's own seat does; a Chief bot fades */
    firefight_mode = 1;
    shooter[5] = 1; vehicles.v[0].driver = 6;
    assert(near(object_reach_rule(&m, &veh, &fades), 36.0f) && fades);    /* an attacking driver still fades */
    shooter[5] = 0; vehicles.v[0].driver = -1;
    player_vehicle = 0;
    assert(near(object_reach_rule(&m, &veh, &fades), 72.0f) && !fades);   /* the player's vehicle never */
    player_vehicle = -1;
    vehicles.v[0].gunner = 0;
    assert(near(object_reach_rule(&m, &veh, &fades), 72.0f) && !fades);
    vehicles.v[0].gunner = -1;
    placement_t bot = {0}; bot.actor = -1; bot.bot = 1;
    assert(near(object_reach_rule(&m, &bot, &fades), 36.0f) && fades);
    assert(near(object_reach_rule(&m, &prop, &fades), FF_PROP_REACH) && !fades);   /* her ask 2026-10-26: the arena's props are never culled by range and never fade */
    assert(near(placement_reach(&m, &prop, 0), FF_PROP_REACH));
    firefight_mode = 0;

    /* the seated Chief: his vehicle's reach, the far clip, no fade */
    assert(near(object_reach_rule(&m, &seat, &fades), 72.0f) && !fades);

    /* AI riders follow their vehicle, hostile or not */
    actor_vehicle[5] = 1;
    assert(near(object_reach_rule(&m, &rider, &fades), 36.0f) && fades);
    player_vehicle = 0;
    assert(near(object_reach_rule(&m, &rider, &fades), 72.0f) && !fades);
    player_vehicle = -1;
    actor_vehicle[5] = 0;
    assert(near(object_reach_rule(&m, &rider, &fades), 0.0f) && near(placement_reach(&m, &rider, 0), MODEL_FAR));

    /* allies and neutrals: the slider; enemies, shooters, .pl cull and cards keep their rules */
    assert(near(object_reach_rule(&m, &ally, &fades), 36.0f) && fades);
    assert(near(placement_reach(&m, &ally, 1), 36.0f));
    assert(object_reach_rule(&m, &enemy, &fades) == 0.0f && !fades);
    assert(near(placement_reach(&m, &enemy, 0), MODEL_FAR));
    shooter[3] = 1; assert(object_reach_rule(&m, &ally, &fades) == 0.0f); shooter[3] = 0;
    placement_t card = ally; card.representation = 2;
    assert(object_reach_rule(&m, &card, &fades) == 0.0f);
    placement_t acull = ally; acull.cull = 80;
    assert(object_reach_rule(&m, &acull, &fades) == 0.0f && near(placement_reach(&m, &acull, 0), 8.0f));
    placement_t body = ally; body.corpse = 1;
    assert(object_reach_rule(&m, &body, &fades) == 0.0f);

    /* weapons, equipment, doors, panels, light fixtures: MODEL_FAR (not the slider) with the fade (pickups since 2026-10-27); not a cutscene or a card; a .pl cull fades at its own reach */
    for (int kind = 3; kind <= 7; kind++) {
        placement_t dev = prop; dev.kind = kind;
        assert(!far_scenery(&dev));
        /* her ruling 2026-10-28: doors, panels and light fixtures (kinds 5..7) take OBJECT DISTANCE; a door covering a doorway portal keeps MODEL_FAR */
        /* the pickups (kinds 3 / 4, 2026-10-29): twice MODEL_FAR at the menu's DRAW DISTANCE, at most 50 wu; DYNAMIC lowering model_far does not shrink it */
        const float want = kind >= 5 ? object_reach() : 24.0f;
        assert(near(object_reach_rule(&m, &dev, &fades), want) && fades);
        if (kind <= 4) {
            model_far = 3.6f;  assert(near(object_reach_rule(&m, &dev, &fades), 24.0f));   /* DYNAMIC at its floor */
            model_far = 15.0f; assert(near(object_reach_rule(&m, &dev, &fades), 30.0f));   /* DYNAMIC above the start */
            pickup_far_static = 40.0f; assert(near(object_reach_rule(&m, &dev, &fades), 50.0f));   /* the cap */
            pickup_far_static = 12.0f; model_far = 12.0f;
        }
        assert(near(placement_reach(&m, &dev, 0), want) && near(placement_reach(&m, &dev, 1), want));
        placement_t gate = dev; gate.portal_door = 1;
        assert(near(object_reach_rule(&m, &gate, &fades), kind >= 5 ? MODEL_FAR : 24.0f) && fades);   /* portal_door is a machine's (kinds 5..7) */
        {   /* #408: a model with a light beam: its row reaches xfar_reach (never less than the rule gave), kinds 5..7 only, not a row with its own cull */
            model_t beam = m; beam.beam_far = 1u;
            const float far = xfar_reach() > want ? xfar_reach() : want;
            assert(near(object_reach_rule(&beam, &dev, &fades), kind >= 5 ? far : want) && fades);
            placement_t bcull = dev; bcull.cull = 55; assert(near(object_reach_rule(&beam, &bcull, &fades), 5.5f) && fades);
        }
        cinema_mode = 1; assert(object_reach_rule(&m, &dev, &fades) == 0.0f && !fades); cinema_mode = 0;
        placement_t dcull = dev; dcull.cull = 55; assert(near(object_reach_rule(&m, &dcull, &fades), 5.5f) && fades);
        placement_t dfar = dev; dfar.cull = 300; assert(near(object_reach_rule(&m, &dfar, &fades), 30.0f) && near(placement_reach(&m, &dfar, 0), 30.0f) && fades);   /* 2026-10-28: Visible up to is not capped at MODEL_FAR (12 here) */
        placement_t dcard = dev; dcard.representation = 2; assert(object_reach_rule(&m, &dcard, &fades) == 0.0f && !fades);
    }
    /* enemy ships (user ruling 2026-10-21): OpenCE's z_far (map_far, past the shortened far clip), no fade (a fogged far card by then), crewed or not;
     * not as scenery, not in a cutscene */
    vehicles.v[0].driver = vehicles.v[0].gunner = -1;
    assert(near(object_reach_rule(&ship, &veh, &fades), 90.0f) && !fades);
    shooter[5] = 1; vehicles.v[0].driver = 6;
    assert(near(object_reach_rule(&ship, &veh, &fades), 90.0f) && !fades);
    shooter[5] = 0; vehicles.v[0].driver = -1;
    map_far = 60.0f; assert(near(object_reach_rule(&ship, &veh, &fades), 72.0f)); map_far = 90.0f;   /* never short of the far clip */
    assert(near(object_reach_rule(&ship, &prop, &fades), 36.0f));   /* a crashed ship as scenery: the slider */
    cinema_mode = 1; assert(object_reach_rule(&ship, &veh, &fades) == 0.0f); cinema_mode = 0;
    placement_t rifle = prop; rifle.kind = 4;
    assert(near(object_reach_rule(&m, &rifle, &fades), 24.0f) && fades);
    firefight_mode = 1; assert(near(object_reach_rule(&m, &rifle, &fades), FF_PROP_REACH) && !fades); firefight_mode = 0;   /* the ring: never culled by range, as the props (2026-10-27) */
    /* #105 B: a bound machine whose OpenCE bounding radius is at least BIG_MACHINE_WU takes the gameplay far reach, no fade (c20 lift platforms); a small one, an unbound one and a scene keep their rule (a10 too since her 2026-11-10 lift) */
    placement_t lift = prop; lift.kind = 5; lift.device = 1;
    devices.dev[1].valid = devices.dev[1].bound = 1; devices.dev[1].bound_radius = 25.0f;
    assert(near(object_reach_rule(&m, &lift, &fades), far_gameplay) && !fades);
    devices.dev[1].bound_radius = 9.0f; assert(near(object_reach_rule(&m, &lift, &fades), object_reach()) && fades); devices.dev[1].bound_radius = 25.0f;
    devices.dev[1].bound = 0; assert(near(object_reach_rule(&m, &lift, &fades), object_reach())); devices.dev[1].bound = 1;
    current_map = MAP_A10; assert(near(object_reach_rule(&m, &lift, &fades), far_gameplay) && !fades); current_map = MAP_C20;   /* a10 too since her 2026-11-10 lift */
    cinema_mode = cinema_devices = 1; assert(object_reach_rule(&m, &lift, &fades) == 0.0f); cinema_mode = cinema_devices = 0;
    return 0;
}
'''


class ReachRuleTests(unittest.TestCase):
    def test_reach_rules_c(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        fade = re.search(r"^#define REACH_FADE .*$", LEVEL, re.M).group()
        cull = re.search(r"^#define CULL_UNIT .*$", LEVEL, re.M).group()
        big = re.search(r"^#define BIG_MACHINE_WU .*$", LEVEL, re.M).group()
        beam = re.search(r"^static float beam_body_reach\(.*$", LEVEL, re.M).group()   # #408: a one line function (function() wants a closing brace in column 0)
        body = big + "\n" + "\n".join(function(n) for n in ("big_machine", "object_reach", "far_scenery", "reach_fade", "xfar_reach", "xfar_near_reach", "handoff_fade", "xfar_alpha", "xfar_on", "vehicle_player_aboard", "vehicle_reach_exempt")) + "\n" + beam + "\n" + "\n".join(function(n) for n in ("beam_far_row",
                                                "object_reach_rule", "placement_reach"))
        ffmesh = re.search(r"^#define FF_XFAR_MESH_WU .*$", LEVEL, re.M).group()
        pickup = "\n".join(re.search(rf"^#define {n} .*$", LEVEL, re.M).group() for n in ("PICKUP_REACH_SCALE", "PICKUP_REACH_CAP")) + "\n" + function("pickup_reach")
        source = FIXTURE + fade + "\n" + ffmesh + "\n" + pickup + "\n" + body + "\n" + MAIN
        with tempfile.TemporaryDirectory() as folder:
            c = Path(folder) / "object_distance.c"
            exe = Path(folder) / "object_distance.exe"
            c.write_text(source)
            subprocess.run([cc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I",
                            str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(c), "-o", str(exe), "-lm"], check=True)
            subprocess.run([str(exe)], check=True)


class WiringTests(unittest.TestCase):
    def test_far_mesh_and_card_share_both_fades(self):
        self.assertIn("const float alpha = xfar_alpha(dist2);", function("xfar_draw"))
        draw = function("xfar_draw_in")
        self.assertIn("draw_fade = alpha < 1.0f ? alpha : 0.0f;", draw)
        self.assertIn("draw_alpha = (uint8_t)(alpha * 255.0f);", draw)

    def test_slider_is_read_at_level_start_and_resume(self):
        apply = function("video_apply_options")
        self.assertIn("video_object_distance[video_option(video ? video->object_distance : -1, VIDEO_OBJECT_DISTANCE_COUNT,", apply)

    def test_dead_scenery_table_and_card_fade_are_gone(self):
        for gone in ("scenery_far_by_option", "scenery_far_reach", "scenery_mesh_fade", "SCENERY_FADE", "SCENERY_REACH_SHARE"):
            self.assertNotIn(gone, LEVEL, gone)

    def test_crew_follows_its_vehicle(self):
        riders = function("vehicle_riders_frame")
        self.assertIn("memset(actor_vehicle, 0, sizeof(actor_vehicle));", riders)
        self.assertIn("actor_vehicle[slot] = (uint8_t)(vi + 1);", riders)
        self.assertIn("memset(actor_vehicle, 0, sizeof(actor_vehicle));", function("vehicles_frame"))

    def test_draw_models_admits_the_fade_and_poses_allies(self):
        draw = function("draw_models")
        self.assertIn("object_reach_rule(m, pl, &reach_fades)", draw)
        self.assertIn("fade = handoff ? handoff_fade(object_reach_wu, dist2) : reach_fade(object_reach_wu, dist2);", draw)
        self.assertIn("object_reach_wu > 0.0f", draw)          # beyond_mesh off and the pose kept inside the reach


if __name__ == "__main__":
    unittest.main()
