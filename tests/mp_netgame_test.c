/* Host reader of src/mp_netgame.h: prints a canonical dump of an mpgame.bin that tests/test_export_netgame.py compares with the Python packer's rows. */
#include <stdio.h>
#include <stdlib.h>
#include "mp_netgame.h"
#include "mp_lift.h"
#include "mp_kill.h"

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 2;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint32_t *buf = malloc((size_t)n + 4);   /* 4-byte aligned, as the loader's memalign */
    if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) return 2;
    fclose(f);
    mp_netgame_t ng;
    if (mp_netgame_parse(buf, (uint32_t)n, &ng) != 0) { printf("parse -1\n"); return 0; }
    printf("counts %u %u %u %u %u %u\n", ng.h->starts, ng.h->flags, ng.h->items, ng.h->collections, ng.h->perms, ng.h->paths);
    for (int i = 0; i < ng.h->starts; i++) {
        const mp_start_t s = mp_netgame_start(&ng, i);
        printf("start %.3f %.3f %.3f %.3f %d %d %d %d %d %d\n", s.pos[0], s.pos[1], s.pos[2], s.facing, s.team, ng.start[i].bsp, s.types[0], s.types[1], s.types[2], s.types[3]);
    }
    for (int i = 0; i < ng.h->flags; i++)
        printf("flag %.3f %.3f %.3f %d %d -> %d\n", ng.flag[i].pos[0], ng.flag[i].pos[1], ng.flag[i].pos[2], ng.flag[i].type, ng.flag[i].usage, mp_netgame_teleport_to(&ng, i));
    for (int i = 0; i < ng.h->items; i++) {
        const mp_netgame_item_t *it = &ng.item[i];
        printf("item %.3f %.3f %.3f %d %d %d %d %d %d %u %d\n", it->pos[0], it->pos[1], it->pos[2], it->types[0], it->types[1], it->types[2], it->types[3], it->team,
               it->spawn_time, it->flags, it->collection);
    }
    for (int i = 0; i < ng.h->collections; i++) {
        printf("coll %d", ng.coll[i].default_spawn_time);
        for (int k = 0; k < ng.coll[i].count; k++) {
            const mp_netgame_perm_t *p = &ng.perm[ng.coll[i].first + k];
            printf(" %.3f:%s", p->weight, p->path >= 0 ? mp_netgame_path(&ng, p->path) : "-");
        }
        printf("\n");
    }
    for (int i = 0; i < ng.h->lifts; i++) {   /* #589: read in place; the centre, and a point 1.5 up (inside a box 2 high, past a cut 1 up) */
        const mp_lift_t *l = (const mp_lift_t *)ng.lift + i;
        printf("lift %u %.3f %.3f %.3f in %d up %d\n", (unsigned)l->kind, l->a[0], l->a[1], l->a[2], mp_lift_inside(l, shz_vec3_init(l->a[0], l->a[1], l->a[2])),
               mp_lift_inside(l, shz_vec3_init(l->a[0], l->a[1], l->a[2] + 1.5f)));
    }
    for (int i = 0; i < ng.kills; i++) {   /* a point just inside, one past the box */
        const mp_kill_box_t *k = (const mp_kill_box_t *)ng.kill + i;
        const float in[3] = { k->origin[0] + 0.5f, k->origin[1] + 0.5f, k->origin[2] + 0.5f };
        const float out[3] = { k->origin[0] + k->extent[0] + 1.0f, k->origin[1], k->origin[2] };
        printf("kill %.3f %.3f %.3f in %d out %d\n", k->origin[0], k->origin[1], k->origin[2],
               mp_kill_box_holds(k, in), mp_kill_box_holds(k, out));
    }
    free(buf);
    return 0;
}
