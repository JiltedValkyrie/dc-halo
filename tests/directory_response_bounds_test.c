/* Syntax/lifecycle sanitizer harness. Crypto mocked ONLY to reach parser;
 * actual master/host signatures independently exercised by Python tests. */
#include "net/directory_request.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static int sha(void *context, const uint8_t *p, size_t n, uint8_t out[32]) {
    (void)context; (void)p; assert(n == 32); memset(out, 0, 32); return 1;
}
static int verify(void *context, const uint8_t key[32], const uint8_t *p,
                  size_t n, const uint8_t signature[64]) {
    (void)context; (void)key; (void)p; (void)signature;
    assert(n > 0 && n <= DIRECTORY_RESPONSE_MAX); return 1;
}
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    FILE *f = fopen(argv[1], "rb"); assert(f);
    uint8_t body[DIRECTORY_RESPONSE_MAX + 1] = {0};
    size_t n = fread(body, 1, sizeof body, f); fclose(f);
    char signature[97] = "ed25519=";
    memset(signature + 8, 'A', 86); signature[94] = signature[95] = '='; signature[96] = 0;
    directory_headers_t headers = {{signature, 96}, {"0000000000000000", 16}};
    directory_trust_t trust = {{0}, 1760900000, 38, 1, NULL};
    directory_crypto_t crypto = {verify, sha, NULL};
    directory_response_t out;
    assert(directory_response_read(&out, body, n, &headers, &trust, &crypto));
    assert(out.count == 1);
    unsigned calls = 1;
    const uint8_t mutations[] = {0, '"', '\\', 255, '}', ',', '[', '0'};
    for (size_t i = 0; i < n; ++i) {
        if (!directory_response_read(&out, body, i, &headers, &trust, &crypto)) assert(!out.count);
        ++calls;
        uint8_t saved = body[i];
        for (size_t m = 0; m < sizeof mutations; ++m) {
            body[i] = mutations[m];
            if (!directory_response_read(&out, body, n, &headers, &trust, &crypto)) {
                const uint8_t *p = (const uint8_t *)&out;
                for (size_t z = 0; z < sizeof out; ++z) assert(!p[z]);
            }
            ++calls;
        }
        body[i] = saved;
    }
    assert(!directory_response_read(&out, body, sizeof body, &headers, &trust, &crypto));
    assert(!directory_response_read(&out, NULL, 1, &headers, &trust, &crypto));
    assert(!directory_response_read(NULL, body, n, &headers, &trust, &crypto));
    printf("response bounds passed; calls=%u request=%zu entry=%zu response=%zu\n",
           calls, sizeof(directory_request_t), sizeof(directory_entry_t), sizeof out);
    return 0;
}
