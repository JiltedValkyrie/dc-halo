/* Host test for src/collision.c:  gcc -O2 -Dmemalign\(a,n\)=malloc\(n\) -Isrc tests/collision_test.c src/collision.c -lm -o collision_test
 * ./collision_test assets_build/a10/bsp/a10a.dcc  x y z(eye)   (defaults: a10a start position) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "collision.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

/* Corridor x>=0 has a 0.65-wu ceiling and optional 0.08-wu step.
 * Standing body is 0.75 wu tall; crouching body is 0.50 wu tall. */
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

    CHECK(write_tunnel(path,.08f)==0,"write step/ceiling fixture");
    CHECK(coll_load(path)==0,"load step/ceiling fixture");
    memcpy(walk,start,sizeof(walk));
    CHECK(!coll_slide_height(walk,move,COLL_CROUCH_HEAD),"crouched step path used standing height");
    CHECK(walk[0]>.99f && walk[2]>.27f && walk[2]<.29f,"crouched step landed wrong: x%.3f z%.3f",walk[0],walk[2]);
    memcpy(walk,start,sizeof(walk));
    CHECK(coll_slide(walk,move) && walk[0]<.1f,"standing step bypassed ceiling");
    coll_free();
    CHECK(remove(path)==0,"remove synthetic collision fixture");
}

int main(int argc, char **argv) {
    crouch_regression(argv[0]);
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
