/* Bounded campaign combat. Positions use Halo world units, Z up, at actor feet.
 * All state is pointer-free: copying gameplay_t makes a checkpoint snapshot.
 * Collision/renderer/audio ownership remains with the caller. */
#ifndef GAMEPLAY_H
#define GAMEPLAY_H

#include <stdint.h>
#include "weapon.h"   /* the record types, and the weapons.bin v4 readers (difficulty rows, bodies, damage materials) gameplay.c calls */
#include "ai_fire.h"  /* ai_fire_t: the burst state of one actor (the implementation is compiled into gameplay.c) */

#define GP_MAX_ACTORS 32
/* #140 campaign active camouflage (2026-11-08): the actor variant's actv flag. The MULTIPLAYER ELF keeps its own (F15.camo, level.c mp_bots_camo_tick). */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#define GP_ACTOR_CAMO 0
#else
#define GP_ACTOR_CAMO 1
#endif
#define GP_CAMO_ACTIVE 1u
#define GP_CAMO_SUPER 2u
/* Resident pickup slots: placed pickups spawn within 3 wu of the player (level.c populate_pickups) and need a slot each, dropped weapons are held to
 * GP_MAX_DROP_RESIDENT of them. a30's crash site has 20 placed pickups within 3 wu of one spot (tools/assets/audit_a30_spawns.py), so 20 + 16 drops fit. */
#define GP_MAX_PICKUPS 40
#define GP_MAX_DROP_RESIDENT 16
#define GP_MAX_PERSISTENT 1280  /* the largest persistent pool, >= CAMPAIGN_MAX_SPAWNS (tests/stream_test.c checks it); the pool itself is sized at load (gameplay_reserve) */
#define GP_DEFAULT_PERSISTENT 768   /* the pool gameplay_init makes when the state has none (an Alpha map, the host tests): today's size */
#define GP_MAX_PICKUP_SAVE 768  /* placed and dropped pickups the state remembers: not tied to the spawn rows */
#define GP_MAX_WAYPOINTS 8
#define GP_MAX_PROJECTILES 64      /* one pool: player shots, actor shots and grenades (docs/archive/feature/WEAPONS_SPEC.md D3) */
#define GP_PROJ_TRACE_BUDGET 16    /* world traces per 30 Hz tick; a projectile over budget waits and moves later in one segment */
#define GP_PROJ_MAX_SUBSTEPS 3     /* collisions per projectile per tick (OpenCE MAXIMUM_PROJECTILE_COLLISIONS_PER_UPDATE 10) */
#define GP_AI_PROJECTILES 1        /* actors fire the projectile weapons (plasma, needles, fuel rods) into the pool; 0: the flat hitscan fallback ray for all (the burst model still aims it) */
#define GP_AI_MAX_IN_FLIGHT 8      /* projectiles of one actor in the pool at once. OpenCE has no such limit; the pool (64) does the work: a full pool drops
                                    * the oldest actor shot. Three could not hold an elite's 5 shots a second (a bolt lives about a second), and the
                                    * burst model's hit rate would have been cut by the cap instead of by the aim. */
#define GP_MAX_DETONATIONS_PER_TICK 2   /* area damage scans per tick; the rest wait for the next tick */
#define GP_STEP (1.0f / 30.0f)
/* Catch-up cap, shared by gameplay_update and the level's AI tick loop (one policy, so AI and gameplay never run different tick counts).
 * PERF_PLAN phase 6 item 7, a Dreamcast departure: OpenCE runs every 30 Hz tick it owes. Below ~15 fps each extra tick lengthens the frame that
 * pays for it (2-3x sim cost per frame), so the port caps the ticks a frame and drops the rest (slow motion; dropped_ticks counts it).
 * The 30 Hz tick itself is unchanged. Campaign (F-ONE-TICK, 2026-12-07, DEPARTURE, perf): 2 is the MAXIMUM; the cap in force is 1 tick a frame (slow
 * motion between 15 and 30 fps) and 2 only while frames are under 15 fps (catchup_cap.h catchup_floor_frame). OpenCE game_time.c:420-452 runs every owed tick, up to 7. */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* MP ELF only; the campaign ELF keeps 2 (2026-11-03: a player who hitches must not lose out; Lead phase 1 D): 6 ticks a frame, a 200 ms frame
 * still keeps the 30 Hz game time (OpenCE game_time.c:420-452 runs every owed tick up to 7 a frame on a local game, :419-420; 30 on a network game,
 * :414-417, TICKS_PER_SECOND); only past that the ticks drop. The frame draws once (frame skip). Junior's model: at 2 a hitch of H ms loses H / 33.3 - 2 ticks for good. */
#define GP_MAX_STEPS 6
#else
#define GP_MAX_STEPS 2
#endif
#define GP_PLAYER_HEIGHT 0.55f
#define GP_PLAYER_CROUCH_HEIGHT 0.30f
#define GP_PLAYER_RADIUS 0.20f
#define GP_INVALID_ID UINT32_MAX
#define GP_WEAPON_KINDS WPN_TYPES   /* 8 in the campaign ELF; the multiplayer ELF adds its Halo 2 kinds (weapon.h), and the pickup kinds after the weapons move with it */
#define GP_GRENADE_ENCOUNTERS (GP_ENCOUNTER_SEEN + 1)   /* one per scenario encounter (campaign.h CAMPAIGN_MAX_ENCOUNTERS) + one shared by the actors of none (an infection form); #385 offset: was 256 (mod) */
#define GP_PLAYER_ACCELERATION_SCALE 0.7f   /* the cyborg biped's `acceleration scale` (damage.c :1050); a tag field the port does not export for the player yet */
#define GP_GRENADE_TYPES 2         /* matg grenades: 0 human fragmentation, 1 covenant plasma */
#define GP_GRENADE_MAX 4           /* matg grenades[].maximum count (a10: 4 of each) */
/* Weapon and equipment reach: the unit's bounding sphere touches the item's bounding sphere. The
 * sphere's centre is the cyborg's pelvis (node 0), PICKUP_UNIT_PELVIS_HEIGHT above the feet. */
#define PICKUP_UNIT_PELVIS_HEIGHT 0.3944f   /* characters\cyborg\cyborg, node 0 translation z */
#define PICKUP_UNIT_RADIUS_CAMPAIGN 0.45f   /* characters\cyborg\cyborg bounding radius */
#define PICKUP_UNIT_RADIUS_MATCH 0.42f      /* characters\cyborg_mp\cyborg_mp bounding radius */
#define GP_ACTOR_DANGER 2u   /* transient danger goal; separate from player ownership (ai/actor_type_elite.c:82 -> ai/actions.c:4433). Cleared when src/ai.c rebuilds the actor orders */
#define GP_ACTOR_INVULNERABLE 1u   /* _object_cannot_take_damage_bit (damage.c:764): damage does nothing; scripted kills still work */
/* gameplay_actor_t.ai_flags: set by src/ai.c from the scripted orders (ai.h) and the squad logic */
#define GP_AI_BRAINDEAD 1u   /* ai_braindead (actors.c:3444): no sensing, moving or firing */
#define GP_AI_PLAYFIGHT 2u   /* ai_playfight (ai_script.c:1290): bursts 1.7 times further apart (actor_combat.c:612) */
#define GP_AI_OBEY 4u        /* a command list controls the unit: it does not chase its target */
#define GP_AI_HOLD 8u        /* at its firing position: it shoots from there and does not chase */
#define GP_AI_SEATED 32u     /* in a vehicle seat (vehicles spec P-B5, units.c unit_enter_seat): level.c holds its position at the seat marker, it does not move and src/ai.c leaves it alone; damage and sight still apply. It fires as the gunner (gunner_attack) or, 9c P2, its own weapon when its seat can use it (gameplay_gunner_ops_t.passenger) */
#define GP_AI_IGNORED 16u    /* ai_disregard (ai_script.c:4044): other actors' perception skips this unit (actor_perception.c:3806 prop->ignore) */
#define GP_AI_FORCE_ACTIVE 64u   /* ai_force_active (ai_script.c:1588 encounter->force_active): never dormant (actors.c:3972-3980) */
#define GP_AI_BLIND 256u         /* ai_set_blind (ai_script.c:1707 encounter_set_blind, encounter->blind): the actor's encounter cannot see; sense() acquires nothing by sight (actor_perception.c:3795, :4007, :4140, :4173). Mirrored from ai.c each tick */
#define GP_AI_DEAF 512u          /* ai_set_deaf (ai_script.c:1681 encounter_set_deaf, encounter->deaf): the actor's encounter hears nothing (actors.c:3473, actor_perception.c:4238). Read by the F21-S3 hearing (perception_heard, only in a PERCEPTION_ON image): a deaf actor does not notice a shot */
#define GP_AI_ADVANCE 1024u      /* FIREFIGHT / OUTPOST (Halo: DCE DEPARTURE, level.c firefight_hunt_tick): the unit presses on toward its target instead of camping: the Jackal's defensive crouch halt and GP_AI_HOLD yield to the chase. Never set in the campaign */
#define GP_AI_IMPERVIOUS 2048u   /* unit_impervious (unit_scripting_commands.c:225, _unit_impervious_bit): no ping reaction to a hit (units.c:7132; no knockback in the port either) */
#define GP_AI_PREFERRED 4096u    /* ai_prefer_target (ai_script.c:4073 _unit_preferred_target_bit): enemies score this unit as a quarter as far (actor_perception.c:2212 preferred_weight) */
#define GP_AI_NO_MELEE 8192u     /* object_set_melee_attack_inhibited (damage.c:809): the unit never starts a melee charge (action_charge.c:939 _charge_melee_inhibited) */
#define GP_AI_FORCE_BERSERK 16384u   /* ai_berserk true (ai_script.c:1261 ai_scripting_berserk -> actor_perception.c:2968 actor_berserk): the emotion stays on until the script turns it off, whatever the unit's own berserk rules say */
#define GP_AI_KEEP_YAW 128u     /* a go-to-and-face command owns the facing at its destination (src/ai.c cl_perform writes the yaw): move_actor leaves the yaw alone */
#define GP_AI_REMOTE_HUMAN 32768u /* online match only: human damage impulse; the host's player mover consumes knock_actor, never actor_knock */
/* gameplay_actor_t.melee_state: OpenCE's charge action with the melee goal (ai/action_charge.c) and the unit's melee attack animation state.
 * CHARGE: the actor runs at its target (gameplay.c move_actor) until the strike condition holds; SWING: the animation plays (the actor neither
 * moves under its own control nor shoots), melee_age counts its frames. */
enum { GP_MELEE_NONE = 0, GP_MELEE_CHARGE = 1, GP_MELEE_SWING = 2 };
/* gameplay_actor_t.move_dir: OpenCE's _actor_facing_* candidates (actor_moving.c:246-252) */
enum { GP_MOVE_FRONT = 0, GP_MOVE_BACK = 1, GP_MOVE_FACE_LEFT = 2, GP_MOVE_FACE_RIGHT = 3 };
#define GP_PREFER_NONE (-1)       /* gameplay_actor_t.prefer: no preferred target */
#define GP_PREFER_PLAYER (-3)     /* ai_try_to_fight_player */
#define GP_NO_WEAPON 0xFFu         /* gameplay_actor_t.weapon: unarmed (OpenCE actor variant without a weapon) */
#define GP_WEAPON_UNKNOWN 0xFEu    /* armed, weapon not given by the caller (tests, actors without a variant row) */

/* GP_UNUSED6: OpenCE team unused6 (game.h _game_team_unused6), the team of characters\marine_suicidal (c10): game_allegiance_initialize_for_new_map (game_allegiance.c:142) leaves it
 * friendly to itself only, so it is hostile to the player, the marines, the covenant, the Flood and the sentinels until a script makes an allegiance (none does). CAMPAIGN_FACTION_LAST
 * (campaign.h) is this value. */
/* One ai_allegiance record of the player and the humans (index 0) or the sentinels (index 1). */
#define GP_ALLEGIANCE_RECORDS 2
#define GP_ENCOUNTER_SEEN 96   /* campaign.h CAMPAIGN_MAX_ENCOUNTERS */
#define GP_ALLEGIANCE_THRESHOLD 5          /* ai_script.c:3326 incident_threshold */
typedef struct { uint8_t active, broken; int16_t incidents, decay_left, decay_time; } gameplay_allegiance_t;   /* decay_left: ticks to the next incident forgotten (0 none); decay_time by difficulty */
enum { GP_NEUTRAL, GP_HUMAN, GP_COVENANT, GP_FLOOD, GP_SENTINEL, GP_UNUSED6, GP_PLAYER, GP_FACTIONS };   /* GP_PLAYER: OpenCE game team 1 (the player), appended after GP_UNUSED6 so every campaign_t spawn row faction keeps its number; no actor has it */
/* The faction of the player's unit (game_team_player, game.h team 1). Step 1 of the player-faction refactor (ai_allegiance): still the marines' GP_HUMAN, every site that means
 * "the player's side" reads this name so the next step can give the player a team of its own. */
#define GP_PLAYER_FACTION GP_PLAYER
/* Actor kinds: the spawn row's kind byte (tools/assets/actor_kinds.py, the one rule convert_campaign.py and export_weapons.py share).
 * GP_FLOODCOMBAT: both combat forms (floodcombat_human and floodcombat elite, OpenCE actor type combat_form); GP_INFECTION: infection_form;
 * GP_CARRIER: carrier_form; GP_SENTINEL_K: the sentinel (actor type sentinel); GP_MONITOR: the monitor (343 Guilty Spark, actor type
 * monitor, which OpenCE runs with the sentinel's decision function, actor_types.c actor_type_definitions[]). */
enum { GP_CREW, GP_MARINE, GP_GRUNT, GP_JACKAL, GP_ELITE, GP_HUNTER,
       GP_FLOODCOMBAT, GP_INFECTION, GP_CARRIER, GP_SENTINEL_K, GP_MONITOR, GP_KINDS };
/* The kinds whose actor definition carries OpenCE's `flying` flag (the sentinel; the monitor runs as one): their path questions are 3D rays, not walks (#383, ai.c body_reach). */
static inline int gp_kind_flies(unsigned kind) { return kind == GP_SENTINEL_K || kind == GP_MONITOR; }
#define GP_KIND_LAST GP_MONITOR   /* the highest valid kind: src/campaign.c validates the spawn rows against it (as the literal 10) */
enum { GP_IDLE, GP_MOVE, GP_ATTACK, GP_DEAD };
/* gameplay_actor_t.aim_flags: biped tag unit flag bits the aim assist reads (unit_definitions.h:42,44) */
enum { GP_AIM_INCONSEQUENTIAL = 1, GP_AIM_IGNORED = 2 };
/* Pickup kinds carry the grenade type / weapon kind: GP_PICKUP_GRENADE + type, GP_PICKUP_WEAPON + kind, GP_PICKUP_AMMO + kind
 * (kind = WPN_* of weapon.h, the weapons.bin record order). GP_PICKUP_SUPPLY: FIREFIGHT / OUTPOST loot only (Halo: DCE DEPARTURE, src/ff_loot.h), no OpenCE
 * item: taken whole by walking over it like an ammo box; `amount` is the SUPPLY it pays (level.c firefight_take_supply). */
enum { GP_PICKUP_HEALTH, GP_PICKUP_SHIELD, GP_PICKUP_GRENADE,
       GP_PICKUP_WEAPON = GP_PICKUP_GRENADE + GP_GRENADE_TYPES,
       GP_PICKUP_AMMO = GP_PICKUP_WEAPON + GP_WEAPON_KINDS,
       GP_PICKUP_SUPPLY = GP_PICKUP_AMMO + GP_WEAPON_KINDS,
       GP_PICKUP_CAMO = GP_PICKUP_SUPPLY + 1,   /* the active camouflage powerup (equipment powerup type 3): `amount` carries its hud item message, one pickup */
       GP_PICKUP_SKULL = GP_PICKUP_CAMO + 1,    /* a found-skull marker (GitHub #33, Halo: DCE DEPARTURE, src/skull_places.h): `amount` is the skull index + 1, taken whole by walking into its reach, floats (no drop physics) */
       GP_PICKUP_KINDS = GP_PICKUP_SKULL + 1 };
/* Skulls that change the numbers in here (GitHub #33; Halo: DCE DEPARTURE, default OFF, single-player campaign only: the level passes the mask, 0 in FIREFIGHT / OUTPOST / a match).
 * MYTHIC: a Grunt, Jackal or Elite spawns with twice the body and shield vitality. BOOM: every area damage (grenades, rockets, vehicles, pops) reaches twice as far. */
enum { GP_SKULL_MYTHIC = 1, GP_SKULL_BOOM = 2,
       GP_SKULL_GRENADE = 4 };   /* #473 (F-SKULLBASHER): the player's grenades are SKULL grenades: set at the throw, see gameplay_skull_grenades_clear */
void gameplay_set_skulls(unsigned mask);
/* #473: a player grenade thrown while GP_SKULL_GRENADE is set goes off on first contact (no arming wait), is not a danger to anyone (gameplay_live_grenades skips it), blasts twice as far
 * for 0.75 of the damage, and its GP_EVENT_EXPLOSION id carries GP_EXPLOSION_SKULL (bit 16; the definition index is id & 0xFFFF). The slot mask is module state (8 B, not in gameplay_t:
 * the checkpoint copies the whole struct, so a field per projectile would cost twice); a revert calls gameplay_skull_grenades_clear (the in-flight ones become plain grenades). */
#define GP_EXPLOSION_SKULL 0x10000u
void gameplay_skull_grenades_clear(void);
/* Powerups (OpenCE game/players.c player_handle_powerup_equipment :4398-4471, objects/damage.c object_double_charge_shield :531, units/units.c :5621-5670, ai/actor_perception.c :4181):
 * GP_PICKUP_SHIELD is the over shield: taken only at a shield of 100 % or less, it starts the over charge (shield +1/30 of its maximum a tick up to 300 %, all damage then goes to the shield),
 * above 100 % it decays 0.00074074 of the maximum a tick (damage.c :2043-2075). GP_PICKUP_CAMO sets the camo timer (every active camouflage tag: 45 s, the port does not export the tag's
 * `powerup time`); the unit's camo value climbs 1/120 a tick while it runs and falls 1/120 after, above 0.5 the hostile actors do not see the player (actor_perception.c :4181-4184,
 * the player is an enemy prop to them). Not done: the screen and HUD effects, the pickup sounds. */
#define GP_OVERSHIELD_MAX 300.0f
#define GP_CAMO_TICKS (45 * 30)
/* GP_EVENT_EXPLOSION: a projectile detonated: id = its definition index, pos, target[0] = the damage cutoff radius (0: none). With a cutoff (an area blast)
 *   target[1..2] = the direction into the surface it last struck, packed by scorch_dir_pack (src/scorch_probe.h; 0 0: none = straight down), for the scorch
 *   probe. A needle that went off alone (no cutoff) packs its direction the same way; target[0] -1 when it is stuck to a unit (no scorch).
 * GP_EVENT_PROJECTILE_IMPACT: a projectile hit something: id = its definition index (bits 0-12), bit 13 a body was hit, bit 14 water (a media hit: OpenCE decal_new_from_media_collision makes no decal), bits 15-20 the struck material type (& 63; 63 none: F-DECAL-SIZES), pos, target = the surface normal.
 * GP_EVENT_PROJECTILE_WATER: a projectile's water material effect (projectiles.c projectile_collision :1759 / :1775 and projectile_detonate :1465
 *   with the water material): id = GP_WATER_ID (definition index, the player's own, which effect, the effect scale), pos, target = the normal.
 * Bit 13 of the id means a different thing in each of these three events: PROJECTILE_IMPACT a body was hit, BODY_IMPACT the potential effect, PROJECTILE_WATER
 * the player fired it. Each reader looks at its own event's bit (level.c projectile_impact_fx, body_impact_fx, projectile_water_fx). */
enum { GP_EVENT_PLAYER_HURT = 1, GP_EVENT_PLAYER_DEAD = 2,
       GP_EVENT_ACTOR_SHOT = 4, GP_EVENT_ACTOR_DEAD = 8,
       GP_EVENT_PICKUP = 16, GP_EVENT_EXPLOSION = 32, GP_EVENT_PROJECTILE_IMPACT = 64,
       GP_EVENT_ACTOR_PING = 128,
       GP_EVENT_ACTOR_HURT = 256, GP_EVENT_ACTOR_SIGHTED = 512, GP_EVENT_ACTOR_SCREAM = 1024, GP_EVENT_SOUND = 2048,
       GP_EVENT_ACTOR_MELEE = 4096, GP_EVENT_CARRIER_BURST = 8192, GP_EVENT_GRENADE_RETURNED = 16384,
       GP_EVENT_PROJECTILE_WATER = 32768,
       GP_EVENT_VEHICLE_DEATH = 65536,   /* a vehicle's body was depleted (damage.c:1362 object_deplete_body): id = the vehicle table slot, pos = where it blew (its centre), target[0] = the blast's cutoff radius, target[1] = its falloff radius (0 / 0: no blast). The area damage has been dealt by gameplay.c; the effect, the sound and the riders' deaths are the level's. */
       GP_EVENT_ACTOR_BEAM = 131072,   /* sentinel beam: muzzle -> hit or range; src/sentinel_beam.h */
       GP_EVENT_SNIPER_TRAIL = 262144,   /* sniper contrail: pos = muzzle, target = actual hitscan endpoint */
#if DCE_MULTIPLAYER
       GP_EVENT_HUMAN_STUN = 2097152, /* MP-only internal callback: id = remote human id, pos = feet; target = scaled stun increment, scaled maximum, duration seconds. Not a wire event. */
       GP_EVENT_HUMAN_IMPULSE = 4194304, /* id = remote human; target = this hit's additive impulse, wu/tick. */
       GP_EVENT_HUMAN_HURT = 8388608, /* id = rumble source, pos = damage source; target = scale, ownerless, killed. After IMPULSE/STUN, before death. */
#endif
       GP_EVENT_BODY_IMPACT = 524288,   /* a round hit a body (actor or player; any projectile, grenades too): the response's effect (projectiles.c:1581-1616, the struck material. The port's material is
                                           * the shield-aware actor material (shield > 0 before the hit); OpenCE damage.c:1868-1884 uses the shield's when shield damage > body damage. See gameplay.c emit_body_impact.)
                                           * id: bits 0-12 the projectile definition index, bit 13 the potential effect, bits 14-19 the material (wpn_projectile_spatter),
                                           * bits 20-31 the surface normal (octahedral 6+6, gameplay_impact_normal); pos = the hit, target = the unit travel direction. The particles
                                           * and the decal are the level's. */
       GP_EVENT_ACTOR_DIVE = 1048576,   /* an actor began a dive or evade clip (gameplay_actor_dive): id = its id, pos = its feet, target = its facing (unit, xy) and target[2] = the GP_DIVE_* kind */
       GP_EVENT_ACTOR_TRACER = 16777216 };   /* R1 (F-AI-TRACERS): a campaign AI hitscan round that is a tracer round (OpenCE weapons.c:2582) and leaves a contrail: pos = the shot origin (the muzzle), target = the hit or the range end. Campaign only (#if !DCE_MULTIPLAYER). */
void gameplay_impact_normal(uint32_t id, float normal[3]);   /* decodes GP_EVENT_BODY_IMPACT's normal */
/* GP_EVENT_PROJECTILE_WATER id: bits 0-12 the projectile definition index (wpn_projectile_def_t), bit 13 the player fired it, bits 14-15 the
 * effect (0 the response's default effect, 1 its potential effect, 2 its detonation effect), bits 16-23 the effect scale 0..1 as 0..255. */
#define GP_WATER_ID(def, mine, which, scale) ((uint32_t)(def) | ((uint32_t)(mine) << 13) | ((uint32_t)(which) << 14) | ((uint32_t)((scale) * 255.0f + 0.5f) << 16))
#define GP_WATER_DEF(id) ((id) & 0x1FFFu)
#define GP_WATER_MINE(id) (((id) >> 13) & 1u)
#define GP_WATER_WHICH(id) (((id) >> 14) & 3u)
#define GP_WATER_SCALE(id) ((float)(((id) >> 16) & 0xFFu) * (1.0f / 255.0f))
/* GP_EVENT_GRENADE_RETURNED (Dreamcast departure, gameplay.c grenade_lost): the player's grenade fell out of the world and went back to the
 * player: id = its definition index, pos = where it was lost, target[0] = the grenade type (0 frag, 1 plasma), target[1] = the material it
 * last struck + 1 (0: none, it never touched anything). */
/* The last GRENADE LOST (Dreamcast diagnostics, gameplay.c grenade_lost): the lost grenade's last GP_GRENADE_TRAIL ticks, oldest first, valid while the event is delivered
 * (read it from the combat_event of GP_EVENT_GRENADE_RETURNED). hit_kind: what the tick's trace met last (0 nothing, 1 the world, 2 a body, 3 a vehicle hull, 4 a water plane),
 * hit_material its material (0xFF none), substeps the collisions that tick (GP_PROJ_MAX_SUBSTEPS stops the tick: the grenade stays where it is). */
#define GP_GRENADE_TRAIL 8
typedef struct { float pos[3], vel[3]; uint8_t hit_kind, hit_material, substeps, deferred; } gameplay_grenade_sample_t;
typedef struct { uint32_t tick, serial; uint16_t flags; uint8_t count, type; float odometer; gameplay_grenade_sample_t s[GP_GRENADE_TRAIL]; } gameplay_grenade_loss_t;
const gameplay_grenade_loss_t *gameplay_last_grenade_loss(void);
/* GP_EVENT_ACTOR_MELEE: an actor began its melee swing (units.c:4372 unit_melee_attack_begin, from ai/action_charge.c:714): id = its id, pos = its
 * feet, target = its facing (unit, xy) and target[2] = the drawn melee attack permutation (0 the head clip of the weapon class' chain, 1 its next;
 * the same value stays in gameplay_actor_t.melee_perm for the whole swing, gameplay_actor_melee_perm). The swing runs gameplay_actor_t.melee_age
 * ticks of 30 Hz (the permutation's frame count, one frame a tick); the blow lands on its key frame. level.c plays the clip on this event.
 * GP_EVENT_CARRIER_BURST: a carrier form was destroyed (units.c:2698 unit_destroy -> unit_test_spawning :1617 -> ai/actors.c:2851 actors_spawn_from_unit): id =
 * the carrier's id, pos = its feet, target[0] = how many infection forms to spawn (GP_BURST_FORMS_MIN..GP_BURST_FORMS_MAX), target[1] = the throw velocity
 * in wu per tick. The pop's area damage has already been dealt by gameplay.c. The runtime spawn is the level's: one infection form per count, in the
 * carrier's encounter and squad, in the alert state, placed and thrown by gameplay_burst_form; the carrier's body is gone (no corpse). */
#define GP_BURST_FORMS_MIN 3      /* bipd `spawned actor count` of floodcarrier (characters\floodcarrier\floodcarrier: 3 .. 6) */
#define GP_BURST_FORMS_MAX 6
#define GP_BURST_THROW (3.0f * 0.033333335f)   /* bipd `spawned velocity` 3.0 x 0.033333335 (units.c:1639): wu per tick of the throw acceleration */
/* GP_EVENT_SOUND: a projectile effect's sound (bounce, detonation started, explosion): id = the snd! tag, pos where it plays. */
/* Voice events (src/aivox.c; id = the actor id, pos = its feet):
 * GP_EVENT_ACTOR_HURT: a hit that did not kill (units.c:7231 unit_make_damage_sound's alive branch): target[0] = the actor's recent body
 *   damage fraction after the hit (object.recent_body_damage), target[1] = this hit's body damage fraction (0: the shield took it), target[2] = flags as a float: bit 0 the
 *   player made the hit, bit 1 an explosion (GP_HIT_EXPLOSION: level.c's Flood area damage effect, #111).
 *   Not sent for a silent hit (GP_HITF_SILENT) or a hit with no context (hit NULL: a scripted damage).
 * GP_EVENT_ACTOR_SIGHTED: the actor acknowledged an enemy it saw (actor_stimulus.c:1040 actor_stimulus_prop_sighted): target[0] =
 *   GP_SIGHT_FIRST for the first enemy it ever saw (sighted_enemy), GP_SIGHT_AGAIN for one seen again after it was out of sight
 *   GP_SIGHT_LOST_TICKS or more (found_enemy); target[1] = ticks since it last saw an enemy (0xFFFF: never).
 * GP_EVENT_ACTOR_SCREAM: target[0] = GP_SCREAM_GRENADE_ATTACHED: a projectile sticks to the actor (unit_scream, action_flee.c:707).
 *   Sent every tick the projectile hangs on a living actor; the speech rules drop it while the scream plays. */
enum { GP_SIGHT_FIRST = 0, GP_SIGHT_AGAIN = 1 };
enum { GP_SCREAM_GRENADE_ATTACHED = 1 };
#define GP_SIGHT_LOST_TICKS 180   /* ai_communication.c:6054 enemy_status_enabled[2]: since_any_target_visible_timer >= 180 */
/* GP_EVENT_ACTOR_PING: an actor flinched (a soft ping overlay or a hard ping): id = its id, pos = its feet, target = the unit travel
 * direction of the hit. The kind, side and part are on the actor (ping_kind, ping_side, ping_part; ping_serial changes per ping).
 * GP_EVENT_ACTOR_DEAD keeps id, pos, target == pos; the death record (death_*) is on the actor before the event is emitted. */
#define GP_DAMAGE_SOURCE_FRAG_GRENADE (UINT32_MAX - 1u)
enum { GP_SPAWN_FULL = -1, GP_SPAWN_DEAD = -2, GP_SPAWN_INVALID = -3 };

/* ---- hit context, death and ping record, persistent animator (docs/archive/feature/WEAPON_AUDIT.md M4) ---- */
#define GP_DEATH_DURATION_DEFAULT 1.0f   /* seconds a dead actor keeps its slot, until level.c sets the death clip's length */
/* OpenCE damage parts (units.c build_damage_animation_index part index): the DC has no per-region collision, so the part is a height
 * band of the hit point on the body (gameplay.c GP_PART_*_FRAC, a labelled Dreamcast adaptation). GP_PART_UNKNOWN: unknown, the death
 * and ping record store 0 (gut) for it, as unit_ping_animation does for NONE. */
enum { GP_PART_GUT = 0, GP_PART_CHEST = 1, GP_PART_HEAD = 2, GP_PART_UNKNOWN = 0xFF };
/* Direction classes of the unit_damage_animations rows (units.c unit_ping_animation :6593; model_animations.c:365 index order) */
enum { GP_SIDE_FRONT, GP_SIDE_LEFT, GP_SIDE_RIGHT, GP_SIDE_BACK };
enum { GP_HIT_BULLET, GP_HIT_MELEE, GP_HIT_EXPLOSION, GP_HIT_PROJECTILE, GP_HIT_SCRIPTED };
/* gameplay_hit_t.flags: the damage definition bits unit_damage_aftermath reads. weapons.bin does not carry them yet, so no caller sets
 * them today (default: pings on, not instantaneous). */
enum { GP_HITF_INSTANT = 1,           /* instantaneous_acceleration >= 2 (units.c:7099): no random death frame, weapon_drop_delay 0 */
       GP_HITF_NO_PING = 2,           /* _damage_definition_does_not_ping_units_bit (:7099) */
       GP_HITF_PINGS_RESISTANT = 4,   /* _damage_definition_pings_resistant_units_bit (:7131) */
       GP_HITF_FORCE_HARD = 8,        /* _object_being_damaged_force_hard_ping_bit (damage.c:1258) */
       GP_HITF_SILENT = 16,           /* _damage_silent_bit (:7090): no ping, no sound */
       GP_HITF_KILLED_INSTANTLY = 32 };   /* _object_being_damaged_killed_instantly_bit (damage.c:1256): the headshot rule or a kill-instantly damage;
                                           * recorded in gameplay_actor_t.death_flags (never set on a hit passed in, only by gameplay.c) */
/* gameplay_actor_t.vlink: how the actor is tied to the weapons.bin variant (aifire) block */
enum { GP_VLINK_UNSET, GP_VLINK_LINKED, GP_VLINK_NONE };
enum { GP_PING_NONE, GP_PING_SOFT, GP_PING_HARD };
/* gameplay_set_actor_thresholds flags */
enum { GP_UNIT_RESISTS_PINGS = 1,       /* _unit_resists_pings_bit (:7126): no hard ping unless the damage pings resistant units */
       GP_UNIT_IGNORE_HARD_PINGS = 2,   /* _unit_ignore_hard_pings_bit (:6575) */
       GP_UNIT_BERSERK = 4 };           /* H2: the actor's emotions.berserk (actor_perception.c:2968-3010), kept with the unit flags it drives */
/* Where a damage came from. dir is the unit travel direction of the damage (source -> victim, CONFIRMED: units.c:6629 reads the angle
 * of damage.direction against the unit forward, a shot travelling along the facing is BACK; the fill sites projectiles.c:1566,
 * damage.c:2576, units.c:9257 are all travel directions). A zero dir is a damage without a direction. point is the world hit point.
 * source: -1 the player, an actor slot, GP_TARGET_NONE (-2) nobody. */
typedef struct {
    float dir[3], point[3];
    uint8_t part, kind, flags, pad;
    int16_t source;
} gameplay_hit_t;

/* The per-actor animator the level draws from (pointer-free: copied with checkpoints). Clip indices are the graph's (DCN2 index), -1: none.
 * base: the base pose clip, t in frames; overlay: a soft ping / fire overlay; blend: the pose to blend from (frozen at the switch),
 * index of count ticks done. level.c advances it; gameplay.c only zeroes it at spawn. */
typedef struct { int16_t anim; uint8_t looping, done; float t; } gameplay_anim_t;
typedef struct { int16_t anim; float t; } gameplay_overlay_t;
typedef struct { int16_t prev_anim; float prev_t; uint8_t index, count; } gameplay_blend_t;
typedef struct { gameplay_anim_t base; gameplay_overlay_t overlay; gameplay_blend_t blend; } gameplay_animator_t;

typedef struct {
    uint32_t id, model_tag, variant_tag;
    uint16_t encounter, persist;
    uint8_t occupied, kind, faction, state;
    float pos[3], yaw, health, shield, radius, height;
    float autoaim_width;   /* biped tag autoaim_width (bipeds.c:1055), the aim pill; radius stays the hit sphere */
    float cooldown, last_seen, flash, hurt, death_age;
    int16_t target; /* -2 none, -1 player, otherwise actor slot. */
    uint8_t waypoint_count, waypoint;
    uint8_t pop_done;      /* a destroyed-after-dying kind (carrier, infection form) has popped (units/units.c:2698 unit_destroy): once per death, gameplay.c destroyed_after_dying */
    uint8_t aim_flags;     /* GP_AIM_*: _unit_is_inconsequential_bit (19), _unit_ignored_by_autoaiming_bit (21) of the biped tag unit flags (0x17c) */
    uint8_t weapon;        /* WPN_* kind the actor variant carries (actors.c:2440 actor_customize_unit), GP_NO_WEAPON, GP_WEAPON_UNKNOWN */
    uint8_t grenades, grenade_type;   /* actors.c:2459: grenade count and type (GP_NO_WEAPON: none) */
    uint8_t flags;         /* GP_ACTOR_*: scripted object flags plus the transient danger goal */
    uint16_t ai_flags;     /* GP_AI_* (16 bits since CAMPAIGN_VERSION 6 / SAVE_VERSION 6: the bits 8 and 9 are the encounter's blind and deaf) */
    uint8_t goal_valid;    /* goal_valid: `goal` is where src/ai.c sends the unit (before chasing and its own waypoints) */
    uint8_t dcrouch;       /* J2a: GP_DCROUCH_* the defensive crouch (docs/archive/feature/ENEMY_BEHAVIOUR.md); this byte and dcrouch_timer / dcrouch_yaw fill old padding */
    int16_t prefer;        /* encounter whose units this one prefers to shoot (ai_try_to_fight), GP_PREFER_PLAYER, GP_PREFER_NONE */
    float goal[3];
    uint16_t ai_trigger;   /* weapons.bin trigger the actor shoots (weapon_trigger_at), WPN_NO_TRIGGER: the flat hitscan fallback ray (8, elite 12, hunter 45 damage), aimed by the same burst model */
    uint16_t dcrouch_timer;   /* J2a: emotions.defensive_crouch_timer, ticks (actor_perception.c:3581-3585) */
    float waypoints[GP_MAX_WAYPOINTS][3], last_target[3];
    /* body / shield damage fractions (damage.c:1311 object_damage_body, :988 object_damage_shield; decay in object_damage_update :2129).
     * The decay timers count ticks since the last hit, -1: not decaying (damage.c body_damage_decay_timer NONE). */
    float current_body_damage, recent_body_damage, current_shield_damage;
    int16_t body_decay_timer, shield_decay_timer;
    /* unit tag thresholds (unit_definitions.h:139) in the body damage fraction domain, from gameplay_set_actor_thresholds; ping_enabled 0:
     * the actor never pings (only killed / hard kill are classified). */
    float soft_ping, hard_ping, hard_death;
    uint8_t ping_enabled, ping_flags, soft_interrupt, hard_interrupt;   /* ticks; GP_UNIT_* */
    /* the kill (set before GP_EVENT_ACTOR_DEAD): units.c unit_ping_animation killed branch */
    float death_dir[3];
    uint8_t death_part, death_kind, death_side, death_hard, death_flags;   /* GP_PART_*, GP_HIT_*, GP_SIDE_*, hard kill, GP_HITF_* */
    uint8_t dcrouch_yaw;   /* J2a: control.fixed_stationary_facing_vector as a yaw, 256 steps a turn (actor_looking.c:1868-1876) */
    int16_t death_source;
    /* the last accepted ping (GP_EVENT_ACTOR_PING); ping_kind stays until gameplay_ping_finished. *_age: ticks since a soft / hard ping
     * began, 255 when none runs (the interrupt gates read them). */
    float ping_dir[3];
    uint8_t ping_kind, ping_part, ping_side, ping_serial, soft_age, hard_age;
    int16_t ping_source;
    float death_duration;   /* seconds the dead actor keeps its slot and counts as dying (the death clip's length); death_age counts it */
    /* sighting memory for GP_EVENT_ACTOR_SIGHTED: seen_ever = it has had a target (target.any_target_ever), sighted = it perceives one now
     * (last_seen > 0), unseen = ticks since it last perceived one (meaningful once seen_ever; counted from the last refresh, so it starts at
     * 60 when last_seen runs out) */
    uint16_t unseen;
    uint8_t seen_ever, sighted;
    /* Vitality and the AI fire model. health / shield are ABSOLUTE amounts in tag units, held against the SCALED
     * maxima below: max = variant (or collision) value x the team's difficulty row (damage.c:455 object_get_maximum_body_vitality, so
     * damage.c's fractions, which divide by the scaled maximum, are health / max_body). Until a variant is linked (vlink GP_VLINK_UNSET /
     * NONE) the maxima are the old kind numbers (actor_max_body_health, shield 70 elite / 35 jackal). */
    float max_body, max_shield;
    float vel[3];                  /* per tick, from move_actor: the lead of shots at it (actor_combat.c:2196 prop->velocity) */
    ai_fire_t fire;                /* actor_combat.c control: fire state, timers, burst geometry, burst error and damage modifier */
    uint16_t shield_stun;          /* ticks until the shield recharges (object.shield_stun_ticks, damage.c:1012) */
    uint16_t target_ticks;         /* control.current_fire_target_timer: ticks since the target changed */
    int16_t fire_target;           /* the target `target_ticks` counts for */
    uint8_t variant, vlink;        /* index in the weapons.bin variant / aifire block; GP_VLINK_* */
    uint8_t from_record, vis;      /* spawned from a persistent record; the cached sight / range decision of the fire model */
    uint8_t moving;                /* control.moving: > 0 while the unit is under throttle (move_actor sets GP_MOVING_TICKS, tick_actor_vitality counts it down);
                                    * level.c picks the walk clip and the footsteps from it (bipeds.c:3597-3624 derives the state from the throttle) */
    uint8_t blocked;               /* WP7: consecutive ticks the body's move was blocked and made under half its step (control.movement_thwarted, actor_moving.c:2157); src/ai.c reads it */
    uint8_t move_dir;              /* WP7b, derived each throttle tick (not saved): the actor_move_calculate_controlled_by_aiming candidate facing the body keeps while it moves
                                    * (actor_moving.c:2842-2917): GP_MOVE_FRONT, GP_MOVE_BACK, GP_MOVE_FACE_LEFT (faces m rotated +90 degrees: moves to its right, throttle.j -1, the
                                    * move-right clip) or GP_MOVE_FACE_RIGHT (faces m rotated -90: the move-left clip, throttle.j +1; bipeds.c:3597-3625). 0 unless it is engaged */
    /* PERF_PLAN phase 7, actor dormancy (OpenCE actors.c:3978-4034 actor_general_update, encounters.c:704-778): dormant_desire = the body's cluster is
     * outside the player's PVS (refreshed every 30 ticks, encounters.c:2301 encounters_test_activation); dormant_ticks = become_dormant_timer (60
     * ticks of desire while it may sleep, reset only on a wake, actors.c:3041); dormant = actor->meta.dormant: no sense, sight memory, move, fire,
     * damage decay or shield recharge (actors.c:4217, actor_perception.c:6178, objects.c:4667 object_update of an active object only). */
    uint8_t dormant, dormant_desire, dormant_ticks;
    /* AI melee (gameplay.c "AI melee"; ai/actions.c:2255-2350 decision, ai/action_charge.c, units.c:4372, :8840): melee_state GP_MELEE_*; melee_age = ticks since
     * the charge began (CHARGE) or the swing began (SWING: the animation frame); melee_check = emotions.last_melee_check_time and melee_last =
     * emotions.last_melee_attack_time as gameplay ticks (0: NONE, the tick counter starts at 1). */
    uint8_t melee_state, melee_perm;   /* melee_perm: the melee attack permutation drawn at the strike (animation_choose_random_permutation_internal), 0 the chain head */
    uint16_t melee_age;
    uint32_t melee_check, melee_last;
    gameplay_animator_t anim;
} gameplay_actor_t;

/* The biped tag's standing collision height, crouch scaled: the reference weapons.bin's height bands and the aim assist's axis are fractions of (gameplay.c "The shot volume"); a->height stays the AI's. */
float gameplay_actor_pill_height(const gameplay_actor_t *a);

typedef struct {
    uint32_t id;
    float pos[3], yaw, health, shield;
    uint8_t dead, waypoint;
} gameplay_persistent_t;

/* Weapon pickups (kind GP_PICKUP_WEAPON + k) keep reserve + 1 in `amount` / `remaining`, so a weapon with no spare rounds still exists
 * (0 means collected); gameplay_collected_t reports the reserve. `loaded` is the magazine (GP_LOADED_FULL: a full one, the placed
 * weapon of weapons.c:852 weapon_new), `age_q` the battery age 0..255 (weapons dropped by the player or an actor). */
#define GP_LOADED_FULL 0xFFFFu
typedef struct {
    uint32_t id, model_tag;
    float pos[3];
    uint16_t amount, loaded;
    uint8_t occupied, kind, age_q, pad;
} gameplay_pickup_t;

typedef struct {
    uint32_t id, model_tag;
    float pos[3];
    uint16_t remaining, loaded;
    uint8_t kind, age_q;
} gameplay_pickup_save_t;

/* items/projectiles.c projectile_datum: flags (GP_PF_*), the arming / detonation / deceleration timers (0..1), the odometer. */
enum { GP_PF_COLLIDED_ONCE = 1, GP_PF_STOPPED = 2, GP_PF_COUNTING = 4, GP_PF_ATTACHED = 8, GP_PF_AT_REST = 16,
       GP_PF_SUPER_DONE = 32, GP_PF_WILL_SUPER = 64,
       GP_PF_SKIP_SET = 128 };   /* skip_vehicle holds the shooter's vehicle, read once (projectiles.c:543-544 sets ignore_object_index at creation) */
enum { GP_PA_NONE, GP_PA_DETONATE, GP_PA_DISAPPEAR };
#define GP_TARGET_NONE (-2)        /* target / ignore / owner / attached: no one */
typedef struct {
    float pos[3], vel[3], prev[3];   /* wu, wu per tick; prev is last tick's position, for drawing */
    float odometer, timer, timer_delta, arming, decel_timer;
    union {
        float attach_off[3];         /* attached to an actor: the offset from its feet in its yaw frame */
        float into[3];               /* otherwise: into the last world surface it struck (-normal, gameplay.c collide), 0 0 0 none: the blast scorch probe (GP_EVENT_EXPLOSION) */
    };
    int16_t target;                  /* homing target: GP_TARGET_NONE, -1 the player, an actor slot */
    int16_t attached;                /* the parent when GP_PF_ATTACHED: -1 the player, an actor slot, GP_TARGET_NONE the world */
    int16_t ignore, owner;           /* not hit by this body (the shooter, a body already passed through); who shot it */
    uint8_t active, def, flags, action, faction, deferred;
    uint8_t hit_material;            /* projectile hit_material_type + 1 (projectiles.c, the last surface it struck), 0: none yet */
    uint8_t skip_vehicle;            /* the vehicle the shooter sat in when it was fired + 1, 0 none (projectiles.c:544: the owner's ultimate parent is ignored, its riders with it) */
    uint32_t serial;                 /* spawn counter: the wander phase (projectiles.c:793) */
} gameplay_projectile_t;

typedef struct {
    float health, shield, hurt_delay, damage_flash;
    uint8_t dead, invulnerable, grenades, crouched;   /* grenades: human fragmentation */
    uint8_t god_mode, plasma_grenades;
    uint8_t shield_off;                               /* unit_set_maximum_vitality with a shield maximum of 0 (the a10 tutorial): no shield to absorb damage or recharge */
    uint8_t grenade_type;                             /* the selected type (matg grenades index): 0 fragmentation, 1 plasma */
    /* health / shield stay a PERCENT (0..100) of the maximum scaled by the friend rows (damage.c:455: cyborg 75 / 75 x friend vitality /
     * shield), so the HUD, saves and checkpoints are unchanged; an incoming damage of d tag units takes d / scaled maximum x 100.
     * max_body / max_shield are the unscaled tag maxima (gameplay_set_player_max; 0 with max_set 0: the cyborg of weapons.bin, else 100);
     * shield_stun counts the ticks before the shield recharges (damage.c:1012, restarted by every hit and while the shield is 0);
     * hurt_delay mirrors it in seconds for the HUD's shield-charging test. */
    float max_body, max_shield;
    uint16_t shield_stun;
    uint8_t max_set, pad_max;
    /* object.current_shield_damage (damage.c:994 sets 1.0 on a shield hit; :2149-2167 takes 1/60 a tick once shield_damage_decay_timer runs): the
     * input "recent shield damage" of the cyborg's functions, which drives the shield flare on the arms (plasma_shield.h). Timer -1: not decaying. */
    float shield_damage;
    int16_t shield_damage_timer, pad_damage;
    /* last damage: where it came from (the HUD's damage arrows, OpenCE player_effects.c:1282) and a counter that changes with each hit */
    float hit_source[3];
    uint32_t hit_serial;
    float knock[3];               /* damage.c :1040-1110: the velocity (wu/s) a hit's `instantaneous acceleration` adds to the player; level.c takes it into the walk each frame and clears it */
    float body_stun;              /* unit.body_stun 0..1 (units.c :7231-7290: a plasma or ship bolt's `damage stun`), reset when stun_ticks runs out (:5692) */
    uint16_t stun_ticks;          /* unit.body_stun_ticks, 30 Hz */
    float camo;                   /* unit.active_camouflage 0..1 */
    uint16_t camo_ticks;          /* the powerup's ticks left */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    float camo_regrowth;          /* MP (F15.k): the weapon in hand's active camo regrowth rate, 0 none (level.c sets it each frame of a match; src/mp_camo.h) */
    uint8_t camo_cause;           /* MP: unit.cause_for_camo_regrowth, 1 shot fired (game_engine.c:5545), back to 0 at 1.0 (units.c:5700) */
#endif
#if WPN_H2_KINDS
    float hit_dir[3];             /* #582: the pending Halo 2 camera kick's push direction (world; 0 0 0 none) and its camera row + 1 (0 none; */
    uint8_t hit_cam;              /* a blast's camera the explosion event starts, a Halo CE effect has none). The view clears it when it plays it */
#endif
    uint8_t over_charging, hit_ownerless;   /* hit_ownerless: the last hit had no attacker (a fall, a script): player_effects.c :1282 shows no arrow */   /* object.damage_flags over charging bit */
} gameplay_player_t;

typedef struct {
    /* Trace returns unobstructed fraction [0,1]. NULL means no world geometry.
     * Move performs collision/ground following; return 1 if blocked by wall.
     * No callback may add/remove actors during gameplay_update(). */
    float (*trace)(void *user, const float from[3], const float to[3], float radius);
    int (*move)(void *user, float pos[3], const float delta[3]);
    /* For GP_EVENT_PLAYER_HURT only: id is the source actor-variant tag (or the
     * GP_DAMAGE_SOURCE_* sentinel), and target[0] carries OpenCE damage scale.
     * Multiplayer program with the Halo 2 kinds only: target[1] is the Halo 2 rumble row
     * of the hit + 1 (weapon_h2_rumble_row; 0 none), target[2] is 1 when the hit is a
     * blast whose rumble row plays from the explosion (no hit rumble). Else both 0. */
    void (*event)(void *user, unsigned kind, uint32_t actor_id,
                  const float pos[3], const float target[3]);
    void *user;
    /* The same trace plus the surface normal at the hit (unit, facing the origin). Optional: without it a hit faces back along the ray. */
    float (*trace_n)(void *user, const float from[3], const float to[3], float radius, float normal[3]);
    /* The same trace plus what it struck: the struck BSP surface's material type (COLL_MATERIAL_NONE, 255, unknown or a miss) and the
     * placement id of the door it struck (-1 none). Optional; only the player's melee asks (units.c:9103 collision_test_vector). */
    float (*trace_m)(void *user, const float from[3], const float to[3], float radius, unsigned *material, int *device);
    /* PERF_PLAN phase 6 (members last so the positional initialisers stay valid). Both optional.
     * trace_sight: an AI line of sight (ai.c:2286 ai_test_line_of_sight with test_line_of_fire FALSE: two-sided surfaces ignored, :2335; structure,
     *   scenery and machines block, collisions.h:60). Returns the clear fraction like trace. NULL: trace with radius 0.
     * coarse_vis: the PVS gate before any sight ray (ai.c:2314 scenario_test_pvs of the two bodies' clusters). Bodies: -1 the player, else an actor
     *   slot; -2 (dormancy only) is the players' combined PVS: the player's cluster OR the script-activated object's (OpenCE players.c:1797-1847), -1 stays the player for sight.
     *   0: the PVS says `a` cannot see `b` (no ray is cast, and an actor the player's PVS does not hold may go dormant, phase 7); 1: possible
     *   or unknown. NULL: always possible, never dormant. */
    float (*trace_sight)(void *user, const float from[3], const float to[3]);
    int (*coarse_vis)(void *user, int a, int b);
} gameplay_world_t;
/* The water media a projectile crosses (OpenCE collision_test_vector's media test, collisions.c:583-641): 1 when the segment from -> to crosses the fog
 * plane of the cluster it ends in (a water plane); *fraction of the segment, normal the plane's facing `from`. Projectiles only. Registered like the
 * projectile tables (a new gameplay_world_t member would break every positional initialiser); user = world->user. NULL (the default): no media. */
void gameplay_set_media(int (*media)(void *user, const float from[3], const float to[3], float *fraction, float normal[3]));
/* The walking actor in slot `slot` moves by `delta` (xy, per tick) through OpenCE's biped mover (src/actor_mover.c, level.c actor_move_slot): the mover keeps a ground plane, a
 * velocity and an airborne flag per actor, so it must know WHICH actor, which gameplay_world_t.move does not say. Same contract as move (pos is the feet, returns 1 when the move
 * was blocked). Registered like the projectile tables (below): a callback does not belong in the snapshot and a new gameplay_world_t member would break every positional
 * initialiser. Used instead of world->move (with the same world->user) whenever the world has a move at all; NULL (the default): world->move. */
/* J2a, the defensive crouch (docs/archive/feature/ENEMY_BEHAVIOUR.md "J2a"): gameplay_actor_t.dcrouch bits. WANT = emotions.defensive_crouch (actor_perception.c:3581-3680);
 * DOWN = control.crouching, the body is crouched (actor_moving.c:3161-3170, :3431-3451): level.c plays the crouch idle and the hit capsule is the crouching
 * height; FIXED = control.fixed_stationary_facing (actor_looking.c:1868-1919), the yaw in dcrouch_yaw. */
#define GP_DCROUCH_WANT 1u
#define GP_DCROUCH_DOWN 2u
#define GP_DCROUCH_FIXED 4u
/* J2b, cover and cower (docs/archive/feature/ENEMY_BEHAVIOUR.md "J2b"), set by src/ai.c: SEEK = the cover flee (action_flee with panic_type none, actions.c:4408-4431
 * actor_action_try_to_seek_cover): it walks to a hidden firing position and still shoots what it sees (action_flee.c:450-513); COWER = the guard that follows
 * (action_guard.c:271-350 action_guard_setup_from_fleeing, cower TRUE): it holds the spot crouched and never shoots (action_guard.c:893-899). */
#define GP_DCROUCH_SEEK 8u
#define GP_DCROUCH_COWER 16u
/* J2c, the panic (docs/archive/feature/ENEMY_BEHAVIOUR.md "J2c"): PANIC with SEEK = the flee with a panic type (actions.c:3688-3711 actor_action_try_to_panic): no shot, the
 * look on the movement (action_flee.c:456-461); PANIC with COWER = the panicked cower (action_guard.c:271-350 cower_panicked). DAMAGED = stimuli.was_damaged
 * (actor_stimulus.c:653): gameplay.c sets it on every hit, src/ai.c reads and clears it each decision (actors.c:1962-1963 actor_stimulus_clear). */
#define GP_DCROUCH_PANIC 32u
#define GP_DCROUCH_DAMAGED 64u
/* FIREFIGHT allies (src/firefight_allies_drive.h): the level holds the unit crouched (a bot reviving a friend). defensive_crouch_update leaves DOWN alone while this bit is set. */
#define GP_DCROUCH_HELD 128u
#define GP_DCROUCH_AI (GP_DCROUCH_SEEK | GP_DCROUCH_COWER | GP_DCROUCH_PANIC | GP_DCROUCH_DAMAGED)   /* the bits src/ai.c owns */

typedef int (*gameplay_move_actor_fn)(void *user, int slot, float pos[3], const float delta[3]);
void gameplay_set_move_actor(gameplay_move_actor_fn fn);

/* The struck collision material of a hit on the actor in `slot` (weapons.bin body `body`): the ray origin + t * dir, 0 < t < length (dir unit),
 * through the actor's posed collision mesh (level.c body_test_slot, src/body_mesh.h; OpenCE collision_model_test_vector). Returns the collision
 * material index, -1 for no answer (no mesh, not posable, missed): the height bands decide. Registered like gameplay_set_move_actor (user =
 * world->user); NULL (the default): the bands. At most GP_BODY_TESTS_PER_TICK hits a tick are tested (CPU cap, docs/archive/feature/ENEMY_BEHAVIOUR.md). */
#define GP_BODY_TESTS_PER_TICK 4
typedef int (*gameplay_body_test_fn)(void *user, int slot, unsigned body, const float origin[3], const float dir[3], float length);
void gameplay_set_body_test(gameplay_body_test_fn fn);
/* Enemy perception from the actor tags, stage 1 (src/perception.h, docs/archive/feature/PERCEPTION.md, F21): 1 = sense() looks as far and as wide as the actor's weapons.bin v14 perception row says,
 * 0 (the default) = the flat 18 wu all round, byte for byte as before. An actor whose variant has no row (a v13 file, no actr) keeps the flat sensing either way. */
void gameplay_set_perception(int on);
void gameplay_set_perception_rows(const wpn_percep_t *rows, unsigned count);   /* tests and tuners: rows indexed by gameplay_actor_t.variant, instead of the weapons.bin table (NULL: the table) */
/* The arena's gravity scale for projectiles and grenades (FIREFIGHT TERMINUS; DEPARTURE: OpenCE's global_gravity, physics.c:287, is a constant). 1.0 everywhere else. */
void gameplay_set_gravity_scale(float scale);
/* A walking speed multiplier for one actor slot (FIREFIGHT's MAYHEM giants; DEPARTURE, not OpenCE), 1.0 for every fresh spawn; kept outside gameplay_actor_t so its size and the saves do not change. */
void gameplay_set_speed_scale(int slot, float scale);
/* F-AI-SPEED step 2: the root motion speed of the move clip the slot's unit plays (anim_damage_move_speed; bipeds.c:3633-3702 moves an AI biped by it), wu/s; 0 or out of
 * range: the kind's speed. A speed scale above wins (it is a departure of its own). Cleared at every spawn; kept outside gameplay_actor_t (saves unchanged). */
void gameplay_set_clip_speed(int slot, float wu_per_s);
float gameplay_walk_speed(unsigned kind);   /* F-AI-SPEED: a kind's walk speed, wu/s (its move-front clip; the speed scale multiplies it) */
/* OUTPOST O3: an actor's aim error scale on foot and from a vehicle gun (below 1 = more accurate; 0 = its own). Reset when the slot gets a fresh unit. */
void gameplay_set_aim_scale(int slot, float foot, float turret);
void gameplay_body_test_stats(unsigned *tested, unsigned *capped);   /* the last completed tick's tested and capped hits */

/* CE fidelity F (docs/archive/feature/VEHICLES.md "Banshee combat and damage"): the vehicles in the combat world, registered like gameplay_set_move_actor (user = world->user).
 * OpenCE objects/damage.c: a direct hit damages the struck object and its parents (object_cause_damage :1517-1543, outermost first :1678); a vehicle that `takes body
 * damage for children` takes the body damage of a hit on its rider and stops the walk there (:1815-1848, unless the rider's coll says `parent never takes body damage
 * for us` :1569); the vehicle's own body step is object_damage_body (:1158: only_hurt_while_occupied :1179, the inverse of the difficulty scaled maximum :1193-1211,
 * the material modifier :1222); a non-area hit on a vehicle passes (1 - jpt vehicle_passthrough_penalty) x the unit's child_damage_fraction to its driver, shields
 * bypassed for an AI one (:1588-1630). Area damage never finds a rider (attached objects have no cluster, objects.c:1987-1994) unless the vehicle has
 * `children take area damage` (damage.c:2616). NULL ops (the default): no vehicle takes or blocks damage, seated actors are hit as before. */
typedef struct {
    float max_body;                 /* coll maximum body vitality, unscaled; 0: never hurt */
    float body_mult;                /* the hull material's body damage multiplier */
    float child_fraction;           /* the unit's child_damage_fraction (rider damage fraction) */
    uint32_t resist_flags;          /* coll resistance flags (vehicle.h DCVH_RESIST_*) */
    uint16_t material;              /* the hull material's OpenCE type, 0xFFFF none */
    uint8_t faction;                /* the vehicle's team: its driver's (units.c:5589), GP_NEUTRAL none */
    uint8_t driven;                 /* a driver sits in it */
    uint8_t player_aboard;          /* the player sits in a seat: a hull hit passes him the rider fraction too (damage.c :1595-1620: a player child always, an AI one only as the driver) */
    float accel_scale;              /* the object's `acceleration scale` (damage.c:1049): 0 takes no knock */
    int16_t driver;                 /* actor slot of the AI driver, -1 none */
    uint8_t shield_only;            /* #142 shield scenery (c_field_generator): max_body is its maximum SHIELD vitality, material its shield material type; the hit is a shield step */
    uint8_t prop;                   /* a destructible prop: its blast is the shooter's */
} gameplay_vehicle_info_t;
/* The death blast of a vehicle (objects/damage.c object_deplete_body :549 -> the collision model's body depleted effect -> effects.c :1739-1759 the effect's damage part
 * -> area_of_effect_cause_damage): where it blows and the jpt's numbers (tools/assets/export_vehfx.py, src/vehfx.h). flags: the jpt's damage flags (bit 0 does not hurt the owner,
 * bit 3 does not hurt friends: 0 hurts both, the Ghost / Wraith / Banshee death explosion). */
typedef struct {
    float pos[3];
    float falloff, cutoff, lower, lo, hi;
    uint32_t flags;
} gameplay_vehicle_blast_t;
typedef struct {
    /* the nearest hull of a hittable vehicle on from + dir * [0, max_dist] (dir unit), grown by radius; skip: a vehicle not tested (-1 none). id >= 0 or -1 */
    int (*ray)(void *user, const float from[3], const float dir[3], float max_dist, float radius, int skip, float *dist, float normal[3]);
    int (*info)(void *user, int vehicle, gameplay_vehicle_info_t *out);          /* 0: no such vehicle (or not hittable) */
    int (*damage)(void *user, int vehicle, float fraction);                       /* body loss as a fraction of the scaled maximum; 1 when it depleted the body */
    int (*seat_of)(void *user, int slot);                                         /* the vehicle an actor slot sits in, -1 none */
    float (*distance)(void *user, int vehicle, const float point[3]);             /* point to the hull (0 inside), -1 not hittable */
    int count;                                                                    /* vehicle ids are 0 .. count - 1 */
    int (*death)(void *user, int vehicle, gameplay_vehicle_blast_t *out);         /* optional (NULL: none): the vehicle's body was just depleted; 1 and the blast when its type has one (called once, the same tick, after damage) */
    /* optional (NULL: none): damage.c :1085-1113 object_cause_damage -> vehicle_accelerate: the acceleration (wu/tick) a damage effect's `instantaneous acceleration` gives this vehicle; 1 when applied */
    int (*accelerate)(void *user, int vehicle, const float accel[3]);
} gameplay_vehicle_ops_t;
void gameplay_set_vehicle_ops(const gameplay_vehicle_ops_t *ops);

typedef struct {
    gameplay_player_t player;
    gameplay_actor_t actors[GP_MAX_ACTORS];
    gameplay_pickup_t pickups[GP_MAX_PICKUPS];
#if DCE_MULTIPLAYER
    uint32_t mp_hurt_id;   /* GP_EVENT_HUMAN_HURT: whose body (its id carries the rumble source) */
#endif
    gameplay_projectile_t projectiles[GP_MAX_PROJECTILES];
    /* The actor records are a heap pool of persistent_cap entries (one per spawn row at most: a record is looked up by its id first), sized by gameplay_reserve to the
     * campaign's rows (DREAMCAST ADAPTATION, RAM: docs/archive/campaign/CAMPAIGN_RUNTIME.md "Spawn tables sized at load"). The struct holds a pointer: never copy it with `=`;
     * gameplay_copy is the one deep copy (the checkpoint), gameplay_release frees the pool. */
    gameplay_persistent_t *persistent;
    gameplay_pickup_save_t pickup_save[GP_MAX_PICKUP_SAVE];
    float player_pos[3], accumulator;
    float player_vel[3];   /* per tick, clamped: the lead of shots at the player */
    float player_aim[3];   /* J2a: the player's aiming vector (unit, level.c sets it from the view each update): the facing of the player's prop (actor_perception.c:3956) */
    /* held weapons piece b: the muzzle of the weapon a DRAWN armed actor held last (level.c capture_held; held_muzzle.h). Transient render data: never saved, a stale or
     * far one is ignored (held_muzzle_usable), so a body that is not drawn fires from the old point. */
    float actor_muzzle[GP_MAX_ACTORS][3];
    uint32_t actor_muzzle_tick[GP_MAX_ACTORS];
    uint8_t actor_muzzle_weapon[GP_MAX_ACTORS];
    /* ENEMY HIDE (level.c actor_veil_frame, 2026-10-27; Halo: DCE DEPARTURE): 1 while the renderer hides that actor slot's enemy past OBJECT DISTANCE (not
     * fighting the player): the player's rays pass through it (hitscan, projectiles, melee fan, aim assist: gameplay_ray_actors, aim.c). Set each frame by level.c. */
    uint8_t actor_veiled[GP_MAX_ACTORS];
    struct { uint8_t kind, age; } dive[GP_MAX_ACTORS];   /* F-PARITY-EVADE (gameplay.c "AI dive"), per actor slot (gameplay_actor_t keeps its size): kind 0 none, else 1 + GP_DIVE_* while the dive / evade clip runs; age = ticks played */
    uint32_t rng, tick, events, dropped_ticks, projectile_serial;
    uint32_t player_shot_tick;   /* F-GRUNT-GRENADE: the tick the player last fired (gameplay_fire_projectile / gameplay_hitscan_def with owner -1): a target "shooting" (prop->shooting) for the danger emotion */
    struct { uint8_t trying, wind, danger, hand_set; uint32_t check; float aim[3], hand[3]; } gren[GP_MAX_ACTORS];   /* per actor slot (gameplay_actor_t keeps its size): grenade_trying_to_throw (actions.c :3302), the wind-up ticks left of a throw (0 none), the tick + 1 of the last check (:3352), the planned throw velocity in wu a tick */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    uint8_t over_charging[GP_MAX_ACTORS];   /* MP, a guest human: bit 0 its over shield filling (damage.c:2043-2058), as player.over_charging; bit 1 it took the camouflage, level.c mp_bots_camo_tick starts the timer */
    float actor_camo_damage[GP_MAX_ACTORS];   /* MP (F15.camo): the `active camouflage damage` the hits dealt an actor since level.c last took it (units.c :7050), level.c mp_bots_camo_tick */
#endif
#if GP_ACTOR_CAMO
    float actor_camo[GP_MAX_ACTORS];        /* #140: unit.active_camouflage 0..1 of a campaign actor (a stealth Elite): 1 at spawn, units.c:5657-5706 tick, units.c:7088 hits; level.c draws it */
    uint8_t actor_camo_on[GP_MAX_ACTORS];   /* GP_CAMO_ACTIVE (_unit_active_camouflaged_bit, cleared at death: units.c:2815), GP_CAMO_SUPER (_unit_super_camouflaged_bit) */
#endif
    float knock_actor[GP_MAX_ACTORS][3];   /* damage.c :1040-1110: the velocity (wu a tick) a hit's `instantaneous acceleration` gives an actor; gameplay.c actor_knock walks it off, decaying by the run acceleration */
    uint32_t grenade_throw_tick[GP_GRENADE_ENCOUNTERS];   /* encounter->last_grenade_throw_time + 1 (actions.c :2066 test_grenade), indexed by the actor's encounter id, the last entry for none */
    uint8_t grenades_enabled_off;   /* ai_grenades false (ai.c:1905: enabled by default) */
    uint8_t dialogue_triggers_off;  /* ai_dialogue_triggers false or a cinematic running (ai.c:566, cinematics.c:192 / :247; on by default): src/aivox.c makes no idle chatter or communication line (fills the pad byte before persistent_count) */
    uint16_t persistent_count, pickup_save_count, persistent_cap;
    float pickup_pack_range;   /* FIREFIGHT (Halo: DCE DEPARTURE): health and shield packs stay resident this far from the player (0: the same range as every pickup), so the bots can see them (level.c) */
    uint8_t difficulty, friendly_fire, sense_cursor;
    uint64_t vehicle_no_damage;   /* object_cannot_take_damage of a vehicle: bit per vehicle slot (level.c vc_damage); in gameplay_t so a checkpoint keeps it */
    uint8_t player_no_damage;  /* object_cannot_take_damage (players): damage.c _object_cannot_take_damage_bit */
    uint8_t player_preferred;  /* ai_prefer_target (players) */
    uint8_t player_ignored;    /* ai_disregard (players): the actors' perception skips the player (ai_script.c:4044) */
    uint8_t friendly_damage;   /* the damage of a shot, a blast or a blow reaches allies too (the campaign: OpenCE has no game engine, friendly damage ALL); the AI's target choice is not changed */
    /* game_allegiance_globals.friendly_bitvector (game/game_allegiance.c): friend_mask[a] bit b = faction b is not an enemy of faction a.
     * gameplay_init sets what OpenCE's game_allegiance_initialize_for_new_map sets (every team friendly to itself only); the mission script's
     * ai_allegiance changes it (gameplay_set_allegiance). Part of the snapshot. */
    uint8_t friend_mask[GP_FACTIONS];
    /* game_allegiance_globals.allegiances (game/game_allegiance.c): the two records that can break, the player with the humans (0) and with the sentinels (1) -- ai_script.c:3297 gives only a
     * pair of the player and the human or sentinel team an incident threshold (5) and a decay time by difficulty; every other pair never breaks. Part of the snapshot and of the save. */
    gameplay_allegiance_t allegiance[GP_ALLEGIANCE_RECORDS];
    uint32_t enemy_seen[GP_ENCOUNTER_SEEN];   /* per encounter: the tick + 1 an actor of it last saw an enemy (encounter->enemy_visible_timer, 0 = never; the betrayal test of an incident) */
    /* the player's last hit's travel direction, world, not unit (0 0 0: none): the damage
       direction of the camera impulse. Last, so the fields before it keep their offsets. */
    float player_hurt_dir[3];
} gameplay_t;

/* A weapon: amount = reserve rounds, loaded = magazine (GP_LOADED_FULL), age_q = battery age * 255. */
typedef struct { unsigned kind, amount; uint32_t id; unsigned loaded, age_q; } gameplay_collected_t;
/* Indexed by weapon kind. Unowned ammo room=0; weapon room is non zero when the weapon may be picked up on contact (a free slot);
 * carried kinds drain a same-kind pickup for ammo instead (weapons.c:1092) and take at most ammo[k] rounds. */
typedef struct { unsigned ammo[GP_WEAPON_KINDS], weapon[GP_WEAPON_KINDS]; uint8_t carried[GP_WEAPON_KINDS]; } gameplay_inventory_room_t;

void gameplay_init(gameplay_t *g, unsigned difficulty, uint32_t seed);
void gameplay_set_player_aim(gameplay_t *g, const float aim[3]);   /* J2a: the player's aiming vector this update (any length; zero keeps the last) */
/* Team relations (game/game_allegiance.c game_team_is_enemy :192, game_allegiance_create :477 / game_allegiance_remove :555, the hs ops
 * ai_allegiance / ai_allegiance_remove). CONFIRMED: after game_allegiance_initialize_for_new_map only a team's own diagonal is friendly, so
 * covenant, flood, sentinel and human are enemies of each other until a script makes an allegiance. The port has no player team apart from
 * the humans (the player is GP_PLAYER, the marines and every unit placed on the player or human team GP_HUMAN); gameplay_init starts GP_PLAYER and GP_HUMAN as friends (a DC departure: OpenCE
 * starts them as enemies until the mission script's ai_allegiance player human).
 * gameplay_set_allegiance(a, b, 1): the two factions are not enemies (symmetric); 0: they are (game_allegiance_remove). Not modelled: the
 * allegiance incidents / suspicion (game_allegiance_incident), so a betrayal does not break it by itself (a50 traitor_bitch). A faction
 * past GP_FACTIONS or GP_NEUTRAL is refused (returns 0). The mission scripts' calls (c10: player+sentinel, human+sentinel, player+human,
 * player+flood then removed; c20: sentinel+player) are compiled by tools/assets/convert_campaign.py (CAMP_ALLEGIANCE) and applied by level.c script_allegiance (lane B, wave 2, docs/archive/campaign/CAMPAIGN_RUNTIME.md "Allegiance and faction tests").
 * gameplay_faction_of_team maps an OpenCE game team index (game.h _game_team_*: default 0, player 1, human 2, covenant 3, flood 4, sentinel
 * 5, unused6 6) to the port faction; any other team (default, unused7..9) is GP_NEUTRAL. */
int gameplay_set_allegiance(gameplay_t *g, unsigned faction_a, unsigned faction_b, int friendly);
/* ai_scripting_allegiance / _remove for the player and a human or sentinel team (ai_script.c:3297, game_allegiance.c:477 / :555): create arms the incident counter (threshold 5, decay time
 * 300 / 450 / 1200 / 2700 ticks by difficulty) and mends a break; remove drops the record. Any other pair: nothing. gameplay_allegiance_broken: the record exists and is broken
 * (ai_scripting_allegiance_broken: ally and enemy at once), which = 0 the humans, 1 the sentinels. */
void gameplay_allegiance_record(gameplay_t *g, unsigned faction_a, unsigned faction_b, int create);
/* A saved record (save_t.allegiance_rec, level.c save_apply): active / broken / incidents / ticks to the next forgotten, after gameplay_init and the pair word. which >= 2: nothing. */
void gameplay_allegiance_restore(gameplay_t *g, unsigned which, int active, int broken, int incidents, int decay_left);
int gameplay_allegiance_broken(const gameplay_t *g, unsigned which);
/* #358: the incident a kill of an ally is, before the pair is broken (ai_communication.c:5953-5966): a grenade (damage category 3), high explosive (4) or vehicle (9) kill that is
 * not a betrayal is unobserved; a grenade kill is never a betrayal. -> 0 (not counted), 1 (accident) or 3 (betrayal). `category` is the jpt damage category (wpn_damage_def_t). */
int gameplay_allegiance_increment(int betrayal, int observed, unsigned category);
int gameplay_faction_of_team(int team);
/* game_team_is_enemy for two port factions (0 when either is GP_NEUTRAL or they are the same faction). For level.c / aim.c, which still read
 * the faction numbers directly (level.c enemy tests, aim.c hostile_to_player): a sentinel is an enemy of the player now unless a script allied them. */
int gameplay_factions_hostile(const gameplay_t *g, unsigned faction_a, unsigned faction_b);

/* MULTIPLAYER (docs/archive/multiplayer/MP_PORT_PLAN.md S2; never set in the campaign, FIREFIGHT or OUTPOST). In a match every player has a faction of
 * its own: the player GP_PLAYER, bot i GP_MP_FACTION0 + i (past GP_FACTIONS, so no campaign table, save bit or allegiance row sees them). Two factions
 * are enemies when their teams differ (OpenCE game_team_is_enemy over player teams, game/game_allegiance.c:192: in free for all every player is his own
 * team, in a team game red 0 / blue 1). damage: every hit that reaches a victim (victim -1 the player, else an actor slot; attacker -1 the player, an
 * actor slot or GP_TARGET_NONE; amount after the attacker's scale and damage_scale), for the match's kill credit (units.c:6385 unit_record_damage).
 * The caller maps victim / attacker -1 to the human's player index and an actor slot to its bot's player index. Not credited (noted): damage to a
 * vehicle's riders through vehicle_cause_damage (the vehicle takes it; S9).
 * damage_scale: in a match the campaign's difficulty enemy-damage scale is NOT applied (OpenCE objects/damage.c:1520: with a game engine running the
 * damage takes game_engine_get_damage_multiplier instead, game/game_engine.c:7907 = 1 / PIN(variant health, 0.25, 4); Slayer has no player traits).
 * The struct is the caller's and must outlive the match; NULL ends it. gameplay_init clears it: the level calls gameplay_mp_set after every
 * gameplay_init of a match (level_multiplayer asserts it). Not part of the gameplay_t snapshot (a match has no checkpoint). */
#ifndef DCE_MULTIPLAYER
#define DCE_MULTIPLAYER 0   /* the one default: 1 only from the MP ELF's -D (disc 3); level.c and gameplay.c read it here (-Wundef clean) */
#endif
#define GP_MP_FACTION0 8
/* team[] covers GP_PLAYER and one faction a further match player: GP_MP_FACTION0..+6 for a match this console runs (8 players). A crossplay image seats a native roster of 16
 * (mp_engine.h MP_MAX_PLAYERS), so its last player's faction is GP_MP_FACTION0 + 14 = 22: 16 rows would be written past the end by a Team Slayer match's ninth player
 * (level.c mp_native_set_team). level.c asserts the table holds every slot's faction. */
#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
#define GP_MP_FACTION_SLOTS 40   /* GP_PLAYER and GP_MP_FACTION0..+31: a 32-player match */
#elif (defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC) || \
    (defined(MP_BENCH_BOTS) && MP_BENCH_BOTS)
#define GP_MP_FACTION_SLOTS 24
#else
#define GP_MP_FACTION_SLOTS 16   /* team[] covers factions 0..15: GP_PLAYER and GP_MP_FACTION0..+7 */
#endif
typedef struct {
    int8_t team[GP_MP_FACTION_SLOTS];   /* the OpenCE team of each faction in the match; -1 none */
    void (*damage)(void *user, int victim, int attacker, float amount);
    void *user;
    float damage_scale;   /* every hit's multiplier in the match (1 for the default variants) */
    float (*trait_scale)(void *user, int victim, int attacker);   /* game_engine_get_damage_multiplier's trait part (game_engine.c:7919-7928: attacker EXTRA DAMAGE x1.5, victim DAMAGE RESISTANT x0.5); NULL: 1 */
    uint8_t infinite_grenades;   /* the variant's infinite grenades: a throw uses no count */
} gameplay_mp_t;
const gameplay_mp_t *gameplay_mp_get(void);   /* the match hook, NULL outside a match (level_multiplayer's assert) */
void gameplay_mp_set(const gameplay_mp_t *mp);
/* #256: the unstick watch's state is runtime only (gameplay.c statics, not in gameplay_t: a checkpoint copy or a save carries none). gameplay_init and gameplay_mp_set clear it; a checkpoint
 * revert calls gameplay_unstick_reset. gameplay_unstick_count: the escapes since (the HITCHX2 rows). */
void gameplay_unstick_reset(void);
unsigned gameplay_unstick_count(void);
/* The actor record pool (gameplay_t.persistent): gameplay_init keeps the state's pool (emptied) or makes GP_DEFAULT_PERSISTENT records when it has none; gameplay_reserve
 * replaces it with an empty pool of `records` (<= GP_MAX_PERSISTENT; call it right after gameplay_init, it forgets every record): 0, or -1 when it cannot be allocated (the old pool
 * stays). gameplay_copy copies every field of src into dst, the records included, into dst's own pool (made or resized to src's): 0, or -1 (dst unchanged). gameplay_release frees
 * the pool (cap 0: no actor can be spawned until gameplay_init or gameplay_reserve). */
int gameplay_reserve(gameplay_t *g, unsigned records);
int gameplay_copy(gameplay_t *dst, const gameplay_t *src);
/* 1 when a and b are the same state: every byte of the struct but the pool pointer, and the same records (the host tests' checkpoint comparisons) */
int gameplay_same(const gameplay_t *a, const gameplay_t *b);
void gameplay_release(gameplay_t *g);
/* Preserve persistent actor/pickup history and player inventory across BSP loads.
 * In-flight projectiles disappear at a loading boundary. */
void gameplay_clear_actors(gameplay_t *g);
void gameplay_projectiles_delete_all(gameplay_t *g);   /* cinematic_start */
/* Free one resident slot without erasing its persistent state. */
void gameplay_suspend_actor(gameplay_t *g, int actor);
/* Source ai_erase deletes an actor, including its dormant state. */
void gameplay_forget_actor(gameplay_t *g, uint32_t id);
int gameplay_spawn(gameplay_t *g, uint32_t id, uint16_t encounter,
                   uint32_t model_tag, uint8_t kind, uint8_t faction,
                   const float pos[3], float yaw);
int gameplay_set_waypoints(gameplay_t *g, int actor, const float (*points)[3], unsigned count);
int gameplay_living_count(const gameplay_t *g, uint16_t encounter);
void gameplay_remove_encounter(gameplay_t *g, uint16_t encounter, int killed);
void gameplay_update(gameplay_t *g, float dt, const float player_feet[3], const gameplay_world_t *world);
/* F-FRAMETIME-CATCHUP (catchup_cap.h): the catch-up cap in force, 1..GP_MAX_STEPS (GP_MAX_STEPS at rest, half of it while a console is sustained-slow), and the optional per-tick timing hook. */
extern unsigned gameplay_step_cap;
extern void (*gameplay_tick_hook)(unsigned step, int end);
extern void (*gameplay_muzzle_refresh)(int slot);   /* #518: refresh a stale actor muzzle from the gameplay pose (level.c), NULL = none */
#if DCE_MULTIPLAYER
/* Client presentation time only: no shield/camo rules, AI, combat, projectile,
 * pickup or physics callbacks. Authoritative positions/vitality stay intact. */
void gameplay_update_guest(gameplay_t *g, float dt);
/* The guest's own walk: the feet gameplay_update takes on the host. The INPUT position claim and the reconcile history read this. */
void gameplay_guest_own_body(gameplay_t *g, float dt, const float feet[3]);
#endif
#if DCE_MULTIPLAYER && defined(DCE_OPENCE) && DCE_OPENCE
enum { GP_NATIVE_TICK_BEFORE, GP_NATIVE_TICK_AFTER };
enum { GP_NATIVE_TICK_SIMULATION, GP_NATIVE_TICK_PRESENTATION };
/* Optional synchronous weak observer, only in the explicit native MP build.
 * BEFORE sees pre_tick before the existing increment/work; AFTER sees post_tick
 * after that one loop iteration. post_tick == pre_tick + 1 modulo uint32_t.
 * No call for zero, invalid or discarded ticks. Borrow g only during the call;
 * never mutate/reenter gameplay here. The observer must ignore non-native mode.
 *
 * Pinned OpenCE: game/player_queues_new.c:685-735 captures actions with the
 * preincrement game_time_get(); game/game_time.c:506-518 advances time after
 * game_tick, then network_distributed_tick. port/linux/game/network_distributed.c:
 * 2759-2801 sends that captured input.tick separately from observed host_time.
 * These are DCE loop boundaries, NOT native host time or full game_tick parity:
 * level.c currently runs player movement/weapons outside this loop. The guest
 * loop is PRESENTATION only (no movement/weapon simulation). Do not turn its
 * clock into simulated native actions, or reconstruct tick history per frame.
 * Real native input capture and hit flushing require the owning level adapter. */
void gameplay_native_tick_boundary(const gameplay_t *g, unsigned phase, unsigned kind,
                                    uint32_t pre_tick, uint32_t post_tick);
#endif
unsigned gameplay_take_events(gameplay_t *g);
/* A damage without an attacker (a fall, a script): `damage` tag units against the UNSCALED cyborg maxima (damage.c:842-847, :1186-1191:
 * falling damage on the player ignores the friend vitality / shield rows), no enemy-damage row, no material. Everything else that hurts
 * the player goes through the one damage chain of gameplay.c (shots, bolts, blasts). */
void gameplay_damage_player(gameplay_t *g, float damage, const gameplay_world_t *world);
void gameplay_damage_player_scaled(gameplay_t *g, float damage, float shield_scale, float body_scale, const gameplay_world_t *world);
/* NULL-context damage: the kill (if any) is recorded as GP_HIT_SCRIPTED with no direction, part gut, and no ping is classified.
 * Same as gameplay_damage_actor_ex(g, actor, damage, NULL, world). */
void gameplay_damage_actor(gameplay_t *g, int actor, float damage, const gameplay_world_t *world);
/* Damage with its context. Accumulates current / recent body and shield damage (damage fractions of the actor's scaled maximum body
 * health, gameplay_actor_t.max_body; no attacker, no collision material: scripted and raw damage), then classifies like units.c unit_damage_aftermath: a kill records death_* on the actor before
 * GP_EVENT_ACTOR_DEAD; a hit that survives may ping (ping_* fields, GP_EVENT_ACTOR_PING). hit NULL: no ping, scripted kill. */
void gameplay_damage_actor_ex(gameplay_t *g, int actor, float damage, const gameplay_hit_t *hit, const gameplay_world_t *world);
/* Unit tag thresholds (unit_definitions.h:139-143, body damage fraction domain) and the hard ping minimum interrupt in ticks. Enables
 * pings for the actor (soft_ping 0 means any damage pings, as in OpenCE); an actor never given thresholds never pings. hard_death 0:
 * no hard kills. flags: GP_UNIT_*. Call after gameplay_spawn (spawn clears them). Returns 0 for a bad slot or value. */
int gameplay_set_actor_thresholds(gameplay_t *g, int actor, float soft, float hard, float hard_death, unsigned hard_interrupt_ticks, unsigned flags);
/* runtime_soft_ping_minimum_interrupt_ticks (a soft ping is dropped while the last one is at most this many ticks old); default 0. */
int gameplay_set_actor_soft_interrupt(gameplay_t *g, int actor, unsigned ticks);
/* The level finished playing the ping (the overlay ended, the hard ping clip ended): frees its interrupt gate and clears ping_kind. */
void gameplay_ping_finished(gameplay_t *g, int actor, unsigned kind);
/* Does the actor's animation graph have a clip for a ping of this kind (GP_PING_*), side (GP_SIDE_*) and part (GP_PART_*)? Only the hard ping asks. Process-wide like
 * gameplay_set_projectile_defs (a callback does not belong in the snapshot, and a new gameplay_world_t member would break every positional initialiser). OpenCE units.c:6833
 * (unit_ping_animation): the hard_ping state, the unit's new animation and the end of a running melee swing all happen only when animation_choose_random_permutation_internal
 * found a clip (`animation_index != NONE`); a hit whose table entry is empty (b30's hunter, back / chest) changes nothing, so the swing goes on. gameplay.c decides this when
 * it classifies the ping, in the tick of the damage, because the level's animator runs once a FRAME (up to GP_MAX_STEPS ticks later) and a decision taken there depends on
 * how the ticks were batched. A hard ping the query refuses is dropped whole: no ping record, no GP_EVENT_ACTOR_PING, no interrupt gate. Answer exactly what the
 * animator's ping start would find (level.c actor_ping_start: anim_damage_head >= 0 and a clip with frames). NULL (the default): every actor has a clip. */
typedef int (*gameplay_ping_clip_fn)(void *user, int actor, unsigned kind, unsigned side, unsigned part);
void gameplay_set_ping_clip_query(gameplay_ping_clip_fn query, void *user);
/* Seconds the dead actor keeps its slot (default GP_DEATH_DURATION_DEFAULT): the death clip's length. Replaces the old fixed second in
 * slot reuse (gameplay_spawn) and in gameplay_danger_near_player. */
int gameplay_set_death_duration(gameplay_t *g, int actor, float seconds);
/* The same checks the slot reuse and the danger test use, for level.c to share: dying: dead and death_age < death_duration (the old
 * `death_age < 1`); death_done: dead and death_age > death_duration (the old `death_age > 1`: the slot may go). */
int gameplay_actor_dying(const gameplay_actor_t *actor);
int gameplay_actor_death_done(const gameplay_actor_t *actor);
/* actor_set_dormant(actor, FALSE) (actors.c:2978-3043): a dormant actor wakes and its become_dormant_timer restarts; an awake one is unchanged
 * (the timer keeps what it counted, as in OpenCE). Callers: damage, the player's magic sight, a command list that moves it (actor_moving.c:2258). */
static inline void gameplay_actor_wake(gameplay_actor_t *a) { if (a->dormant) { a->dormant = 0; a->dormant_ticks = 0; } }
/* ENEMY SLEEP (2026-10-27; Halo: DCE DEPARTURE): an enemy of the player farther than `wu` from the player also wants to be dormant (tick_dormancy: the
 * same timer, the same exceptions: fighting the player, force active, damage wakes it). 0: off (OpenCE's PVS rule alone; FIREFIGHT, cutscenes). */
void gameplay_set_awake_range(float wu);
/* #441 AI MOVE HZ (dev images): steps a second = 30 / n; 1 = every tick (OpenCE, the default). Realtime; level.c actor_veil_frame sets it each frame. */
void gameplay_set_move_groups(unsigned n);
unsigned gameplay_move_groups(void);
/* F-AI-RATE-TIER (gameplay.c; a stub in a match): the enemy walk by distance band (NEAR 30 Hz, FAR 20 Hz, SUPER FAR 10 Hz, interpolated drawing), campaign only. level.c sets it each
 * time the options apply: on for the campaign Performance and Balanced (DEBUG AI MOVE HZ = TIERS, the default), off in a match, FIREFIGHT, a cutscene or with another AI MOVE HZ.
 * The pin is the aimed enemy's slot (#458), -1 none: it walks every tick. gameplay_actor_draw_pose: 1 and the blended position / yaw in pos / *yaw (frac: the accumulator in ticks). */
void gameplay_set_rate_tiers(int on);
void gameplay_set_rate_pin(int slot);
int gameplay_actor_draw_pose(const gameplay_t *g, int slot, float frac, float pos[3], float *yaw);
void gameplay_set_freeze_ai(int on);   /* DEBUG (dev images): every actor dormant while on */
extern int gameplay_pickup_trace;   /* DEBUG INFO >= 2: pickup contact / refusal lines (gameplay_collect_inventory) */
float gameplay_camo_view_alpha(unsigned camo_ticks, float minimum);   /* the first person gun's alpha under active camo: 1 with no camo, minimum right after the pickup */
void gameplay_debug_give(gameplay_t *g, int shield, int camo);   /* DEBUG TOOLS > GIVE OVER SHIELD / CAMO (dev images): the pickups' own state changes, without their gates */
/* A weaponless Flood form (combat form, infection form, carrier): it fights by melee alone, so it never holds at a firing position and closes in on its
 * target (gameplay.c move_actor, "AI melee"). src/ai.c chases with such a unit (and with any other charging unit, gameplay_actor_charges) instead of sending it to a firing position. */
int gameplay_actor_melee_only(const gameplay_actor_t *actor);
/* 1 when the unit's `crouch try not to move` halts it this tick (gameplay.c crouch_halts): it stands and shoots, so a route steering must not take it for stuck. */
int gameplay_actor_crouch_halts(const gameplay_t *g, const gameplay_actor_t *a);
/* Whether OpenCE keeps this actor in the charge action (goal close range) instead of the fight action while it is engaged, so it never goes to a firing
 * position (only action_fight / action_avoid / action_uncover select one, actor_firing_position.c:2477): ai/actions.c:2411-2423 desires_charge =
 * emotions.forced_to_charge, or a weaponless actor whose actr has charge_in_attacking_mode; actor_perception.c:3365-3379 forced_to_charge = berserk or actr
 * always_charge, and charge_in_attacking_mode while the platoon is not defending. By tag flag: infection form and carrier always_charge; both combat forms
 * charge_in_attacking_mode; everything else fights. `defending`: the unit's platoon is in the defending state (src/ai.c). */
int gameplay_actor_charges(const gameplay_actor_t *actor, int defending);
/* H2: whether the actor is berserk (emotions.berserk; the Hunter's, docs/archive/feature/ENEMY_BEHAVIOUR.md "H2"). A berserk unit charges (forced_to_charge): src/ai.c
 * closes in to the upper berserk firing range, out of reach (gameplay_actor_berserk_range); gameplay.c melees from the berserk melee range. */
int gameplay_actor_berserk(const gameplay_actor_t *actor);
/* actor_berserk(actor, berserk) for a script (ai_berserk): the emotion and unit flag 7 (_unit_ignore_hard_pings_bit) follow each other (actor_perception.c:2974-3009), forced_to_charge with it. */
void gameplay_actor_script_berserk(gameplay_actor_t *actor, int on);
float gameplay_actor_berserk_range(const gameplay_actor_t *actor);   /* the berserk firing range upper bound, wu; 0 none */
/* J2b (src/ai.c cover): the actor's weapons.bin v7 defense row when its actr is a modelled defensive kind (the Jackal's `hide behind shield`), else NULL;
 * whether it saw its target at its latest sense pass (OpenCE visibility, the J2a GP_SIGHT_FRESH rule; a hit refreshes it: currently damaging me);
 * the eye height over its feet when crouched (the port's eye rule, height x 0.7, at the crouching collision height: OpenCE's crouching head estimate). */
const wpn_defense_t *gameplay_actor_defense(const gameplay_actor_t *actor);
/* F-GRUNT-PANIC: the same row for every kind that panics (the Jackal's, the Grunt's `danger` and the Elite's `low shields` row), NULL else. src/ai.c reads it for the panic and
 * the cower; only gameplay_actor_defense (the Jackal) crouches behind a shield and seeks cover. */
const wpn_defense_t *gameplay_actor_panic_defense(const gameplay_actor_t *actor);
int gameplay_actor_sees_target(const gameplay_actor_t *actor);
float gameplay_actor_crouch_eye(const gameplay_actor_t *actor);
void gameplay_set_actor_muzzle(gameplay_t *g, int slot, const float pos[3], unsigned weapon);   /* the muzzle of the weapon the drawn actor holds now (held_muzzle.h) */
#ifndef PERCEPTION_ON
#define PERCEPTION_ON 0   /* F21-S3 hearing is compiled in only when 1 (Makefile var PERCEPTION_ON, 1 for the campaign ELF; mk/mp.mk passes 0 so a match carries none of it; gameplay.o and level.o get the same value) */
#endif
#if PERCEPTION_ON
void gameplay_note_shot(gameplay_t *g, int owner, unsigned volume);   /* F21-S3: owner (-1 the player, else an actor slot) fired a trigger of this firing noise (wpn_trigger_def_t.firing_noise, PERCEPTION_NOISE_*); an enemy within hearing may notice it when the perception flag is on */
#else
#define gameplay_note_shot(g, owner, volume) ((void)0)
#endif
/* J2c (src/ai.c panic): whether the unit's target faces it (J2a's `visible facing me` quantized facing, actor_perception.c:3956-3988), and whether a delayed
 * projectile hangs on the actor in `slot` (actors.c:1792-1804: a stuck grenade, or needles that will super-detonate). */
int gameplay_actor_threat_facing(const gameplay_t *g, const gameplay_actor_t *actor);
int gameplay_actor_attached_delayed(const gameplay_t *g, int slot);
int gameplay_projectile_is_skull(const gameplay_t *g, int slot);   /* #473: 1 when projectile slot `slot` is a live skull grenade (level.c draws its pool and its model) */
#define GP_GREN_LIVE 8   /* the grenades the AI sees at once (F-AI-GRENADE-DANGER) */
int gameplay_live_grenades(const gameplay_t *g, uint8_t live[GP_GREN_LIVE]);   /* the pool's live, unattached grenades (frag, plasma): their projectile slots, 0..GP_GREN_LIVE */
int gameplay_grenade_zone(const gameplay_t *g, const gameplay_actor_t *a, int slot, int proj, float out[9]);   /* the zone of projectile slot `proj` for the actor: origin, velocity (wu/tick), radius, hostility 0/1/2, ticks until it detonates (-1: its timer does not run); 0 when it is out of reach (radius + 10 wu) */
float gameplay_grenade_dive_chance(const gameplay_actor_t *a);   /* the actr's `dive from grenade chance` (weapons.bin v15 perception row; a v14 file, no row: 0) */
float gameplay_actor_dive_distance(const gameplay_actor_t *a);   /* the unit's `distance of dive anim` in wu (the evade distance, same row; 0: no escape probe, no dive) */
float gameplay_notice_projectile(const gameplay_actor_t *a);   /* the actor's notice_projectile_chance (1 with no actr row) */
/* J2c: the simulation's one random stream (gameplay_t.rng), for src/ai.c's panic rolls (OpenCE real_seed_random on the global seed) */
uint32_t gameplay_random(gameplay_t *g);
float gameplay_random_unit(gameplay_t *g);   /* [0, 1) */
/* The melee attack permutation of the swing (0 the chain head, 1 the next): see GP_EVENT_ACTOR_MELEE. 0 for an actor that is not swinging. */
unsigned gameplay_actor_melee_perm(const gameplay_actor_t *actor);

/* AI dive and evade (F-PARITY-EVADE; OpenCE ai/actions.c:3495 actor_action_try_to_dive, units/units.c:8558-8594 impulse -> weapon class slot, units.c:8719
 * unit_test_animation_impulse, biped_update_moving root motion bipeds.c:3633-3764). The kinds are the weapon class' slots in the order tools/assets/convert_anims.py
 * DIVE_SLOTS bakes them (impulses 8, 9, 10, 11 diving front / back / left / right, 6, 7 evade left / right).
 * gameplay_actor_dive starts one: the actor is busy (no step under its own control, no shot, no grenade, no melee) for the clip's ticks, each tick the clip's frame
 * info (dx forward, dy left in wu, dyaw in radians, the corpse_motion convention) turns and moves it through the world's move. GP_EVENT_ACTOR_DIVE: id = the actor, pos = its
 * feet, target = its facing (unit, xy) and target[2] = the kind; level.c plays the clip on it (the pose is gameplay_actor_dive_age). A hard ping ends it. The ops are the
 * level's: ticks = the clip's length in 30 Hz ticks for this actor's weapon class (0: it has no such clip, the actor cannot do it), motion = the frame info of frame
 * `frame` (0: none). NULL ops: nobody dives. */
enum { GP_DIVE_FRONT, GP_DIVE_BACK, GP_DIVE_LEFT, GP_DIVE_RIGHT, GP_DIVE_EVADE_LEFT, GP_DIVE_EVADE_RIGHT, GP_DIVE_KINDS };
typedef struct {
    unsigned (*ticks)(void *user, int actor, unsigned kind);
    int (*motion)(void *user, int actor, unsigned kind, unsigned frame, float out[3]);
    void *user;
} gameplay_dive_ops_t;
void gameplay_set_dive_ops(const gameplay_dive_ops_t *ops);
unsigned gameplay_actor_dive_ticks(const gameplay_t *g, const gameplay_actor_t *a, unsigned kind);   /* 0: this actor has no clip for that kind */
int gameplay_actor_dive(gameplay_t *g, gameplay_actor_t *a, unsigned kind, const gameplay_world_t *world);   /* 1: started */
int gameplay_actor_diving(const gameplay_t *g, const gameplay_actor_t *a);   /* GP_DIVE_* of the running dive, -1 none */
unsigned gameplay_actor_dive_age(const gameplay_t *g, const gameplay_actor_t *a);   /* ticks the running dive has played */
/* One infection form of a carrier burst (ai/actors.c:2877-2935 actors_spawn_from_unit), in the order OpenCE draws: the angle, then the throw factors. offset:
 * from the carrier's origin to where the form is placed (0.3 along the angle and 0.3 up); velocity: the throw to add to the form, wu per tick (biped_accelerate).
 * Draws three numbers from the gameplay stream. */
void gameplay_burst_form(gameplay_t *g, float offset[3], float velocity[3]);
/* GP_SIDE_* of a damage travel direction against an actor facing yaw (radians, forward = cos, sin): units.c:6629 signed angle of the
 * 2D direction to the forward, |a| < 0.785398 BACK, |a| > 2.159845 FRONT, a > 0 LEFT else RIGHT. A zero 2D direction is BACK (OpenCE
 * leaves the angle 0 when direction_valid is FALSE, so scripted kills and damage without a direction fall BACK). */
unsigned gameplay_damage_side(const float dir[3], float yaw);
/* units.c:6853 weapon_drop_delay_ticks: random in [n/4, n/2 + n/4) of the death clip's n frames, at least 1; 0 when instant (damage
 * instantaneous_acceleration >= 2, GP_HITF_INSTANT). Uses the gameplay RNG, so it is deterministic and checkpoint-safe. */
unsigned gameplay_weapon_drop_delay(gameplay_t *g, unsigned frame_count, int instant);
/* Normalized body health for the campaign ai_strength predicate; shields excluded. health / the scaled maximum body vitality. */
float gameplay_actor_body_vitality(const gameplay_actor_t *actor);
/* game.c:523 game_all_quiet and :533 game_safe_to_save build on these (ai.c:1977 ai_enemies_endanger_player, projectiles.c:453,
 * units.c:2331 any_unit_is_dangerous). */
int gameplay_enemies_endanger_player(const gameplay_t *g);   /* an enemy aware of the player, or within 4 wu */
int gameplay_danger_near_player(const gameplay_t *g);        /* a projectile in flight, or a unit still dying */
int gameplay_projectiles_near_player(const gameplay_t *g);   /* a projectile in flight (game_safe_to_speak) */
/* How far along the ray (unit dir) the nearest living actor's shot volume is (the hitscan's body test), limit when none. No side effect: FIREFIGHT's third person reticle trace (level.c ff_tp_aim). */
float gameplay_ray_actors(const gameplay_t *g, const float origin[3], const float dir[3], float limit);
/* The point the player's camera ray strikes (src/aim_line.h; OpenCE aim_assist.c:608-623 player_aim_projectile: collision_test_vector with the projectile flags,
 * ignoring the player's unit): the nearest of the world (structure + doors), water, the living actors' bodies and the vehicle hulls on start -> end, as one of the
 * player's own shots would find them (the player's body, his vehicle and the units seated in it are skipped); end when nothing is struck. */
void gameplay_player_aim_point(gameplay_t *g, const float start[3], const float end[3], const gameplay_world_t *world, float out[3]);
/* Unit or non-unit dir accepted. Returns nearest actor slot, -1 for miss/wall.
 * Allies block shots; damage follows g->friendly_fire (off by default). */
int gameplay_hitscan(gameplay_t *g, const float origin[3], const float dir[3],
                     float range, float damage, const gameplay_world_t *world);
/* The player's melee blow (units.c:9037 unit_cause_player_melee_damage): a 5 x 5 fan of rays from `origin` (the head), each aim * 0.8
 * plus (i * cross + j * perpendicular) * 0.1 for i, j in -2..2; the nearest actor any ray strikes (a ray the world stops short does
 * not) takes the weapon's melee damage (wpn_melee_t, scaled by `scale`: forward speed over run speed, 0..1, or 1.5 airborne), a hostile
 * one or any with friendly_fire. A door struck with no actor in the way is reported for devices_melee_open. material: the struck
 * material type (0xFFFF none) for the hit sound; hit: anything was struck (OpenCE hit_material_type != NONE). */
typedef struct {
    int actor;
    int device;
    int hit;
    unsigned material;
    int body;   /* 1: a body was struck (an actor, or the player) */
} gameplay_melee_t;
gameplay_melee_t gameplay_melee(gameplay_t *g, const float origin[3], const float aim[3], const wpn_melee_t *melee, float scale,
                                const gameplay_world_t *world);
#if DCE_MULTIPLAYER
/* Host-only human swing: same fan, excludes its owner, can strike the local
 * player. player_yaw is the host's current facing for rear-hit qualification.
 * actor == -1 can mean a struck local player; hit/material distinguish a miss. */
gameplay_melee_t gameplay_mp_human_melee(gameplay_t *g, int owner, const float origin[3], const float aim[3],
                                        const wpn_melee_t *melee, float scale, float player_yaw, const gameplay_world_t *world);
/* A match bot's sword blow: the same fan at full scale, its centre ray `reach` wu long (the
 * sword's), the bot the attacker. */
gameplay_melee_t gameplay_mp_bot_melee(gameplay_t *g, int owner, const float origin[3],
                                      const float aim[3], const wpn_melee_t *melee, float reach,
                                      float player_yaw, const gameplay_world_t *world);
#endif
/* The same shot with its hit kind (GP_HIT_BULLET, or GP_HIT_MELEE for the player's melee ray); the shooter is the player. */
int gameplay_hitscan_kind(gameplay_t *g, const float origin[3], const float dir[3],
                          float range, float damage, unsigned kind, const gameplay_world_t *world);
int gameplay_spawn_pickup(gameplay_t *g, uint32_t id, uint32_t model_tag,
                          unsigned kind, unsigned amount, const float pos[3]);
/* A weapon with its own magazine and battery age (a dropped weapon). reserve may be 0. */
int gameplay_spawn_weapon_pickup(gameplay_t *g, uint32_t id, uint32_t model_tag, unsigned weapon_kind,
                                 unsigned reserve, unsigned loaded, unsigned age_q, const float pos[3]);
/* The nearest resident weapon pickup within `reach` that the player can see (the swap candidate, players.c:4362 action search).
 * Returns its slot or -1; out is filled like a collection. Nothing is removed. */
int gameplay_nearest_weapon(const gameplay_t *g, const float pos[3], float reach, gameplay_collected_t *out, const gameplay_world_t *world);
/* #33 (Halo: DCE DEPARTURE, OpenCE has no skulls): the found-skull pickup is taken with the action button, like a weapon swap (players.c:4362 player_examine_nearby_item), never by walking into it
 * (gameplay_collect_inventory skips it). Nearest resident skull pickup within `reach` of the player's body centre and in sight, or -1. gameplay_take_skull takes it out of the pool (the save row is
 * spent) and returns the skull number (amount - 1), or -1 when the slot is not a skull. */
int gameplay_nearest_skull(const gameplay_t *g, const float pos[3], float reach, const gameplay_world_t *world);
int gameplay_take_skull(gameplay_t *g, int slot);
/* Remove a resident pickup after the player took it (swap). */
void gameplay_remove_pickup(gameplay_t *g, int slot);
/* FIREFIGHT (Halo: DCE DEPARTURE, a bot takes a health or shield pack): the actor takes as much of pickup `pickup` (kind HEALTH or SHIELD) as it is missing, the pack keeping the rest as the player's does
 * (gameplay_collect_inventory). The pack's amount is in the player's 0..100 units; the actor gets that share of its max body / shield. Returns the amount taken (0: nothing missing, not a pack). */
unsigned gameplay_actor_take_pickup(gameplay_t *g, int actor, int pickup);
/* Evict distant resident pickups; restore nearby persistent drops (model_tag=0).
 * Call at the residency refresh rate, not once per actor or once per tick. */
void gameplay_update_pickup_residency(gameplay_t *g, const float pos[3], float range);
#if DCE_MULTIPLAYER
/* Online host: one bounded pool around both authoritative human positions.
 * NULL/nonfinite peer falls back to the original single-center refresh. */
void gameplay_update_pickup_residency_pair(gameplay_t *g, const float pos[3], const float peer[3], float range);
void gameplay_update_pickup_residency_peers(gameplay_t *g, const float pos[3], const float (*peer)[3], unsigned peers, float range);
#endif
/* Collect at most one pickup. Ammo room supplied by current weapon inventory.
 * Health/shield/grenades applied here; caller applies returned ammo/weapon. */
int gameplay_collect(gameplay_t *g, const float pos[3], unsigned ammo_room,
                      gameplay_collected_t *out, const gameplay_world_t *world);
int gameplay_collect_inventory(gameplay_t *g, const float pos[3], const gameplay_inventory_room_t *room,
                                gameplay_collected_t *out, const gameplay_world_t *world);
#if DCE_MULTIPLAYER
/* Host remote human: same ammo/weapon/grenade transaction, at its actor's feet
 * with its tag-derived eye. Vitality/camo and FIREFIGHT supply are not taken. */
int gameplay_mp_human_collect_inventory(gameplay_t *g, int owner, const float eye[3], uint8_t *frags, uint8_t *plasmas,
                                const gameplay_inventory_room_t *room, gameplay_collected_t *out, const gameplay_world_t *world);
#endif
/* A wall health/shield kit (above the walk-over band). take 0: report the nearest in reach. take 1: apply it
 * (OpenCE player_handle_action / _button_action_reload). 0 if none. */
/* ---- projectiles (docs/archive/feature/WEAPONS_SPEC.md W4; items/projectiles.c) ----
 * The tables come from weapons.bin (weapon.h) and are not copied: set them when a map loads (the pointers must outlive the game). */
void gameplay_set_projectile_defs(const wpn_projectile_def_t *defs, unsigned def_count, const wpn_response_t *responses, unsigned response_count);
/* The projectile definitions of the matg grenade types (weapon_grenade(type)->projectile_def). */
void gameplay_set_grenade_defs(unsigned frag, unsigned plasma);
/* Spawns a projectile of definition `def` at origin along dir (unit or not) at its initial velocity. owner: -1 the player, an actor
 * slot, GP_TARGET_NONE nobody. target: the homing target (-1 the player, an actor slot, GP_TARGET_NONE). Returns the pool slot, -1
 * when the pool is full and nothing could be evicted, -2 for a bad definition or vector. */
int gameplay_fire_projectile(gameplay_t *g, unsigned def, const float origin[3], const float dir[3], int owner, int target);
/* The same with the world: the shooter's vehicle (the hull and its riders the projectile never strikes) is taken now, at creation (projectiles.c:543-544).
 * gameplay_fire_projectile takes it at the projectile's first step instead (the tick it was made, before it moves). */
int gameplay_fire_projectile_from(gameplay_t *g, unsigned def, const float origin[3], const float dir[3], int owner, int target, const gameplay_world_t *world);
/* Shoots a hitscan projectile (a bullet, a shotgun pellet): the damage falls with distance per the definition's damage range and the
 * ray passes through up to three bodies where the material response says overpenetrate. Returns the first actor hit or -1. */
typedef struct { float point[3], normal[3]; int hit_world; int bodies; unsigned material; } gameplay_shot_t;   /* material: the struck world surface's material type (F-DECAL-SIZES: its response's decal size), 255 a hull or none */
#if DCE_MULTIPLAYER
/* A synchronous, borrowed collision observation, NOT an encoded native hit.
 * Every pointer expires on callback return. IDs here are full DCE actor/tag
 * identities, never native salted IDs. -1 denotes the local player; a vehicle
 * target uses the vehicle-ops ID instead of an actor slot. actor_id is INVALID
 * for the player/vehicle, whose live identity is owned by the match adapter.
 * The adapter must resolve current native object/owner/damage IDs and life /
 * connection generations before copying a report into its bounded queue.
 * These ray capsules/hulls do not provide native collision-node/region/material
 * indices. They remain -1; surface_type and body_part are presentation metadata
 * and MUST NOT be substituted for those indices. The adapter must reject any
 * report it cannot represent truthfully. No packet, clock or damage is invented.
 */
enum { GP_NATIVE_HIT_BODY, GP_NATIVE_HIT_VEHICLE };
enum { GP_HIT_NOT_NATIVE, GP_HIT_NATIVE_REPORTED, GP_HIT_NATIVE_DROPPED };
typedef struct {
    const float *muzzle, *direction, *point, *normal;
    uint32_t owner_actor_id, target_actor_id, projectile_index, projectile_tag;
    int owner, target;
    float distance, scale;
    int16_t node, region, material;
    uint16_t surface_type;
    uint8_t target_kind, body_part, reserved[2];
} gameplay_native_hit_t;
/* Optional weak MP link seam: no callback storage or gameplay_t growth.
 * Called only inside an active MP match for an eligible hitscan body/hull hit,
 * before damage, knockback, kill credit or AI retaliation. Unbound = old path.
 * NOT_NATIVE must mean the match is actually outside native client authority,
 * never queue pressure, missing identity or a failed native report. Any other
 * result suppresses local harm; REPORTED and DROPPED distinguish queue outcome.
 * OpenCE network_damage.c:748-805 suppresses unauthorized client harm even when
 * its report queue is full. Sound/impact effects and ray continuation remain.
 * Do not change objects, poll networking or re-enter gameplay in this callback.
 * Native projectile impacts use collision point for damage origin/epicenter
 * (items/projectiles.c:1560-1575); muzzle is retained as shot evidence, not a
 * replacement damage origin. Native host time comes from the actual session.
 * Melee, moving projectiles, explosions and host aftermath need their own seams.
 */
int gameplay_native_hitscan_hit(const gameplay_t *g, const gameplay_native_hit_t *hit,
                                 const gameplay_world_t *world);
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
#if defined(DCE_OPENCE) && DCE_OPENCE
/* Borrowed pre-harm observation. def is the loaded damage record, not a tag
 * guess. All native outcomes suppress local health/score/impulse, including a
 * full report queue. source retains the originating unit position for melee;
 * point retains the real impact/blast position. Adapter resolves native
 * melee head/centre from the actual constructed unit before encoding. */
typedef struct {
    const wpn_damage_def_t *definition;
    const gameplay_hit_t *hit;
    const float *source, *point, *direction;
    int owner, target;
    float scale;
    uint8_t area, weapon, bypass;
} gameplay_native_damage_t;
int gameplay_native_damage(const gameplay_t *, const gameplay_native_damage_t *,
                            const gameplay_world_t *);
/* Real projectile creation/update identity; update(NULL) ends the borrowed
 * scope. Captured ownership must outlive a dead/replaced owner unit. */
void gameplay_native_projectile_created(const gameplay_t *, const gameplay_projectile_t *);
void gameplay_native_projectile_scope(const gameplay_t *, const gameplay_projectile_t *);
int gameplay_native_client(const gameplay_t *);
/* Actual object/projectile phase of ONE native tick, no clock/accumulator
 * advance, AI, local shield regeneration, spawn or score authority. The level
 * owner runs movement/control/weapon phases and completes only after success. */
int gameplay_update_native_tick(gameplay_t *, uint32_t pre_tick, const gameplay_world_t *);
enum { GP_NATIVE_REPLAY_EFFECT, GP_NATIVE_REPLAY_AFTERMATH, GP_NATIVE_REPLAY_KILL };
/* Trusted host replay entry. Caller has already verified content/full target
 * identity, native node bounds, session, receive ordering and event type.
 * AFTERMATH cannot change vitality or kill. KILL follows real damage/death
 * plumbing with a private authorization bit unavailable to local hit reports. */
typedef struct {
    const wpn_damage_def_t *definition;
    gameplay_hit_t hit;
    float origin[3], epicenter[3], scale, total, shield_damage, body_damage;
    uint32_t damage_flags, aftermath_flags;
    int owner, target;
    uint8_t kind;
} gameplay_native_replay_t;
int gameplay_native_replay(gameplay_t *, const gameplay_native_replay_t *, const gameplay_world_t *);
/* Trusted native unit_kill_no_statistics fallback only, after repeated host
 * dead observation and its actual local-tick wait. No damage/score callback. */
int gameplay_native_kill_fallback(gameplay_t *, int body, const gameplay_world_t *);
/* Actual object destruction: retire local handles without rebinding live
 * projectiles to the next unit that reuses this player/actor storage. */
void gameplay_native_forget_body(gameplay_t *, int body);
#endif
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
#endif
int gameplay_hitscan_def(gameplay_t *g, unsigned def, const float origin[3], const float dir[3], int owner,
                         const gameplay_world_t *world, gameplay_shot_t *shot);
/* ---- difficulty, vitality, damage chain and the AI fire model (weapons.bin v4; OpenCE objects/damage.c, ai/actor_combat.c) ----
 * The tables are weapon.c's (the loaded weapons.bin: wpn_difficulty, wpn_ai_fire_t, wpn_damage_def_t, wpn_body_t), read through its
 * bounds-checked accessors, so there is nothing to bind but a switch. Enabled by default; it takes effect once a v4 weapons.bin is
 * loaded (weapon_defs_loaded). enable 0: every difficulty row reads 1.0, no variant link, no collision material and no cyborg
 * table: the old kind numbers (the host tests without a bin). */
void gameplay_set_combat_tables(int enable);
/* The weapons.bin variant index of an actor variant tag (campaign_spawn_t.variant_tag), -1 when the bin has none. */
int gameplay_variant_index(uint32_t variant_tag);
/* Ties a spawned actor to its variant row: max_body / max_shield = the variant's resolved vitality x the enemy / friend vitality and shield
 * rows of its faction at g->difficulty, its collision body (materials, head, bands, shield stun and recharge) and its fire block. Call it
 * right after gameplay_spawn (a respawn after gameplay_suspend_actor too: spawn clears the link); a fresh actor starts at full body and shield,
 * one restored from its persistent record or whose health was already set keeps its absolute health, clamped to the new maximum. An actor
 * with a variant_tag set and no call is linked on the first gameplay_update. Returns 0 for a bad slot, 1 otherwise (an index with no row:
 * the actor keeps the old kind numbers). */
int gameplay_set_actor_variant(gameplay_t *g, int actor, int variant_index);
int gameplay_set_actor_variant_tag(gameplay_t *g, int actor, uint32_t variant_tag);
/* FIREFIGHT / OUTPOST (Halo: DCE DEPARTURE): fn(actor) != 0 makes that actor's resistance (maxima, shield stun and recharge, materials) the player's cyborg body; NULL for none. */
void gameplay_set_spartan_actors(int (*fn)(const gameplay_actor_t *a));
/* unit_set_maximum_vitality on the player (the a10 tutorial: body 100, shield 75): the absolute tag maxima, scaled by the friend rows when
 * damage lands. A shield maximum of 0 takes the shield away (shield_off). health / shield stay percentages and are NOT touched: the
 * caller refills them (level.c apply_player_event). Default without a call: the cyborg of weapons.bin (75 / 75), else 100 / 100; (-1, -1)
 * returns to that default (a new map: only the a10 Normal tutorial's script sets 100 / 75, the cyborg is 75 / 75 everywhere else). */
int gameplay_set_player_max(gameplay_t *g, float body, float shield);
/* #530 a Halo 2 arena (multiplayer ELF only, level.c mp_level_vitals): the shield recharge per tick (a fraction of the maximum) and the seconds it waits after a hit, for the
 * player and every actor of the match; a Halo CE map and the campaign never set it (recharge 0 = the weapons.bin body record's own). */
void gameplay_set_arena_vitals(float shield_recharge_per_tick, float shield_stun_seconds, float body_recharge_per_tick, float body_stun_seconds);
/* FIREFIGHT (Halo: DCE DEPARTURE): the player takes this share (0.05..1) of the damage an enemy deals; 1, the default, everywhere else (level_firefight puts it back). */
void gameplay_set_player_damage_scale(float scale);
/* The campaign's held skull (Halo: DCE DEPARTURE, her design 2026-11-14; level.c every tick): the share (0.05..1) of every damage the player takes, his melee reach in wu (0.8 .. 1.6,
 * OpenCE 0.8), and the shield rush (1: no stun wait, twice the recharge). (1, 0.8, 0) = OpenCE, the default. */
void gameplay_set_player_held_item(float damage_taken, float melee_reach, int shield_rush);
void gameplay_set_stun_limits(float minimum_seconds, float maximum_seconds);   /* matg player_information minimum / maximum stun time (the .dcm player block); 0 and 1.25 until set */
void gameplay_set_overshield_decay(int on);   /* 1 in FIREFIGHT / OUTPOST, 0 (default) in the campaign: OpenCE decays the over shield only under a game engine (damage.c :2056) */
/* The scaled maxima the player's damage divides by now (for the HUD, tests): friend rows applied. */
void gameplay_player_pools(const gameplay_t *g, float *body, float *shield);

/* Throws the selected grenade type (the player's grenade_type); returns 0 when there is none left or no pool slot. */
int gameplay_throw_grenade(gameplay_t *g, const float eye[3], const float dir[3]);
/* The same thrown early (OpenCE units.c:11950-11963): power 0..1 scales the throw speed and (1 - power) of a 0.6 to 1.4 wu/s drop along the aim is added; power >= 1 is gameplay_throw_grenade. */
int gameplay_throw_grenade_power(gameplay_t *g, const float eye[3], const float dir[3], float power);
/* #385: 1 while the wind-up of slot's throw runs (its grenade is in the hand, OpenCE unit_throw_grenade_move_to_hand); *type gets the grenade type. */
int gameplay_actor_grenade_in_hand(const gameplay_t *g, int slot, int *type);
/* The throw's clip sets the wind-up (OpenCE units.c:10367-10371: the grenade leaves when the throw
 * clip ends): ticks from now to the release. No throw running: nothing. */
void gameplay_set_actor_throw_ticks(gameplay_t *g, int slot, unsigned ticks);
/* The ticks left before a throw's release, 0 when none runs. */
unsigned gameplay_actor_throw_left(const gameplay_t *g, int slot);
/* #385 v2: the level sets the left hand point of a throwing actor each drawn frame; the release starts the flying grenade there (hand_set 0: the old 0.75 height point). */
void gameplay_set_actor_grenade_hand(gameplay_t *g, int slot, const float p[3]);
#if DCE_MULTIPLAYER
/* Host-owned human grenade, using the local player's origin/velocity model.
 * Counts and selection are host inventory; only a successful spawn consumes.
 * Does not change the local player's inventory or use bot ballistic aiming. */
int gameplay_mp_human_throw(gameplay_t *g, int owner, const float eye[3], const float dir[3], float power,
                            uint8_t *frags, uint8_t *plasmas, uint8_t *selected);
/* MP: a bot's grenade of `type` (0 frag, 1 plasma) thrown from `origin` toward `to` on the
 * low arc at the unit's grenade velocity; the owner is the bot's actor slot. 1 thrown. */
int gameplay_mp_bot_throw(gameplay_t *g, int slot, const float origin[3], const float to[3],
                          unsigned type);
/* MP: the live grenades (frag and plasma defs) for the bots' danger test: position, velocity (wu a tick), blast radius (its jpt cutoff), parent (GP_PF_ATTACHED: -1 the
 * player, an actor slot; GP_TARGET_NONE loose). Returns how many were written (at most max). */
typedef struct { float pos[3], vel[3], radius; int16_t attached; uint16_t id; } gameplay_danger_t;
int gameplay_mp_dangers(const gameplay_t *g, gameplay_danger_t *out, int max);
#endif
/* Cycles the selected grenade type to the next one the player has (ACT_SWITCH_GRENADE). */
int gameplay_switch_grenade(gameplay_t *g);

/* CE fidelity G / V1 (docs/archive/feature/WEAPON_AUDIT.md "Vehicle weapons"): seated gunners, registered like gameplay_set_vehicle_ops (user = world->user).
 * weapon_of: the vehicle weapon actor `slot` guns (OpenCE units.c unit_update_driver_and_gunner: the seat with the gunner flag; a driver seat that has
 * it too guns when no other unit holds a gunner seat), as its weapons.bin record kind (WPN_TYPES..) and the muzzle (world); 0 when the slot guns
 * nothing (a passenger, the vehicle has no weapon). fire: the gunner's decision of this 30 Hz tick: pull 1 = the trigger is pulled, aim = the world
 * point the burst aims at (NULL: no target, let go), error = the burst error in radians (< 0: the trigger's own). NULL ops (the default): a seated
 * unit never fires (before V1). */
/* 9c P2: a seated unit that guns nothing fires its OWN weapon (ai/actors.c:984 actor_get_weapon: the vehicle's weapon for the gunner only, else the unit's), when the seat's
 * animation lets the unit hold it (units.c:8192 unit_set_or_test_seat_and_weapon_label / :2390 unit_can_use_weapon: a weapon class of that seat has the weapon's type label;
 * otherwise unit_enter_seat :3105-3127 readies no usable weapon and the unit sits unarmed). passenger (NULL: never): 1 when actor `slot` may fire from its seat now, with
 * the muzzle (world: the weapon hand of the seat pose), the seat frame (unit forward / left / up, world) and the aiming screen: aim 1 when the seat's armed class has one
 * (units.c:10098 the idle state's aiming_still), bounds x0 x1 (yaw, right negative) y0 y1 (pitch) in radians, units.c:7579 unit_clip_to_aiming_bounds. */
typedef struct { float muzzle[3], forward[3], left[3], up[3], bounds[4]; uint8_t aim; } gameplay_seat_fire_t;
typedef struct {
    int (*weapon_of)(void *user, int slot, unsigned *kind, float muzzle[3]);
    void (*fire)(void *user, int slot, int pull, const float aim[3], float error);
    int (*passenger)(void *user, int slot, gameplay_seat_fire_t *out);
} gameplay_gunner_ops_t;
/* units.c:7579 unit_clip_to_aiming_bounds on the direction from `from` to the point `aim` (kept at its distance): the yaw / pitch relative to the seat frame
 * (math/real_math.c:2474 euler_angles2d_from_vector3d) clamped to the bounds. Returns 1 when it clipped. Exposed for the tests. */
int gameplay_seat_clip_aim(const gameplay_seat_fire_t *s, const float from[3], float aim[3]);
void gameplay_set_gunner_ops(const gameplay_gunner_ops_t *ops);
void gameplay_set_bombard(uint32_t firing_tag, float range);   /* ai.bin: the variant whose gunner shells a lost target (range 0: none) */

/* AIFIRE diagnostic (VERBOSE row, c40 "infinite fire" boot report): call gameplay_aifire_tick(gameplay.tick) once a tick (it
 * resets at a second boundary and remembers the previous second's worst shooter); gameplay_aifire_worst returns that slot's
 * index (-1 none) and its shot count over that second. */
void gameplay_aifire_tick(uint32_t tick);
void gameplay_aifire_reset(void);   /* a new map: the slot counts and the worst shooter start over (gameplay_init calls it) */
int gameplay_aifire_worst(uint16_t *shots);

#endif
