/* Actual reader, scripted I/O faults. No fake data accepted after short/error. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include "discio.h"
static FILE *fixture;
static unsigned calls, closes, callbacks, cancel_at, short_at, error_at;
static int fail_open, fail_close, fake_error, hide_eof, failures;
static uint32_t *observed_size, previous_size;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
static int test_error(FILE *f) { return fake_error || ferror(f); }
static int test_eof(FILE *f) { return !hide_eof && feof(f); }
static int test_close(FILE *f) { CHECK(f == fixture); closes++; return fail_close ? EOF : 0; }
#define ferror test_error
#define feof test_eof
#define fclose test_close
#include "net_manifest_io.h"
/* Compile the production TU under the scripted stdio fault hooks. */
#include "../src/net/net_manifest_io.c"
#undef ferror
#undef feof
#undef fclose
disc_stats_t disc_stats;
FILE *disc_fopen(const char *path, const char *mode) {
    (void)path; CHECK(!strcmp(mode, "rb"));
    if (fail_open) return NULL;
    rewind(fixture); return fixture;
}
size_t disc_fread(void *dst, size_t size, size_t count, FILE *f) {
    CHECK(size == 1 && count == 8192 && !((uintptr_t)dst & 31u));
    calls++;
    if (calls == error_at) { fake_error = 1; return fread(dst, 1, 17, f); }
    if (calls == short_at) return fread(dst, 1, 17, f); /* no EOF */
    return fread(dst, size, count, f);
}
static int keep(void *user) {
    (void)user;
    callbacks++;
    if (callbacks > 1) {
        CHECK(*observed_size >= previous_size && *observed_size - previous_size <= 2048);
        previous_size = *observed_size;
    }
    return !cancel_at || callbacks < cancel_at;
}
static void reset(void) {
    calls = closes = callbacks = cancel_at = short_at = error_at = 0;
    fail_open = fail_close = fake_error = hide_eof = 0;
    previous_size = 0;
}
static int read_file(uint32_t *size, uint32_t *crc) {
    observed_size = size;
    return net_manifest_file("fixture", size, crc, keep, NULL);
}
int main(void) {
    static const unsigned lengths[] = {0, 1, 2047, 2048, 8191, 8192, 8193, 65536, 65537};
    uint32_t size, crc;
    for (unsigned i = 0; i < sizeof lengths / sizeof *lengths; i++) {
        fixture = tmpfile(); CHECK(fixture != NULL); if (!fixture) return 99;
        uint32_t expected = 0;
        for (unsigned j = 0; j < lengths[i]; j++) {
            uint8_t byte = (uint8_t)(j * 17u + 9u);
            CHECK(fputc(byte, fixture) != EOF); expected = net_manifest_crc(expected, &byte, 1);
        }
        fflush(fixture); reset();
        CHECK(read_file(&size, &crc) == NET_DATA_OK);
        CHECK(size == lengths[i] && crc == expected && closes == 1);
        CHECK(calls == lengths[i] / 8192 + 1);
        CHECK(callbacks == lengths[i] / 2048 + 2);
        reset(); fail_close = 1;
        CHECK(read_file(&size, &crc) == NET_DATA_IO && closes == 1);
        reset(); cancel_at = 1;
        CHECK(read_file(&size, &crc) == NET_DATA_CANCEL && calls == 0 && closes == 0);
        reset(); fail_open = 1;
        CHECK(read_file(&size, &crc) == NET_DATA_IO && calls == 0 && closes == 0);
        if (lengths[i] > 8192) {
            reset(); cancel_at = 2;
            CHECK(read_file(&size, &crc) == NET_DATA_CANCEL && calls == 1 && closes == 1 && size == 2048);
            reset(); cancel_at = 4;
            CHECK(read_file(&size, &crc) == NET_DATA_CANCEL && calls == 1 && closes == 1 && size == 6144);
            reset(); short_at = 1;
            CHECK(read_file(&size, &crc) == NET_DATA_IO && calls == 1 && closes == 1);
            reset(); error_at = 2;
            CHECK(read_file(&size, &crc) == NET_DATA_IO && calls == 2 && closes == 1 && size == 8192);
            reset(); cancel_at = 2; fail_close = 1;
            CHECK(read_file(&size, &crc) == NET_DATA_CANCEL && closes == 1);
        }
        reset(); hide_eof = 1;
        CHECK(read_file(&size, &crc) == NET_DATA_IO && closes == 1);
        fclose(fixture);
    }
    printf("manifest_io_faults: %d failures\n", failures);
    return failures != 0;
}
