/* MAP_STARTS gate: the REAL campaign_load validator (src/campaign.c validate) on every compiled campaign package.
 * argv[1..] = .dccp files written by tests/test_campaign_load.py from the current converter (a dry run per map). Prints one line per package. */
#include <stdio.h>
#include <string.h>
#include "campaign.h"

int main(int argc, char **argv) {
    int failed = 0;
    static campaign_t c;
    for (int i = 1; i < argc; i++) {
        int r = campaign_load(&c, argv[i]);
        printf("%s: %s%s%s\n", argv[i], r == 0 ? "ok" : "REFUSED", r == 0 ? "" : " : ", r == 0 ? "" : c.error);
        if (r != 0) failed++;
        campaign_free(&c);
    }
    printf("campaign_load_test: %s\n", failed ? "FAILED" : "ok");
    return failed ? 1 : 0;
}
