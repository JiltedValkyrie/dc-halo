/* Host test of src/shadow.c (OpenCE object shadow fade and colour, the Dreamcast quad). Built by tests/test_depth_cues.py. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "shadow.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)
#define NEAR(a, b, eps) (fabsf((a) - (b)) <= (eps))

int main(void) {
    const float black[3] = { 0.03f, 0.03f, 0.03f }, light[3] = { 0.85f, 0.85f, 0.85f }, mid[3] = { 0.75f, 0.75f, 0.75f };
    /* render_objects.c:1164-1178: nothing at or under 30 px or 0.19 darkness, full from 45 px and 0.30 */
    CHECK(shadow_intensity(30.0f, black, 0.0f) == 0.0f, "30 px: none");
    CHECK(NEAR(shadow_intensity(37.5f, black, 0.0f), 0.5f, 1e-5f), "37.5 px: half (%g)", shadow_intensity(37.5f, black, 0.0f));
    CHECK(shadow_intensity(400.0f, black, 0.0f) == 1.0f, "big and dark: full");
    CHECK(shadow_intensity(400.0f, light, 0.0f) == 0.0f, "darkness 0.15: none");
    CHECK(NEAR(shadow_intensity(400.0f, mid, 0.0f), (0.25f - 0.19f) * 9.0909081f, 1e-4f), "darkness 0.25 (%g)", shadow_intensity(400.0f, mid, 0.0f));
    CHECK(NEAR(shadow_intensity(400.0f, black, 0.75f), 0.25f, 1e-6f), "camouflage scales it");
    CHECK(shadow_intensity(1e30f, black, 0.0f) == 1.0f, "a movie star (REAL_MAX pixels)");

    /* the vertex colour: dst x (1 - c) = lerp(dst, dst x shadow, intensity) */
    CHECK(shadow_argb(black, 1.0f) == 0xfff7f7f7u, "full black-ish shadow %08x", shadow_argb(black, 1.0f));
    CHECK(shadow_argb(black, 0.0f) == 0xff000000u, "no intensity: no darkening");
    const float tint[3] = { 1.0f, 0.5f, 0.0f };
    CHECK(shadow_argb(tint, 1.0f) == 0xff0080ffu, "per channel %08x", shadow_argb(tint, 1.0f));

    /* the disc: white middle, black corners and edge, symmetric */
    uint16_t tex[SHADOW_TEXTURE * SHADOW_TEXTURE];
    shadow_disc_texture(tex, SHADOW_TEXTURE);
    CHECK(tex[16 * SHADOW_TEXTURE + 16] == 0xffffu && tex[0] == 0 && tex[SHADOW_TEXTURE * SHADOW_TEXTURE - 1] == 0 && tex[16 * SHADOW_TEXTURE] == 0,
          "disc centre %04x corner %04x edge %04x", tex[16 * SHADOW_TEXTURE + 16], tex[0], tex[16 * SHADOW_TEXTURE]);
    CHECK(tex[5 * SHADOW_TEXTURE + 9] == tex[9 * SHADOW_TEXTURE + 5] && tex[5 * SHADOW_TEXTURE + 9] == tex[26 * SHADOW_TEXTURE + 22], "symmetric");

    /* the vehicle box: full across most of the box (where the disc has already faded), black at the edge, symmetric */
    uint16_t box[SHADOW_TEXTURE * SHADOW_TEXTURE];
    shadow_box_texture(box, SHADOW_TEXTURE);
    CHECK(box[16 * SHADOW_TEXTURE + 16] == 0xffffu && (box[16 * SHADOW_TEXTURE] >> 5 & 0x3f) <= 1 && box[0] == 0, "box centre %04x edge %04x", box[16 * SHADOW_TEXTURE + 16], box[16 * SHADOW_TEXTURE]);
    CHECK(box[16 * SHADOW_TEXTURE + 24] == 0xffffu && (box[24 * SHADOW_TEXTURE + 24] & 0x1f) > (tex[24 * SHADOW_TEXTURE + 24] & 0x1f),
          "box: full at half way along an axis, darker than the disc toward the corner (%04x vs %04x)", box[24 * SHADOW_TEXTURE + 24], tex[24 * SHADOW_TEXTURE + 24]);
    CHECK(box[5 * SHADOW_TEXTURE + 9] == box[9 * SHADOW_TEXTURE + 5] && box[5 * SHADOW_TEXTURE + 9] == box[26 * SHADOW_TEXTURE + 22], "box symmetric");

    /* a biped 0.5 above a floor at z 0, light straight down: the quad is its footprint on the floor, lifted */
    shadow_caster_t c = { { 1.0f, 2.0f, 0.5f }, 0.5f, { 0.3f, 0.0f, 0.0f }, { 0.0f, 0.2f, 0.0f }, { 0.0f, 0.0f, -1.0f } };
    float end[3], quad[4][3];
    shadow_ray(&c, end);
    CHECK(NEAR(end[2], 0.5f - 2.0f, 1e-6f), "ray 4 r down");
    float floor_p[3] = { 1.0f, 2.0f, 0.0f }, up[3] = { 0.0f, 0.0f, 1.0f };
    float fade = shadow_quad(&c, floor_p, up, 0.25f, quad);
    CHECK(fade == 1.0f, "feet on the floor: full (%g)", fade);
    CHECK(NEAR(quad[0][0], 0.7f, 1e-5f) && NEAR(quad[0][1], 2.2f, 1e-5f) && NEAR(quad[3][0], 1.3f, 1e-5f) && NEAR(quad[3][1], 1.8f, 1e-5f) &&
          NEAR(quad[0][2], SHADOW_LIFT, 1e-6f), "footprint TL (%g %g %g) BR (%g %g)", quad[0][0], quad[0][1], quad[0][2], quad[3][0], quad[3][1]);

    /* light at 45 degrees along +x: the footprint slides +x by its height over the floor, so the shadow leans away from the light */
    c.dir[0] = 0.70710678f; c.dir[2] = -0.70710678f;
    fade = shadow_quad(&c, floor_p, up, 0.35f, quad);
    CHECK(fade == 1.0f && NEAR(quad[0][0], 0.7f + 0.5f - SHADOW_LIFT, 1e-3f), "leaning shadow (%g)", quad[0][0]);

    /* far below: fades out at 4 r */
    c.dir[0] = 0.0f; c.dir[2] = -1.0f;
    CHECK(NEAR(shadow_quad(&c, floor_p, up, 0.6875f, quad), 0.5f, 1e-5f), "2.75 r below: half (%g)", shadow_quad(&c, floor_p, up, 0.6875f, quad));
    CHECK(shadow_quad(&c, floor_p, up, 1.0f, quad) == 0.0f, "4 r below: none");
    /* a wall the vector grazes: none */
    float wall[3] = { 1.0f, 0.0f, 0.0f };
    CHECK(shadow_quad(&c, floor_p, wall, 0.2f, quad) == 0.0f, "grazed wall: no quad");
    {   /* FAIRY (user 2026-10-22): the foot cone stays on the foot, points away from the light, grows with the light's slope, fades with height */
        const float flat_p[3] = { 0.0f, 0.0f, 0.0f }, upn[3] = { 0.0f, 0.0f, 1.0f }, hint[3] = { 1.0f, 0.0f, 0.0f };
        shadow_foot_t f = { { 2.0f, 1.0f, 0.05f }, { 1.0f, 0.0f, -1.0f }, 0.08f };   /* a 45 degree light travelling +x */
        float q[4][3];
        CHECK(NEAR(shadow_foot_quad(&f, hint, flat_p, upn, q), 1.0f - 0.05f / SHADOW_FOOT_LIFT, 1e-5f), "foot 5 cm up: nearly full");
        const float len = 0.08f * (SHADOW_FOOT_MIN_LEN + SHADOW_FOOT_GAIN * 1.0f);
        /* TL/TR at the tip (the heel), BL/BR ahead: the cone runs from the tip away from the light only (2026-10-24) */
        CHECK(NEAR(q[0][0], 2.0f, 1e-4f) && NEAR(q[2][0], 2.0f + len, 1e-4f), "cone along +x from the tip (%g %g)", q[0][0], q[2][0]);
        CHECK(NEAR(q[0][1] + q[1][1], 2.0f, 1e-4f) && NEAR(fabsf(q[0][1] - q[1][1]), 0.16f, 1e-4f), "centred on the foot across, 2 radii wide");
        CHECK(NEAR(q[0][2], SHADOW_LIFT, 1e-5f) && NEAR(q[3][2], SHADOW_LIFT, 1e-5f), "on the lifted floor");
        f.away[0] = 3.0f; f.away[2] = -1.0f;   /* a low light: capped at SHADOW_FOOT_MAX_SLOPE */
        shadow_foot_quad(&f, hint, flat_p, upn, q);
        CHECK(NEAR(q[2][0] - q[0][0], 0.08f * (SHADOW_FOOT_MIN_LEN + SHADOW_FOOT_GAIN * SHADOW_FOOT_MAX_SLOPE), 1e-4f), "low light: longest cone");
        f.away[0] = 0.0f; f.away[1] = 0.0f; f.away[2] = -1.0f;   /* overhead: the shortest cone along the caster's axis */
        shadow_foot_quad(&f, hint, flat_p, upn, q);
        CHECK(NEAR(q[2][0] - q[0][0], 0.08f * SHADOW_FOOT_MIN_LEN, 1e-4f) && NEAR(q[0][1] + q[1][1], 2.0f, 1e-4f), "overhead: short, along the hint");
        f.away[0] = -1.0f; f.away[2] = -1.0f;   /* the light from the other side: the cone turns, the foot stays */
        shadow_foot_quad(&f, hint, flat_p, upn, q);
        CHECK(q[2][0] < 2.0f && NEAR(q[0][0], 2.0f, 1e-4f), "the cone follows the light, the tip stays");
        f.foot[2] = SHADOW_FOOT_LIFT + 0.01f;
        CHECK(shadow_foot_quad(&f, hint, flat_p, upn, q) == 0.0f, "foot in the air: none");
        f.foot[2] = 0.0f;
        const float wall_n[3] = { 1.0f, 0.0f, 0.0f };
        CHECK(shadow_foot_quad(&f, hint, flat_p, wall_n, q) == 0.0f, "wall: none");
        static uint16_t tex[SHADOW_TEXTURE * SHADOW_TEXTURE];
        shadow_foot_texture(tex, SHADOW_TEXTURE);
        const unsigned foot_row = (unsigned)(SHADOW_FOOT_APEX * SHADOW_TEXTURE), mid = SHADOW_TEXTURE / 2;
        const unsigned at_foot = tex[foot_row * SHADOW_TEXTURE + mid] >> 11, far = tex[(SHADOW_TEXTURE - 6) * SHADOW_TEXTURE + mid] >> 11;
        const unsigned narrow = tex[foot_row * SHADOW_TEXTURE + 4] >> 11, wide = tex[(SHADOW_TEXTURE - 8) * SHADOW_TEXTURE + 4] >> 11;
        CHECK(at_foot >= 28 && far > 0 && far < at_foot, "darkest at the foot, fading away (%u %u)", at_foot, far);
        CHECK(wide > narrow, "a cone: wider away from the foot (%u %u)", narrow, wide);
        CHECK(tex[0] == 0 && tex[SHADOW_TEXTURE - 1] == 0 && tex[SHADOW_TEXTURE * SHADOW_TEXTURE - 1] == 0, "clear corners");
        /* the feet: pelvis, left / right thigh, calf, foot (a biped), then a hovering model */
        const float c[7 * 3] = { 0, 0, 0.45f,  0, 0.08f, 0.35f,  0, -0.08f, 0.35f,  0, 0.08f, 0.2f,  0, -0.08f, 0.2f,  0.02f, 0.09f, 0.04f,  0.02f, -0.09f, 0.05f };
        const float r[7] = { 0.1f, 0.08f, 0.08f, 0.07f, 0.07f, 0.06f, 0.06f };
        uint8_t feet[2];
        CHECK(shadow_pick_feet(c, r, 7, 0.0f, 0.7f, feet) == 2 && feet[0] == 5 && feet[1] == 6, "biped: both feet (%u %u)", feet[0], feet[1]);
        float rz[7] = { 0.1f, 0.08f, 0.08f, 0.07f, 0.07f, 0.0f, 0.06f };   /* the left foot has no vertices: the lowest is the right foot, the other side the left calf */
        CHECK(shadow_pick_feet(c, rz, 7, 0.0f, 0.7f, feet) == 1 && feet[0] == 6 && feet[1] == SHADOW_NO_FOOT, "calves are above the foot zone (%u %u)", feet[0], feet[1]);
        CHECK(shadow_pick_feet(c, r, 5, 0.0f, 0.7f, feet) == 0 && feet[0] == SHADOW_NO_FOOT, "no node low enough: no feet");
    }

    /* FAIRY / FOGGY HILL: what a character's floor shadow is (user 2026-10-22: FOGGY HILL "use the fairy shadows instead of blobs for bipeds ... in addition to the soft shadows") */
    {
        CHECK(SHADOW_FAIRY_CASTERS == 32 && SHADOW_FAIRY_CASTERS <= SHADOW_QUEUE, "every visible character, the queue's cap (2026-10-24; six before)");
        for (unsigned rank = 0; rank < 40; rank++) {
            CHECK(shadow_fairy_choice(0, rank, 1) == SHADOW_CHOICE_BLOB && shadow_fairy_choice(0, rank, 0) == SHADOW_CHOICE_BLOB, "neither mode: the blob (rank %u)", rank);
            const int near = rank < SHADOW_FAIRY_CASTERS;
            CHECK(shadow_fairy_choice(1, rank, 1) == (near ? SHADOW_CHOICE_CONES : SHADOW_CHOICE_SKIP), "FAIRY biped rank %u", rank);
            CHECK(shadow_fairy_choice(1, rank, 0) == (near ? SHADOW_CHOICE_BLOB : SHADOW_CHOICE_SKIP), "FAIRY without feet rank %u", rank);
            CHECK(shadow_fairy_choice(2, rank, 1) == (near ? SHADOW_CHOICE_CONES : SHADOW_CHOICE_BLOB), "FOGGY HILL biped rank %u: cones within the cap, the blob after", rank);
            CHECK(shadow_fairy_choice(2, rank, 0) == SHADOW_CHOICE_BLOB, "FOGGY HILL without feet rank %u: the blob", rank);
        }
    }

    /* the caster queue (user 2026-10-23: vehicles ALWAYS get their box, outside the shadow cap) */
    {
        shadow_queue_t q[SHADOW_QUEUE + SHADOW_VEHICLES];
        unsigned n = 0;
        for (unsigned i = 0; i < 20; i++) n = shadow_queue_add(q, n, 16, SHADOW_VEHICLES, i, 10.0f + (float)i, 1.0f, 0);   /* 20 characters, 16 fit */
        CHECK(n == 16, "16 characters: %u", n);
        for (unsigned i = 0; i < n; i++) CHECK(q[i].placement == i && !q[i].vehicle, "the 16 nearest characters in order");
        n = shadow_queue_add(q, n, 16, SHADOW_VEHICLES, 100, 500.0f, 1.0f, 1);   /* a vehicle farther than all of them */
        CHECK(n == 17 && q[16].placement == 100 && q[16].vehicle, "a far vehicle is queued although the 16 characters fill the cap");
        n = shadow_queue_add(q, n, 16, SHADOW_VEHICLES, 101, 1.0f, 1.0f, 1);   /* a vehicle nearer than every character */
        CHECK(n == 18 && q[0].placement == 101 && q[0].vehicle, "a near vehicle sorts first");
        n = shadow_queue_add(q, n, 16, SHADOW_VEHICLES, 102, 5.0f, 1.0f, 0);   /* a character nearer than the 16th: it replaces the farthest character, never a vehicle */
        unsigned chars = 0, vehicles = 0;
        for (unsigned i = 0; i < n; i++) { chars += !q[i].vehicle; vehicles += q[i].vehicle; }
        CHECK(n == 18 && chars == 16 && vehicles == 2, "a nearer character replaces the farthest character: %u characters %u vehicles", chars, vehicles);
        for (unsigned i = 0; i + 1 < n; i++) CHECK(q[i].dist2 <= q[i + 1].dist2, "nearest first");
        for (unsigned i = 0; i < 10; i++) n = shadow_queue_add(q, n, 16, SHADOW_VEHICLES, 200 + i, 20.0f + (float)i, 1.0f, 1);
        vehicles = 0;
        for (unsigned i = 0; i < n; i++) vehicles += q[i].vehicle;
        CHECK(vehicles == SHADOW_VEHICLES && n <= SHADOW_QUEUE + SHADOW_VEHICLES, "at most %d vehicles (%u)", SHADOW_VEHICLES, vehicles);
        n = shadow_queue_add(q, n, 0, SHADOW_VEHICLES, 300, 0.5f, 1.0f, 0);   /* cap 0 (OFF): no character */
        CHECK(q[0].placement != 300, "a zero character cap queues no character");
        n = 0;
        n = shadow_queue_add(q, n, 4, SHADOW_VEHICLES, 1, 3.0f, 1.0f, 0);
        n = shadow_queue_add(q, n, 4, SHADOW_VEHICLES, 2, 3.0f, 1.0f, 1);
        CHECK(n == 2, "an old 4 blob cap leaves the vehicle in");
    }

    /* who gets a volume (her confirmed order 2026-10-23): the hero list, the extras, the enemies, Cortana, the lifepod pilot, the editor override */
    {
        shadow_actor_t a;
        memset(&a, 0, sizeof(a));
        CHECK(shadow_character_class(&a) == SHADOW_CLASS_OTHER, "a friendly character that is nobody in particular: OTHER (a marine)");
        a.chief = 1;
        CHECK(shadow_character_class(&a) == SHADOW_CLASS_HERO, "the Chief is a hero (no dialogue needed)");
        memset(&a, 0, sizeof(a)); a.keyes = 1;
        CHECK(shadow_character_class(&a) == SHADOW_CLASS_HERO, "Keyes");
        memset(&a, 0, sizeof(a)); a.johnson = 1;
        CHECK(shadow_character_class(&a) == SHADOW_CLASS_HERO, "Johnson (marine_armored variant 100, or his own model)");
        for (int crew = SHADOW_CREW_CREWMAN; crew <= SHADOW_CREW_ENGINEER; crew++) {
            memset(&a, 0, sizeof(a)); a.crew = (uint8_t)crew; a.speaking = 1;
            CHECK(shadow_character_class(&a) == SHADOW_CLASS_HERO, "speaking crew %d is a hero", crew);
            a.speaking = 0;
            CHECK(shadow_character_class(&a) != SHADOW_CLASS_HERO, "an extra crew %d (the panic and sitting crew) is never a hero", crew);
        }
        memset(&a, 0, sizeof(a)); a.crew = SHADOW_CREW_CREWMAN;
        CHECK(shadow_character_class(&a) == SHADOW_CLASS_OTHER, "a non speaking crewman: allowed in what is left (OTHER)");
        memset(&a, 0, sizeof(a)); a.crew = SHADOW_CREW_PILOT; a.speaking = 1; a.lifepod_scene = 1;
        CHECK(shadow_character_class(&a) == SHADOW_CLASS_NONE, "the lifepod scene's pilot is explicitly out");
        a.lifepod_scene = 0;
        CHECK(shadow_character_class(&a) == SHADOW_CLASS_HERO, "the pilot elsewhere, speaking, is a hero");
        memset(&a, 0, sizeof(a)); a.crew = SHADOW_CREW_ENGINEER; a.hostile = 1; a.speaking = 1;
        CHECK(shadow_character_class(&a) == SHADOW_CLASS_HERO, "a speaking engineer is a hero although the model is hostile");
        a.speaking = 0;
        CHECK(shadow_character_class(&a) == SHADOW_CLASS_NONE, "an engineer extra is an enemy: none");
        memset(&a, 0, sizeof(a)); a.hostile = 1;
        CHECK(shadow_character_class(&a) == SHADOW_CLASS_NONE, "an enemy gets none");
        a.override = 1;
        CHECK(shadow_character_class(&a) == SHADOW_CLASS_HERO, "an enemy flagged hero in the editor is a hero");
        memset(&a, 0, sizeof(a)); a.chief = 1; a.override = 2;
        CHECK(shadow_character_class(&a) == SHADOW_CLASS_NONE, "the editor can force a hero off");
        memset(&a, 0, sizeof(a)); a.cortana = 1; a.chief = 1; a.override = 1;
        CHECK(shadow_character_class(&a) == SHADOW_CLASS_NONE, "Cortana never, whatever the flag");
        memset(&a, 0, sizeof(a)); a.corpse = 1; a.keyes = 1;
        CHECK(shadow_character_class(&a) == SHADOW_CLASS_NONE, "a body never");
        /* the ranges: 3 wu for a character, 5 wu from a vehicle's hull, the same hysteresis band */
        CHECK(shadow_range_of(SHADOW_CLASS_HERO) == SHADOW_VOLUME_RANGE && shadow_range_of(SHADOW_CLASS_OTHER) == SHADOW_VOLUME_RANGE && shadow_range_of(SHADOW_CLASS_VEHICLE) == SHADOW_VEHICLE_RANGE, "ranges by class");
        CHECK(SHADOW_VOLUME_RANGE == 3.0f && SHADOW_VEHICLE_RANGE == 5.0f, "her 3 wu and 5 wu");
        CHECK(shadow_volume_in_range_class(SHADOW_CLASS_HERO, 2.9f * 2.9f, 0) && !shadow_volume_in_range_class(SHADOW_CLASS_HERO, 3.1f * 3.1f, 0), "a character at 3 wu");
        CHECK(shadow_volume_in_range_class(SHADOW_CLASS_VEHICLE, 4.9f * 4.9f, 0) && !shadow_volume_in_range_class(SHADOW_CLASS_VEHICLE, 5.1f * 5.1f, 0), "a vehicle at 5 wu");
        CHECK(shadow_volume_in_range_class(SHADOW_CLASS_VEHICLE, 5.5f * 5.5f, 1) && !shadow_volume_in_range_class(SHADOW_CLASS_VEHICLE, 6.1f * 6.1f, 1), "the vehicle's band to 6 wu");
        CHECK(shadow_volume_in_range(2.0f * 2.0f, 0) == shadow_volume_in_range_class(SHADOW_CLASS_HERO, 2.0f * 2.0f, 0), "the old call is the character's");
        /* her rules 6a and 6c (2026-10-23): the Chief in a cutscene always, at any range; a rider with the vehicle's 5 wu; everyone else by class */
        memset(&a, 0, sizeof(a)); a.chief = 1; a.cutscene = 1;
        CHECK(shadow_actor_in_range(&a, SHADOW_CLASS_HERO, 100.0f * 100.0f, 0) && shadow_actor_in_range(&a, SHADOW_CLASS_HERO, 1e9f, 0), "the Chief in a cutscene keeps his volume at any range");
        a.cutscene = 0;
        CHECK(shadow_actor_in_range(&a, SHADOW_CLASS_HERO, 2.0f * 2.0f, 0) && !shadow_actor_in_range(&a, SHADOW_CLASS_HERO, 4.0f * 4.0f, 0), "the Chief on foot in gameplay: the 3 wu range (no volume there anyway)");
        a.seated = 1; a.cutscene = 1;
        CHECK(shadow_actor_in_range(&a, SHADOW_CLASS_HERO, 4.5f * 4.5f, 0) && !shadow_actor_in_range(&a, SHADOW_CLASS_HERO, 5.5f * 5.5f, 0), "a rider is measured with the vehicle's 5 wu, never 'always'");
        memset(&a, 0, sizeof(a)); a.keyes = 1; a.cutscene = 1;
        CHECK(!shadow_actor_in_range(&a, SHADOW_CLASS_HERO, 4.0f * 4.0f, 0), "Keyes does not get the Chief's any-range rule");
        memset(&a, 0, sizeof(a)); a.keyes = 1;
        CHECK(shadow_actor_in_range(&a, SHADOW_CLASS_HERO, 3.4f * 3.4f, 1) && !shadow_actor_in_range(&a, SHADOW_CLASS_HERO, 3.7f * 3.7f, 1), "the hysteresis band still applies");
        /* the slots by priority: heroes first, then vehicles, then the others */
        {
            uint8_t prio[4] = { SHADOW_CLASS_OTHER, SHADOW_CLASS_OTHER, SHADOW_CLASS_VEHICLE, SHADOW_CLASS_HERO };
            float dist2[4] = { 1.0f, 4.0f, 2.0f, 3.0f };
            CHECK(shadow_slot_pick(prio, dist2, 3, 4, SHADOW_CLASS_OTHER, 9.0f) == 3, "a free slot is taken first");
            CHECK(shadow_slot_pick(prio, dist2, 4, 4, SHADOW_CLASS_HERO, 9.0f) == 1, "a hero takes the farthest OTHER's slot");
            CHECK(shadow_slot_pick(prio, dist2, 4, 4, SHADOW_CLASS_VEHICLE, 9.0f) == 1, "a vehicle too");
            CHECK(shadow_slot_pick(prio, dist2, 4, 4, SHADOW_CLASS_OTHER, 3.0f) == 1, "a nearer OTHER takes the farthest OTHER's slot");
            CHECK(shadow_slot_pick(prio, dist2, 4, 4, SHADOW_CLASS_OTHER, 5.0f) == -1, "an OTHER farther than every OTHER gets none");
            uint8_t full[4] = { SHADOW_CLASS_HERO, SHADOW_CLASS_HERO, SHADOW_CLASS_HERO, SHADOW_CLASS_HERO };
            float fd[4] = { 1.0f, 2.0f, 3.0f, 4.0f };
            CHECK(shadow_slot_pick(full, fd, 4, 4, SHADOW_CLASS_VEHICLE, 0.1f) == -1, "four heroes: a vehicle, however near, waits");
            CHECK(shadow_slot_pick(full, fd, 4, 4, SHADOW_CLASS_HERO, 2.5f) == 3, "a nearer hero takes the farthest hero's slot");
            CHECK(shadow_slot_pick(full, fd, 4, 4, SHADOW_CLASS_HERO, 9.0f) == -1, "a fifth, farther hero gets none");
            CHECK(shadow_slot_pick(prio, dist2, 0, 4, SHADOW_CLASS_OTHER, 1.0f) == 0, "an empty list");
        }
    }

    /* who casts, who is a vehicle (her boot 2026-10-23: no shadow under the x10 hangar's Warthogs, cutscene actors of placement kind 2 with no vehicles.v[] slot) */
    {
        CHECK(SHADOW_KIND_VEHICLE == 2, "convert_placements kind_id of a vehicle");
        CHECK(shadow_is_vehicle_placement(3, 0) && shadow_is_vehicle_placement(0, SHADOW_KIND_VEHICLE) && !shadow_is_vehicle_placement(0, 0) && !shadow_is_vehicle_placement(0, 1) && !shadow_is_vehicle_placement(0, 5),
              "a gameplay vehicle (slot) and a cutscene one (kind 2) are vehicles; scenery, a biped and a machine are not");
        /*                          distant machine actor slot kind corpse seated character */
        CHECK(shadow_is_caster(0, 0, -1, 0, SHADOW_KIND_VEHICLE, 0, 0, 0), "a cutscene Warthog casts (it did not: its box and volume were never queued)");
        CHECK(shadow_is_caster(0, 0, -1, 4, 0, 0, 0, 0), "a gameplay vehicle casts");
        CHECK(shadow_is_caster(0, 0, -1, 0, 1, 0, 0, 1), "a cutscene biped casts");
        CHECK(shadow_is_caster(0, 0, 5, 0, 1, 0, 0, 0) && shadow_is_caster(0, 0, -1, 0, 0, 1, 0, 0) && shadow_is_caster(0, 0, -1, 0, 0, 0, 1, 0), "an actor, a corpse and a rider cast");
        CHECK(!shadow_is_caster(0, 0, -1, 0, 0, 0, 0, 0), "static scenery does not");
        CHECK(!shadow_is_caster(0, 1, -1, 0, 5, 0, 0, 0) && !shadow_is_caster(0, 1, -1, 0, SHADOW_KIND_VEHICLE, 0, 0, 0), "a machine never casts");
        CHECK(!shadow_is_caster(1, 0, -1, 4, SHADOW_KIND_VEHICLE, 0, 0, 1), "a distant model never casts");
    }

    /* CALIBUR / WORLD SERIES (user 2026-10-23): the volume range with its hysteresis band, and CALIBUR's darkness */
    {
        CHECK(SHADOW_VOLUME_RANGE == 3.0f, "3 wu (her 1 wu was a bit close)");
        CHECK(shadow_volume_in_range(1.5f * 1.5f, 0) && shadow_volume_in_range(2.97f * 2.97f, 0), "inside the range");
        CHECK(!shadow_volume_in_range(9.0f, 0) && !shadow_volume_in_range(3.15f * 3.15f, 0), "outside it, from nothing: the volume starts at 3 wu");
        CHECK(shadow_volume_in_range(3.15f * 3.15f, 1) && shadow_volume_in_range(3.57f * 3.57f, 1), "a caster inside last frame stays to 1.2 x the range");
        CHECK(!shadow_volume_in_range(3.63f * 3.63f, 1), "and leaves beyond it");
        CHECK(shadow_volume_in_range(0.0f, 0), "on top of the camera");
        /* the soft limb self shade's cutoff: full to 3 wu, a smoothstep to nothing at 5 wu, none beyond */
        CHECK(shadow_soft_strength(0.0f) == 1.0f && shadow_soft_strength(2.99f * 2.99f) == 1.0f && shadow_soft_strength(3.0f * 3.0f) == 1.0f, "soft shade: full inside 3 wu");
        CHECK(NEAR(shadow_soft_strength(4.0f * 4.0f), 0.5f, 1e-4f), "soft shade: half at 4 wu (%g)", shadow_soft_strength(16.0f));
        CHECK(shadow_soft_strength(4.99f * 4.99f) > 0.0f && shadow_soft_strength(4.99f * 4.99f) < 0.01f, "soft shade: nearly nothing at 4.99 wu");
        CHECK(shadow_soft_strength(5.0f * 5.0f) == 0.0f && shadow_soft_strength(50.0f * 50.0f) == 0.0f, "soft shade: none from 5 wu");
        CHECK(shadow_soft_strength(3.5f * 3.5f) > shadow_soft_strength(4.5f * 4.5f), "soft shade: falls with distance");
        CHECK(shadow_calibur_scale(0.0f) == 1.0f && shadow_calibur_scale(-1.0f) == 1.0f, "no intensity: no shadow");
        CHECK(NEAR(shadow_calibur_scale(1.0f), SHADOW_CALIBUR_KEEP, 1e-6f) && NEAR(shadow_calibur_scale(7.0f), SHADOW_CALIBUR_KEEP, 1e-6f), "full intensity keeps 30 %% of the lit floor (SoulCalibur's 20-30 %%)");
        CHECK(shadow_calibur_scale(0.5f) > shadow_calibur_scale(1.0f) && shadow_calibur_scale(0.5f) < 1.0f && SHADOW_CALIBUR_KEEP < 0.4f, "monotone, darker than the old floor of 0.4");
    }

    if (failures) {
        printf("%d failures\n", failures);
        return 1;
    }
    puts("shadow_test: ok");
    return 0;
}
