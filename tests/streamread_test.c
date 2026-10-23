/* Host test of src/streamread.h: the sector-staged reader of the campaign audio streams. A pseudo random file, clips at unaligned offsets read the way
 * dialogue.c fill reads them (blocks of 8 KB through views), random access against the file's own bytes, the number of reads, the limits, a short file.
 *   gcc -std=c11 -Wall -Wextra -Werror -I src tests/streamread_test.c -o out/streamread_test.exe */
#undef NDEBUG
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "streamread.h"

#define FILE_BYTES 100003u
#define STAGE 16384u

static uint8_t content[FILE_BYTES];
static uint8_t stage[STAGE] __attribute__((aligned(32)));

static FILE *make_file(size_t bytes, int unbuffered) {
    FILE *f = tmpfile();
    assert(f);
    if (unbuffered) setvbuf(f, NULL, _IONBF, 0);
    assert(fwrite(content, 1, bytes, f) == bytes);
    rewind(f);
    return f;
}

/* The gather dialogue.c fill does: `want` bytes from `offset` through views. */
static size_t gather(sread_t *r, uint32_t offset, uint8_t *dst, size_t want) {
    size_t got = 0;
    while (got < want) {
        size_t avail = 0;
        const uint8_t *src = sread_view(r, offset + (uint32_t)got, &avail);
        if (!src) break;
        assert(avail >= 1 && src >= stage && src + avail <= stage + STAGE && r->base % SREAD_SECTOR == 0);
        const size_t take = avail < want - got ? avail : want - got;
        memcpy(dst + got, src, take);
        got += take;
    }
    return got;
}

static uint32_t roundup(uint32_t v) { return (v + SREAD_SECTOR - 1) / SREAD_SECTOR * SREAD_SECTOR; }

int main(void) {
    srand(12345);
    for (size_t i = 0; i < FILE_BYTES; i++) content[i] = (uint8_t)(rand() >> 7);
    for (int unbuffered = 0; unbuffered < 2; unbuffered++) {
        /* a clip at an unaligned offset read front to back in 8 KB blocks: every byte right, each sector read once (the first one whole) */
        {
            FILE *f = make_file(FILE_BYTES, unbuffered);
            const uint32_t off = 5000, size = 70000;
            sread_t r;
            sread_open(&r, f, stage, STAGE, roundup(off + size));
            uint8_t block[8192];
            for (uint32_t pos = 0; pos < size; pos += 8192) {
                const size_t want = size - pos < 8192 ? size - pos : 8192;
                assert(gather(&r, off + pos, block, want) == want);
                assert(!memcmp(block, content + off + pos, want));
            }
            assert(!r.failed);
            assert(r.reads == 5 && r.bytes == roundup(off + size) - 4096);   /* base 4096, 16 KB a read, up to the end of the clip's last sector */
            size_t avail;
            assert(sread_view(&r, roundup(off + size), &avail) == NULL && !r.failed);   /* past the limit: nothing, not an error */
            assert(r.reads == 5);
            fclose(f);
        }
        /* a short clip inside one stage: one read for all of it */
        {
            FILE *f = make_file(FILE_BYTES, unbuffered);
            sread_t r;
            sread_open(&r, f, stage, STAGE, roundup(30000 + 3000));
            uint8_t block[3000];
            assert(gather(&r, 30000, block, 3000) == 3000 && !memcmp(block, content + 30000, 3000) && r.reads == 1 && r.bytes == roundup(33000) - 28672);
            fclose(f);
        }
        /* a clip that starts on a sector boundary and ends inside a stage: nothing is read twice, nothing past its last sector */
        {
            FILE *f = make_file(FILE_BYTES, unbuffered);
            sread_t r;
            sread_open(&r, f, stage, STAGE, roundup(8192 + 20000));
            uint8_t block[20000];
            assert(gather(&r, 8192, block, 20000) == 20000 && !memcmp(block, content + 8192, 20000));
            assert(r.reads == 2 && r.bytes == roundup(8192 + 20000) - 8192);
            fclose(f);
        }
        /* random access: a seek back, a jump forward, the stage reused while it holds the offset */
        {
            FILE *f = make_file(FILE_BYTES, unbuffered);
            sread_t r;
            sread_open(&r, f, stage, STAGE, FILE_BYTES);
            static uint8_t block[40000];
            for (int k = 0; k < 400; k++) {
                const uint32_t off = (uint32_t)rand() % (FILE_BYTES - 1), want = 1 + (uint32_t)rand() % 30000;
                const size_t n = want < FILE_BYTES - off ? want : FILE_BYTES - off;
                assert(gather(&r, off, block, n) == n && !memcmp(block, content + off, n));
            }
            assert(!r.failed);
            size_t avail;
            assert(sread_view(&r, 70000, &avail));
            const uint32_t reads = r.reads;
            assert(sread_view(&r, 70000 + (uint32_t)avail - 1, &avail) && r.reads == reads);   /* the last byte of the stage: a hit reads nothing */
            fclose(f);
        }
        /* the limit is the file's end: the last, short stage */
        {
            FILE *f = make_file(FILE_BYTES, unbuffered);
            sread_t r;
            sread_open(&r, f, stage, STAGE, FILE_BYTES);
            static uint8_t tail[3000];
            assert(gather(&r, FILE_BYTES - 3000, tail, 3000) == 3000 && !memcmp(tail, content + FILE_BYTES - 3000, 3000) && !r.failed);
            size_t avail;
            assert(sread_view(&r, FILE_BYTES, &avail) == NULL);
            fclose(f);
        }
        /* a file shorter than the index says: the read fails and stays failed */
        {
            FILE *f = make_file(20000, unbuffered);
            sread_t r;
            sread_open(&r, f, stage, STAGE, 60000);
            size_t avail;
            assert(sread_view(&r, 18000, &avail) == NULL && r.failed);
            assert(sread_view(&r, 0, &avail) == NULL);   /* failed is final */
            fclose(f);
        }
        /* degenerate: no stage, no file */
        {
            sread_t r;
            size_t avail;
            sread_open(&r, NULL, stage, STAGE, 1000);
            assert(sread_view(&r, 0, &avail) == NULL);
            FILE *f = make_file(100, unbuffered);
            sread_open(&r, f, stage, 0, 1000);
            assert(sread_view(&r, 0, &avail) == NULL);
            fclose(f);
        }
    }
    puts("streamread ok");
    return 0;
}
