/* Production I/O. Synthetic fixtures are NOT native
 * gameplay evidence; the optional real-stage case uses exactly the same code. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/net/opence_content_kos.c"

static unsigned calls, cancel_at;
static int keep(void *user) { (void)user; ++calls; return !cancel_at || calls < cancel_at; }
int main(int argc, char **argv) {
    if (argc<3) return 99;
    if (argc>3) cancel_at=(unsigned)strtoul(argv[3],NULL,10);
    opence_verified_content_t result; memset(&result,0x55,sizeof result);
    int error=opence_content_verify(argv[1],argv[2],&result,keep,NULL);
    printf("error=%d crc=%08x tags=%u output=%zu calls=%u\n",error,result.manifest_crc,result.view.tags,sizeof result,calls);
    if (error) {
        const unsigned char *bytes=(const unsigned char *)&result;
        for (size_t i=0;i<sizeof result;++i) if (bytes[i]) return 97;
    }
    return error;
}
