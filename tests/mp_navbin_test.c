/* Host reader of an mpnav.bin (src/mp_nav.h mp_nav_parse) for tests/test_mp_nav_bake.py: argv[2..] = pairs of points; prints for each pair the route
 * between their nearest nodes ("route n cost kinds"), or "parse -1". */
#include <stdio.h>
#include <stdlib.h>
#include "mp_nav.h"

static mp_nav_work_t work;

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 2;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint32_t *buf = malloc((size_t)n + 4);
    if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) return 2;
    fclose(f);
    mp_nav_t nav;
    if (mp_nav_parse(buf, (uint32_t)n, &nav) != 0) { printf("parse -1\n"); return 0; }
    printf("nodes %u links %u\n", nav.node_count, nav.link_count);
    for (int a = 2; a + 5 < argc; a += 6) {
        const float p[3] = { strtof(argv[a], NULL), strtof(argv[a + 1], NULL), strtof(argv[a + 2], NULL) };
        const float q[3] = { strtof(argv[a + 3], NULL), strtof(argv[a + 4], NULL), strtof(argv[a + 5], NULL) };
        const int s = mp_nav_nearest(&nav, p), e = mp_nav_nearest(&nav, q);
        uint16_t r[MP_NAV_MAX];
        const int len = mp_nav_route(&nav, &work, s, e, 1, r, MP_NAV_MAX);   /* teleports 1: the heuristic counts the graph's teleporters (#40) */
        float cost = 0.0f;
        unsigned kinds = 0;
        int cur = s;
        for (int i = 0; i < len; i++) {
            for (unsigned k = nav.nodes[cur].first; k < (unsigned)nav.nodes[cur].first + nav.nodes[cur].count; k++)
                if (nav.links[k].to == r[i]) { cost += nav.links[k].cost; kinds |= 1u << nav.links[k].kind; break; }
            cur = r[i];
        }
        printf("route %d %.2f %u\n", len, cost, kinds);
    }
    free(buf);
    return 0;
}
