#include "campaign.h"
#include "perf_counters.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

/* Header followed by nine tightly packed tables and the group table (reserved[0] rows); all disk scalars little endian. */
typedef struct { char magic[4]; uint32_t version, bytes, hash, count[9], flags, reserved[2]; } disk_header_t;
typedef char check_header_size[sizeof(disk_header_t) == 64 ? 1 : -1];
typedef char check_volume_size[sizeof(campaign_volume_t) == 92 ? 1 : -1];
typedef char check_spawn_size[sizeof(campaign_spawn_t) == 60 ? 1 : -1];   /* version 2: + flags; 7: the waypoints in a table (156 -> 60 bytes) */
typedef char check_door_size[sizeof(campaign_door_t) == 128 ? 1 : -1];   /* version 4 */
typedef char check_group_size[sizeof(campaign_group_t) == 40 ? 1 : -1];
typedef char check_track_size[sizeof(campaign_track_t) == 44 ? 1 : -1];
typedef char check_snapshot_size[sizeof(campaign_snapshot_t) == 23100 ? 1 : -1];   /* + the begin_random run masks (#359, 64 x 2 B after the activating object, 4 B alignment): 23100; + the activating object (F103a, 4 B with alignment): 22972; 1280 spawns (the per-difficulty squads): 22968; + the HUD timer: 22248; 1216 spawns (disc 2): 22232; 768 spawns: 17192 (the save of a disc 1 map still writes 768 rows, savegame.c); version 6: 192 tracks (16804 with 160), version 5: 160 tracks, 64 conversations, dormant bits, 768 spawns (CAMPAIGN_MAX_SPAWNS was 512: 13924; host and SH4 agree: 4 byte members only) */

static int finite_float(float value) {
    union { float f; uint32_t u; } bits;
    bits.f = value;
    return (bits.u & 0x7f800000u) != 0x7f800000u;
}

static uint32_t hash_bytes(const unsigned char *data, size_t size) {
    uint32_t hash = 2166136261u;
    while (size--) hash = (hash ^ *data++) * 16777619u;
    return hash;
}

static uint32_t mix32(uint32_t h, uint32_t v) { for (int k = 0; k < 4; ++k, v >>= 8) h = (h ^ (v & 255u)) * 16777619u; return h; }   /* #391 R2: FNV-1a over a word */
static uint32_t mixf(uint32_t h, float f) { uint32_t u; memcpy(&u, &f, 4); return mix32(h, u); }
static uint32_t mix_bytes(uint32_t h, const void *p, size_t n) { const unsigned char *b = p; while (n--) h = (h ^ *b++) * 16777619u; return h; }

static int failure(campaign_t *c, const char *message) {
    snprintf(c->error, sizeof(c->error), "%s", message);
    c->state.status = CAMP_FAILED;
    return -1;
}

void campaign_free(campaign_t *c) {
    if (!c) return;
    free(c->storage);
    memset(c, 0, sizeof(*c));
}

/* Open interval matches Halo's scenario_trigger_volume_test_point. */
int campaign_contains(const campaign_volume_t *v, const float p[3]) {
    shz_vec3_t d = shz_vec3_sub(shz_vec3_init(p[0], p[1], p[2]),
                                shz_vec3_init(v->origin[0], v->origin[1], v->origin[2]));
    unsigned i;
    for (i=0; i<3; ++i) {
        const float *axis = v->basis + i*3;
        float projection = shz_vec3_dot(shz_vec3_init(axis[0], axis[1], axis[2]), d);
        if (!finite_float(projection) || projection <= 0.0f || projection >= v->extent[i]) return 0;
    }
    return 1;
}

int campaign_spawn_matches(const campaign_spawn_t *spawn, uint32_t datum) {
    unsigned scope = datum >> 30, child = (datum >> 16) & 255;
    if (scope == 3) return (datum & 0x3fff0000u) == 0 && ((spawn->flags & CAMPAIGN_SPAWN_NAMED_MASK) >> CAMPAIGN_SPAWN_NAMED_SHIFT) == (datum & 65535u) + 1u;   /* CAMP_AI_NAMED | object name: the one named spawn */
    if (spawn->encounter != (datum & 65535u)) return 0;
    if (scope == 0) return 1;
    if (scope == 1) return spawn->platoon == child;
    if (scope == 2) return spawn->squad == child;
    return 0;
}

static int bit_get(const uint32_t *bits, uint32_t id) { return !!(bits[id >> 5] & (1u << (id & 31))); }
static void bit_set(uint32_t *bits, uint32_t id, int value) {
    if (value) bits[id >> 5] |= 1u << (id & 31);
    else bits[id >> 5] &= ~(1u << (id & 31));
}

/* ---- runtime spawn rows (campaign.h) ---- */
uint32_t campaign_package_spawns(const campaign_t *c) { return c->spawn_count - c->dynamic_count; }

static uint32_t original_of(const campaign_t *c, uint32_t i) {   /* generations placed: a runtime row keeps its parent above the low bits */
    uint32_t v=c->state.spawn_original_count[i];
    return i>=campaign_package_spawns(c) ? (v&((1u<<CAMPAIGN_DYN_PARENT_SHIFT)-1u)&~CAMPAIGN_DYN_CLONE) : v;
}

const campaign_spawn_t *campaign_dynamic_template(const campaign_t *c, const campaign_spawn_t *parent) {
    const campaign_spawn_t *any=NULL;
    for (uint32_t i=0;i<campaign_package_spawns(c);++i) {
        const campaign_spawn_t *s=c->spawns+i;
        if (s->kind!=CAMPAIGN_KIND_INFECTION) continue;
        if (s->encounter==parent->encounter) return s;
        if (!any) any=s;
    }
    return any;
}

static void dynamic_blank(campaign_spawn_t *r, uint32_t id) {
    memset(r,0,sizeof(*r));
    r->id=id; r->encounter=r->squad=r->platoon=r->bsp=CAMPAIGN_NONE; r->kind=CAMPAIGN_KIND_INFECTION;
}

static int dynamic_fill(const campaign_t *c, campaign_spawn_t *r, uint32_t id, uint32_t parent, int clone) {
    if (parent>=campaign_package_spawns(c)) return 0;
    const campaign_spawn_t *p=c->spawns+parent, *t=clone ? p : campaign_dynamic_template(c,p);
    if (!t || p->encounter>=CAMPAIGN_MAX_ENCOUNTERS || p->squad==CAMPAIGN_NONE) return 0;
    memset(r,0,sizeof(*r));
    r->id=id; r->encounter=p->encounter; r->squad=p->squad; r->platoon=p->platoon; r->bsp=p->bsp;
    r->model_tag=t->model_tag; r->variant_tag=t->variant_tag; r->kind=t->kind; r->faction=t->faction;
    memcpy(r->pos,p->pos,sizeof(r->pos)); r->yaw=p->yaw;
    r->flags=t->flags&CAMPAIGN_SPAWN_LOD_MASK;
    return 1;
}

void campaign_dynamic_rebuild(campaign_t *c, campaign_snapshot_t *state) {
    for (uint32_t d=campaign_package_spawns(c);d<c->spawn_count;++d) {
        uint32_t parent=(uint32_t)(state->spawn_original_count[d]>>CAMPAIGN_DYN_PARENT_SHIFT);
        if (parent && dynamic_fill(c,c->spawns+d,d,parent-1u,(state->spawn_original_count[d]&CAMPAIGN_DYN_CLONE)!=0)) continue;
        dynamic_blank(c->spawns+d,d);
        state->spawn_original_count[d]=0;
        bit_set(state->spawn_active,d,0); bit_set(state->spawn_dead,d,0);
        state->spawn_body_vitality[d]=0.0f; state->spawn_flags[d]=0; state->spawn_health[d]=0.0f;
    }
}

uint32_t campaign_dynamic_enable(campaign_t *c) {
    if (!c->storage || c->dynamic_count || !c->spawn_count || c->spawn_count>=CAMPAIGN_MAX_SPAWNS) return 0;
    int carrier=0, form=0, spawn_actor=0;
    for (uint32_t i=0;i<c->spawn_count;++i) { carrier|=c->spawns[i].kind==CAMPAIGN_KIND_CARRIER; form|=c->spawns[i].kind==CAMPAIGN_KIND_INFECTION; }
    for (uint32_t i=0;i<c->instruction_count && !spawn_actor;++i)
        spawn_actor=c->instructions[i].op==CAMP_OP_EVENT && c->instructions[i].a==CAMP_AI && c->instructions[i].value==(float)CAMP_AI_OP_SPAWN_ACTOR;
    if ((!carrier || !form) && !spawn_actor) return 0;
    uint32_t n=CAMPAIGN_DYNAMIC_SPAWNS;
    if (n>CAMPAIGN_MAX_SPAWNS-c->spawn_count) n=CAMPAIGN_MAX_SPAWNS-c->spawn_count;
    char *old=(char *)c->storage;
    char *end=c->waypoints ? (char *)(c->waypoints+c->waypoint_point_count) : (char *)(c->groups+c->group_count);   /* the waypoint table is the package's last table */
    size_t total=(size_t)(end-old), head=(size_t)((char *)(c->spawns+c->spawn_count)-old), gap=n*sizeof(campaign_spawn_t);
    char *fresh=malloc(total+gap);
    if (!fresh) return 0;
    memcpy(fresh,old,head); memset(fresh+head,0,gap); memcpy(fresh+head+gap,old+head,total-head);
#define MOVE(field,type) do { if (c->field) c->field=(type *)(fresh+((char *)c->field-old)+((size_t)((char *)c->field-old)>=head ? gap : 0)); } while (0)
    MOVE(volumes,campaign_volume_t); MOVE(switches,campaign_switch_t); MOVE(points,campaign_point_t); MOVE(spawns,campaign_spawn_t);
    MOVE(doors,campaign_door_t); MOVE(tracks,campaign_track_t); MOVE(instructions,campaign_instruction_t); MOVE(predicates,campaign_predicate_t);
    MOVE(initial_globals,float); MOVE(groups,campaign_group_t);
    if (c->waypoints) c->waypoints=(const float (*)[3])(fresh+((const char *)c->waypoints-old)+gap);   /* after the spawns: moved by the gap */
#undef MOVE
    free(old);
    c->storage=fresh; c->spawn_count+=n; c->dynamic_count=n;
    campaign_dynamic_rebuild(c,&c->state);
    return n;
}

static int dynamic_spawn(campaign_t *c, uint32_t parent, const float feet[3], float yaw, int clone) {
    uint32_t base=campaign_package_spawns(c), d, found=CAMPAIGN_NONE;
    if (!c->dynamic_count || parent>=base || !finite_float(yaw) || !finite_float(feet[0]) || !finite_float(feet[1]) || !finite_float(feet[2])) return -1;
    for (d=base;d<c->spawn_count;++d) if (!(c->state.spawn_original_count[d]>>CAMPAIGN_DYN_PARENT_SHIFT)) { found=d; break; }   /* unused first */
    for (d=base;d<c->spawn_count && found==CAMPAIGN_NONE;++d) if (!campaign_spawn_alive(c,d)) found=d;                      /* then a dead or erased unit's row */
    if (found==CAMPAIGN_NONE || !dynamic_fill(c,c->spawns+found,found,parent,clone)) return -1;
    memcpy(c->spawns[found].pos,feet,sizeof(c->spawns[found].pos)); c->spawns[found].yaw=yaw;
    c->state.spawn_original_count[found]=(uint16_t)(((parent+1u)<<CAMPAIGN_DYN_PARENT_SHIFT)|(clone ? CAMPAIGN_DYN_CLONE : 0u)|1u);   /* encounter_attach_unit: original_count++ (encounters.c:2138) */
    bit_set(c->state.spawn_active,found,1); bit_set(c->state.spawn_dead,found,0);
    c->state.spawn_body_vitality[found]=1.0f; c->state.spawn_flags[found]=0; c->state.spawn_health[found]=0.0f; c->landing[found]=0;
    return (int)found;
}

int campaign_dynamic_spawn(campaign_t *c, uint32_t parent, const float feet[3], float yaw) { return dynamic_spawn(c,parent,feet,yaw,0); }

int campaign_dynamic_spawn_actor(campaign_t *c, uint32_t ref) {
    const uint32_t kind=ref>>30, encounter=ref&0xffffu, child=(ref>>16)&0xffu, base=campaign_package_spawns(c);
    uint32_t squad=CAMPAIGN_NONE, count=0, i;
    if (!c->dynamic_count || (kind!=1 && kind!=2)) return -1;   /* ai_script.c:3027: an encounter reference has no squad (squad_index NONE): nothing is placed */
    if (kind==2) squad=child;
    else for (i=0;i<base;++i)   /* :3030-3052: the first squad (in index order) of the platoon */
        if (c->spawns[i].encounter==encounter && c->spawns[i].platoon==child && c->spawns[i].squad<squad) squad=c->spawns[i].squad;
    for (i=0;i<base;++i) count+=c->spawns[i].encounter==encounter && c->spawns[i].squad==squad;
    if (!count) return -1;
    c->state.random_seed=c->state.random_seed*1664525u+1013904223u;   /* encounters.c:1520: a starting location drawn at random */
    uint32_t pick=(c->state.random_seed>>16)%count;
    for (i=0;i<base;++i) if (c->spawns[i].encounter==encounter && c->spawns[i].squad==squad && pick--==0) break;
    return dynamic_spawn(c,i,c->spawns[i].pos,c->spawns[i].yaw,1);
}

uint32_t campaign_dynamic_parent(const campaign_t *c, uint32_t row) {
    if (row<campaign_package_spawns(c) || row>=c->spawn_count) return CAMPAIGN_NONE;
    uint32_t parent=(uint32_t)(c->state.spawn_original_count[row]>>CAMPAIGN_DYN_PARENT_SHIFT);
    return parent ? parent-1u : CAMPAIGN_NONE;
}

void campaign_dynamic_release(campaign_t *c, uint32_t id) {
    if (id<campaign_package_spawns(c) || id>=c->spawn_count) return;
    c->state.spawn_original_count[id]=0;
    campaign_dynamic_rebuild(c,&c->state);
}

void campaign_set_dead(campaign_t *c, uint32_t id) {
    if (id < c->spawn_count) {
        bit_set(c->state.spawn_dead, id, 1);
        c->state.spawn_body_vitality[id] = 0.0f;
    }
}

void campaign_erase_spawn(campaign_t *c, uint32_t id) {
    if (id < c->spawn_count) {
        bit_set(c->state.spawn_active, id, 0);
        c->state.spawn_body_vitality[id] = 0.0f;
    }
}

int campaign_named_spawn(const campaign_t *c, uint32_t name) {
    for (uint32_t i = 0; i < c->spawn_count; ++i) if (((c->spawns[i].flags & CAMPAIGN_SPAWN_NAMED_MASK) >> CAMPAIGN_SPAWN_NAMED_SHIFT) == name + 1u) return (int)i;
    return -1;
}

int campaign_spawn_placed(const campaign_t *c, uint32_t spawn_id) {
    return spawn_id < c->spawn_count && bit_get(c->state.spawn_active, spawn_id);
}

void campaign_set_body_vitality(campaign_t *c, uint32_t id, float fraction) {
    if (id >= c->spawn_count || !finite_float(fraction) || fraction < 0.0f || fraction > 1.0f ||
        !bit_get(c->state.spawn_active, id) || bit_get(c->state.spawn_dead, id)) return;
    c->state.spawn_body_vitality[id] = fraction;
}

void campaign_spawn_start_pos(const campaign_t *c, uint32_t id, float out[3]) {
    /* eight directions, two rings: 0.9 and 1.8 world units (1 wu = 3.048 m) around the flag; the id fixes the spot, so a revisit puts a unit in the same place */
    static const float ring[8][2]={{1,0},{0.7071f,0.7071f},{0,1},{-0.7071f,0.7071f},{-1,0},{-0.7071f,-0.7071f},{0,-1},{0.7071f,-0.7071f}};
    if (id>=c->spawn_count) { out[0]=out[1]=out[2]=0; return; }
    if (id<CAMPAIGN_MAX_SPAWNS && c->landing[id] && (uint32_t)c->landing[id]-1<c->point_count) {
        const float *p=c->points[c->landing[id]-1].pos;
        float radius=0.9f*(float)(1+((id>>3)&1u));
        out[0]=shz_fmaf(ring[id&7u][0],radius,p[0]); out[1]=shz_fmaf(ring[id&7u][1],radius,p[1]); out[2]=p[2];
        return;
    }
    memcpy(out,c->spawns[id].pos,3*sizeof(float));
}

int campaign_spawn_alive(const campaign_t *c, uint32_t id) {
    return id < c->spawn_count && bit_get(c->state.spawn_active, id) && !bit_get(c->state.spawn_dead, id);
}

int campaign_nth_living_spawn(const campaign_t *c, uint32_t datum, uint32_t n) {
    uint32_t i, seen=0;
    for (i=0; i<c->spawn_count; ++i) {
        if (!campaign_spawn_matches(c->spawns+i, datum) || !bit_get(c->state.spawn_active,i) || bit_get(c->state.spawn_dead,i)) continue;
        if (seen++==n) return (int)i;
    }
    return -1;
}

static float living_count(const campaign_t *c, uint32_t datum) {
    uint32_t i, alive=0;
    for (i=0; i<c->spawn_count; ++i) {
        if (!campaign_spawn_matches(c->spawns+i, datum) || !bit_get(c->state.spawn_active,i)) continue;
        if (!bit_get(c->state.spawn_dead,i)) ++alive;
    }
    return (float)alive;
}

/* ai_scripting_nonswarm_count (ai_script.c:2014 -> :4656 FLOOR(current_count - current_swarm_count, 0)): encounters.c:960-989 adds every living unit to current_count and a swarm
 * actor's units to current_swarm_count as well, so the difference is the living units that are not infection forms. */
static float nonswarm_count(const campaign_t *c, uint32_t datum) {
    uint32_t i, alive=0;
    for (i=0; i<c->spawn_count; ++i) {
        if (c->spawns[i].kind==CAMPAIGN_KIND_INFECTION || !campaign_spawn_matches(c->spawns+i, datum) || !bit_get(c->state.spawn_active,i)) continue;
        if (!bit_get(c->state.spawn_dead,i)) ++alive;
    }
    return (float)alive;
}

/* OpenCE encounters.c accumulates each living actor's body vitality, divides by
 * original_count, then subtracts 0.001 to avoid an exact 1.0 result. Scripted
 * erase goes through actor_died and keeps original_count, same as death. */
/* ai_scripting_living_fraction (ai_script.c:2026): the living count over encounter->original_count, the units ever placed (a scripted erase or a
 * death keeps it, as body_strength notes); 0 when none was placed. */
static float living_fraction(const campaign_t *c, uint32_t datum) {
    uint32_t i, original=0;
    for (i=0; i<c->spawn_count; ++i)
        if (campaign_spawn_matches(c->spawns+i, datum)) original+=original_of(c,i);
    return original ? living_count(c,datum)/(float)original : 0.0f;
}

static float body_strength(const campaign_t *c, uint32_t datum) {
    uint32_t i, original=0;
    float vitality=0.0f;
    for (i=0; i<c->spawn_count; ++i) {
        if (!campaign_spawn_matches(c->spawns+i, datum)) continue;
        original+=original_of(c,i);
        if (bit_get(c->state.spawn_active,i) && !bit_get(c->state.spawn_dead,i))
            vitality+=c->state.spawn_body_vitality[i];
    }
    if (!original) return 0.0f;
    vitality=vitality/(float)original-0.001f;
    return shz_fmaxf(vitality, 0.0f);
}

/* unit_get_health of a named object (hs.c:7339 -> units/unit_scripting_commands.c:171 unit_scripting_get_health): -1 when the object does not exist, 0 once it is dead, else its body
 * vitality. A named biped is its spawn row (placed by object_create, so before that it does not exist; the row's vitality follows the damage, campaign_set_body_vitality); any other
 * name is a vehicle, answered by the level (CAMP_VQ_HEALTH, thousandths; no callback, no vehicle: -1). */
static float object_health(const campaign_t *c, uint32_t name) {
    int row=campaign_named_spawn(c,name);
    if (row>=0) {
        if (!bit_get(c->state.spawn_active,(uint32_t)row)) return -1.0f;
        return bit_get(c->state.spawn_dead,(uint32_t)row) ? 0.0f : c->state.spawn_body_vitality[row];
    }
    if (!c->vehicle_query) return -1.0f;
    {
        int milli=c->vehicle_query(c->vehicle_user,CAMP_VQ_HEALTH,name,0,NULL);
        return milli<0 ? -1.0f : (float)milli*0.001f;
    }
}

/* volume_test_objects (hs_library_external.c:210) over the living units of an ai reference: any of them inside the volume, or every
 * one (_all). An empty list is FALSE for any and TRUE for all. `index` >= 0 selects the nth living unit (list_get). */
static uint32_t av_inside, av_total, av_row_tick;   /* the last actors_in_volume count, for ACTORSVOL */
static float actors_in_volume(const campaign_t *c, uint32_t datum, uint32_t code) {
    uint32_t i, volume=(code>>1)&255u, all=code&1u, index=(code>>9)-1u, seen=0, inside=0, total=0;
    int whole=(code>>9)==0;
    for (i=0; i<c->spawn_count; ++i) {
        const float *pos=c->spawn_pos ? c->spawn_pos[i] : c->spawns[i].pos;
        int in;
        if (!campaign_spawn_matches(c->spawns+i, datum) || !bit_get(c->state.spawn_active,i) || bit_get(c->state.spawn_dead,i)) continue;
        if (!whole && seen++ != index) continue;
        in=campaign_contains(c->volumes+volume, pos);
        ++total; inside+=in!=0;
    }
    av_inside=inside; av_total=total;
    return all ? (float)(inside==total) : (float)(inside>0);
}
/* ACTORSVOL (her a10 blast door report 2026-11-05: containment_1_door_1 closes when an Elite of the script's squad stands in containment_1_slam): each ai_actors volume test
 * when it first runs and every time its answer flips, 24 rows a level, VERBOSE tier ("ACTORSVOL"). Cleared by campaign_start. */
static void actors_volume_row(const campaign_t *c, const campaign_predicate_t *p, float result) {
    static const campaign_predicate_t *last;
    static unsigned rows, last_true;
    if (c->game_ticks == 0 || c->game_ticks < av_row_tick) { rows = 0; last = NULL; }   /* a new level: the tick starts over */
    av_row_tick = c->game_ticks;
    if (rows >= 24u || (p == last && (result != 0.0f) == (last_true != 0u))) return;   /* a row when the predicate or its answer changes */
    last = p; last_true = result != 0.0f; rows++;
    printf("ACTORSVOL: tick %u predicate %u list 0x%x volume %u %s: %u of %u inside\n", (unsigned)c->game_ticks, (unsigned)(p - c->predicates), (unsigned)p->arg, (unsigned)(((uint32_t)p->value >> 1) & 255u),
           result != 0.0f ? "TRUE" : "false", (unsigned)av_inside, (unsigned)av_total);
}

/* hs_unit_can_see_object / _flag -> unit_can_see_point (units.c:2936): the direction from the head to the point against the looking
 * vector, inside the cone of `degrees`; no line of sight test, no range. An unresolvable target (a machine that is not in the package,
 * a unit that is dead or not placed) is not seen, except that a missing machine counts as seen so a wait on it cannot hang. */
static float can_see(const campaign_t *c, uint32_t target, uint32_t code) {
    float point[3];
    uint32_t i, n=(code>>10);
    float degrees=(float)(code&1023u);
    int found=0;
    if (target>=CAMP_SEE_DOOR) {
        if ((target&0xff000000u)==CAMP_SEE_FLAG) {
            memcpy(point,c->points[target&0xffffu].pos,sizeof(point));
            found=1;
        } else {
            for (i=0;i<c->door_count;++i) if (c->doors[i].object_name==(target&0xffffu)) {
                memcpy(point,c->doors[i].pos,sizeof(point));
                point[2]+=c->doors[i].height*0.5f;
                found=1;
                break;
            }
            if (!found) return 1.0f;
        }
    } else {
        int nth=campaign_nth_living_spawn(c,target,n?n-1u:0u);
        if (nth<0) return 0.0f;
        i=(uint32_t)nth;
        memcpy(point,c->spawn_pos ? c->spawn_pos[i] : c->spawns[i].pos,sizeof(point));
        point[2]+=0.5f;   /* the head of a standing biped: campaign data has no unit height */
        found=1;
    }
    if (c->player_absent) return 0.0f;   /* no player unit, nothing sees */
    {
        shz_vec3_t d=shz_vec3_sub(shz_vec3_init(point[0],point[1],point[2]),shz_vec3_init(c->view_eye[0],c->view_eye[1],c->view_eye[2]));
        float len2=shz_vec3_dot(d,d);
        if (len2<1e-12f) return 1.0f;
        d=shz_vec3_scale(d,shz_inv_sqrtf(len2));
        return (float)(shz_vec3_dot(d,shz_vec3_init(c->view_dir[0],c->view_dir[1],c->view_dir[2]))>shz_cosf(degrees*(3.14159265f/180.0f)));
    }
}

static int validate_expression(const campaign_t *c, uint32_t start, uint32_t count) {
    uint32_t i;
    int depth=0;
    if (!count || start > c->predicate_count || count > c->predicate_count-start) return 0;
    for (i=start; i<start+count; ++i) {
        const campaign_predicate_t *p=c->predicates+i;
        if (p->op > CAMP_P_LAST || !finite_float(p->value)) return 0;
        if (p->op == CAMP_P_CONV_STATUS && p->arg >= CAMPAIGN_MAX_CONVERSATIONS) return 0;
        if (p->op == CAMP_P_CONV_HOLD && p->arg >= 2 * CAMPAIGN_MAX_CONVERSATIONS) return 0;
        if (p->op == CAMP_P_JUMP_TABLE) return 0;   /* a switch table, never part of an expression */
        if (p->op == CAMP_P_RANDOM_PICK && (p->arg >= CAMPAIGN_RANDOM_SITES || p->value < 1.0f || p->value > (float)CAMPAIGN_RANDOM_CHILDREN)) return 0;
        if (p->op == CAMP_P_CONV_VARIANT && ((p->arg&255u) >= CAMPAIGN_MAX_CONVERSATIONS || (p->arg>>16&255u) < 1u || (p->arg>>16&255u) > 6u || (p->arg>>24))) return 0;
        if (p->op == CAMP_P_CAN_SEE && (p->arg & 0xff000000u) == CAMP_SEE_FLAG && (p->arg & 0xffffu) >= c->point_count) return 0;
        if (p->op == CAMP_P_ACTORS_VOLUME && (((uint32_t)p->value>>1)&255u) >= c->volume_count) return 0;
        if (p->op == CAMP_P_GLOBAL && p->arg >= c->global_count) return 0;
        if (p->op == CAMP_P_GROUP && p->arg >= c->group_count) return 0;
        if (p->op == CAMP_P_VOLUME && p->arg >= c->volume_count) return 0;
        if ((p->op == CAMP_P_VEH_SEAT_TEST || p->op == CAMP_P_VEH_IN_VOLUME || p->op == CAMP_P_VEH_REC_TIME || p->op == CAMP_P_VEH_GOING) && (p->arg >= CAMPAIGN_MAX_OBJECTS || p->value < 0.0f || p->value >= 16777216.0f)) return 0;
        if (p->op == CAMP_P_VEH_IN_VOLUME && ((uint32_t)p->value>>1) >= c->volume_count) return 0;
        if (p->op == CAMP_P_VEH_SEAT_TEST && ((uint32_t)p->value >> 16) > 0) return 0;   /* the only unit list is the players */
        if ((p->op == CAMP_P_DEVICE || p->op == CAMP_P_DEVICE_POWER) && p->arg >= CAMPAIGN_MAX_OBJECTS) return 0;
        if (p->op == CAMP_P_ALLEGIANCE_BROKEN && p->arg > 1) return 0;
        if (p->op == CAMP_P_NOT) { if (depth<1) return 0; }
        else if ((p->op >= CAMP_P_AND && p->op <= CAMP_P_MAX) || p->op == CAMP_P_RANDOM_RANGE || p->op == CAMP_P_RANDOM_INT || p->op == CAMP_P_DIV) {
            if (depth<2) return 0;
            --depth;
        }
        else if (++depth > 32) return 0;
    }
    return depth==1;
}

/* CAMP_P_RANDOM_PICK: one entry of a begin_random site (hs_runtime.c:2368-2423). */
static float random_pick(campaign_t *c, uint32_t site, uint32_t n) {
    uint16_t *mask=c->state.random_mask+site;
    uint32_t i;
    c->state.random_seed=c->state.random_seed*1664525u+1013904223u;   /* random_math.c:196 seed_random */
    const uint32_t draw=n*(c->state.random_seed>>16)>>16;              /* :202 seed_random_range(0, n) */
    for (i=0;i<n;++i) {
        const uint32_t child=(draw+i)%n;
        if (!(*mask>>child&1u)) { *mask|=(uint16_t)(1u<<child); return (float)child; }
    }
    *mask=0;
    return (float)n;
}

static float evaluate(campaign_t *c, uint32_t start, uint32_t count) {
    float stack[32];
    uint32_t i;
    unsigned depth=0;
    for (i=start; i<start+count; ++i) {
        const campaign_predicate_t *p=c->predicates+i;
        float a,b;
        /* #95: random_range (CAMP_P_RANDOM_INT) is binary too; outside this test it fell to the operand switch, pushed 0, and the whole expression read its first operand
         * (c10 bridge_c `(sleep (random_range 15 75))` slept 15 ticks every time) */
        if ((p->op >= CAMP_P_AND && p->op <= CAMP_P_MAX) || p->op == CAMP_P_RANDOM_RANGE || p->op == CAMP_P_RANDOM_INT || p->op == CAMP_P_DIV) {
            b=stack[--depth]; a=stack[depth-1];
            switch (p->op) {
            case CAMP_P_AND: a=(a!=0.0f && b!=0.0f); break;
            case CAMP_P_OR: a=(a!=0.0f || b!=0.0f); break;
            case CAMP_P_EQ: a=(a==b); break;
            case CAMP_P_NE: a=(a!=b); break;
            case CAMP_P_LT: a=(a<b); break;
            case CAMP_P_LE: a=(a<=b); break;
            case CAMP_P_GT: a=(a>b); break;
            case CAMP_P_GE: a=(a>=b); break;
            case CAMP_P_DIV: a=a/b; break;
            case CAMP_P_ADD: a+=b; break;
            case CAMP_P_SUB: a-=b; break;
            case CAMP_P_MUL: a*=b; break;
            case CAMP_P_MAX: if (b>a) a=b; break;
            case CAMP_P_RANDOM_INT: {   /* random_range (hs_library_external.c): integer a <= n < b */
                c->state.random_seed = c->state.random_seed * 1664525u + 1013904223u;
                float random = (float)(c->state.random_seed >> 16) * (1.0f / 65536.0f);
                a = shz_floorf(shz_lerpf(a, b, random));
                break;
            }
            case CAMP_P_RANDOM_RANGE: {
                c->state.random_seed = c->state.random_seed * 1664525u + 1013904223u;
                float random = (float)(c->state.random_seed >> 16) * (1.0f / 65535.0f);
                a = shz_lerpf(a, b, random);
                break;
            }
            }
            stack[depth-1]=a;
        } else if (p->op == CAMP_P_NOT) stack[depth-1]=(stack[depth-1]==0.0f);
        else {
            switch (p->op) {
            case CAMP_P_CONST: a=p->value; break;
            case CAMP_P_GLOBAL: a=c->state.globals[p->arg]; break;
            case CAMP_P_VOLUME: a=(float)(!c->player_absent && campaign_contains(c->volumes+p->arg,c->position)); break;
            case CAMP_P_BSP: a=(float)c->state.bsp; break;
            case CAMP_P_LIVING: a=living_count(c,p->arg); break;
            case CAMP_P_HUD_TIMER: a=(float)campaign_hud_timer_ticks(c); break;
            case CAMP_P_NONSWARM: a=nonswarm_count(c,p->arg); break;
            case CAMP_P_ACTORS_VOLUME: a=actors_in_volume(c,p->arg,(uint32_t)p->value); actors_volume_row(c,p,a); break;
            case CAMP_P_CAN_SEE: a=can_see(c,p->arg,(uint32_t)p->value); break;
            case CAMP_P_QUIET: a=(float)!c->busy; break;
            case CAMP_P_GRENADES: a=c->player_grenades; break;
            case CAMP_P_SAVING: a=(float)(c->saving!=0); break;
            case CAMP_P_REVERTED: a=(float)(c->reverted!=0); break;
            case CAMP_P_SHIELD: a=c->player_shield; break;
            case CAMP_P_ALLEGIANCE_BROKEN: a=(float)(c->allegiance_broken>>(p->arg&1u)&1u); break;
            case CAMP_P_PLAYER_HEALTH: a=c->player_health; break;   /* unit_get_health of the player */
            case CAMP_P_OBJ_HEALTH: a=object_health(c,p->arg); break;
            case CAMP_P_CONV_STATUS: a=(float)CAMP_CONV_STATUS(c->state.conv_status[p->arg]); break;
            case CAMP_P_CONV_HOLD: a=bit_get(c->conv_hold,p->arg) ? 1.0f : 0.0f; break;
            case CAMP_P_RANDOM_PICK: a=random_pick(c,p->arg,(uint32_t)p->value); break;
            case CAMP_P_CONV_VARIANT: {   /* the participant's variant of this conversation, the same for each of its lines */
                const uint32_t conv=p->arg&255u, part=p->arg>>8&255u, n=p->arg>>16&255u;
                a=(float)(((uint32_t)(c->state.conv_status[conv]>>3)+part*3u)%n);
                break;
            }
            case CAMP_P_LOOK_INVERTED: a=(float)(c->look_inverted!=0); break;
            case CAMP_P_JOYSTICK_NORMAL: a=(float)(c->joystick_normal!=0); break;
            case CAMP_P_CL_STATUS: a=c->cl_status ? (float)c->cl_status(c->cl_user,p->arg) : 1.0f; break;
            case CAMP_P_AI_STATUS: a=c->ai_status ? (float)c->ai_status(c->cl_user,p->arg) : 0.0f; break;   /* ai_scripting_status; no AI: nothing is active, status 0 */
            case CAMP_P_ACTION: a=(float)((c->state.action_flags&p->arg)==p->arg); break;
            case CAMP_P_STRENGTH: a=body_strength(c,p->arg); break;
            case CAMP_P_GROUP: a=c->group_value[p->arg]; break;
            case CAMP_P_SAFE_SAVE: a=(float)!c->unsafe_save; break;
            case CAMP_P_SAFE_SPEAK: a=(float)!c->unsafe_speak; break;
            case CAMP_P_LIVING_FRACTION: a=living_fraction(c,p->arg); break;
            case CAMP_P_GAME_TIME: a=(float)c->game_ticks; break;
            case CAMP_P_CAMERA_TIME: a=c->camera_ticks>0.0f ? shz_floorf(c->camera_ticks) : 0.0f; break;   /* scripted_camera_time returns a short of timer * 30 */
            case CAMP_P_WEAPON_READIED: a=(float)(c->player_weapon && (uint32_t)(c->player_weapon-1)==p->arg); break;   /* a player with no weapon (0) readies none */
            case CAMP_P_NIGHT_VISION: a=(float)(c->night_vision!=0); break;
            case CAMP_P_VEH_SEAT_TEST: a=(float)(c->vehicle_query && c->vehicle_query(c->vehicle_user,CAMP_VQ_SEAT_TEST,p->arg,(uint32_t)p->value,NULL)!=0); break;
            case CAMP_P_VEH_IN_VOLUME: {   /* hs_trigger_volume_test_objects over one object: false when it does not exist  */
                float point[3];
                uint32_t code=(uint32_t)p->value;
                if (c->vehicle_query && c->vehicle_query(c->vehicle_user,CAMP_VQ_POSITION,p->arg,0,point)) a=(float)(campaign_contains(c->volumes+(code>>1),point)!=0);
                else a=(float)(code&1u);   /* no such object: the result stays `all`, FALSE for volume_test_objects */
                break;
            }
            case CAMP_P_VEH_REC_TIME: a=c->vehicle_query ? (float)c->vehicle_query(c->vehicle_user,CAMP_VQ_REC_TIME,p->arg,0,NULL) : 0.0f; break;
            case CAMP_P_VEH_GOING: a=c->vehicle_query ? (float)c->vehicle_query(c->vehicle_user,CAMP_VQ_GOING,p->arg,0,NULL) : 0.0f; break;   /* ai_going_to_vehicle: 0 with no vehicle table or no such vehicle */
            case CAMP_P_DEVICE: a=c->state.door_position[p->arg]; break;
            case CAMP_P_DEVICE_POWER: a=c->state.door_power[p->arg]; break;
            case CAMP_P_DIFFICULTY: a=(float)c->state.difficulty; break;
            case CAMP_P_SOUND_TIME: {
                unsigned slot;
                a=0;
                for (slot=0;slot<32;++slot) if (c->state.sound_tags[slot]==p->arg) { a=c->state.sound_remaining[slot]; break; }
                break;
            }
            default: a=0.0f; break; /* All opcodes checked when package is loaded. */
            }
            stack[depth++]=a;
        }
    }
    return stack[0];
}

static int validate(campaign_t *c) {
    uint32_t i,j;
    for (i=0; i<c->volume_count; ++i) {
        campaign_volume_t *v=c->volumes+i;
        if (!memchr(v->name,0,32)) return 0;
        for (j=0;j<3;++j) if (!finite_float(v->origin[j]) || !finite_float(v->extent[j]) || v->extent[j]<=0) return 0;
        for (j=0;j<9;++j) if (!finite_float(v->basis[j])) return 0;
    }
    for (i=0; i<c->switch_count; ++i) {
        campaign_switch_t *s=c->switches+i;
        if (s->volume >= c->volume_count || s->source>=CAMPAIGN_MAX_BSPS || s->destination>=CAMPAIGN_MAX_BSPS) return 0;
    }
    for (i=0; i<c->point_count; ++i) {
        campaign_point_t *p=c->points+i;
        if (!memchr(p->name,0,32) || (p->bsp>=CAMPAIGN_MAX_BSPS && p->bsp!=CAMPAIGN_NONE)) return 0;
        for (j=0;j<3;++j) if (!finite_float(p->pos[j])) return 0;
        if (!finite_float(p->yaw) || !finite_float(p->pitch)) return 0;
    }
    for (i=0; i<c->spawn_count; ++i) {
        campaign_spawn_t *s=c->spawns+i;
        if (s->id!=i || s->bsp>=CAMPAIGN_MAX_BSPS || s->encounter>=CAMPAIGN_MAX_ENCOUNTERS || s->kind>10 || s->faction>CAMPAIGN_FACTION_LAST) return 0;   /* kind: gameplay.h GP_CREW..GP_MONITOR (10); faction GP_NEUTRAL..GP_UNUSED6 */
        if ((s->flags&~(CAMPAIGN_SPAWN_DISABLED|CAMPAIGN_SPAWN_LOD_MASK|CAMPAIGN_SPAWN_SKIP_MASK|CAMPAIGN_SPAWN_NAMED_MASK|CAMPAIGN_SPAWN_LEADER_MASK)) ||
            (s->flags&CAMPAIGN_SPAWN_LOD_MASK)==CAMPAIGN_SPAWN_LOD_MASK) return 0;
        for (j=0;j<3;++j) if (!finite_float(s->pos[j])) return 0;
        if (!finite_float(s->yaw)) return 0;
        if (s->waypoint_count>8 || (uint32_t)s->waypoint_first+s->waypoint_count>c->waypoint_point_count) return 0;
    }
    for (i=0; i<c->waypoint_point_count; ++i)
        for (j=0;j<3;++j) if (!finite_float(c->waypoints[i][j])) return 0;
    for (i=0; i<c->door_count; ++i) {
        campaign_door_t *d=c->doors+i;
        if (d->object_name>=CAMPAIGN_MAX_OBJECTS || (d->bsp>=CAMPAIGN_MAX_BSPS && d->bsp!=CAMPAIGN_NONE)) return 0;
        if (d->type>3 || (d->power_group>=c->group_count && d->power_group!=CAMPAIGN_NONE) ||
            (d->position_group>=c->group_count && d->position_group!=CAMPAIGN_NONE)) return 0;
        {
            const float *tune=&d->v_pow;   /* v_pow .. delay_ticks: seven finite non-negative floats */
            for (j=0;j<7;++j) if (!finite_float(tune[j]) || tune[j]<0) return 0;
        }
        for (j=0;j<3;++j) if (!finite_float(d->bound_offset[j])) return 0;
        if (!finite_float(d->bound_radius) || d->bound_radius<=0 || !finite_float(d->activation_radius) || d->activation_radius<0) return 0;
        for (j=0;j<3;++j) if (!finite_float(d->pos[j])) return 0;
        if (!finite_float(d->yaw) || !finite_float(d->radius) || d->radius<=0 ||
            !finite_float(d->height) || d->height<=0 || !finite_float(d->position) ||
            !finite_float(d->power) || d->position<0 || d->position>1 || d->power<0 || d->power>1) return 0;
    }
    for (i=0;i<c->group_count;++i) {
        const campaign_group_t *g=c->groups+i;
        if (!memchr(g->name,0,32) || !finite_float(g->initial) || g->initial<0 || g->initial>1 || (g->flags&~1u)) return 0;
    }
    for (i=0;i<c->global_count;++i) if (!finite_float(c->initial_globals[i])) return 0;
    for (i=0; i<c->track_count; ++i) {
        campaign_track_t *t=c->tracks+i;
        if (!t->count || t->start>c->instruction_count || t->count>c->instruction_count-t->start ||
            (t->gate&~(CAMPAIGN_TRACK_GATE_MASK|CAMPAIGN_TRACK_DORMANT)) || (t->gate&CAMPAIGN_TRACK_GATE_MASK)>2 || !memchr(t->name,0,32)) return 0;
        for (j=t->start;j<t->start+t->count;++j) {
            campaign_instruction_t *in=c->instructions+j;
            if (in->op>CAMP_OP_SWITCH || !finite_float(in->value)) return 0;
            if ((in->op==CAMP_OP_WAIT || in->op==CAMP_OP_DELAY || in->op==CAMP_OP_BRANCH || in->op==CAMP_OP_SWITCH) &&
                !validate_expression(c,in->a,in->b)) return 0;
            if (in->op==CAMP_OP_WAIT && in->c>32767u) return 0;   /* the period is a short in OpenCE (hs_runtime.c:2564) */
            if (in->op==CAMP_OP_SET && (in->a>=c->global_count || !validate_expression(c,in->b,in->c))) return 0;
            if (in->op==CAMP_OP_BRANCH && (in->c<t->start || in->c>=t->start+t->count)) return 0;
            if (in->op==CAMP_OP_JUMP && (in->a<t->start || in->a>=t->start+t->count)) return 0;
            if (in->op==CAMP_OP_SWITCH) {   /* the pick is 0 .. n: n + 1 table entries, each inside the track */
                uint32_t k,n;
                if (in->b!=1 || c->predicates[in->a].op!=CAMP_P_RANDOM_PICK || (in->value!=0.0f && in->value!=1.0f)) return 0;
                n=(uint32_t)c->predicates[in->a].value;
                if (in->c>c->predicate_count || (n+2u)/2u>c->predicate_count-in->c) return 0;
                for (k=0;k<=n;++k) {
                    const campaign_predicate_t *e=c->predicates+in->c+k/2u;
                    const uint32_t to=e->arg>>(16u*(k&1u))&0xffffu;
                    if (e->op!=CAMP_P_JUMP_TABLE || to<t->start || to>=t->start+t->count) return 0;
                }
            }
            if (in->op==CAMP_OP_EVENT) {
                if (in->a>CAMP_SOUND_AT) return 0;
                if (in->a==CAMP_SOUND_AT && (!(in->value>=-(float)CAMPAIGN_MAX_OBJECTS && in->value<16777216.0f) || (in->c&0xffffu)>(in->c>>16))) return 0;   /* #191: a source, minimum <= maximum */
                if (in->a==CAMP_HUD_TIMER && (in->c>CAMP_TIMER_PAUSE || ((in->c==CAMP_TIMER_SET || in->c==CAMP_TIMER_WARNING) && in->b+1u>=c->global_count) ||
                                              ((in->c==CAMP_TIMER_SHOW || in->c==CAMP_TIMER_PAUSE) && in->value!=0.0f && in->value!=1.0f))) return 0;
                if (in->a==CAMP_ALLEGIANCE && (in->b>=CAMPAIGN_GAME_TEAMS || in->c>=CAMPAIGN_GAME_TEAMS || (in->value!=0.0f && in->value!=1.0f))) return 0;   /* two game teams, create or remove */
                if (in->a==CAMP_WAKE && (in->b>=c->track_count || in->c>1)) return 0;   /* aux 1: park */
                if (in->a==CAMP_BSP && in->b>=CAMPAIGN_MAX_BSPS) return 0;   /* a script's switch_bsp */
                if (in->a==CAMP_PLAYER && (in->c>CAMP_PLAYER_UNZOOM || ((in->c==CAMP_PLAYER_SUSPENDED || in->c==CAMP_PLAYER_IGNORED || in->c==CAMP_PLAYER_GRENADES || in->c==CAMP_PLAYER_PREFERRED || in->c==CAMP_PLAYER_NO_DAMAGE || in->c==CAMP_PLAYER_DIALOGUE_TRIGGERS) && in->b>1) || (in->c==CAMP_PLAYER_FACING && in->b>=c->point_count) || ((in->c==CAMP_PLAYER_HUD_SHOW || in->c==CAMP_PLAYER_HUD_BLINK) && in->b>CAMP_HUD_MOTION) ||
                                           in->value<0.0f || in->value>65535.0f)) return 0;
                if (in->a==CAMP_CAMERA && (in->c>CAMP_CAMERA_DEAD || (in->c==CAMP_CAMERA_SKIP && in->b>1) || (in->c==CAMP_CAMERA_NEAR_CLIP && !(in->value>=0.0f && in->value<1.0f)))) return 0;
                if (in->a==CAMP_SHAKE && (in->c>1 || in->b+2u>=c->global_count)) return 0;
                if (in->a==CAMP_SCREEN && (in->c&0xffu)==CAMP_SCREEN_FX) {   /* #364: op 0 start (arg the clear bit), 1 stop, 2 set_filter (value 0..600 s), 3 tint (arg rgb) */
                    const uint32_t op=in->c>>8;
                    if (op>3u || (op==0u && in->b>1u) || (op==1u && in->b) || (op==3u && in->b>0xffffffu) || in->value<0.0f || in->value>600.0f || (op!=2u && in->value!=0.0f)) return 0;
                } else if (in->a==CAMP_SCREEN && (in->c>CAMP_SCREEN_FLASH || (in->c!=CAMP_SCREEN_FLASH && in->b>65535u) || (in->c==CAMP_SCREEN_TITLE && in->value>=8192.0f) || in->value<0.0f || in->value>16777215.0f)) return 0;
                if (in->a==CAMP_CONVERSATION && (in->b>=CAMPAIGN_MAX_CONVERSATIONS || in->c>CAMP_CONVERSATION_LINE_GATE)) return 0;
                if (in->a==CAMP_AI && (in->value<0.0f || in->value>=37.0f)) return 0;
                if (in->a==CAMP_AI && (in->value==(float)CAMP_AI_OP_LAND || in->value==(float)CAMP_AI_OP_TELEPORT) && (in->value==(float)CAMP_AI_OP_TELEPORT ? (in->c&0xffffu) : in->c)>=c->point_count) return 0;   /* the landing / teleport flag must exist (a teleport's high 16 bits are the unit index + 1, ai_teleport) */
                if (in->a==CAMP_OBJECT && (in->b>=CAMPAIGN_MAX_OBJECTS || in->c>CAMP_OBJECT_PVS_CLEAR)) return 0;
                if (in->a==CAMP_CHOREO && (in->b>=CAMPAIGN_MAX_OBJECTS || in->c>CAMP_CHOREO_PLAYER_ENTER)) return 0;
                if (in->a==CAMP_VEHICLE) {   /* aux = op | name << 8; value = hash | (n + 1) << 16 (an integer below 2^24) */
                    uint32_t op=in->c&255u;
                    if (((in->c>>8)>=CAMPAIGN_MAX_OBJECTS && !((op==CAMP_VEH_EXIT || op==CAMP_VEH_AI_EXIT) && (in->c>>8)==CAMP_VEH_ANY)) || in->value<0.0f || in->value>=16777216.0f) return 0;
                    if (op!=CAMP_VEH_TELEPORT && op!=CAMP_VEH_ENTER && op!=CAMP_VEH_EXIT && op!=CAMP_VEH_ENTERABLE && op!=CAMP_VEH_FREE_RIDERS &&
                        op!=CAMP_VEH_LOAD_MAGIC && op!=CAMP_VEH_HOVER && op!=CAMP_VEH_RECORDING && op!=CAMP_VEH_CARGO && op!=CAMP_VEH_LOAD_SQUAD && op!=CAMP_VEH_UNLOAD && op!=CAMP_VEH_CAMERA &&
                        op!=CAMP_VEH_GO_TO && op!=CAMP_VEH_DOOR && op!=CAMP_VEH_COLLIDEABLE && op!=CAMP_VEH_FIRST_PERSON && op!=CAMP_VEH_AIM &&
                        op!=CAMP_VEH_AI_EXIT && op!=CAMP_VEH_NO_DAMAGE && (op<CAMP_VEH_AI_ENCOUNTER || op>CAMP_VEH_ENTERABLE_DISABLE)) return 0;
                    if (op==CAMP_VEH_NO_DAMAGE && (in->b>1 || in->value!=0.0f)) return 0;
                    if (op==CAMP_VEH_AI_EXIT && ((in->c>>8)!=CAMP_VEH_ANY || in->value!=0.0f)) return 0;   /* 9c P1 ai_exit_vehicle: names no vehicle (CAMP_VEH_ANY); 9c P3 found it was refused here */
                    if ((op==CAMP_VEH_AI_ENCOUNTER || op==CAMP_VEH_ENTERABLE_ACTORS) && (in->value!=0.0f || (in->b!=CAMPAIGN_NONE && (in->b>>30)>2))) return 0;   /* 9c P3: an encounter / platoon / squad reference (NONE: none) */
                    if ((op==CAMP_VEH_ENTERABLE_TEAM || op==CAMP_VEH_ENTERABLE_TYPE) && ((in->b>=16u && in->b!=255u) || in->value!=0.0f)) return 0;   /* a port faction / kind, 255 none */
                    if ((op==CAMP_VEH_ENTERABLE_DISTANCE || op==CAMP_VEH_ENTERABLE_DISABLE) && in->b!=0) return 0;   /* DISTANCE: the radius is the value */
                    if (op==CAMP_VEH_ENTERABLE_DISABLE && in->value!=0.0f) return 0;
                    if (op==CAMP_VEH_FIRST_PERSON && (in->b>=16u || in->value!=0.0f)) return 0;   /* A2: a seat index of the vehicle type */
                    if (op==CAMP_VEH_AIM && (in->b>=1024u || in->value!=0.0f)) return 0;           /* A2: a recording index of the scenario */
                    if ((op==CAMP_VEH_DOOR || op==CAMP_VEH_COLLIDEABLE) && (in->b>1 || in->value!=0.0f)) return 0;   /* work item F: arg 0 / 1 */
                    if (op==CAMP_VEH_GO_TO && (in->value>=131072.0f || ((uint32_t)in->value&65535u)==0 || (in->b>>30)>2)) return 0;   /* a seat mask (16 bits, at least one) and the override bit, over an encounter / platoon / squad reference */
                    if (op==CAMP_VEH_TELEPORT && in->b>=c->point_count) return 0;
                    if ((op==CAMP_VEH_ENTERABLE || op==CAMP_VEH_HOVER) && in->b>1) return 0;
                    if (op==CAMP_VEH_RECORDING && (in->b>=1024 || in->value<0.0f || in->value>=32768.0f || ((uint32_t)in->value&3u)>2u)) return 0;   /* a recording index of the scenario; value = mode (0 hover, 1 delete, 2 (P-C4) the pilot dies at the end) + 4 x the head start in ticks (a scene's wake, convert_campaign RECORDING_HEAD_START) */
                    if (op==CAMP_VEH_CARGO && (in->b>=CAMPAIGN_MAX_OBJECTS || in->value>=65536.0f)) return 0; /* the cargo's object name; the value is a 16 bit label hash */
                    if (op==CAMP_VEH_LOAD_MAGIC && (in->b!=CAMP_VEH_UNIT_PLAYER || in->value>=65536.0f)) return 0;   /* only the player is loaded by this op (the squads: LOAD_SQUAD) */
                    if ((op==CAMP_VEH_LOAD_SQUAD || op==CAMP_VEH_UNLOAD) && (in->value<1.0f || in->value>=65536.0f)) return 0;   /* a seat mask: 16 seats, at least one */
                    if (op==CAMP_VEH_UNLOAD && in->b!=0) return 0;
                    if (op==CAMP_VEH_CAMERA && (in->b>=65536u || in->value<0.0f || in->value>32767.0f)) return 0;   /* a camera point of the cameras file; value = the transition's ticks (0: a jump) */
                }
                if (in->a==CAMP_CHECKPOINT && in->c>3) return 0;
                if (in->a==CAMP_EQUIPMENT && (in->c>1 || in->b>=8u)) return 0;   /* P2b: aux 1 = reset_equipment, arg a starting profile index (START_PROFILES_MAX 8 in level.c) */
                if (in->a==CAMP_HELP && (in->c>CAMP_ACTION_RESET || (in->c==CAMP_HELP_TEXT && in->b>255))) return 0;
                if (in->a==CAMP_ACTOR && (in->c>CAMP_ACTOR_SEAT || in->value<0.0f || in->value>(in->c==CAMP_ACTOR_SEAT ? (float)(CAMPAIGN_MAX_OBJECTS-1) : 1000.0f))) return 0;
                if ((in->a==CAMP_NAV_ON || in->a==CAMP_NAV_OFF) && (in->b&CAMP_NAV_OBJECT) && (in->b&~CAMP_NAV_OBJECT)>=CAMPAIGN_MAX_OBJECTS) return 0;   /* an object nav point: a scenario object name */
                if (((in->a==CAMP_NAV_ON || in->a==CAMP_NAV_OFF) && !(in->b&(CAMP_NAV_OBJECT|CAMP_NAV_ACTOR)) && in->b>=c->point_count) || (in->a==CAMP_EFFECT && in->b>=c->point_count)) return 0;
                if (in->a==CAMP_TELEPORT && in->b>=c->point_count) return 0;
                if (in->a==CAMP_MOVIE && in->b>=8) return 0;   /* the scene index of the map's cinematics.bin: below cinematic.h CINEMATIC_MAX_SCENES */
                if (in->a==CAMP_DOOR && (in->b>=CAMPAIGN_MAX_OBJECTS || in->c>CAMP_DOOR_ONCE_MORE || in->value<0 || in->value>1)) return 0;
                if (in->a==CAMP_DOOR && (in->c==CAMP_DOOR_GROUP || in->c==CAMP_DOOR_GROUP_IMMEDIATE || in->c==CAMP_DOOR_ONCE_MORE) && in->b>=c->group_count) return 0;
            }
        }
        if (c->instructions[t->start+t->count-1].op!=CAMP_OP_END) return 0;
    }
    return 1;
}

int campaign_load(campaign_t *c, const char *path) {
    static const size_t sizes[9]={sizeof(campaign_volume_t),sizeof(campaign_switch_t),sizeof(campaign_point_t),
        sizeof(campaign_spawn_t),sizeof(campaign_door_t),sizeof(campaign_track_t),sizeof(campaign_instruction_t),
        sizeof(campaign_predicate_t),sizeof(float)};
    disk_header_t h;
    FILE *file;
    unsigned char *data,*cursor;
    size_t bytes=64;
    uint32_t i;
    uint32_t groups;
    campaign_free(c);
    file=fopen(path,"rb");
    if (!file) return failure(c,"Campaign package missing");
    if (fread(&h,1,sizeof(h),file)!=sizeof(h) || memcmp(h.magic,"DCAM",4) ||
        h.version!=CAMPAIGN_VERSION || h.bytes>1048576u || h.bytes<64u) {
        fclose(file); return failure(c,"Campaign header invalid");
    }
    groups=h.reserved[0];
    if (groups>CAMPAIGN_MAX_GROUPS || h.reserved[1]>65535u) { fclose(file); return failure(c,"Campaign table oversized"); }
    for (i=0;i<9;++i) {
        if (h.count[i] > 16384 || h.count[i]*sizes[i] > 1048576-bytes) {
            fclose(file); return failure(c,"Campaign table oversized");
        }
        bytes+=h.count[i]*sizes[i];
    }
    bytes+=groups*sizeof(campaign_group_t)+h.reserved[1]*sizeof(float[3]);
    if (bytes!=h.bytes || h.count[3]>CAMPAIGN_MAX_SPAWNS || h.count[4]>CAMPAIGN_MAX_OBJECTS ||
        !h.count[5] || h.count[5]>CAMPAIGN_MAX_TRACKS || h.count[8]!=CAMPAIGN_MAX_GLOBALS) {
        fclose(file); return failure(c,"Campaign table counts invalid");
    }
    data=malloc(bytes-64);
    if (!data) { fclose(file); return failure(c,"Campaign allocation failed"); }
    /* layout_id (convert_campaign.py layout_trailer): four bytes after the hashed body, the hash of the package with the sound durations zeroed. A package without them (an older
     * file, the tests' hand built ones) keeps the file hash as its id. */
    uint32_t trailer=0;
    const size_t trailer_bytes=fread(data,1,bytes-64,file)==bytes-64 ? fread(&trailer,1,sizeof trailer,file) : (size_t)-1;
    if (trailer_bytes==(size_t)-1 || (trailer_bytes!=0 && trailer_bytes!=sizeof trailer) || fgetc(file)!=EOF || hash_bytes(data,bytes-64)!=h.hash) {
        fclose(file); free(data); return failure(c,"Campaign truncated or checksum mismatch");
    }
    fclose(file);
    c->storage=data; c->file_hash=h.hash; c->package_id=trailer_bytes ? trailer : h.hash; c->flags=h.flags; cursor=data;
    fprintf(stderr,"Campaign: layout id %08lx, package hash %08lx%s\n",(unsigned long)c->package_id,(unsigned long)h.hash,trailer_bytes ? "" : " (no layout trailer: saves follow the package hash)");
#define TABLE(field,numfield,type,index) c->field=(type *)cursor; c->numfield=h.count[index]; cursor+=h.count[index]*sizeof(type)
    TABLE(volumes,volume_count,campaign_volume_t,0);
    TABLE(switches,switch_count,campaign_switch_t,1);
    TABLE(points,point_count,campaign_point_t,2);
    TABLE(spawns,spawn_count,campaign_spawn_t,3);
    TABLE(doors,door_count,campaign_door_t,4);
    TABLE(tracks,track_count,campaign_track_t,5);
    TABLE(instructions,instruction_count,campaign_instruction_t,6);
    TABLE(predicates,predicate_count,campaign_predicate_t,7);
    TABLE(initial_globals,global_count,float,8);
#undef TABLE
    c->groups=(campaign_group_t *)cursor; c->group_count=groups; cursor+=groups*sizeof(campaign_group_t);
    c->waypoints=h.reserved[1] ? (const float (*)[3])cursor : NULL; c->waypoint_point_count=h.reserved[1]; cursor+=h.reserved[1]*sizeof(float[3]);
    if (!validate(c)) { campaign_free(c); return failure(c,"Campaign invalid instruction or geometry"); }
    memset(c->parkable,0,sizeof(c->parkable));   /* the tracks a CAMP_WAKE aux 1 parks (validate checked their index) */
    for (i=0;i<c->instruction_count;++i) {
        const campaign_instruction_t *in=c->instructions+i;
        if (in->op==CAMP_OP_EVENT && in->a==CAMP_WAKE && in->c==1 && in->b<c->track_count) bit_set(c->parkable,in->b,1);
    }
    {   /* #391 R2: what a save indexes (spawns, doors, volumes, switches, points, groups, waypoints, globals, the tracks by name and gate), no instruction or predicate */
        uint32_t k=2166136261u;
        const uint32_t n[9]={c->volume_count,c->switch_count,c->point_count,c->spawn_count,c->door_count,c->group_count,c->track_count,c->global_count,c->waypoint_point_count};
        for (i=0;i<9;++i) k=mix32(k,n[i]);
        k=mix_bytes(k,c->volumes,c->volume_count*sizeof(*c->volumes)); k=mix_bytes(k,c->switches,c->switch_count*sizeof(*c->switches));
        k=mix_bytes(k,c->points,c->point_count*sizeof(*c->points)); k=mix_bytes(k,c->spawns,c->spawn_count*sizeof(*c->spawns));
        k=mix_bytes(k,c->doors,c->door_count*sizeof(*c->doors)); k=mix_bytes(k,c->groups,c->group_count*sizeof(*c->groups));
        if (c->waypoints) k=mix_bytes(k,c->waypoints,c->waypoint_point_count*sizeof(float[3]));
        k=mix_bytes(k,c->initial_globals,c->global_count*sizeof(float));
        for (i=0;i<c->track_count;++i) { k=mix_bytes(k,c->tracks[i].name,32); k=mix32(k,c->tracks[i].gate); }
        c->table_key=k?k:1u;
    }
    campaign_start(c,1);
    return 0;
}

/* FIREFIGHT (firefight.h, DEPARTURE not OpenCE): a package built in memory, no file: one start point, `spawns` zeroed unit rows (the wave rows level.c fills at run
 * time), one track holding one CAMP_OP_END (a script that has finished), no volumes, switches, doors, groups or predicates, the 128 globals at zero. Everything
 * the engine asks of a campaign (spawn alive bits, the state snapshot, campaign_update) then works with nothing to script. campaign_free frees it as any package. */
int campaign_synth(campaign_t *c, const campaign_point_t *start, uint32_t spawns) {
    campaign_free(c);
    if (!start || spawns > CAMPAIGN_MAX_SPAWNS) return failure(c, "Synthetic campaign oversized");
    const size_t bytes = sizeof(campaign_point_t) + spawns * sizeof(campaign_spawn_t) + sizeof(campaign_track_t) + sizeof(campaign_instruction_t) + CAMPAIGN_MAX_GLOBALS * sizeof(float);
    unsigned char *data = calloc(1, bytes), *cursor = data;
    if (!data) return failure(c, "Synthetic campaign allocation failed");
    c->storage = data;
    c->package_id = 0x46495245u;   /* "FIRE" */
    c->flags = 0;
    c->volumes = NULL; c->volume_count = 0;
    c->switches = NULL; c->switch_count = 0;
    c->points = (campaign_point_t *)cursor; c->point_count = 1; cursor += sizeof(campaign_point_t);
    c->spawns = (campaign_spawn_t *)cursor; c->spawn_count = spawns; cursor += spawns * sizeof(campaign_spawn_t);
    c->doors = NULL; c->door_count = 0;
    c->tracks = (campaign_track_t *)cursor; c->track_count = 1; cursor += sizeof(campaign_track_t);
    c->instructions = (campaign_instruction_t *)cursor; c->instruction_count = 1; cursor += sizeof(campaign_instruction_t);
    c->predicates = NULL; c->predicate_count = 0;
    c->initial_globals = (float *)cursor; c->global_count = CAMPAIGN_MAX_GLOBALS; cursor += CAMPAIGN_MAX_GLOBALS * sizeof(float);
    c->groups = (campaign_group_t *)cursor; c->group_count = 0;   /* zero rows, at the end of the storage: campaign_dynamic_enable finds the package's end by it */
    c->waypoints = NULL; c->waypoint_point_count = 0;
    c->points[0] = *start;
    snprintf(c->points[0].name, sizeof(c->points[0].name), "__start_0");   /* campaign_start_point(c, 0) finds the start by this name */
    c->points[0].bsp = 0;
    c->tracks[0].start = 0; c->tracks[0].count = 1; c->tracks[0].gate = 0;
    snprintf(c->tracks[0].name, sizeof(c->tracks[0].name), "firefight");
    c->instructions[0].op = CAMP_OP_END;
    for (uint32_t i = 0; i < spawns; i++) c->spawns[i].id = i;
    campaign_start(c, 1);
    return 0;
}

/* FIREFIGHT: row `id` of a synthetic package becomes the unit (model tag, variant tag, kind, faction) at pos facing yaw. place 0 only writes the row (the load
 * reads the rows to make every roster model resident); place 1 also puts the unit in the world, as a CAMP_SPAWN does (campaign_ack): a fresh body vitality, no old
 * object flags, the start position, one more generation, alive. The encounter, squad and platoon are 0 for every row. */
void campaign_synth_unit(campaign_t *c, uint32_t id, uint32_t model_tag, uint32_t variant_tag, uint32_t kind, uint32_t faction, const float pos[3], float yaw, int place) {
    if (!c->storage || id >= c->spawn_count) return;
    campaign_spawn_t *s = c->spawns + id;
    s->id = id; s->encounter = s->squad = s->platoon = 0; s->bsp = 0;
    s->model_tag = model_tag; s->variant_tag = variant_tag; s->kind = kind; s->faction = faction;
    s->flags = 0; s->waypoint_first = s->waypoint_count = 0;
    if (pos) { s->pos[0] = pos[0]; s->pos[1] = pos[1]; s->pos[2] = pos[2]; }
    s->yaw = yaw;
    if (!place) return;
    c->state.spawn_body_vitality[id] = 1.0f;
    c->state.spawn_flags[id] = 0;
    if (id < CAMPAIGN_MAX_SPAWNS) c->landing[id] = 0;
    if (c->state.spawn_original_count[id] < UINT16_MAX) ++c->state.spawn_original_count[id];
    bit_set(c->state.spawn_dead, id, 0);
    bit_set(c->state.spawn_active, id, 1);
}

int campaign_hud_timer_ticks(const campaign_t *c) {   /* hud_messaging.c:822 */
    const campaign_snapshot_t *s=&c->state;
    if (!s->timer_enabled) return 0;
    if (s->timer_ticks==-1) return -1;
    if (s->timer_paused) return s->timer_ticks;
    return (int16_t)(s->timer_ticks+s->timer_reference-(int32_t)c->game_ticks);
}

int campaign_hud_timer_frame(campaign_t *c, int *ticks, int *flash, int *time_up) {   /* hud_render_timer :853-910, the state it writes */
    campaign_snapshot_t *s=&c->state;
    if (!s->timer_enabled) return 0;
    const int left=campaign_hud_timer_ticks(c);
    *flash=0; *time_up=0;
    if (left>0) {
        if (left<=s->timer_flash_cutoff) {
            *flash=1;
            if (s->timer_ticks>s->timer_flash_cutoff) { s->timer_ticks=s->timer_flash_cutoff; s->timer_reference=s->timer_flash_cutoff-left+(int32_t)c->game_ticks; }
        }
    } else {
        s->timer_ticks=-1; *time_up=1; *flash=1;
        if (s->timer_reference==-1) s->timer_reference=(int32_t)c->game_ticks;
    }
    *ticks=left>0 ? left : 0;
    return 1;
}

void campaign_start(campaign_t *c, unsigned difficulty) {
    uint32_t i;
    memset(&c->state,0,sizeof(c->state));
    memset(c->landing,0,sizeof(c->landing));
    memset(c->conv_hold,0,sizeof(c->conv_hold));
    c->pending_valid=0;
    if (!c->storage) { failure(c,"Campaign not loaded"); return; }
    memcpy(c->state.globals,c->initial_globals,c->global_count*sizeof(float));
    c->state.difficulty=difficulty>3 ? 1 : difficulty;
    c->state.random_seed=0xDEADBEEFu;   /* game.c:412 options->random_seed, set at game_initialize_for_new_map (:660) (#359) */
    c->state.help_message=-1;
    c->state.generation=c->package_id;
    for (i=0;i<32;++i) c->state.sound_tags[i]=CAMPAIGN_NONE;
    for (i=0;i<c->track_count;++i) {
        c->state.pc[i]=c->tracks[i].start; c->state.delay_target[i]=-1;
        bit_set(c->state.dormant,i,(c->tracks[i].gate&CAMPAIGN_TRACK_DORMANT)!=0);   /* a dormant script starts asleep (hs_runtime.c: sleep_until NONE-1) */
    }
    /* OpenCE devices.c device_add_scenario_information: a grouped device takes its group's initial value, the placement flags
     * only decide an ungrouped one. The row already holds this (convert_campaign.py); recomputing keeps the two from drifting. */
    for (i=0;i<c->door_count;++i) {
        const campaign_door_t *d=c->doors+i;
        c->state.door_position[d->object_name]=d->position_group!=CAMPAIGN_NONE ? c->groups[d->position_group].initial : (d->device_flags&1 ? 1.0f : 0.0f);
        c->state.door_power[d->object_name]=d->power_group!=CAMPAIGN_NONE ? c->groups[d->power_group].initial : (d->device_flags&2 ? 0.0f : 1.0f);
    }
    c->error[0]=0;
    campaign_dynamic_rebuild(c,&c->state);   /* a fresh state: every runtime row unused */
}

const campaign_event_t *campaign_event(const campaign_t *c) { return c->pending_valid ? &c->pending : NULL; }

/* A track runs once its stage gate is reached and, for a dormant script, after a wake. */
static int track_runs(const campaign_t *c, uint32_t track) {
    return (c->tracks[track].gate&CAMPAIGN_TRACK_GATE_MASK)<=c->state.stage && !bit_get(c->state.dormant,track);
}

void campaign_update(campaign_t *c, float dt, const float player_center[3]) {
    uint32_t track,i;
    int in_switch=0;
    if (!c->storage || c->pending_valid || c->state.status!=CAMP_PLAYING) return;
    if (!finite_float(dt) || dt<0 || !finite_float(player_center[0]) ||
        !finite_float(player_center[1]) || !finite_float(player_center[2])) {
        failure(c,"Campaign invalid simulation input"); return;
    }
    dt=shz_fminf(dt,0.25f);
    memcpy(c->position,player_center,sizeof(c->position));
    for (i=0;i<32;++i) {
        c->state.sound_remaining[i]-=dt*30.0f;
        if (c->state.sound_remaining[i]<0) c->state.sound_remaining[i]=0;
    }
    /* Every active thread accrues time once, even if an earlier thread yields an event. */
    for (track=0;track<c->track_count;++track)
        if (track_runs(c,track)) c->state.wait[track]+=dt;
    for (track=0;track<c->track_count;++track) {
        campaign_track_t *t=c->tracks+track;
        unsigned budget=128;
        if (!track_runs(c,track)) continue;
        while (budget--) {
            uint32_t pc=c->state.pc[track], next=pc+1;
            campaign_instruction_t *in=c->instructions+pc;
            float value;
            if (in->op==CAMP_OP_END) break;
            switch (in->op) {
            case CAMP_OP_WAIT:
                if (in->c) {
                    /* sleep_until with its period (PERF_PLAN phase 6 item 6), OpenCE hs/hs_runtime.c:2497-2573 hs_evaluate_sleep_until, re-verified
                     * 2026-10-19: the period defaults to 30 ticks (:2518), the condition is evaluated and the thread sleeps
                     * MAX(1, period) ticks (:2555-2559, at most until the timeout, :2560-2563), and only then is the result read (:2548). So the
                     * condition is evaluated once per period, first one period after the wait began; the timeout ends the wait whatever the
                     * condition (:2549). delay_target holds the wait time of the next evaluation (seconds), -1 on entry. c == 0 (the port's own
                     * waits and packages older than the period): every frame, as before. */
                    if (in->value>=0 && c->state.wait[track]>=in->value) break;   /* the timeout */
                    if (c->state.delay_target[track]<0) c->state.delay_target[track]=(float)in->c*(1.0f/30.0f);
                    if (c->state.wait[track]<c->state.delay_target[track]) goto blocked;
                    PERF_ADD(script_preds);
                    if (evaluate(c,in->a,in->b)) break;
                    c->state.delay_target[track]=c->state.wait[track]+(float)in->c*(1.0f/30.0f);   /* sleep_until = now + period */
                    goto blocked;
                }
                PERF_ADD(script_preds);
                if (!evaluate(c,in->a,in->b) && (in->value<0 || c->state.wait[track]<in->value)) goto blocked;
                break;
            case CAMP_OP_DELAY:
                if (c->state.delay_target[track]<0) {
                    value=evaluate(c,in->a,in->b)*(1.0f/30.0f);
                    if (value<0) { c->state.pc[track]=t->start+t->count-1; goto blocked; }
                    c->state.delay_target[track]=value;
                    c->state.wait[track]=0;
                }
                if (c->state.wait[track]<c->state.delay_target[track]) goto blocked;
                break;
            case CAMP_OP_SET:
                value=evaluate(c,in->b,in->c);
                if (!finite_float(value)) { failure(c,"Campaign arithmetic overflow"); return; }
                c->state.globals[in->a]=value;
                if (in->a==CAMPAIGN_GLOBAL_STAGE) c->state.stage=(uint32_t)value;
                break;
            case CAMP_OP_EVENT:
                /* scenario.c:1056 scenario_switch_structure_bsp: a switch to the BSP that is loaded does nothing (no reload, the track goes on) */
                if (in->a==CAMP_BSP && in->b==c->state.bsp) break;
                c->pending.id=pc+1; c->pending.type=in->a; c->pending.arg=in->b;
                c->pending.aux=in->c; c->pending.value=in->value;
                c->pending_track=track; c->pending_valid=1;
                if (in->a==CAMP_MOVIE) c->state.status=CAMP_CINEMATIC;
                return;
            case CAMP_OP_BRANCH: if (!evaluate(c,in->a,in->b)) next=in->c; break;
            case CAMP_OP_JUMP: next=in->a; break;
            case CAMP_OP_SWITCH: {
                if (in->value!=0.0f) c->state.random_mask[c->predicates[in->a].arg]=0;   /* the site's first entry */
                const uint32_t k=(uint32_t)evaluate(c,in->a,in->b);
                next=c->predicates[in->c+k/2u].arg>>(16u*(k&1u))&0xffffu;
                break;
            }
            default: failure(c,"Campaign invalid opcode"); return;
            }
            c->state.pc[track]=next;
            c->state.wait[track]=0;
            c->state.delay_target[track]=-1;
        }
blocked: ;
    }
    /* players.c:5202-5256: the player inside a switch volume of the current BSP switches BSP. a10's port gates them by its
     * cryo / bridge stages; an Alpha package (no scripts) switches from the start, as OpenCE does. */
    int gated=(c->flags&CAMPAIGN_FLAG_A10_STAGES)!=0;
    if (gated && !c->state.stage) return;
    for (i=0;i<c->switch_count;++i) {
        campaign_switch_t *s=c->switches+i;
        if (c->player_absent || !campaign_contains(c->volumes+s->volume,c->position)) continue;   /* a dead player is in no players-list volume */
        in_switch=1;
        if (c->state.transition_latch || s->source!=c->state.bsp || (gated && c->state.stage<2 && s->destination>1)) continue;
        c->pending.id=0x80000000u|i; c->pending.type=CAMP_BSP;
        c->pending.arg=s->destination; c->pending.aux=s->source; c->pending.value=0;
        c->pending_track=CAMPAIGN_NONE; c->pending_valid=1;
        return;
    }
    if (!in_switch) c->state.transition_latch=0;
}

int campaign_ack(campaign_t *c, uint32_t id) {
    uint32_t i;
    campaign_event_t *event=&c->pending;
    if (!c->pending_valid || event->id!=id) return -1;
    switch (event->type) {
    case CAMP_MOVIE: c->state.status=CAMP_PLAYING; break;
    case CAMP_BSP: c->state.bsp=event->arg; c->state.transition_latch=1; break;
    case CAMP_TELEPORT:
        if (c->points[event->arg].bsp!=CAMPAIGN_NONE) c->state.bsp=c->points[event->arg].bsp;
        break;
    case CAMP_OBJECTIVE: c->state.objective=event->arg; break;
    case CAMP_NAV_ON: {
        /* hud_activate_nav_point (hud_nav_points.c): the same reference (type and index: a flag, or with CAMP_NAV_OBJECT an object name, both in
         * `flag`) updates in place, else the first free slot; none free is an OpenCE error() and the point is dropped */
        int slot=-1;
        for (i=0;i<CAMPAIGN_MAX_NAV;++i)
            if (c->state.nav[i].used && c->state.nav[i].flag==event->arg) { slot=(int)i; break; }
        for (i=0;slot<0 && i<CAMPAIGN_MAX_NAV;++i)
            if (!c->state.nav[i].used) slot=(int)i;
        if (slot>=0) { c->state.nav[slot].used=1; c->state.nav[slot].flag=event->arg; c->state.nav[slot].arrow=event->aux; c->state.nav[slot].z=event->value; }
        break;
    }
    case CAMP_NAV_OFF:
        for (i=0;i<CAMPAIGN_MAX_NAV;++i)
            if (c->state.nav[i].used && c->state.nav[i].flag==event->arg) memset(&c->state.nav[i],0,sizeof(c->state.nav[i]));
        break;
    case CAMP_WIN: c->state.status=CAMP_FINISHED; c->state.stage=3; break;
    case CAMP_HUD_TIMER: {   /* interface/hud_messaging.c :696-806 */
        campaign_snapshot_t *s=&c->state;
        const int16_t now=(int16_t)c->game_ticks;
        const int16_t timer_value=event->aux<=CAMP_TIMER_WARNING ? (int16_t)(30*(60*(int16_t)s->globals[event->arg]+(uint16_t)s->globals[event->arg+1])) : 0;   /* 30 * (60 * minutes + seconds) */
        switch (event->aux) {
        case CAMP_TIMER_SET:   /* scripted_hud_set_timer_time */
            s->timer_ticks=timer_value; s->timer_paused=0; s->timer_enabled=1; s->timer_reference=(int32_t)c->game_ticks;
            s->timer_corner=(int16_t)(s->timer_corner<0 ? 0 : s->timer_corner>4 ? 4 : s->timer_corner);
            break;
        case CAMP_TIMER_WARNING: s->timer_flash_cutoff=timer_value; break;   /* scripted_hud_set_timer_warning_cutoff */
        case CAMP_TIMER_POSITION: {   /* scripted_hud_set_timer_position */
            int corner=(int)event->value;
            s->timer_x=(int16_t)(event->arg&0xffffu); s->timer_y=(int16_t)(event->arg>>16); s->timer_corner=(int16_t)(corner<0 ? 0 : corner>4 ? 4 : corner);
            break;
        }
        case CAMP_TIMER_SHOW: s->timer_enabled=(uint8_t)(event->value!=0.0f); break;   /* scripted_hud_show_timer */
        case CAMP_TIMER_PAUSE:   /* scripted_hud_pause_timer: the ticks absorb the time that passed, so the count stops (or goes on) where it was */
            s->timer_paused=(uint8_t)(event->value!=0.0f);
            if (s->timer_ticks>0) s->timer_ticks=(int16_t)(s->timer_ticks+(s->timer_paused ? (int16_t)(s->timer_reference-now) : (int16_t)(now-s->timer_reference)));
            break;
        }
        break;
    }
    case CAMP_WAKE: {
        /* hs_runtime.c hs_wake: a thread whose sleep_until is not NONE gets sleep_until = 0, which starts a dormant script (sleep_until NONE-1) and
         * ends the sleep or sleep_until it is in (the top frame is popped when it is a sleep_until call, :1488-1503). A thread that is not sleeping
         * (running, or finished: sleep_until NONE) is left alone, and a wake is never queued, so a wake that finds nothing asleep is lost. A track
         * waiting on an instruction (WAIT = sleep_until, DELAY = sleep) is asleep; one at an event or past its END is not. */
        uint32_t t=event->arg;
        if (event->aux==1) {   /* PARK: (sleep -1 <script>) of another thread: it sleeps until a wake, the dormant bit the snapshot and the VMU save already carry (MAP_STARTS P4) */
            if (t<c->track_count) bit_set(c->state.dormant,t,1);
        } else if (t<c->track_count) {
            /* hs_wake (:1468-1509): a parked thread (_hs_thread_sleeping_bit, set by the sleep of another thread, which keeps previous_sleep_until) gets its previous sleep back and the flag cleared: it does NOT
             * end the sleep it was in (b40 general_save, parked at its (sleep -1), swallows the first wake). The port's dormant bit is that flag for a parked thread and the start gate for a dormant script. */
            if (bit_get(c->state.dormant,t)) bit_set(c->state.dormant,t,0);
            else if (track_runs(c,t)) {
                const campaign_instruction_t *in=c->instructions+c->state.pc[t];
                if (in->op==CAMP_OP_WAIT || in->op==CAMP_OP_DELAY) {
                    ++c->state.pc[t]; c->state.wait[t]=0; c->state.delay_target[t]=-1;
                }
            }
        }
        break;
    }
    case CAMP_DOOR:
        /* Only writes that are certain at ack time: power is immediate (devices.c device_set_power) and a snap sets the
         * position. A desired position (aux 0, 4) is a group target the runtime eases toward; the real position comes back
         * from the device write-back every frame. aux 2 (operates automatically) is device state, not campaign state. */
        if (event->aux==CAMP_DOOR_POWER) c->state.door_power[event->arg]=event->value;
        else if (event->aux==CAMP_DOOR_POSITION_IMMEDIATE) c->state.door_position[event->arg]=event->value;
        else if (event->aux==CAMP_DOOR_GROUP_IMMEDIATE)
            for (i=0;i<c->door_count;++i)
                if (c->doors[i].position_group==event->arg) c->state.door_position[c->doors[i].object_name]=event->value;
        break;
    case CAMP_DIALOGUE: case CAMP_SOUND_AT: {
        const uint32_t tag=event->type==CAMP_SOUND_AT ? event->arg&0xffffu : event->arg;   /* #191: CAMP_SOUND_AT keeps the tag in the low 16 bits */
        float duration=0;
        unsigned slot=0,j;
        for (i=0;i<c->predicate_count;++i)
            if (c->predicates[i].op==CAMP_P_SOUND_TIME && c->predicates[i].arg==tag) { duration=c->predicates[i].value; break; }
        for (j=0;j<32;++j) {
            if (c->state.sound_tags[j]==tag) { slot=j; break; }
            if (c->state.sound_remaining[j]<=0) slot=j;
        }
        c->state.sound_tags[slot]=tag;
        c->state.sound_remaining[slot]=duration;
        break;
    }
    case CAMP_OBJECT:
        if (event->aux==CAMP_OBJECT_PVS_SET || event->aux==CAMP_OBJECT_PVS_CLEAR) {   /* F103a: one activating object, a set replaces it (objects.c:550, :575) */
            c->state.pvs_object=(uint16_t)(event->aux==CAMP_OBJECT_PVS_SET && event->arg<CAMPAIGN_MAX_OBJECTS ? event->arg+1u : 0u);
            break;
        }
        if (event->arg<CAMPAIGN_MAX_OBJECTS) {
            bit_set(c->state.object_touched,event->arg,1);
            bit_set(c->state.object_alive,event->arg,event->aux==CAMP_OBJECT_CREATE);
        }
        break;
    case CAMP_CONVERSATION:
        if (event->arg<CAMPAIGN_MAX_CONVERSATIONS) {
            if (event->aux==0) { if (CAMP_CONV_STATUS(c->state.conv_status[event->arg])!=5) c->state.conv_status[event->arg]=(uint8_t)((c->state.conv_status[event->arg]&~7u)|1u); }   /* the level may have set 5; bits 3..7: the variant seed */
            else if (event->aux==1 && CAMP_CONV_STATUS(c->state.conv_status[event->arg])==1) c->state.conv_status[event->arg]=(uint8_t)((c->state.conv_status[event->arg]&~7u)|6u);
        }
        break;
    case CAMP_HELP:
        if (event->aux==CAMP_HELP_SHOW) c->state.help_show=event->arg!=0;
        else if (event->aux==CAMP_HELP_FLASH) c->state.help_flash=event->arg!=0;
        else if (event->aux==CAMP_HELP_TEXT) { if (c->state.help_show) c->state.help_message=(int32_t)event->arg; }
        else if (event->aux==CAMP_ACTION_RESET) c->state.action_flags=0;
        break;
    case CAMP_ACTOR:
        if (event->aux==CAMP_ACTOR_DESTROY) {   /* object_delete of the unit: gone like an ai_erase of that one unit (CAMP_ERASE below) */
            int victim=campaign_nth_living_spawn(c,event->arg,(uint32_t)event->value);
            if (victim>=0) {
                bit_set(c->state.spawn_active,(uint32_t)victim,0);
                c->state.spawn_body_vitality[victim]=0.0f;
            }
            break;
        }
        if (event->aux==CAMP_ACTOR_SEAT) break;   /* #365: the level seats the units (no script state) */
        if (event->aux==CAMP_ACTOR_FLASHLIGHT) {   /* the object list of the units living now; a later ai_place clears it (the fresh unit's flags) */
            for (i=0;i<c->spawn_count;++i) if (campaign_spawn_matches(c->spawns+i,event->arg) && campaign_spawn_alive(c,i)) {
                if (event->value!=0.0f) c->state.spawn_flags[i]|=CAMPAIGN_SPAWN_F_FLASHLIGHT;
                else c->state.spawn_flags[i]&=(uint8_t)~CAMPAIGN_SPAWN_F_FLASHLIGHT;
            }
            break;
        }
        for (i=0;i<c->spawn_count;++i) if (campaign_spawn_matches(c->spawns+i,event->arg)) {
            uint8_t *flags=c->state.spawn_flags+i;
            if (event->aux==CAMP_ACTOR_INVULNERABLE) *flags|=CAMPAIGN_SPAWN_F_INVULNERABLE;
            else if (event->aux==CAMP_ACTOR_VULNERABLE) *flags&=(uint8_t)~CAMPAIGN_SPAWN_F_INVULNERABLE;
            else if (event->aux==CAMP_ACTOR_NO_DROP) *flags|=CAMPAIGN_SPAWN_F_NO_DROP;
            else { *flags|=CAMPAIGN_SPAWN_F_HEALTH; c->state.spawn_health[i]=event->value; }
        }
        break;
    case CAMP_SPAWN: case CAMP_ERASE: case CAMP_KILL:
        for (i=0;i<c->spawn_count;++i) if (campaign_spawn_matches(c->spawns+i,event->arg)) {
            if (event->type==CAMP_KILL) campaign_set_dead(c,i);
            else if (event->type==CAMP_SPAWN) {
                if (i>=campaign_package_spawns(c)) continue;   /* a runtime row is made by its parent's destruction, never by ai_place (campaign.h) */
                if (c->spawns[i].flags&CAMPAIGN_SPAWN_DISABLED) continue;   /* editor-disabled: never placed, never counted */
                if (c->state.difficulty<4 && (c->spawns[i].flags>>(CAMPAIGN_SPAWN_SKIP_SHIFT+c->state.difficulty)&1u)) continue;   /* not placed on this difficulty (encounters.c:2205) */
                if ((c->spawns[i].flags&CAMPAIGN_SPAWN_NAMED_MASK) && (event->arg>>30)!=3) continue;   /* a named biped is made by its object_create, not by the ai_place of its encounter */
                if (!bit_get(c->state.spawn_active,i) || bit_get(c->state.spawn_dead,i)) {
                    c->state.spawn_body_vitality[i]=1.0f;
                    c->state.spawn_flags[i]=0;   /* a freshly placed unit carries none of the old object flags */
                    if (i<CAMPAIGN_MAX_SPAWNS) c->landing[i]=0;   /* ... and starts at its start position (P-A5 dropship interim) */
                    if (c->state.spawn_original_count[i]<UINT16_MAX)
                        ++c->state.spawn_original_count[i];
                }
                bit_set(c->state.spawn_dead,i,0);
                bit_set(c->state.spawn_active,i,1);
            } else {
                bit_set(c->state.spawn_active,i,0);
                c->state.spawn_body_vitality[i]=0.0f;
            }
        }
        break;
    default: break;
    }
    if (c->pending_track!=CAMPAIGN_NONE) {
        ++c->state.pc[c->pending_track];
        c->state.wait[c->pending_track]=0;
        c->state.delay_target[c->pending_track]=-1;
    }
    c->pending_valid=0;
    return 0;
}

void campaign_save(const campaign_t *c, campaign_snapshot_t *out) { *out=c->state; }

int campaign_restore(campaign_t *c, const campaign_snapshot_t *saved) {
    uint32_t i;
    if (!c->storage || saved->generation!=c->package_id || saved->bsp>=CAMPAIGN_MAX_BSPS || saved->stage>3 ||
        saved->difficulty>3 || saved->status>CAMP_FINISHED) return -1;
    for (i=0;i<c->track_count;++i)
        if (saved->pc[i]<c->tracks[i].start || saved->pc[i]>=c->tracks[i].start+c->tracks[i].count ||
            !finite_float(saved->wait[i]) || saved->wait[i]<0 || !finite_float(saved->delay_target[i]) || saved->delay_target[i]<-1) return -1;
    for (i=0;i<c->track_count;++i)   /* only a dormant script, or a thread some script parks (CAMP_WAKE aux 1), can be asleep in this way */
        if (bit_get(saved->dormant,i) && !(c->tracks[i].gate&CAMPAIGN_TRACK_DORMANT) && !bit_get(c->parkable,i)) return -1;
    for (i=c->track_count;i<CAMPAIGN_MAX_TRACKS;++i) if (bit_get(saved->dormant,i)) return -1;
    for (i=0;i<c->global_count;++i) if (!finite_float(saved->globals[i])) return -1;
    for (i=0;i<32;++i) if (!finite_float(saved->sound_remaining[i]) || saved->sound_remaining[i]<0) return -1;
    for (i=0;i<c->spawn_count;++i)
        if (!finite_float(saved->spawn_body_vitality[i]) || saved->spawn_body_vitality[i]<0.0f ||
            saved->spawn_body_vitality[i]>1.0f) return -1;
    for (i=0;i<CAMPAIGN_MAX_OBJECTS;++i)
        if (!finite_float(saved->door_position[i]) || !finite_float(saved->door_power[i]) ||
            saved->door_position[i]<0 || saved->door_position[i]>1 || saved->door_power[i]<0 || saved->door_power[i]>1) return -1;
    if (saved->help_message<-1 || saved->help_message>255) return -1;
    for (i=0;i<c->spawn_count;++i) if (!finite_float(saved->spawn_health[i])) return -1;
    const uint32_t seed=c->state.random_seed;   /* #359: the seed is random_math_globals (random_math.c:76-101), outside the game state: a revert or a load draws on from it */
    c->state=*saved;
    c->state.random_seed=seed;
    campaign_dynamic_rebuild(c,&c->state);   /* the runtime rows are what the state says (campaign.h) */
    memset(c->landing,0,sizeof(c->landing));   /* the P-A5 dropship interim is not saved: a restored squad is at its start */
    if (c->state.status==CAMP_CINEMATIC) c->state.status=CAMP_PLAYING; /* Unacknowledged scene replays. */
    c->pending_valid=0;
    c->error[0]=0;
    return 0;
}

static uint32_t mix_expr(uint32_t h, const campaign_t *c, uint32_t start, uint32_t count) {   /* an expression by content, not by where it sits */
    for (uint32_t i=start;i<start+count && i<c->predicate_count;++i) { const campaign_predicate_t *p=c->predicates+i; h=mix32(mix32(h,p->op),p->arg); h=mixf(h,p->value); }
    return mix32(h,count);
}

/* #391 R2: a track's code, the jumps as offsets in the track and the expressions by content (an edit in another track moves neither). */
uint32_t campaign_track_hash(const campaign_t *c, uint32_t track) {
    if (track>=c->track_count) return 0;
    const campaign_track_t *t=c->tracks+track;
    uint32_t h=mix32(2166136261u,t->count);
    for (uint32_t j=t->start;j<t->start+t->count;++j) {
        const campaign_instruction_t *in=c->instructions+j;
        h=mixf(mix32(h,in->op),in->value);
        switch (in->op) {
        case CAMP_OP_WAIT: h=mix_expr(mix32(h,in->c),c,in->a,in->b); break;
        case CAMP_OP_DELAY: h=mix_expr(h,c,in->a,in->b); break;
        case CAMP_OP_SET: h=mix_expr(mix32(h,in->a),c,in->b,in->c); break;
        case CAMP_OP_EVENT: h=mix32(mix32(mix32(h,in->a),in->b),in->c); break;
        case CAMP_OP_BRANCH: h=mix32(mix_expr(h,c,in->a,in->b),in->c-t->start); break;
        case CAMP_OP_JUMP: h=mix32(h,in->a-t->start); break;
        case CAMP_OP_SWITCH: {
            h=mix_expr(h,c,in->a,in->b);
            const uint32_t n=(uint32_t)c->predicates[in->a].value;
            for (uint32_t k=0;k<=n;++k) h=mix32(h,(c->predicates[in->c+k/2u].arg>>(16u*(k&1u))&0xffffu)-t->start);
            break;
        }
        default: break;
        }
    }
    return h;
}

void campaign_resume_prepare(const campaign_t *c, const campaign_snapshot_t *s, campaign_resume_t *r) {
    memset(r,0,sizeof(*r));
    r->table_key=c->table_key; r->valid=c->table_key!=0;
    for (uint32_t t=0;t<c->track_count && r->valid;++t) {
        const campaign_track_t *tr=c->tracks+t;
        const uint32_t pc=s->pc[t];
        if (pc<tr->start || pc>=tr->start+tr->count) r->valid=0;   /* campaign_restore refuses it too */
        else if (pc+1u==tr->start+tr->count && c->instructions[pc].op==CAMP_OP_END) bit_set(r->at_end,t,1);
        else if (pc!=tr->start || s->wait[t]!=0.0f || s->delay_target[t]!=-1.0f) { bit_set(r->live,t,1); r->rel[t]=(uint16_t)(pc-tr->start); r->hash[t]=campaign_track_hash(c,t); }   /* part way, or timing its first statement */
    }
}

int campaign_resume_remap(const campaign_t *c, campaign_snapshot_t *s, const campaign_resume_t *r) {
    if (!r->valid || !c->table_key || r->table_key!=c->table_key) return -1;
    uint32_t sites[CAMPAIGN_RANDOM_SITES / 32]={0};   /* the begin_random sites of the tracks part way through: their run masks stay */
    for (uint32_t t=0;t<c->track_count;++t) {
        const campaign_track_t *tr=c->tracks+t;
        if (bit_get(r->live,t)) {
            if (r->hash[t]!=campaign_track_hash(c,t) || r->rel[t]>=tr->count) {
                if (r->rel[t]) return -1;
                s->pc[t]=tr->start; s->wait[t]=0; s->delay_target[t]=-1;   /* its first statement changed: it starts it again */
                continue;
            }
            for (uint32_t j=tr->start;j<tr->start+tr->count;++j)
                if (c->instructions[j].op==CAMP_OP_SWITCH && c->predicates[c->instructions[j].a].arg<CAMPAIGN_RANDOM_SITES) bit_set(sites,c->predicates[c->instructions[j].a].arg,1);
            s->pc[t]=tr->start+r->rel[t];
        } else if (bit_get(r->at_end,t)) {
            if (c->instructions[tr->start+tr->count-1u].op!=CAMP_OP_END) return -1;
            s->pc[t]=tr->start+tr->count-1u;
        } else { s->pc[t]=tr->start; s->wait[t]=0; s->delay_target[t]=-1; }
    }
    for (uint32_t k=0;k<CAMPAIGN_RANDOM_SITES;++k) if (!bit_get(sites,k)) s->random_mask[k]=0;
    s->generation=c->package_id;
    return 0;
}

void campaign_object_end(campaign_t *c, uint32_t name) {
    if (name>=CAMPAIGN_MAX_OBJECTS) return;
    bit_set(c->state.object_touched,name,1);
    bit_set(c->state.object_alive,name,0);
}

void campaign_object_keep(campaign_t *c, uint32_t name) {
    if (name>=CAMPAIGN_MAX_OBJECTS) return;
    bit_set(c->state.object_touched,name,1);
    bit_set(c->state.object_alive,name,1);
}

int campaign_object_alive(const campaign_t *c, uint32_t name, int initially) {
    if (name>=CAMPAIGN_MAX_OBJECTS || !bit_get(c->state.object_touched,name)) return initially;
    return bit_get(c->state.object_alive,name)!=0;
}

void campaign_note_actions(campaign_t *c, uint32_t bits) { c->state.action_flags|=bits&(CAMP_ACT_PRIMARY|CAMP_ACT_GRENADE|CAMP_ACT_JUMP|CAMP_ACT_ACTION|CAMP_ACT_ZOOM|CAMP_ACT_LOOK_ALL|CAMP_ACT_ACCEPT|CAMP_ACT_BACK); }

static const campaign_point_t *start_point_named(const campaign_t *c, const char *format, unsigned bsp) {
    uint32_t i;
    char name[32];
    snprintf(name,sizeof(name),format,bsp);
    for (i=0;i<c->point_count;++i) if (!strcmp(c->points[i].name,name)) return c->points+i;
    return NULL;
}

#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
/* F-MP-CONSOLE-ID offset: 22,972 B of MP ELF BSS moves to heap, only for this campaign load check. Never runs in a match. */
#define OPENING_PROBE probe_heap
static uint32_t opening_bsp_on(campaign_t *c, int *headless, campaign_snapshot_t *probe_heap) {
#else
#define OPENING_PROBE (&probe)
uint32_t campaign_opening_bsp(campaign_t *c, int *headless) {
    static campaign_snapshot_t probe;   /* big: static, not on the SH-4 stack */
#endif
    int plain = 1;
    if (headless) *headless = 0;
    if (!c->storage) return CAMPAIGN_NONE;
    const campaign_point_t *start = campaign_start_point(c, 0);
    float player[3] = { 0.0f, 0.0f, 0.0f };
    if (start) memcpy(player, start->pos, sizeof(player));
    campaign_save(c, OPENING_PROBE);
    const uint32_t first = c->state.bsp, difficulty = c->state.difficulty;
    uint32_t target = CAMPAIGN_NONE, result = CAMPAIGN_NONE, pre_spawn[8], pre_spawns = 0;
    int done = 0, in_place = 0;
    for (unsigned tick = 0; tick < CAMPAIGN_OPENING_TICKS && !done; tick++) {
        campaign_update(c, 1.0f / 30.0f, player);
        int raised = 0;
        for (const campaign_event_t *e; !done && (e = campaign_event(c)) != NULL;) {
            const uint32_t id = e->id;
            raised = 1;
            switch (e->type) {
            case CAMP_BSP:
                if (target != CAMPAIGN_NONE) { done = 1; break; }   /* a second switch: not an opening this rule knows */
                target = e->arg;
                for (uint32_t k = 0; k < pre_spawns && !done; k++)   /* the rows placed before the switch must belong to the BSP it goes to: they are placed while it is the one loaded */
                    for (uint32_t i = 0; i < c->spawn_count; ++i)
                        if (campaign_spawn_matches(c->spawns + i, pre_spawn[k]) && c->spawns[i].bsp != target) { done = 1; break; }
                break;
            case CAMP_MOVIE:
                if (target != CAMPAIGN_NONE && target != first) result = target;
                else if (target == CAMPAIGN_NONE && c->opening_in_place) in_place = 1;
                done = 1;
                break;
            case CAMP_AI: if (!c->opening_in_place || e->value != (float)CAMP_AI_OP_SPAWN_ACTOR) done = 1; break;   /* level.c campaign_headless_opening runs it: campaign state and the AI table, no level */
            case CAMP_TELEPORT:   /* the player placed in a BSP: only inside the one the opening switches to (or no BSP named) */
                if (e->arg >= c->point_count || (c->points[e->arg].bsp != CAMPAIGN_NONE && (target == CAMPAIGN_NONE || c->points[e->arg].bsp != target))) done = 1;   /* the headless pump (level.c) also refuses a point naming another BSP than the one the level starts in */
                break;
            case CAMP_SPAWN:
                if (target == CAMPAIGN_NONE) { if (pre_spawns >= 8) done = 1; else pre_spawn[pre_spawns++] = e->arg; }
                break;
            case CAMP_MUSIC: case CAMP_PLAYER: plain = 0; break;   /* level-independent for the BSP choice, but the headless pump does not apply them */
            case CAMP_SCREEN: if (e->aux == CAMP_SCREEN_TITLE) plain = 0; break;
            case CAMP_CAMERA: if (e->aux != CAMP_CAMERA_CINEMATIC && e->aux != CAMP_CAMERA_CONTROL && e->aux != CAMP_CAMERA_SKIP) plain = 0; break;
            case CAMP_CHECKPOINT: case CAMP_WAKE: break;
            default: done = 1; break;   /* anything else (a wait on the level, a door, an actor order...): not a plain opening */
            }
            if (campaign_ack(c, id) < 0) done = 1;
        }
        if (!raised && target == CAMPAIGN_NONE && !c->opening_in_place) done = 1;   /* a quiet tick before the switch: a wait on something the level answers; the real run would stand in the start BSP meanwhile */
    }
    if (campaign_restore(c, OPENING_PROBE) < 0) { campaign_start(c, difficulty); return CAMPAIGN_NONE; }   /* never leave the probe's state behind */
    if (headless) *headless = (result != CAMPAIGN_NONE || in_place) && plain;
    return result;
}
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
uint32_t campaign_opening_bsp(campaign_t *c, int *headless) {
    campaign_snapshot_t *probe = malloc(sizeof *probe);
    if (headless) *headless = 0;
    if (!probe) return CAMPAIGN_NONE;   /* same answer as a campaign with no opening rule */
    const uint32_t result = opening_bsp_on(c, headless, probe);
    free(probe);
    return result;
}
#endif

int campaign_quiet_ack(campaign_t *c, const campaign_event_t *e) {
    const int over = e->type == CAMP_MOVIE || (e->type == CAMP_CAMERA && e->aux == CAMP_CAMERA_CINEMATIC && !e->arg);
    switch (e->type) {
    case CAMP_MOVIE: case CAMP_BSP: case CAMP_TELEPORT: case CAMP_CHECKPOINT: case CAMP_DIALOGUE: case CAMP_SOUND_AT: case CAMP_TUTORIAL:
    case CAMP_RUMBLE_SET: case CAMP_RUMBLE_START: case CAMP_RUMBLE_STOP: case CAMP_EFFECT: case CAMP_HELP: case CAMP_CONVERSATION: case CAMP_SCREEN:
    case CAMP_SHAKE: case CAMP_PLAYER: case CAMP_CAMERA: case CAMP_CHOREO: case CAMP_ANIM: break;
    default: return 0;
    }
    const uint32_t bsp = c->state.bsp;
    if (campaign_ack(c, e->id) < 0) return -1;
    c->state.bsp = bsp;
    c->state.transition_latch = 0;
    return over ? 2 : 1;
}

const campaign_point_t *campaign_start_point(const campaign_t *c, unsigned bsp) { return start_point_named(c,"__start_%u",bsp); }

const campaign_point_t *campaign_start_alt(const campaign_t *c, unsigned bsp) { return start_point_named(c,"__startalt_%u",bsp); }

const char *campaign_bsp_name(unsigned map, unsigned bsp) {
    static const char *a10[]={"a10a","a10b","a10c","a10d","a10e","a10f","a10g"};   /* the gameplay sections: a10_space and x10hangar are cutscene sets */
    static const char *a30[]={"a30_a","a30_b"};
    static const char *a50[]={"a50_exterior","a50_muster","a50_hangar","a50_control"};   /* work item J1: the scenario's four structure BSPs in index order */
    static const char *b30[]={"b30a","b30b"};   /* work item K1: the scenario's two structure BSPs in index order */
    static const char *b40[]={"b40_a","b40_b","b40_c","b40_a1","b40_a2","b40_a3","b40_b1","b40_b2","b40_b3","b40_b4","b40_b5","b40_c1","b40_c2"};   /* work item L1: the scenario's 13 structure BSPs in index order (src/map.c) */
    static const char *c40[]={"c40_a","c40_b","c40_c","c40_a1","c40_a2","c40_a3","c40_b1","c40_b2","c40_b3","c40_b4","c40_b5","c40_c1","c40_c2"};   /* disc 2 bring-up: the scenario's 13 structure BSPs in index order (src/map.c) */
    static const char *d20[]={"d20_start","d20_exterior","d20_muster","d20_hangar","d20_control"};
    static const char *c10[]={"c10_exteriora","c10_interiora","c10_interiorb","c10_interiorc","c10_interiord","c10_exteriorb"};
    static const char *c20[]={"c20_1","c20_2","c20_3","c20_4"};
    static const char *d40[]={"d40a","d40b","d40c","d40d","d40e","d40f","d40g","d40h","d40_terrain"};   /* d40_space (9) is not converted: no switch to it compiles (campaign_maps/d40.py) */
    if (map==0) return bsp<7 ? a10[bsp] : NULL;
    if (map==1) return bsp<2 ? a30[bsp] : NULL;
    if (map==2) return bsp<4 ? a50[bsp] : NULL;
    if (map==3) return bsp<2 ? b30[bsp] : NULL;
    if (map==4) return bsp<13 ? b40[bsp] : NULL;
    if (map==5) return bsp<6 ? c10[bsp] : NULL;
    if (map==6) return bsp<4 ? c20[bsp] : NULL;
    if (map==7) return bsp<13 ? c40[bsp] : NULL;
    if (map==8) return bsp<5 ? d20[bsp] : NULL;
    if (map==9) return bsp<9 ? d40[bsp] : NULL;
    return NULL;
}

#ifndef SERIAL_VERBOSE
#define SERIAL_VERBOSE 0   /* the Makefile passes it (a PARITYTEST image 1); serial_tier.h's default */
#endif
/* #121 (Lead 2026-11-08, DEPARTURE: developer tool, OpenCE has none): a PARITYTEST image adds HATCH after FINAL; a release / tester image (SERIAL_VERBOSE 0) has the 6 rows only. */
#define SECTION_ROWS (CAMPAIGN_SECTIONS + SERIAL_VERBOSE)
unsigned campaign_section_count(unsigned map) { return map==0 ? SECTION_ROWS : map>=1 && map<=9 ? 1 : 0; }

/* flag: the point at the middle of the first trigger volume the segment's mission thread waits on (a10.py SECTION_TRIGGERS; the scenario's cheat_* flags lie
 * 4 to 23 wu past it); volume: that volume's name, which level.c settles the player's feet inside (the middle can be a wall). */
static const struct { const char *label, *flag, *volume; unsigned stage; } sections[SECTION_ROWS] = {
    { "BEGINNING", NULL, NULL, 0 },
    { "BRIDGE", "__section_1", "bridge_trigger_1", 1 },
    { "AIRLOCK", "__section_2", "bsp1,2", 2 },
    { "LIFEPOD", "__section_3", "lifepod_1_trigger_1", 2 },
    { "TUNNEL", "__section_4", "tunnel_trigger_close", 2 },
    { "FINAL", "__section_5", "bsp5,6", 2 },
#if SERIAL_VERBOSE
    { "HATCH", NULL, NULL, 2 },   /* hatch_point below */
#endif
};
#if SERIAL_VERBOSE
/* HATCH: a10f (BSP 5), 2.5 wu out from the Jeffrey tube hatch (bsp5_door at -54.79, -19.51, 2.04; its corridor runs along y, the room on +y), on the door's line, facing it (yaw -pi/2),
 * so Parity sees the hatch at once (#121 hatch banks). the nearest oxy tank's box (scenery:138) 0.64 wu to the side, the corridor to the door free. */
static const campaign_point_t hatch_point = { "__section_hatch", { -54.79f, -17.01f, 2.04f }, -1.5707964f, 0.0f, 5u };
#endif

const char *campaign_section_name(unsigned section) { return section < SECTION_ROWS ? sections[section].label : "?"; }

const campaign_volume_t *campaign_section_volume(const campaign_t *c, unsigned section) {
    if (!c->storage || section == 0 || section >= SECTION_ROWS || (SERIAL_VERBOSE && !sections[section].volume) || !(c->flags & CAMPAIGN_FLAG_A10_STAGES)) return NULL;
    for (uint32_t i = 0; i < c->volume_count; ++i)
        if (!strncmp(c->volumes[i].name, sections[section].volume, 32)) return c->volumes + i;
    return NULL;
}

static void finish_track(campaign_t *c, const char *name) {
    for (uint32_t i = 0; i < c->track_count; ++i)
        if (!strncmp(c->tracks[i].name, name, 32) && c->tracks[i].count) c->state.pc[i] = c->tracks[i].start + c->tracks[i].count - 1;   /* the END instruction */
}

static void wake_track(campaign_t *c, const char *name) {   /* CAMP_WAKE of a dormant track by name (hs_runtime.c hs_wake) */
    for (uint32_t i = 0; i < c->track_count; ++i)
        if (!strncmp(c->tracks[i].name, name, 32) && bit_get(c->state.dormant, i)) bit_set(c->state.dormant, i, 0);
}

int campaign_end_opening(campaign_t *c) {
    if (!c->storage || !(c->flags & CAMPAIGN_FLAG_A10_STAGES)) return 0;
    for (uint32_t i = 0; i < c->track_count; ++i)
        if (!strncmp(c->tracks[i].name, "dc_opening", 32) && c->tracks[i].count) {
            if (c->state.pc[i] == c->tracks[i].start + c->tracks[i].count - 1) return 0;   /* already at its END */
            finish_track(c, "dc_opening"); wake_track(c, "x10_post");   /* as campaign_begin_at: the doors x10_post creates */
            return 1;
        }
    return 0;
}

const campaign_point_t *campaign_begin_at(campaign_t *c, unsigned section) {
    if (!c->storage || section == 0 || section >= SECTION_ROWS || !(c->flags & CAMPAIGN_FLAG_A10_STAGES)) return NULL;   /* the sections are a10's developer teleports; a30 has only its beginning */
    const campaign_point_t *p = NULL;
#if SERIAL_VERBOSE
    if (!sections[section].flag) p = &hatch_point;   /* HATCH: no scenario flag, the fixed point */
#endif
    for (uint32_t i = 0; !p && i < c->point_count; ++i)
        if (!strcmp(c->points[i].name, sections[section].flag)) { p = c->points + i; break; }
    if (!p || p->bsp == CAMPAIGN_NONE) return NULL;
    c->state.stage = sections[section].stage;
    c->state.objective = c->state.stage >= 2 ? 27 : 26;   /* mission_a10 hud_set_objective_text: obj_escape after the bridge, else obj_bridge */
    c->state.globals[CAMPAIGN_GLOBAL_STAGE] = (float)c->state.stage;
    c->state.bsp = p->bsp;
    finish_track(c, "dc_opening");   /* movie, cryo tutorial, first objective */
    wake_track(c, "x10_post");       /* dc_opening wakes it right after the movie (mission_a10); it creates the doors the scenario does not place automatically */
    if (c->state.stage >= 2) finish_track(c, "dc_bridge");
    return p;
}
