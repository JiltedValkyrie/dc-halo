/* Object shadows: OpenCE's shadow fade and colour, drawn as one multiplied quad per object. Portable C (no KOS), host tested by tests/shadow_test.c.
 *
 * OpenCE (source/):
 *   render/render.c:343-417 render_window           order: objects, BSP lightmap pass, render_object_shadows, ... diffuse texture multiply: the shadow
 *                                                   darkens the BSP's light, and only the BSP receives it (objects were drawn before it).
 *   render/render_objects.c:1145-1185 render_object no shadow for the first person camera object, a shadowless object (object tag flag
 *                                                   _object_does_not_cast_shadow_bit) or an invisible one without children. Intensity = size x darkness:
 *                                                   size = clamp((lod pixels - 30) / 15), lod pixels the projected bounding sphere DIAMETER
 *                                                   (render_frustum_sphere_diameter_in_pixels, :454-469; a movie star in a cinematic counts as huge);
 *                                                   darkness = clamp((1 - brightness(shadow colour) - 0.19) / 0.11), brightness 0.299 r + 0.587 g + 0.114 b.
 *   render_objects.c:787-831 render_object_shadow_begin   the shadow colour lerps to white by 1 - intensity (and active camouflage scales intensity).
 *   rasterizer/xbox/rasterizer_xbox_shadows.c 208-334, 558-840   a 128 x 128 orthographic view along the shadow vector, then the BSP triangles in a box
 *                                                   from 0.5 r above to 4 r below the centre along it (r: bounding radius), drawn with ZFUNC EQUAL and
 *                                                   SRCBLEND ZERO / DESTBLEND INVSRCCOLOR: dst *= 1 - src. A corner fade texture (scales 1 / 4r, 1 / 0.5r)
 *                                                   fades it along the projection (its curve is a bitmap: HYPOTHESIS, linear here).
 * Dreamcast (render to texture was measured slower and removed, docs/plans/PERF_PLAN.md): no silhouette map. The object's footprint (its model box
 * at the centre's height, along its own x and y axes) is projected along the shadow vector onto the BSP plane a ray along that vector hits, and a
 * soft disc texture is drawn on it with the same blend and colour: dst x (1 - disc x (1 - shadow colour) x intensity), the lerp toward the shadow
 * colour OpenCE's white lerp gives. */
#ifndef DCE_SHADOW_H
#define DCE_SHADOW_H

#include <stdint.h>

#define SHADOW_MIN_PIXELS 30.0f          /* OBJECT_SHADOW_MINIMUM_PIXELS, render_objects.c:149 */
#define SHADOW_MIN_DARKNESS 0.19f        /* OBJECT_SHADOW_MINIMUM_DARKNESS, :150 */
#define SHADOW_REACH 4.0f                /* receivers down to 4 r along the shadow vector (render_object_shadow_end) */
#define SHADOW_FULL 1.5f                 /* port: full strength down to 1.5 r along the vector (a biped under a 45 degree light: 1.41 r), then linear to 4 r */
#define SHADOW_LIFT 0.012f               /* off the hit plane, as the scorch decals (level.c draw_decals) */
#define SHADOW_MIN_FACING 0.25f          /* port: a surface the shadow vector grazes (a wall) gets no quad */
#define SHADOW_TEXTURE 32                /* the disc texture's side */

/* render_object's intensity: diameter_px the projected bounding sphere diameter, camo 0..1 active camouflage. */
float shadow_intensity(float diameter_px, const float shadow_color[3], float camo);

/* The vertex colour (packed ARGB, alpha 255) that makes the PVR's dst x (1 - texel x colour) equal OpenCE's lerp toward the shadow colour:
 * (1 - shadow colour) x intensity x fade. */
uint32_t shadow_argb(const float shadow_color[3], float intensity);

/* The disc texture: RGB565, side x side, row major (non twiddled), white in the middle falling smoothly to black at the edge. */
void shadow_disc_texture(uint16_t *out, unsigned side);

/* CALIBUR and WORLD SERIES draw a character's body-outline volume only near the camera (user 2026-10-23: "only show within certain wu for any character or
 * vehicle (1 wu), otherwise prefer fairy settings beyond and regular blobs for vehicles"): within SHADOW_VOLUME_RANGE wu of the camera, measured as the caster
 * queue measures (shadow_queue_t dist2: the camera to the placement's origin, squared). Beyond it a character takes FAIRY's cones (the nearest SHADOW_FAIRY_CASTERS
 * with posed feet, then the round blob, as FOGGY HILL) and a vehicle its feathered box. ONE number: change it here. About 1.4 body heights of the Chief (0.7 wu); a
 * 56 degree lens fills two thirds of the screen with him at 1 wu and a third at 2 wu. A caster that was inside last frame leaves only at SHADOW_VOLUME_HYSTERESIS x the
 * range (a volume cannot fade: the hand over has a band instead, so a camera hovering on the line does not flicker between a volume and cones). The viewer (DREAMCAST
 * MAGIC) has no range: its orbit starts at 2.2 bounding radii (gallery.h: radius x 1.15 / the 55 degree lens' half tangent, about 1 wu for a character: on the range line) and runs to six radii, and a model is looked at to be inspected. */
#define SHADOW_VOLUME_RANGE 3.0f   /* her first number was 1 wu ("a bit close", 2026-10-23, after the dev boot): 3 wu, about 4.5 Chief heights; the frame budget (4 meshes, 1536 triangles) still bounds the cost */
#define SHADOW_VOLUME_HYSTERESIS 1.2f
int shadow_volume_in_range(float dist2, int was_inside);
/* WHO gets a volume, in what order (her confirmed order 2026-10-23, via the lead). Priority for the volume budget (the mesh slots, SV_FRAME_TRIS): (1) the HEROES in a cutscene
 * within SHADOW_VOLUME_RANGE of the camera, (2) the vehicles within SHADOW_VEHICLE_RANGE of their hull (so the characters' range is 3 wu and the vehicles' 5 wu: two constants),
 * (3) any other character that is allowed. The HERO list is the Chief, Keyes, Johnson (the captain tag, marine_armored with placement variant 100, cinematics\johnson), plus the
 * speaking crew: the pilot, the engineer and the crewman actors WHO HAVE DIALOGUE in the scene (cinematic_actor.non_speaking, the build_cinematics.py speaker table: the bit is set
 * on an actor with no source dialogue attached; the panic and sitting crew are such extras); the pilot of a scene with a lifepod is NOT one (too heavy a scene). Cortana never.
 * Enemies (the Covenant, the Flood, the sentinels, the engineer when it does not speak) get no volume unless flagged hero (override 1, the map editor's Hero checkbox). */
#define SHADOW_VEHICLE_RANGE 5.0f
/* FOGGY HILL / every soft limb self shade (head_ss_*): a distance cutoff, a port departure (OpenCE has no Foggy Hill; this is a Dreamcast CPU budget: the per-vertex tube test cost 14.7 ms
 * for 84 tubes in the a10 line-up, boot 2026-10-24, and a character past 5 wu is under a tenth of the screen). No new number: full strength out to SHADOW_VOLUME_RANGE (the hard volumes' 3 wu), a
 * smoothstep fade to nothing at SHADOW_VEHICLE_RANGE (the longest shadow range, 5 wu), none beyond (the character takes no tubes and uses no soft slot). Halfway along the fade the character
 * drops to its SV_HERO_LIMBS five fixed tubes. dist2 is the caster queue's: the camera to the placement's origin, squared. */
#define SHADOW_SOFT_FULL SHADOW_VOLUME_RANGE
#define SHADOW_SOFT_END SHADOW_VEHICLE_RANGE
float shadow_soft_strength(float dist2);
enum { SHADOW_CLASS_NONE = 0, SHADOW_CLASS_HERO = 1, SHADOW_CLASS_VEHICLE = 2, SHADOW_CLASS_OTHER = 3 };   /* the order is the priority */
enum { SHADOW_CREW_NONE = 0, SHADOW_CREW_CREWMAN, SHADOW_CREW_PILOT, SHADOW_CREW_ENGINEER };
typedef struct {
    uint8_t chief, keyes, johnson, crew;   /* the model: the Chief, Keyes, Johnson (his model or marine_armored with variant 100), SHADOW_CREW_* */
    uint8_t speaking;                      /* the actor has dialogue in the scene */
    uint8_t lifepod_scene;                 /* the scene has a lifepod in it */
    uint8_t hostile;                       /* an enemy model */
    uint8_t cortana, corpse;
    uint8_t override;                      /* 0 the rules, 1 force hero, 2 force none (the map editor's Hero checkbox) */
    uint8_t cutscene;                      /* a cutscene is playing (cinema_mode or an in-level scripted one), not gameplay */
    uint8_t seated;                        /* a rider: the Chief drawn in a vehicle's seat */
} shadow_actor_t;
/* SHADOW_CLASS_NONE (no volume: it takes FAIRY's cones or the blob), _HERO, or _OTHER (a friendly character that is not a hero). */
int shadow_character_class(const shadow_actor_t *a);
/* 1: the actor is within the range of its class (shadow_volume_in_range_class, the hysteresis band when it was inside). Except (her rule 6, 2026-10-23): the Chief in a cutscene ALWAYS
 * gets his volume, at any range; and a rider (the Chief in a vehicle's seat, on a value with vehicle volumes) is measured with the vehicle's range, 5 wu. */
int shadow_actor_in_range(const shadow_actor_t *a, int cls, float dist2, int was_inside);
/* The range of a class in wu (a vehicle's from its hull) and the hysteresis form of shadow_volume_in_range for it. */
float shadow_range_of(int cls);
int shadow_volume_in_range_class(int cls, float dist2, int was_inside);
/* A frame's volume slots (level.c WS_HEROES meshes) by priority: the slot a candidate (cprio SHADOW_CLASS_*, cdist2 its squared distance) takes: count (a free one, count < cap),
 * the index of the worst held slot when the candidate is better (a lower class, or the same class and nearer: that slot's owner loses its mesh), -1 when it is not. */
int shadow_slot_pick(const uint8_t *prio, const float *dist2, unsigned count, unsigned cap, uint8_t cprio, float cdist2);
/* CALIBUR's own look (user 2026-10-23: "choose its in-shadow darkness near SoulCalibur's"): the shadowed floor keeps SHADOW_CALIBUR_KEEP of its light at full
 * intensity (a screenshot of SoulCalibur on the Dreamcast measures 19 against 64-100 lit luminance, 20 to 30 %; WORLD SERIES keeps its softer 60 %). intensity 0..1
 * is OpenCE's size / darkness / fade product, so a faded shadow lightens toward 1. Returns the cheap shadow factor, 1 none .. SHADOW_CALIBUR_KEEP full. */
#define SHADOW_CALIBUR_KEEP 0.30f
float shadow_calibur_scale(float intensity);

/* The vehicle shadow texture (user ruling 2026-10-21: "a feathered box shadow that roughly is their size on the ground"): a rounded box, full
 * inside SHADOW_BOX_CORE of the half side, feathered to black at the edge (superellipse, exponent 4). RGB565, side x side, row major. */
#define SHADOW_BOX_CORE 0.55f
void shadow_box_texture(uint16_t *out, unsigned side);

typedef struct {
    float centre[3];      /* the object's bounding sphere centre */
    float radius;         /* its bounding radius */
    float axis_x[3], axis_y[3];   /* world directions of the model's x and y axes, times the footprint's half extents */
    float dir[3];         /* the shadow vector (unit, travelling down) */
} shadow_caster_t;

/* The ray a caster's shadow is placed with: from the centre along dir for SHADOW_REACH x radius. */
void shadow_ray(const shadow_caster_t *c, float end[3]);

/* The quad (TL, TR, BL, BR as the decal quads) for a caster whose ray hit plane (point, normal facing the caster) at `fraction` of the ray.
 * Returns the fade along the projection (1 down to SHADOW_FULL radii from the centre, 0 at SHADOW_REACH radii), 0 when no quad (grazed surface). */
float shadow_quad(const shadow_caster_t *c, const float point[3], const float normal[3], float fraction, float quad[4][3]);

/* Who is a vehicle and who casts (level.c shadow_caster, shadow_is_vehicle). A GAMEPLAY vehicle is a placement with a vehicles.v[] slot (vehicle_slot > 0); a CUTSCENE one (the x10
 * hangar's Warthogs, level.c cinematic_models) is a cinematic actor with the vehicle slot 0 and placement kind SHADOW_KIND_VEHICLE (convert_placements KINDS: scenery 0, biped 1,
 * vehicle 2, equipment 3, weapon 4, machine 5; the .pl rows of kinds 1 and 2 are not placements, load_models). The vehicles of the first kind cast their box from the day the box
 * existed, the second never did: no box, no volume under a cutscene Warthog (her boot, 2026-10-23). */
#define SHADOW_KIND_VEHICLE 2
int shadow_is_vehicle_placement(int vehicle_slot, int kind);
/* OpenCE render_object skips what has no shadow; the Dreamcast adaptation: the bodies (characters, actors, corpses, riders) and the vehicles; static scenery and machines are left out
 * (one footprint quad under a cryo tube reads as a stain), a distant model never casts. */
int shadow_is_caster(int distant, int machine, int actor, int vehicle_slot, int kind, int corpse, int seated, int character);

/* The caster queue (level.c shadow_enqueue): the nearest SHADOW_QUEUE characters (the OBJECT SHADOWS cap), and, outside that count, the nearest SHADOW_VEHICLES
 * vehicles (user 2026-10-23: "vehicles ALWAYS get a shadow ... there are not that many vehicles"): a crowd of characters can no longer push a vehicle's box out. */
#define SHADOW_QUEUE 32   /* FAIRY and FOGGY HILL (user 2026-10-24): every visible character up to 32 (video_shadow_cap); the other values 16 */
#define SHADOW_VEHICLES 8
typedef struct { uint16_t placement; float dist2, diameter; uint8_t volume, vehicle; } shadow_queue_t;   /* volume: 1 a volume drew it (no disc), 2 a hero's volume drew (a wider, fainter disc) */
/* One caster into q (count entries, nearest first, room for SHADOW_QUEUE + SHADOW_VEHICLES): a character counts against char_cap (clamped to SHADOW_QUEUE), a
 * vehicle against vehicle_cap (SHADOW_VEHICLES at most); a full kind takes the new one only when it is nearer than that kind's farthest, which it replaces.
 * Returns the new count. */
unsigned shadow_queue_add(shadow_queue_t *q, unsigned count, unsigned char_cap, unsigned vehicle_cap, uint32_t placement, float dist2, float diameter, int vehicle);

/* FAIRY (OBJECT SHADOWS value 4, user 2026-10-22: "like Ocarina of Time ... two shadows that change based on nearest light source but always stay under the
 * feet ... conal, both feet"; a Dreamcast-only value, OpenCE has one projected silhouette per object). Per character two foot shadows: each a cone that starts
 * at the heel and widens away from the light. The texture: across u (-1..1), along v (0 the cone's start, its tip, 1 the far end), a round heel ending at
 * v = SHADOW_FOOT_APEX; white = full shadow, the shadow_hdr blend (dst x (1 - texel x colour)). */
#define SHADOW_FOOT_APEX 0.25f      /* the texture's round heel: its centre a quarter of the cone's length from the tip */
#define SHADOW_FOOT_MIN_LEN 3.0f    /* the shortest cone, in foot radii (a light straight overhead: a short round-ended cone) */
#define SHADOW_FOOT_GAIN 3.0f       /* extra length per unit of the light's slope (horizontal / vertical) */
#define SHADOW_FOOT_MAX_SLOPE 2.0f  /* a light near the horizon: the cone stops growing (9 radii) */
#define SHADOW_FOOT_LIFT 0.35f      /* wu: a foot this far above the floor plane has no shadow (linear fade from the plane), as a jumping caster's fade */
void shadow_foot_texture(uint16_t *out, unsigned side);

typedef struct {
    float foot[3];        /* the cone's start, its tip: the heel (fairy_capture: the posed foot sphere's centre, FAIRY_HEEL_BACK radii back along the facing) */
    float away[3];        /* the light's travel direction at the foot (any length; from the light toward the foot) */
    float radius;         /* the foot shadow's half width at the foot, wu */
} shadow_foot_t;

/* The cone quad (TL, TR, BL, BR as shadow_quad; v 0 at TL / TR) on the plane (point, normal facing the caster), lifted SHADOW_LIFT. The tip (f->foot) is dropped
 * onto the plane along the normal and the quad runs from it away from the light only (user 2026-10-24: "the cone tip must start at the right spot on the
 * heel"; it reached a quarter of its length back toward the light before, out from under the foot); its axis is `away` flattened onto the plane (no
 * horizontal part: the caster's own axis_hint).
 * Returns the fade (1 on the plane, 0 at SHADOW_FOOT_LIFT above it), 0 when no quad. */
float shadow_foot_quad(const shadow_foot_t *f, const float axis_hint[3], const float point[3], const float normal[3], float quad[4][3]);

/* FAIRY's extra layers (user 2026-10-25: "extra cones for multi-directional light, up to 4 extra layers, each pointing in a different light-source direction. Farther
 * light = brighter and less obvious dark, like real life. Cheap"). A Dreamcast departure on a Dreamcast-only value: OpenCE casts ONE shadow per object, along
 * distant_lights[0] (object_lights.c build_distant_lights :2354-2368, shadow_vector); the lights it knows are that one, the bounce along the surface normal (distant_lights[1],
 * no direction across the floor) and the point lights reaching the object (find_point_light_for_object :1994-2056, at most MAXIMUM_RENDERED_POINT_LIGHTS 2 for the model
 * lighting; the port keeps DYNLIGHT_FRAME_MAX 16 for the frame). The main cone is unchanged (the first of those, as before); each further light reaching the character casts
 * its own cone from the same heel, SHADOW_FOOT_LAYERS at most, darkness SHADOW_FOOT_LAYER_GAIN x light_attenuation (object_lights.c :1666-1671, 1 - d^2 / r^2) so the
 * farther the light the fainter the shadow; the room's own light (a distant one, no position) takes SHADOW_FOOT_LAYER_FAR. Overlapping cones are all drawn (her
 * ruling 2026-10-27: no 15 degree merge in level.c fairy_layers; SHADOW_FOOT_LAYER_COS and shadow_foot_layer_distinct stay for the library's parity only). SHADOW_FOOT_LAYER_RANGE: only a character this near the camera pays for them
 * (hardware adaptation: 4 vertices a layer a foot; the cones past it are the single main cone as before). These numbers are the library's
 * (third_party/sh4der-core sh4dow_foot_layer_weight / sh4dow_foot_layer_distinct; tests/sh4dow_foot_parity.c keeps the two equal). */
/* The tiers (her ruling 2026-10-25): "Each character gets one cone per foot bone, so all bipeds get 2 cones on FAIRY. FAIRY high gives them up to 8 because of up to 4
 * lights": cones = feet x lights. FAIRY, both FOGGY HILL values (LOW too since her ruling 2026-10-26, one cone a foot before), and CALIBUR / WORLD SERIES for the
 * characters past their volume range (they take FAIRY's behaviour): within SHADOW_FOOT_LAYER_RANGE, half of SHADOW_FAIRY_RANGE, up to SHADOW_FOOT_LIGHTS lights a foot,
 * the main one included (8 cones for a biped); past it to the full range one cone a foot ("too far to tell much in 480p"). menu.c video_shadow_layers says which values. */
#define SHADOW_FOOT_LIGHTS 4               /* lights a foot at most, the main cone's included: SHADOW_FOOT_LIGHTS - 1 extra layers */
#define SHADOW_FOOT_LAYERS 4               /* the capture's candidates a character (the library's SH4DOW_FOOT_LAYERS): the draw keeps the strongest SHADOW_FOOT_LIGHTS - 1 */
#define SHADOW_FOOT_LAYER_GAIN 0.6f
#define SHADOW_FOOT_LAYER_FAR 0.35f
#define SHADOW_FOOT_LAYER_COS 0.9659f
#define SHADOW_FOOT_LAYER_RANGE 10.0f      /* wu from the camera (x the scope's zoom), half of SHADOW_FAIRY_RANGE: full to this less SHADOW_FOOT_LAYER_FADE, nothing at it (8 before 2026-10-25) */
#define SHADOW_FOOT_LAYER_FADE 2.0f
#define SHADOW_FOOT_LAYER_FRAME 192u       /* extra cones a frame (her cap 2026-10-25; 768 vertices of the translucent list at most, inside verts_left); 48 before */
float shadow_foot_layer_weight(float distance, float reach);                  /* reach <= 0: a distant light */
int shadow_foot_layer_distinct(const float away_a[3], const float away_b[3]);  /* z up; 1 when the two cones differ */
float shadow_foot_layer_range_fade(float dist, float zoom);                   /* 1 .. 0 over the layers' own range */

/* A skeleton's feet, from its bind pose node spheres (model_bounds.h centres / radii, model space, z up, y left): the lowest node, then the lowest on the
 * other side (y of the other sign). A node counts only below SHADOW_FOOT_ZONE of the model's height (lo_z..hi_z): a hovering or legless model has none.
 * out[k] = the node, SHADOW_NO_FOOT none (both none, or only out[1] none for one foot). Returns the count found. */
#define SHADOW_NO_FOOT 0xFF
#define SHADOW_FOOT_ZONE 0.25f
unsigned shadow_pick_feet(const float *node_c, const float *node_r, unsigned nodes, float lo_z, float hi_z, uint8_t out[2]);
/* FAIRY and FOGGY HILL (user 2026-10-22: "for foggy hill use the fairy shadows instead of blobs for bipeds ... in addition to the soft shadows"): what a character's floor
 * shadow is. mode: video_shadow_fairy (1 FAIRY, 2 FOGGY HILL, 0 neither); rank: the character's place among the casters of the frame, nearest first; has_feet: fairy_capture
 * recorded its posed feet. The nearest SHADOW_FAIRY_CASTERS characters with feet get a cone under each foot; one without feet gets the round blob; past the sixth FAIRY casts
 * nothing (user: "cap it to nearest 6") and FOGGY HILL keeps the round blob (its 16 blobs are the shadow of everything that is no biped and of the crowd behind the six). */
#define SHADOW_FAIRY_CASTERS 32   /* user 2026-10-24: every visible character (was 6); the safety cap is the queue's */
/* The cones' own range (user 2026-10-24: "every character ... up to 20 wu from the camera, as long as the character is visible, or zoomed into through a
 * scope"): full to SHADOW_FAIRY_RANGE - SHADOW_FAIRY_FADE, nothing at SHADOW_FAIRY_RANGE, both x zoom (the scope's magnification, >= 1). It stands in for
 * OpenCE's 30-45 px size fade, which a cone does not take (a character 12 wu away is under 30 px). Beyond it FAIRY draws nothing, FOGGY HILL the blob. */
#define SHADOW_FAIRY_RANGE 20.0f
#define SHADOW_FAIRY_FADE 2.0f
float shadow_fairy_range_fade(float dist, float zoom);
/* Every floor shadow (blobs, the vehicles' boxes, the cones) at half its darkness (user 2026-10-24: "all too dark now"): draw_shadows' intensity x this. */
#define SHADOW_FLOOR_STRENGTH 0.5f
enum { SHADOW_CHOICE_SKIP, SHADOW_CHOICE_BLOB, SHADOW_CHOICE_CONES };
int shadow_fairy_choice(int mode, unsigned rank, int has_feet);

#endif
