/* FIELD OPS hardware probe (docs/archive/feature/VMU_MINIGAME.md section 7, P0): a TEST image for the user's own Dreamcast and two VMUs, not a release
 * and never numbered. Halo: DCE DEPARTURE, port-only probe, not OpenCE (OpenCE has no VMU training).
 * Controls (controller in port A): A writes FIELDCHR (data file, copyable), X writes FIELDOPS (game-flagged, 0xCC), START lists every VMU's files,
 * B reads FIELDCHR from every VMU and checks its CRC. The text is on the TV (KOS framebuffer console). Build: tools/fieldops_probe/build_fieldops_probe.sh */
#include <kos.h>
#include <dc/maple.h>
#include <dc/maple/controller.h>
#include <dc/vmufs.h>
#include <dc/vmu_pkg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vmu_char.h"
#ifdef FIELDOPS_HER_IDENT
#include "outpost_train.h"   /* her identity (ot_ident) and the HALOPOST save (ops_unpack): the test-3 build only */
#endif

#define CARD_MAX 8
#define GAME_BYTES 512

static maple_device_t *cards[CARD_MAX];
static int ncards;

static void slot_name(const maple_device_t *d, char out[3]) {
    out[0] = (char)('A' + d->port);
    out[1] = (char)('1' + d->unit);
    out[2] = 0;
}

static void find_cards(void) {
    ncards = 0;
    for (size_t n = 0; n < CARD_MAX; n++) {
        maple_device_t *d = maple_enum_type(n, MAPLE_FUNC_MEMCARD);
        if (!d) break;
        cards[ncards++] = d;
    }
    printf("VMUs found: %d\n", ncards);
    for (int i = 0; i < ncards; i++) {
        char s[3];
        slot_name(cards[i], s);
        printf("  VMU %d = slot %s\n", i + 1, s);
    }
}

/* Writes one file: a vmu_pkg (128 byte header + data), flag game for 0xCC. Returns 0 on success. */
static int store(maple_device_t *d, const char *name, uint8_t *data, int len, const char *desc, int game) {
    vmu_pkg_t pkg;
    uint8_t *out = NULL;
    int out_size = 0;
    memset(&pkg, 0, sizeof(pkg));
    strcpy(pkg.desc_short, "Halo FIELD OPS");
    strcpy(pkg.desc_long, desc);
    strcpy(pkg.app_id, "HaloDCE");
    pkg.data = data;
    pkg.data_len = len;
    if (vmu_pkg_build(&pkg, &out, &out_size) < 0) return -1;
    const int flags = VMUFS_OVERWRITE | (game ? VMUFS_VMUGAME : 0);
    const int r = vmufs_write(d, name, out, out_size, flags);
    free(out);
    return r < 0 ? -1 : 0;
}

#ifdef FIELDOPS_HER_IDENT
/* Her identity: the 36-bit share payload of the HALOPOST save on any card (outpost_train.h ot_ident). 0 found, -1 no readable save. */
static int her_ident(uint64_t *out) {
    for (int i = 0; i < ncards; i++) {
        void *buf = NULL;
        int size = 0;
        if (vmufs_read(cards[i], OPS_FILE_NAME, &buf, &size) < 0) continue;
        vmu_pkg_t pkg;
        ops_t o;
        int ok = 0;
        if (vmu_pkg_parse(buf, (size_t)size, &pkg) == 0 && ops_unpack(&o, pkg.data, (unsigned)pkg.data_len) == 0) {
            const uint64_t ident = ot_ident(&o);
            if (ident != UINT64_MAX) { *out = ident; ok = 1; }
        }
        free(buf);
        if (ok) return 0;
    }
    return -1;
}
#endif

static void write_record(void) {
    static unsigned presses;              /* each press is a new session and a new day stamp, so the game merges and pays on every press */
    vchr_t c;
    uint8_t blob[VCHR_FILE_BYTES];
    char s[3];
    if (ncards < 1) { printf("A: no VMU in any slot\n"); return; }
    memset(&c, 0, sizeof(c));
#ifdef FIELDOPS_HER_IDENT
    if (her_ident(&c.ident)) { printf("A: no readable HALOPOST on any VMU: make your profile in the game and let it save first\n"); return; }
    presses++;
    c.level[0] = 2; c.level[1] = 1; c.level[2] = 3; c.level[3] = 0; c.level[4] = 4;
    c.xp = (uint16_t)(50 * presses); c.day = (uint16_t)(1 + presses); c.sessions = 1; c.counter = (uint8_t)presses;
    printf("A: her identity %llu, press %u: levels 2 1 3 0 4, xp %u, day %u, counter %u\n", (unsigned long long)c.ident, presses, (unsigned)c.xp, (unsigned)c.day, (unsigned)c.counter);
#else
    c.ident = 123456789u;                 /* probe value, not a real Spartan */
    c.level[0] = 1; c.level[1] = 2; c.level[2] = 3; c.level[3] = 4; c.level[4] = 5;
    c.xp = 300; c.day = 1; c.sessions = 1; c.counter = 1;
#endif
    if (vchr_pack(&c, blob) != VCHR_OK) { printf("A: pack refused\n"); return; }
    slot_name(cards[0], s);
    printf("A: write FIELDCHR (data, copyable) to %s: %s\n", s,
           store(cards[0], "FIELDCHR", blob, VCHR_FILE_BYTES, "FIELD OPS character", 0) == 0 ? "OK" : "FAILED");
}

static void write_game(void) {
    uint8_t *zero = calloc(1, GAME_BYTES);
    char s[3];
    if (!zero) { printf("X: out of memory\n"); return; }
    if (ncards < 1) { printf("X: no VMU in any slot\n"); free(zero); return; }
    slot_name(cards[0], s);
    printf("X: write FIELDOPS (game 0xCC, 512 bytes zero) to %s: %s\n", s,
           store(cards[0], "FIELDOPS", zero, GAME_BYTES, "FIELD OPS minigame probe", 1) == 0 ? "OK" : "FAILED");
    printf("   do NOT start FIELDOPS on the VMU: it is a probe, not a game\n");
    free(zero);
}

static void list_all(void) {
    for (int i = 0; i < ncards; i++) {
        vmu_dir_t *dir = NULL;
        int cnt = 0;
        char s[3];
        slot_name(cards[i], s);
        if (vmufs_readdir(cards[i], &dir, &cnt) < 0) { printf("START: %s directory unreadable\n", s); continue; }
        printf("START: %s files\n", s);
        for (int k = 0; k < cnt; k++) {
            const vmu_dir_t *e = &dir[k];
            if (e->filetype == VMU_FILE_NONE) continue;
            printf("  %-12.12s %s %s %u blk\n", e->filename,
                   e->filetype == VMU_FILE_GAME ? "GAME" : e->filetype == VMU_FILE_DATA ? "DATA" : "????",
                   e->copyprotect ? "protected" : "copyable", (unsigned)e->filesize);
        }
        if (cnt == 0) printf("  (no files)\n");
        free(dir);
    }
}

/* 0 ok (out filled), -1 no file, -2 not a FIELD OPS package, -3 record refused (CRC, magic, range). */
static int load_record(maple_device_t *d, vchr_t *out) {
    void *buf = NULL;
    int size = 0;
    int r = -1;
    if (vmufs_read(d, "FIELDCHR", &buf, &size) < 0) return -1;
    vmu_pkg_t pkg;
    if (vmu_pkg_parse(buf, (size_t)size, &pkg) == 0 && pkg.data_len >= VCHR_FILE_BYTES) {
        r = vchr_unpack(pkg.data, out) == VCHR_OK ? 0 : -3;
    } else {
        r = -2;
    }
    free(buf);
    return r;
}

static void read_all(void) {
    if (ncards < 1) { printf("B: no VMU in any slot\n"); return; }
    for (int i = 0; i < ncards; i++) {
        vchr_t c;
        char s[3];
        const int r = load_record(cards[i], &c);
        slot_name(cards[i], s);
        if (r == 0) {
            printf("B: %s FIELDCHR CRC ok: ident %llu levels %u %u %u %u %u xp %u day %u counter %u\n", s,
                   (unsigned long long)c.ident, c.level[0], c.level[1], c.level[2], c.level[3], c.level[4],
                   (unsigned)c.xp, (unsigned)c.day, (unsigned)c.counter);
        } else if (r == -1) {
            printf("B: %s no FIELDCHR file\n", s);
        } else if (r == -2) {
            printf("B: %s file is not a FIELD OPS package\n", s);
        } else {
            printf("B: %s FIELDCHR refused (CRC, magic or range)\n", s);
        }
    }
}

static void menu(void) {
#ifdef FIELDOPS_HER_IDENT
    printf("FIELD OPS hardware probe 3 (test, not a release)\n");
    printf("A  write FIELDCHR with HER identity (from HALOPOST) to the first VMU\n");
#else
    printf("FIELD OPS hardware probe 1 (test, not a release)\n");
    printf("A  write FIELDCHR data file to the first VMU\n");
#endif
    printf("X  write FIELDOPS game file (0xCC) to the first VMU\n");
    printf("START  list every VMU's files\n");
    printf("B  read FIELDCHR from every VMU\n\n");
}

int main(void) {
    maple_device_t *ctl;
    uint32_t prev = 0;
    vid_set_mode(DM_640x480, PM_RGB565);
    vid_clear(0, 0, 0);
    dbgio_dev_select("fb");
    menu();
    find_cards();
    ctl = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    while (1) {
        cont_state_t *st = ctl ? (cont_state_t *)maple_dev_status(ctl) : NULL;
        const uint32_t now = st ? st->buttons : 0;
        const uint32_t down = now & ~prev;
        prev = now;
        if (down & CONT_A) write_record();
        if (down & CONT_X) write_game();
        if (down & CONT_START) { find_cards(); list_all(); }
        if (down & CONT_B) read_all();
        if (!ctl) ctl = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        thd_sleep(20);
    }
    return 0;
}
