/* Production I/O and hash implementation. Synthetic fixtures are NOT native
 * gameplay evidence; the optional real-stage case uses exactly the same code. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/net/copyleft/opence_content_kos.c"

static unsigned calls, cancel_at;
static int keep(void *user) { (void)user; ++calls; return !cancel_at || calls < cancel_at; }
int main(int argc, char **argv) {
    if (argc<3) return 99;
    if (!strcmp(argv[1],"--hash")) {
        uint8_t digest[32]; int result=file_digest(argv[2],digest,NULL,NULL);
        if (result) return result;
        for (unsigned i=0;i<32;++i) printf("%02x",digest[i]);
        puts(""); return 0;
    }
    if (!strcmp(argv[1],"--stream")) {
        content_sha256_t sha; sha_begin(&sha);
        size_t length=(size_t)strtoul(argv[2],NULL,10), chunk=argc>3?(size_t)strtoul(argv[3],NULL,10):1;
        uint8_t bytes[4096], digest[32];
        if (!chunk || chunk>sizeof bytes) return 98;
        for (size_t offset=0;offset<length;) {
            size_t n=length-offset; if (n>chunk) n=chunk;
            for (size_t i=0;i<n;++i) bytes[i]=(uint8_t)((offset+i)*37+11);
            sha_add(&sha,bytes,n); offset+=n;
        }
        sha_end(&sha,digest);
        for (unsigned i=0;i<32;++i) printf("%02x",digest[i]);
        puts(""); return 0;
    }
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
