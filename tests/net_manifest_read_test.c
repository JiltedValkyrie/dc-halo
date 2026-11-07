/* Real DPM1 reader over synthetic on-disk assets, invoked by Python tests. */
#include <stdlib.h>
#include "net_manifest_io.h"
static int remaining = -1;
static int keep_going(void *user) { (void)user; return remaining < 0 || remaining-- > 0; }
int main(int argc, char **argv) {
    if (argc < 3) return 99;
    if (argc > 3) remaining = atoi(argv[3]);
    uint32_t crc = 0;
    int result;
    if (!strcmp(argv[2], "--boot")) result = net_manifest_boot(argv[1], &crc, keep_going, NULL);
    else result = net_manifest_verify(argv[1], argv[2], &crc, keep_going, NULL);
    printf("result=%d crc=%08lx state=%u\n", result, (unsigned long)crc, (unsigned)sizeof(net_manifest_t));
    return result;
}
