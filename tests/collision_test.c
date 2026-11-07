/* Host test for src/collision.c:  gcc -O2 -Dmemalign\(a,n\)=malloc\(n\) -Isrc tests/collision_test.c src/collision.c -lm -o collision_test
 * ./collision_test assets_build/a10/bsp/a10a.dcc  x y z(eye)   (defaults: a10a start position) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "collision.h"

#define NONE_ 0xFFFFFFFFu
#define LEAF_ 0x80000000u
static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

/* Corridor x>=0 has a 0.65-wu ceiling and optional 0.08-wu step.
 * Standing body is 0.70 wu tall (OpenCE cyborg); crouching body is 0.50 wu tall. */
static int write_tunnel(const char *path, float step) {
    const uint32_t header[4]={0x42434344u,2,4,4}; /* DCCB */
    const uint32_t nodes[4][3]={
        {0,0xffffffffu,1}, {1,0x80000000u,2},
        {2,0xffffffffu,3}, {3,0x80000000u,0xffffffffu}
    };
    const float planes[4][4]={{0,0,1,0},{1,0,0,0},{0,0,1,step},{0,0,1,.65f}};
    FILE *file=fopen(path,"wb");
    if(!file) return -1;
    int okay=fwrite(header,1,sizeof(header),file)==sizeof(header) &&
             fwrite(nodes,1,sizeof(nodes),file)==sizeof(nodes) &&
             fwrite(planes,1,sizeof(planes),file)==sizeof(planes);
    if(fclose(file)!=0) okay=0;
    return okay?0:-1;
}

static void crouch_regression(const char *program_path) {
    char path[1024];
    if(snprintf(path,sizeof(path),"%s.crouch-test.dcc",program_path)>=(int)sizeof(path)) {
        CHECK(0,"test executable path too long");return;
    }
    CHECK(write_tunnel(path,0)==0,"write low-ceiling fixture");
    if(coll_load(path)<0) { CHECK(0,"load low-ceiling fixture");remove(path);return; }
    const float start[3]={-1,0,COLL_RADIUS+.002f}, end[3]={1,0,COLL_RADIUS+.002f};
    const float solid[3]={0,0,-1};
    CHECK(coll_point_leaf(start)==0 && coll_point_leaf(end)==0,"empty leaf lookup failed");
    CHECK(coll_point_leaf(solid)==-1,"solid point returned a leaf");
    const float move[3]={2,0,0};
    coll_trace_t standing,crouched;
    CHECK(coll_trace_body(start,end,&standing),"standing body entered low tunnel");
    CHECK(!coll_trace_body_height(start,end,COLL_CROUCH_HEAD,&crouched),"crouched body blocked by low tunnel");
    CHECK(standing.fraction<.51f && crouched.fraction==1,"wrong tunnel trace fractions");
    float walk[3];memcpy(walk,start,sizeof(walk));
    CHECK(!coll_slide_height(walk,move,COLL_CROUCH_HEAD),"crouched slide blocked in low tunnel");
    CHECK(walk[0]>.99f,"crouched slide did not cross tunnel entrance");
    float from[3]={walk[0],walk[1],walk[2]+COLL_CROUCH_HEAD};
    float to[3]={walk[0],walk[1],walk[2]+COLL_HEAD};
    CHECK(coll_trace(from,to,COLL_RADIUS,&standing) && standing.normal[2]<-.9f,"uncrouch missed low ceiling");
    from[0]=to[0]=-1;
    CHECK(!coll_trace(from,to,COLL_RADIUS,&standing),"uncrouch blocked outside tunnel");
    memcpy(walk,start,sizeof(walk));
    CHECK(coll_slide(walk,move) && walk[0]<.1f,"standing slide bypassed low ceiling");
    coll_free();
    CHECK(coll_point_leaf(start)==-1,"unloaded BSP returned a leaf");

    CHECK(write_tunnel(path,.08f)==0,"write lip/ceiling fixture");
    CHECK(coll_load(path)==0,"load lip/ceiling fixture");
    /* K2: coll_slide_height has NO step-up (it redid a blocked move COLL_STEP higher; OpenCE has no step code: src/bipmove.c climbs a lip with its edge cylinders). A 0.08 wu lip
     * across the corridor is a wall for this fallback slide, crouched or standing, and the move ends against it (not on top of it). */
    memcpy(walk,start,sizeof(walk));
    CHECK(coll_slide_height(walk,move,COLL_CROUCH_HEAD) && walk[0]<.1f && walk[2]<.25f,"a 0.08 wu lip is a wall for the crouched slide (no step-up): x%.3f z%.3f",walk[0],walk[2]);
    memcpy(walk,start,sizeof(walk));
    CHECK(coll_slide(walk,move) && walk[0]<.1f && walk[2]<.25f,"a 0.08 wu lip is a wall for the standing slide (no step-up): x%.3f z%.3f",walk[0],walk[2]);
    coll_free();
    CHECK(remove(path)==0,"remove synthetic collision fixture");
}

static void sheet_regression(const char *program_path) {
    char path[1024];
    snprintf(path,sizeof(path),"%s.sheet-test.dcc",program_path);
    const uint32_t header[]={0x42434344u,3,1,1};
    const uint32_t node[]={0,0x80000000u,0x80000000u,0};
    const float plane[]={0,0,1,0};
    const uint32_t count[]={1,0,0,0};
    const float sheet[]={-1,-1,0, 2,0,0, 0,2,0, 0,0,1,0, -1,-1,0, 1,1,0, 0};
    FILE *f=fopen(path,"wb");
    CHECK(f!=NULL,"open thin-sheet fixture");
    if(!f) return;
    fwrite(header,sizeof(header),1,f);fwrite(node,sizeof(node),1,f);
    fwrite(plane,sizeof(plane),1,f);fwrite(count,sizeof(count),1,f);fwrite(sheet,sizeof(sheet),1,f);fclose(f);
    CHECK(coll_load(path)==0,"load thin-sheet fixture");
    float a[]={-.3f,-.3f,1}, b[]={-.3f,-.3f,-1};
    coll_trace_t t;
    CHECK(coll_trace(a,b,.2f,&t) && fabsf(t.fraction-.399f)<.001f && t.normal[2]>.99f,"sphere lands on sheet");
    CHECK(coll_trace(b,a,.2f,&t) && t.normal[2]<-.99f,"sheet blocks underside");
    CHECK(coll_trace(a,b,0,&t) && fabsf(t.fraction-.499f)<.001f,"point hits thin sheet");
    a[0]=b[0]=a[1]=b[1]=.8f;
    CHECK(!coll_trace(a,b,0,&t),"triangle bounds do not create phantom floor");
    a[0]=b[0]=a[1]=b[1]=-.3f; b[2]=a[2];b[0]=.3f;
    CHECK(!coll_trace(a,b,.2f,&t),"parallel motion above sheet stays clear");
    coll_free();remove(path);
}

/* coll_set_extra: the hook runs once per coll_trace (re-entry through coll_trace is guarded), never from coll_model_trace,
 * and the nearer of BSP and hook wins. */
static int hook_calls;
static float hook_fraction;
static int hook(const float a[3], const float b[3], float radius, coll_trace_t *t) {
    coll_trace_t inner;
    (void)radius;
    hook_calls++;
    coll_trace(a, b, radius, &inner);
    t->fraction = hook_fraction; t->normal[0] = 1; t->normal[1] = t->normal[2] = 0;
    return hook_fraction < 1;
}

static void hook_regression(const char *program_path) {
    /* DCCB v3 unit box 0..1 as a collision model: six outward planes chained by their back sides */
    static uint32_t blob[52] __attribute__((aligned(16)));
    const uint32_t header[4] = { 0x42434344u, 3, 6, 6 };
    const float planes[6][4] = { {1,0,0,1}, {-1,0,0,0}, {0,1,0,1}, {0,-1,0,0}, {0,0,1,1}, {0,0,-1,0} };
    memset(blob, 0, sizeof(blob));
    memcpy(blob, header, 16);
    for (uint32_t i = 0; i < 6; i++) { blob[4+i*3] = i; blob[5+i*3] = i < 5 ? i+1 : 0xFFFFFFFFu; blob[6+i*3] = 0x80000000u; }
    memcpy(blob + 24, planes, sizeof(planes));
    coll_model_t m;
    CHECK(coll_model_parse(blob, sizeof(blob), &m) == 0, "parse box model");
    float a[3] = { -1, .5f, .5f }, b[3] = { 3, .5f, .5f };
    coll_trace_t t;
    coll_set_extra(hook);
    hook_fraction = .5f; hook_calls = 0;
    CHECK(coll_trace(a, b, .2f, &t) && hook_calls == 1 && t.fraction == .5f, "hook once without BSP (%d calls)", hook_calls);
    hook_calls = 0;
    CHECK(coll_model_trace(&m, a, b, .2f, &t) && hook_calls == 0 && fabsf(t.fraction - .2f) < .01f,
          "coll_model_trace called the hook (%d) or missed the box (%.3f)", hook_calls, t.fraction);

    char path[1024];
    snprintf(path, sizeof(path), "%s.hook-test.dcc", program_path);
    CHECK(write_tunnel(path, 0) == 0 && coll_load(path) == 0, "load tunnel for hook");
    float sa[3] = { -1, 0, COLL_RADIUS + .002f }, sb[3] = { 1, 0, COLL_RADIUS + .002f + .6f };   /* tunnel ceiling hit near x 0 */
    hook_fraction = .1f; hook_calls = 0;
    CHECK(coll_trace(sa, sb, .2f, &t) && t.fraction == .1f && t.normal[0] == 1 && hook_calls == 1, "nearer hook lost");
    hook_fraction = .99f;
    CHECK(coll_trace(sa, sb, .2f, &t) && t.fraction < .9f && t.normal[0] != 1, "farther hook won");
    hook_fraction = 1; hook_calls = 0;
    CHECK(coll_trace_body(sa, sb, &t) && hook_calls == 2, "body trace hook calls %d", hook_calls);
    coll_set_extra(NULL); hook_calls = 0;
    coll_trace(sa, sb, .2f, &t);
    CHECK(hook_calls == 0, "cleared hook called");
    coll_free(); remove(path);
}

/* Write a DCCB v2 tree: nodes are {plane, back, front}. */
static int write_tree(const char *path, const uint32_t (*nodes)[3], uint32_t node_count,
                      const float (*planes)[4], uint32_t plane_count) {
    FILE *file = fopen(path, "wb");
    if (!file) return -1;
    const uint32_t header[4] = { 0x42434344u, 2, node_count, plane_count };
    uint8_t pad[16] = { 0 };
    size_t pad_bytes = (16 - (node_count * 12) % 16) % 16;
    int okay = fwrite(header, 1, sizeof(header), file) == sizeof(header) &&
               fwrite(nodes, 12, node_count, file) == node_count &&
               fwrite(pad, 1, pad_bytes, file) == pad_bytes &&
               fwrite(planes, 16, plane_count, file) == plane_count;
    if (fclose(file) != 0) okay = 0;
    return okay ? 0 : -1;
}

/* Walk +x along a wall at y = 1 while pressing into it. Returns the final x. */
static float wall_walk(void) {
    float pos[3] = { -1, 1 - COLL_RADIUS - .002f, COLL_RADIUS + .002f };
    const float step[3] = { .04f, .015f, 0 };
    for (int i = 0; i < 100; i++)
        coll_slide(pos, step);
    return pos[0];
}

/* Corridor wall (solid y >= 1) with a shallow rib and, in a second fixture, a side recess (x 0..0.3, y 1..1.5), like
 * bulkhead frames and the a10 jeffrey tube openings. OpenCE sweeps the pill against vertex spheres and convex edge
 * cylinders and ignores concave edges (physics/collision_features.c), so the player deflects past both. */
static void wall_bump_regression(const char *program_path) {
    char path[1024];
    snprintf(path, sizeof(path), "%s.wall-test.dcc", program_path);
    const float planes[5][4] = { {0,0,1,0}, {0,1,0,1}, {0,1,0,.95f}, {1,0,0,0}, {1,0,0,.3f} };
    const uint32_t rib[5][3] = { {0,NONE_,1}, {1,2,NONE_}, {2,LEAF_,3}, {3,LEAF_,4}, {4,NONE_,LEAF_} };
    CHECK(write_tree(path, rib, 5, planes, 5) == 0 && coll_load(path) == 0, "load rib fixture");
    float x = wall_walk();
    CHECK(x > 1.0f, "player stuck on shallow wall rib at x %.3f", x);
    coll_free();

    const float recess_planes[5][4] = { {0,0,1,0}, {0,1,0,1}, {1,0,0,0}, {1,0,0,.3f}, {0,1,0,1.5f} };
    const uint32_t recess[5][3] = { {0,NONE_,1}, {1,LEAF_,2}, {2,NONE_,3}, {3,4,NONE_}, {4,LEAF_,NONE_} };
    CHECK(write_tree(path, recess, 5, recess_planes, 5) == 0 && coll_load(path) == 0, "load recess fixture");
    x = wall_walk();
    CHECK(x > 1.0f, "player stuck on side recess jamb at x %.3f", x);

    /* a deep rib is still a wall */
    coll_free();
    const float deep_planes[5][4] = { {0,0,1,0}, {0,1,0,1}, {0,1,0,.7f}, {1,0,0,0}, {1,0,0,.3f} };
    CHECK(write_tree(path, rib, 5, deep_planes, 5) == 0 && coll_load(path) == 0, "load deep rib fixture");
    x = wall_walk();
    CHECK(x < 0.1f, "player walked through a deep rib to x %.3f", x);
    coll_free();
    remove(path);
}

/* DCCB v4 (tools/assets/convert_collision.py): plane_material and the sheet material word. A hit reports the material of the
 * plane (or sheet) it landed on; v2/v3 files, coll models, the extra hook and misses report COLL_MATERIAL_NONE. One node, the
 * floor plane z = 0 (front empty, back solid), plane_material = { 7 }. version 4 with `table` 0: the table is missing. */
static int write_floor(const char *path, uint32_t version, int table, int with_sheet, uint32_t sheet_material, uint8_t floor_material) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    const uint32_t header[4] = { 0x42434344u, version, 1, 1 };
    const uint32_t node[4] = { 0, NONE_, 0x80000000u, 0 };   /* 12 bytes + 4 pad */
    const float plane[4] = { 0, 0, 1, 0 };
    fwrite(header, sizeof(header), 1, f);
    fwrite(node, 12, 1, f);
    fwrite(node + 3, 4, 1, f);
    fwrite(plane, sizeof(plane), 1, f);
    if (version >= 3) {
        const uint32_t count[4] = { (uint32_t)with_sheet, 0, 0, 0 };
        fwrite(count, sizeof(count), 1, f);
        if (with_sheet) {   /* a triangle in the plane z = 3 covering x,y in 0..4 */
            float s[20] = { 0, 0, 3,  4, 0, 0,  0, 4, 0,  0, 0, 1, 3,  0, 0, 3,  4, 4, 3, 0 };
            memcpy(&s[19], &sheet_material, 4);
            fwrite(s, sizeof(s), 1, f);
        }
    }
    if (version == 4 && table) {
        const uint8_t m[4] = { floor_material, 0, 0, 0 };
        fwrite(m, 4, 1, f);
    }
    return fclose(f) == 0 ? 0 : -1;
}

static void material_regression(const char *program_path) {
    char path[1024];
    snprintf(path, sizeof(path), "%s.material-test.dcc", program_path);
    float down_a[3] = { 1, 1, 1 }, down_b[3] = { 1, 1, -1 };
    coll_trace_t t;

    CHECK(write_floor(path, 4, 1, 0, 0, 7) == 0 && coll_load(path) == 0, "load v4 floor");
    CHECK(coll_trace(down_a, down_b, 0, &t) && fabsf(t.fraction - .5f) < .01f && t.material == 7, "point hit material %u", t.material);
    CHECK(coll_trace(down_a, down_b, COLL_RADIUS, &t) && t.material == 7, "sphere hit material %u", t.material);
    float miss_a[3] = { 1, 1, 2 }, miss_b[3] = { 1, 1, 1 };
    CHECK(!coll_trace(miss_a, miss_b, 0, &t) && t.material == COLL_MATERIAL_NONE, "a miss reports NONE");

    /* the extra hook (placed scenery): the nearer hit wins and carries no material */
    hook_fraction = .1f; hook_calls = 0;
    coll_set_extra(hook);
    CHECK(coll_trace(down_a, down_b, 0, &t) && t.fraction == .1f && t.material == COLL_MATERIAL_NONE, "hook hit material %u", t.material);
    hook_fraction = .9f;
    CHECK(coll_trace(down_a, down_b, 0, &t) && t.fraction < .6f && t.material == 7, "BSP hit lost its material to a farther hook");
    coll_set_extra(NULL);

    /* a coll model swapped in during coll_model_trace must not read the level's table (its planes are another array) */
    static uint32_t blob[52] __attribute__((aligned(16)));
    const uint32_t mh[4] = { 0x42434344u, 3, 6, 6 };
    const float mp[6][4] = { {1,0,0,1}, {-1,0,0,0}, {0,1,0,1}, {0,-1,0,0}, {0,0,1,1}, {0,0,-1,0} };
    memset(blob, 0, sizeof(blob));
    memcpy(blob, mh, 16);
    for (uint32_t i = 0; i < 6; i++) { blob[4+i*3] = i; blob[5+i*3] = i < 5 ? i+1 : 0xFFFFFFFFu; blob[6+i*3] = 0x80000000u; }
    memcpy(blob + 24, mp, sizeof(mp));
    coll_model_t m;
    CHECK(coll_model_parse(blob, sizeof(blob), &m) == 0, "parse model");
    float ma[3] = { -1, .5f, .5f }, mb[3] = { 3, .5f, .5f };
    CHECK(coll_model_trace(&m, ma, mb, 0, &t) && t.material == COLL_MATERIAL_NONE, "model hit material %u", t.material);
    CHECK(coll_trace(down_a, down_b, 0, &t) && t.material == 7, "level table lost after a model trace");
    coll_free();
    CHECK(coll_trace(down_a, down_b, 0, &t) == 0, "unloaded collision hit");

    CHECK(write_floor(path, 4, 1, 0, 0, 255) == 0 && coll_load(path) == 0, "load NONE floor");
    CHECK(coll_trace(down_a, down_b, 0, &t) && t.material == COLL_MATERIAL_NONE, "NONE plane material %u", t.material);
    coll_free();
    CHECK(write_floor(path, 4, 1, 0, 0, 40) == 0 && coll_load(path) == 0, "load out of range floor");
    CHECK(coll_trace(down_a, down_b, 0, &t) && t.material == COLL_MATERIAL_NONE, "a type of 32 or more reads NONE (%u)", t.material);
    coll_free();

    /* version 3 and the legacy hull-only version 2: loads, no material */
    CHECK(write_floor(path, 3, 0, 0, 0, 0) == 0 && coll_load(path) == 0, "load v3 floor");
    CHECK(coll_trace(down_a, down_b, 0, &t) && t.material == COLL_MATERIAL_NONE, "v3 reports material %u", t.material);
    coll_free();
    CHECK(write_floor(path, 2, 0, 0, 0, 0) == 0 && coll_load(path) == 0, "load v2 floor");
    CHECK(coll_trace(down_a, down_b, 0, &t) && t.material == COLL_MATERIAL_NONE, "v2 reports material %u", t.material);
    coll_free();

    /* a version 4 file without its table (or with a stray byte) is refused whole */
    CHECK(write_floor(path, 4, 0, 0, 0, 0) == 0 && coll_load(path) < 0 && !coll_loaded(), "v4 without a material table loaded");
    CHECK(write_floor(path, 4, 1, 1, 4, 7) == 0 && coll_load(path) == 0, "load v4 sheet");

    /* sheet material: the sheet at z = 3 over the (empty) front half space carries wood (4); the floor still reports 7 */
    float sa[3] = { 1, 1, 4 }, sb[3] = { 1, 1, 2 };
    CHECK(coll_trace(sa, sb, 0, &t) && fabsf(t.fraction - .5f) < .01f && t.material == 4, "sheet material %u", t.material);
    CHECK(coll_trace(sa, down_b, 0, &t) && fabsf(t.fraction - .2f) < .01f && t.material == 4, "sheet above floor %u", t.material);
    CHECK(!coll_trace_vision(sa, sb, &t) && t.fraction == 1.0f, "a sight ray ignores two-sided sheets");
    CHECK(coll_trace_vision(sa, down_b, &t) && t.material == 7 && fabsf(t.fraction - .8f) < .01f, "a sight ray stops on the solid hull");
    float fa[3] = { 1, 1, 1.5f };
    CHECK(coll_trace(fa, down_b, 0, &t) && t.material == 7, "floor below the sheet %u", t.material);

    /* PERF_PLAN phase 0 counters: read and reset, a ray over the sheet reaches the face test, a far ray stops at the bounds test */
    coll_stats_t st;
    coll_stats_read_reset(&st);
    coll_trace(sa, sb, 0, &t);
    coll_stats_read_reset(&st);
    CHECK(st.point_traces >= 1 && st.sheet_boxtests == 1 && st.sheet_facetests == 1, "stats over the sheet %u %u %u", st.point_traces, st.sheet_boxtests, st.sheet_facetests);
    coll_stats_read_reset(&st);
    CHECK(st.point_traces == 0 && st.sheet_boxtests == 0 && st.sheet_facetests == 0, "stats not reset");
    float far_a[3] = { 100, 100, 4 }, far_b[3] = { 100, 100, 2 };
    coll_trace(far_a, far_b, 0, &t);
    coll_stats_read_reset(&st);
    CHECK(st.sheet_boxtests == 1 && st.sheet_facetests == 0, "stats far ray %u %u", st.sheet_boxtests, st.sheet_facetests);
    coll_trace(sa, sb, COLL_RADIUS, &t);
    coll_stats_read_reset(&st);
    CHECK(st.point_traces > 1, "a sphere sweep descends the BSP at many points (%u)", st.point_traces);
    coll_free();
    CHECK(write_floor(path, 4, 1, 1, 99, 7) == 0 && coll_load(path) == 0, "load v4 sheet with a bad type");
    CHECK(coll_trace(sa, sb, 0, &t) && t.material == COLL_MATERIAL_NONE, "bad sheet type reads %u", t.material);
    coll_free();
    remove(path);
}

/* PERF_PLAN phase 3: the sheet grid must give the linear scan's answer. One floor node, 300 scattered sheets (axis aligned planes,
 * random triangles), 4000 random rays and sphere sweeps with the grid on and off: fraction, normal and material are bit-equal, and the
 * grid tests far fewer sheets. */
static uint32_t lcg_state = 12345;
static float lcg(void) { lcg_state = lcg_state * 1664525u + 1013904223u; return (float)(lcg_state >> 8) * (1.0f / 16777216.0f); }

static int write_sheets(const char *path, int count) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    const uint32_t header[4] = { 0x42434344u, 4, 1, 1 };
    const uint32_t node[4] = { 0, NONE_, 0x80000000u, 0 };
    const float plane[4] = { 0, 0, 1, 0 };
    fwrite(header, sizeof(header), 1, f);
    fwrite(node, 12, 1, f);
    fwrite(node + 3, 4, 1, f);
    fwrite(plane, sizeof(plane), 1, f);
    const uint32_t counts[4] = { (uint32_t)count, 0, 0, 0 };
    fwrite(counts, sizeof(counts), 1, f);
    for (int i = 0; i < count; i++) {
        int axis = i % 3;
        float o[3] = { lcg() * 40.0f, lcg() * 40.0f, 0.5f + lcg() * 5.0f };
        float u[3] = { 0, 0, 0 }, v[3] = { 0, 0, 0 }, n[3] = { 0, 0, 0 };
        n[axis] = 1.0f;
        int ua = (axis + 1) % 3, va = (axis + 2) % 3;
        u[ua] = 0.5f + lcg() * 2.5f; v[va] = 0.5f + lcg() * 2.5f;
        float s[20], lo[3], hi[3];
        for (int k = 0; k < 3; k++) {
            lo[k] = fminf(o[k], fminf(o[k] + u[k], o[k] + v[k]));
            hi[k] = fmaxf(o[k], fmaxf(o[k] + u[k], o[k] + v[k]));
        }
        memcpy(s, o, 12); memcpy(s + 3, u, 12); memcpy(s + 6, v, 12);
        s[9] = n[0]; s[10] = n[1]; s[11] = n[2]; s[12] = n[0] * o[0] + n[1] * o[1] + n[2] * o[2];
        memcpy(s + 13, lo, 12); memcpy(s + 16, hi, 12);
        uint32_t material = (uint32_t)(i % 8);
        memcpy(&s[19], &material, 4);
        fwrite(s, sizeof(s), 1, f);
    }
    const uint8_t m[4] = { 7, 0, 0, 0 };
    fwrite(m, 4, 1, f);
    return fclose(f) == 0 ? 0 : -1;
}

static void sheet_grid_regression(const char *program_path) {
    char path[1024];
    snprintf(path, sizeof(path), "%s.grid-test.dcc", program_path);
    CHECK(write_sheets(path, 300) == 0 && coll_load(path) == 0, "load 300 sheets");
    coll_stats_t st, linear_total = { 0, 0, 0 }, grid_total = { 0, 0, 0 };
    int mismatches = 0, hits = 0;
    for (int i = 0; i < 4000; i++) {
        float a[3] = { lcg() * 40.0f, lcg() * 40.0f, 0.3f + lcg() * 5.5f }, b[3], r = (i & 1) ? 0.0f : COLL_RADIUS;
        float len = 0.5f + lcg() * 6.0f, dir[3] = { lcg() - 0.5f, lcg() - 0.5f, (lcg() - 0.5f) * 0.4f };
        float m = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]) + 1e-6f;
        for (int k = 0; k < 3; k++) b[k] = a[k] + dir[k] / m * len;
        coll_trace_t lin, grd;
        coll_debug_sheet_grid(0);
        coll_stats_read_reset(&st);
        coll_trace(a, b, r, &lin);
        coll_stats_read_reset(&st);
        linear_total.sheet_boxtests += st.sheet_boxtests;
        coll_debug_sheet_grid(1);
        coll_trace(a, b, r, &grd);
        coll_stats_read_reset(&st);
        grid_total.sheet_boxtests += st.sheet_boxtests;
        hits += lin.fraction < 1.0f;
        if (memcmp(&lin.fraction, &grd.fraction, 4) || memcmp(lin.normal, grd.normal, 12) || lin.material != grd.material) mismatches++;
    }
    coll_debug_sheet_grid(1);
    CHECK(hits > 400, "the random traces should hit things (%d)", hits);
    CHECK(mismatches == 0, "%d traces differ between the sheet grid and the linear scan", mismatches);
    CHECK(grid_total.sheet_boxtests * 4 < linear_total.sheet_boxtests, "grid boxT %u vs linear %u", grid_total.sheet_boxtests, linear_total.sheet_boxtests);
    coll_free();
    remove(path);
}

/* OpenCE a10 cyborg camera: 0.62 standing, 0.35 crouched, blended with crouch (feet sphere centre is 0.2 over the floor). */
static void eye_regression(void) {
    float mid=(COLL_HEAD+COLL_CROUCH_HEAD)*.5f;
    CHECK(fabsf(coll_eye_offset(COLL_HEAD)+COLL_RADIUS-.62f)<1e-5f,"standing eye %.4f",coll_eye_offset(COLL_HEAD)+COLL_RADIUS);
    CHECK(fabsf(coll_eye_offset(COLL_CROUCH_HEAD)+COLL_RADIUS-.35f)<1e-5f,"crouched eye");
    CHECK(fabsf(coll_eye_offset(mid)+COLL_RADIUS-.485f)<1e-5f,"half crouched eye");
    /* F109: the body's bounding sphere centre is the bip01 pelvis (objects.c:3085, 0.394 over the floor at rest): the eye is 0.62 - 0.394 = 0.226 above it standing; crouched 0.10 (UNVERIFIED) */
    CHECK(fabsf(coll_eye_over_body_centre(COLL_HEAD)-.226f)<1e-5f,"standing eye over centre %.4f",coll_eye_over_body_centre(COLL_HEAD));
    CHECK(fabsf(coll_eye_over_body_centre(COLL_CROUCH_HEAD)-.10f)<1e-5f,"crouched eye over centre %.4f",coll_eye_over_body_centre(COLL_CROUCH_HEAD));
    CHECK(fabsf(coll_eye_over_body_centre(mid)-.163f)<1e-5f,"half crouched eye over centre");
    CHECK(fabsf(coll_eye_offset(COLL_HEAD+.5f)-coll_eye_offset(COLL_HEAD))<1e-5f,"eye above standing clamps");
}

/* collision_test --material file.dcc x y z0 z1 expected: a point trace from (x y z0) to (x y z1) must hit with that material
 * (tests/test_footsteps.py runs the Python writer's files through the C loader this way; expected 255 = NONE, -1 = no hit) */
static int material_probe(char **argv) {
    if (coll_load(argv[2]) != 0) { printf("load %s failed\n", argv[2]); return 1; }
    float a[3] = { (float)atof(argv[3]), (float)atof(argv[4]), (float)atof(argv[5]) }, b[3] = { a[0], a[1], (float)atof(argv[6]) };
    int expect = atoi(argv[7]);
    coll_trace_t t;
    int hit = coll_trace(a, b, 0, &t);
    printf("hit %d material %u\n", hit, hit ? t.material : 0u);
    coll_free();
    return expect < 0 ? hit != 0 : !hit || t.material != (unsigned)expect;
}

int main(int argc, char **argv) {
    if (argc > 7 && !strcmp(argv[1], "--material"))
        return material_probe(argv);
    eye_regression();
    crouch_regression(argv[0]);
    sheet_regression(argv[0]);
    hook_regression(argv[0]);
    wall_bump_regression(argv[0]);
    material_regression(argv[0]);
    sheet_grid_regression(argv[0]);
    if(argc>1 && !strcmp(argv[1],"--synthetic-only")) {
        printf(failures ? "FAILED (%d)\n" : "crouch regression passed\n",failures);
        return failures!=0;
    }
    const char *path = argc > 1 ? argv[1] : "assets_build/a10/bsp/a10a.dcc";
    float eye[3] = { -55.4303f, 0.79953f, 0.60100f };
    if (argc > 4)
        for (int i = 0; i < 3; i++)
            eye[i] = (float)atof(argv[2 + i]);
    CHECK(coll_load(path) == 0, "load %s", path);
    if (failures)
        return 1;

    if(strstr(path,"a10a.dcc")) {
        float a[]={-54,0,1},b[]={-54,0,-1};coll_trace_t glass;
        CHECK(coll_trace(a,b,.2f,&glass) && glass.normal[2]>.9f && glass.fraction<.41f,
              "authored cryo glass floor missing");
    }

    float pos[3] = { eye[0], eye[1], eye[2] - COLL_HEAD };   /* feet sphere centre */
    coll_trace_t t;

    /* floor under the spawn */
    float p[3] = { pos[0], pos[1], pos[2] };
    int on = coll_ground(p, 2.0f);
    printf("spawn feet z %.3f, floor sphere centre z %.3f (ground=%d) -> floor z %.3f\n", pos[2], p[2], on, p[2] - COLL_RADIUS);
    CHECK(on, "no floor under spawn");
    CHECK(coll_trace_body(pos, pos, &t) == 0, "spawn is inside solid");

    /* ceiling above the spawn */
    float up[3] = { pos[0], pos[1], pos[2] + 5.0f };
    int hit = coll_trace_body(pos, up, &t);
    printf("ceiling above: hit=%d at +%.3f normal %.2f %.2f %.2f\n", hit, 5.0f * t.fraction, t.normal[0], t.normal[1], t.normal[2]);
    CHECK(hit && t.normal[2] < -0.5f, "no ceiling above spawn");

    /* 16 horizontal rays: distance to the nearest wall */
    for (int i = 0; i < 16; i++) {
        float a = i * 6.2831853f / 16, end[3] = { pos[0] + cosf(a) * 20, pos[1] + sinf(a) * 20, pos[2] };
        hit = coll_trace_body(pos, end, &t);
        printf("  ray %2d: %s %.3f  n=(%.2f %.2f %.2f)\n", i, hit ? "wall at" : "clear", 20 * t.fraction, t.normal[0], t.normal[1], t.normal[2]);
    }

    /* walk 30 wu in each direction: must never end up inside solid, and slide must not tunnel */
    int stuck = 0, moved = 0;
    for (int i = 0; i < 16; i++) {
        float a = i * 6.2831853f / 16, q[3] = { pos[0], pos[1], pos[2] }, d[3] = { cosf(a) * 0.05f, sinf(a) * 0.05f, 0 };
        for (int s = 0; s < 600; s++) {
            coll_slide(q, d);
            coll_ground(q, 0.1f);
            if (coll_trace_body(q, q, &t)) { stuck++; break; }
        }
        float dx = q[0] - pos[0], dy = q[1] - pos[1];
        moved += dx * dx + dy * dy > 1;
        printf("  walk %2d: ended %.2f wu away at z %.3f\n", i, sqrtf(dx * dx + dy * dy), q[2]);
    }
    CHECK(!stuck, "%d walks ended embedded in solid", stuck);
    CHECK(moved > 0, "player never moved");

    /* a vertical drop from high above the spawn must land on a floor */
    float hi[3] = { pos[0], pos[1], pos[2] + 0.2f };
    CHECK(coll_ground(hi, 5.0f), "no ground on long drop");

    printf(failures ? "FAILED (%d)\n" : "ok\n", failures);
    return failures != 0;
}
