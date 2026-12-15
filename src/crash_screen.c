/* Crash and hang screen (crash_screen.h, #439). The state half (crumb, scene, console rows) is plain C and is the same on the host; the page and the handlers are the SH-4's. */
#include <stddef.h>
#include <stdint.h>
#include "crash_screen.h"
#include "dce_mem.h"

#define CS_ROWS 8u                 /* console rows kept: a power of 2 */
#define CS_COLS 46u                /* characters of a row the page shows (the overscan-safe width at x 3) */

static char cs_rows[CS_ROWS][CS_COLS + 1u];
static volatile uint32_t cs_row_next;
static char cs_crumb[CS_COLS + 1u];
static volatile uint32_t cs_crumb_ram, cs_crumb_vram;
static volatile uint32_t cs_scene_at[4];   /* scene, ms, event, tag */
static char cs_audio[CS_COLS + 1u];        /* #492: the audio state row (crash_audio_row), refreshed once a second */

void crash_crumb(const char *what, uint32_t ram_kb, uint32_t vram_kb) {
    size_t i = 0;
    if (what) for (; i < sizeof(cs_crumb) - 1u && what[i]; i++) cs_crumb[i] = what[i];
    cs_crumb[i] = 0;
    cs_crumb_ram = ram_kb;
    cs_crumb_vram = vram_kb;
}

void crash_scene_tick(unsigned scene, uint32_t ms) {
    cs_scene_at[0] = scene;
    cs_scene_at[1] = ms;
}

void crash_scene_event(unsigned event, uint32_t tag) {
    cs_scene_at[2] = event;
    cs_scene_at[3] = tag;
}

void crash_audio_row(const char *row) {
    size_t i = 0;
    if (row) for (; i < CS_COLS && row[i]; i++) cs_audio[i] = row[i];
    cs_audio[i] = 0;
}

void crash_log_row(const char *row) {
    if (!row) return;
    while (*row == '\n' || *row == '\r' || *row == ' ') row++;
    if (!*row) return;
    char *dst = cs_rows[cs_row_next++ & (CS_ROWS - 1u)];
    size_t i = 0;
    for (; i < CS_COLS && row[i] && row[i] != '\n' && row[i] != '\r'; i++) dst[i] = row[i];
    dst[i] = 0;
}

#ifdef _arch_dreamcast
#include <kos.h>
#include <dc/vblank.h>
#include <dc/pvr.h>
#include <dc/net/broadband_adapter.h>   /* #504: RT_ register names */
#include <pvr_internal.h>   /* KOS pvr_state: the Makefile adds its folder for this object */
#include "sh4der_dmaq.h"
#include "vram_copy.h"
#include "loading.h"   /* loading_last_stage / loading_last_asset: the load step a hang during a load stopped in */

#define CS_W      640
#define CS_SCALE  3
#define CS_ADV    (4 * CS_SCALE)    /* 3 px glyph + 1 px gap */
#define CS_X0     36                /* the TV's overscan eats the outer 5 %: text stays inside */
#define CS_Y0     24
#define CS_LINE   20
#define CS_BG     0x3000u           /* RGB565 dark red */
#define CS_FG     0xffffu
#define CS_LOG_ROWS 5u              /* console rows the page shows: the newest */
#define CS_LOG_LINE 15              /* the page line of the oldest of them */
#define CS_DMAC_LINE 20             /* the two DMA controller lines */
#define CS_WAIT_CHARS 10u           /* characters of the main thread's wait message */
#define CS_MAIN_TID 1               /* KallistiOS's kernel thread: the game's main() */

/* SH-4 DMA controller (SH7750 manual, P4 area): one controller for the GD-ROM's DMA
   (channel 0) and the PVR's (channel 2). An address error on any channel stops them all. */
#define CS_DMAC(off) (*(volatile uint32_t *)(0xffa00000u + (off)))
#define CS_CHCR0 0x0cu
#define CS_SAR2  0x20u
#define CS_DAR2  0x24u
#define CS_CHCR2 0x2cu
#define CS_DMAOR 0x40u
#define CS_ISTERR (*(volatile uint32_t *)0xa05f6908u)   /* Holly's DMA and bus error bits */

typedef struct {
    uint32_t dmaor;
    uint32_t chcr0;
    uint32_t chcr2;
    uint32_t sar2;
    uint32_t dar2;
    uint32_t isterr;
} cs_dmac_t;

/* 3 x 5 glyphs, one octal digit a row (bit 2 = the left column), top row first. Same order as cs_chars. */
static const char cs_chars[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ:.,-_/=()%+?";
static const uint16_t cs_glyph[] = {
    075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717,                  /* 0-9 */
    025755, 065656, 074447, 065556, 074747, 074644, 074557, 055755, 072227, 011157,                  /* A-J */
    055655, 044447, 057755, 065555, 075557, 075744, 075571, 065655, 074717, 072222,                  /* K-T */
    055557, 055552, 055775, 055255, 055222, 071247,                                                  /* U-Z */
    002020, 000002, 000024, 000700, 000007, 011244, 007070, 012221, 042224, 051245, 002720, 071202,  /* : . , - _ / = ( ) % + ? */
};
_Static_assert(sizeof(cs_glyph) / sizeof(cs_glyph[0]) == sizeof(cs_chars) - 1u, "one glyph a character");

static volatile int cs_once;

static void cs_char(int x, int y, char ch) {
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    unsigned g = 0;
    if (ch != ' ') {
        g = cs_glyph[sizeof(cs_glyph) / sizeof(cs_glyph[0]) - 1u];   /* '?' for a character the font has not */
        for (unsigned i = 0; cs_chars[i]; i++)
            if (cs_chars[i] == ch) { g = cs_glyph[i]; break; }
    }
    for (int row = 0; row < 5; row++)
        for (int col = 0; col < 3; col++)
            if ((g >> ((4 - row) * 3 + (2 - col))) & 1u)
                for (int dy = 0; dy < CS_SCALE; dy++)
                    for (int dx = 0; dx < CS_SCALE; dx++)
                        vram_s[(y + row * CS_SCALE + dy) * CS_W + x + col * CS_SCALE + dx] = CS_FG;
}

static int cs_text(int x, int y, const char *s, unsigned max) {
    for (; *s && max; s++, max--, x += CS_ADV) cs_char(x, y, *s);
    return x;
}

static int cs_hex(int x, int y, uint32_t v) {
    for (int k = 7; k >= 0; k--, x += CS_ADV) cs_char(x, y, cs_chars[(v >> (k * 4)) & 15u]);
    return x;
}

static int cs_dec(int x, int y, uint32_t v) {
    char t[10];
    int n = 0;
    do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v && n < 10);
    while (n) { cs_char(x, y, t[--n]); x += CS_ADV; }
    return x;
}

static int cs_y(int line) { return CS_Y0 + line * CS_LINE; }

/* Holly's normal interrupt bits: read only. */
#define CS_ISTNRM (*(volatile uint32_t *)0xa05f6900u)
/* Channel 2 (vertex) DMA, PVR DMA and GD-ROM DMA start/busy. */
#define CS_SB_C2DST (*(volatile uint32_t *)0xa05f6808u)
#define CS_SB_PDST (*(volatile uint32_t *)0xa05f7c18u)
#define CS_SB_GDST (*(volatile uint32_t *)0xa05f7418u)
#define CS_LABEL_CHARS 16u
/* Vertical blanks each page shows. The crash and hang page alternates on purpose: the
   registers, then the PVR and DMA state. */
#define CS_PAGE_VBLS 180u

/* The PVR driver's and the DMA queue's state when the page opens (page two). */
typedef struct {
    uint32_t lists_enabled;
    uint32_t lists_transferred;
    uint32_t lists_closed;
    uint32_t list_open;
    uint32_t ta_busy;
    uint32_t render_busy;
    uint32_t render_completed;
    uint32_t ta_target;
    uint32_t view_target;
    uint32_t frame_count;
    uint32_t vbl_count;
    uint32_t istnrm;
    uint32_t isterr;
    uint32_t pdst;
    uint32_t gdst;
    uint32_t c2dst;
    uint32_t gate;
    uint32_t scene_open;
    uint32_t piece;
    uint32_t piece_age_us;
    uint32_t overdue;
    uint32_t ends_late;
    uint32_t ends_busy;
    uint32_t refused;
    uint32_t copied;
    uint32_t failed;
    vram_snapshot_t queue;
} cs_dma_state_t;

static void cs_pvr_read(cs_dma_state_t *s) {
    s->lists_enabled = pvr_state.lists_enabled;
    s->lists_transferred = pvr_state.lists_transferred;
    s->lists_closed = pvr_state.lists_closed;
    s->list_open = (uint32_t)pvr_state.list_reg_open;
    s->ta_busy = (uint32_t)pvr_state.ta_busy;
    s->render_busy = (uint32_t)pvr_state.render_busy;
    s->render_completed = (uint32_t)pvr_state.render_completed;
    s->ta_target = (uint32_t)pvr_state.ta_target;
    s->view_target = (uint32_t)pvr_state.view_target;
    s->frame_count = (uint32_t)pvr_state.frame_count;
    s->vbl_count = (uint32_t)pvr_state.vbl_count;
}

static void cs_queue_read(cs_dma_state_t *s) {
    const sh4der_dmaq_t *q = sh4der_dmaq_state();
    s->gate = q->gate;
    s->scene_open = q->scene_open;
    s->piece = q->piece;
    s->piece_age_us = q->piece ? (uint32_t)(timer_us_gettime64() - q->piece_us) : 0u;
    s->overdue = q->overdue;
    s->ends_late = q->ends_late;
    s->ends_busy = q->ends_busy;
    s->refused = q->refused;
    s->copied = q->copied;
    s->failed = q->failed;
    vram_snapshot(&s->queue);
}

/* Read once, as cs_dmac_read does: the page redraws, the hardware may move on. */
static void cs_dma_read(cs_dma_state_t *s) {
    cs_pvr_read(s);
    s->istnrm = CS_ISTNRM;
    s->isterr = CS_ISTERR;
    s->pdst = CS_SB_PDST;
    s->gdst = CS_SB_GDST;
    s->c2dst = CS_SB_C2DST;
    cs_queue_read(s);
}

/* One cell of page two: a label and a field of cs_dma_state_t, decimal or hex. A cell
   whose line equals the last one's continues that line. */
typedef struct {
    const char *label;
    uint16_t offset;
    uint8_t line;
    uint8_t hex;
} cs_cell_t;

#define CS_DEC(label, line, field) { label, (uint16_t)offsetof(cs_dma_state_t, field), line, 0u }
#define CS_HEX(label, line, field) { label, (uint16_t)offsetof(cs_dma_state_t, field), line, 1u }

static const cs_cell_t cs_cells[] = {
    CS_DEC("QUEUE", 1, queue.state), CS_DEC("OP", 1, queue.op), CS_DEC("PEND", 1, queue.pending),
    CS_DEC("PAUSE", 1, queue.pauses), CS_DEC("STUCK", 1, queue.stuck),
    CS_HEX("LAST VRAM", 2, queue.vram), CS_HEX("RAM", 2, queue.ram), CS_DEC("B", 2, queue.bytes),
    CS_DEC("GATE", 3, gate), CS_DEC("SCENE", 3, scene_open), CS_DEC("PIECE", 3, piece),
    CS_DEC("AGE US", 3, piece_age_us),
    CS_DEC("OVERDUE", 4, overdue), CS_DEC("LATE", 4, ends_late), CS_DEC("BUSY", 4, ends_busy),
    CS_DEC("REFUSED", 4, refused),
    CS_DEC("COPIED", 5, copied), CS_DEC("FAILED", 5, failed),
    CS_HEX("LISTS EN", 7, lists_enabled), CS_HEX("TR", 7, lists_transferred),
    CS_HEX("CLOSED", 8, lists_closed), CS_DEC("OPEN", 8, list_open),
    CS_DEC("TA BUSY", 9, ta_busy), CS_DEC("RENDER BUSY", 9, render_busy),
    CS_DEC("DONE", 9, render_completed),
    CS_DEC("TA TARGET", 10, ta_target), CS_DEC("VIEW", 10, view_target),
    CS_DEC("FRAMES", 11, frame_count), CS_DEC("VBL", 11, vbl_count),
    CS_HEX("ISTNRM", 13, istnrm), CS_HEX("ISTERR", 13, isterr),
    CS_HEX("PDST", 14, pdst), CS_HEX("GDST", 14, gdst), CS_HEX("C2DST", 14, c2dst),
};

/* Page two: which of a list end, a render and a copy was still going. Line 0 is the header. */
static void cs_dma_page(const cs_dma_state_t *state) {
    int x = CS_X0;
    uint32_t line = 0;
    for (unsigned i = 0; i < sizeof(cs_cells) / sizeof(cs_cells[0]); i++) {
        const cs_cell_t *c = &cs_cells[i];
        if (c->line != line) {
            line = c->line;
            x = CS_X0;
        }
        const uint32_t v = *(const uint32_t *)((const uint8_t *)state + c->offset);
        x = cs_text(x, cs_y((int)line), c->label, CS_LABEL_CHARS) + CS_ADV;
        x = (c->hex ? cs_hex(x, cs_y((int)line), v) : cs_dec(x, cs_y((int)line), v)) + CS_ADV;
    }
}

/* The DMA state when the page opens: the page redraws, the registers may move on. */
static void cs_dmac_read(cs_dmac_t *d) {
    d->dmaor = CS_DMAC(CS_DMAOR);
    d->chcr0 = CS_DMAC(CS_CHCR0);
    d->chcr2 = CS_DMAC(CS_CHCR2);
    d->sar2 = CS_DMAC(CS_SAR2);
    d->dar2 = CS_DMAC(CS_DAR2);
    d->isterr = CS_ISTERR;
}

/* label, a gap, 8 hex digits; returns the next column after a gap */
static int cs_pair(int x, int line, const char *label, uint32_t v) {
    return cs_hex(cs_text(x, cs_y(line), label, 8u) + CS_ADV, cs_y(line), v) + CS_ADV;
}

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER   /* Lead 12-03: the MP image only; the campaign page stays byte-identical (b40_a / d40 under the 2 MB gate) */
/* #494: the SH-4 exception class of EXPEVT (SH7750 manual, exception codes): an unaligned access is an address error, a silent hard lock on real hardware */
static const char *cs_class(uint32_t evt) {
    switch (evt) {
    case 0x0e0u: return "address error read/fetch";   /* a fetch when tea == pc (a jump to an odd address) */
    case 0x100u: return "address error write";
    case 0x040u: case 0x060u: return "TLB miss";
    case 0x0a0u: case 0x0c0u: return "TLB protection";
    case 0x080u: return "initial page write";
    case 0x120u: return "FPU";
    case 0x160u: return "trap";
    case 0x180u: return "illegal instruction";
    case 0x1a0u: return "illegal slot instruction";
    case 0x640u: return "DMA ch0 end (DMTE0)";   /* #500: an interrupt code, not a CPU fault: an unhandled one lands here */
    default: return "other";
    }
}
#endif
/* One page: hang 0 = exception (evt = the EXPEVT KOS dispatched), 1 = hang (evt = the vertical blanks with no page flip). ctx is the stopped thread's registers. Interrupts are off
 * from here on and it never returns. */
static void cs_page(int hang, uint32_t evt, const irq_context_t *ctx, uint32_t tea,
                    const kthread_t *waiter) {
    uint32_t st[8];
    int n = 0;
    cs_dmac_t dmac;
    cs_dmac_read(&dmac);
    cs_dma_state_t dma;
    cs_dma_read(&dma);
    uint32_t tick = 0;
    const uint32_t sp = ctx->r[15], pr = ctx->pr;
    /* stack words inside .text = return-address candidates. sp is read only when 4-aligned and in main RAM (arch_valid_address): a bad r15 must not fault again in here
     * (a fault inside the handler resets the console) */
    if ((sp & 3u) == 0 && arch_valid_address(sp) && arch_valid_address(sp + 511u))
        for (const uint32_t *w = (const uint32_t *)sp; w < (const uint32_t *)(sp + 512u) && n < 8; w++)
            if (arch_valid_text_address(*w) && *w != pr) st[n++] = *w;
    /* #494: one raw serial line before the screen (dbgio, no stdout lock: the WD rows use it from an interrupt), so a log names the stop even when nobody sees the page */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (hang) dbgio_printf("HANG no page flip for %lu vblanks pc=%08lx pr=%08lx sp=%08lx\n", (unsigned long)evt, (unsigned long)ctx->pc, (unsigned long)pr, (unsigned long)sp);
    else dbgio_printf("CRASH expevt=%03lx %s pc=%08lx pr=%08lx tea=%08lx sp=%08lx\n", (unsigned long)evt, cs_class(evt), (unsigned long)ctx->pc, (unsigned long)pr, (unsigned long)tea, (unsigned long)sp);
#endif
    dbglog_set_level(DBG_DEAD);            /* vid_set_mode logs through printf (the stdout lock): silenced */
    vid_set_mode(DM_640x480, PM_RGB565);   /* then registers only; the PVR is not fed again */
    const char *stage = loading_last_stage(), *asset = loading_last_asset();
    for (;;) {                              /* redrawn each vblank: a render still in flight may land on the same VRAM */
        uint32_t *fill = (uint32_t *)(void *)vram_s;
        for (uint32_t i = 0; i < CS_W * 480u / 2u; i++) fill[i] = (uint32_t)CS_BG << 16 | CS_BG;
        int x;
        if (hang) {
            x = cs_text(CS_X0, cs_y(0), "HANG  NO PAGE FLIP FOR", 40u) + CS_ADV;
            x = cs_dec(x, cs_y(0), evt);
            cs_text(x + CS_ADV, cs_y(0), "VBL", 3u);
        } else {
            x = cs_text(CS_X0, cs_y(0), "CRASH  EXPEVT", 40u) + CS_ADV;
            cs_hex(x, cs_y(0), evt);
        }
        if ((tick++ / CS_PAGE_VBLS) & 1u) {   /* every other CS_PAGE_VBLS: the PVR and DMA page */
            cs_dma_page(&dma);
            vid_waitvbl();
            continue;
        }
        x = cs_pair(CS_X0, 1, "PC", ctx->pc);
        x = cs_pair(x, 1, "PR", pr);
        if (waiter) {
            const char *msg = waiter->wait_msg ? waiter->wait_msg : "-";
            x = cs_text(x, cs_y(1), "WAIT", 4u) + CS_ADV;
            x = cs_text(x, cs_y(1), msg, CS_WAIT_CHARS) + CS_ADV;
            cs_hex(x, cs_y(1), (uint32_t)(uintptr_t)waiter->wait_obj);
        }
        x = cs_pair(CS_X0, 2, "TEA", tea);
        x = cs_pair(x, 2, "SP", sp);
        cs_pair(x, 2, "SR", ctx->sr);
        for (int k = 0; k < 16; k++) {      /* R0..RF, four a line */
            const char lab[3] = { 'R', cs_chars[k], 0 };
            cs_hex(cs_text(CS_X0 + (k & 3) * 12 * CS_ADV, cs_y(3 + k / 4), lab, 2u) + CS_ADV, cs_y(3 + k / 4), ctx->r[k]);
        }
        for (int k = 0; k < n; k++) cs_hex(CS_X0 + (k & 3) * 9 * CS_ADV, cs_y(7 + k / 4), st[k]);
        x = cs_text(CS_X0, cs_y(9), "SCENE", 5u) + CS_ADV;
        x = cs_dec(x, cs_y(9), cs_scene_at[0]);
        x = cs_text(x + CS_ADV, cs_y(9), "MS", 2u) + CS_ADV;
        x = cs_dec(x, cs_y(9), cs_scene_at[1]);
        x = cs_text(x + CS_ADV, cs_y(9), "EV", 2u) + CS_ADV;
        x = cs_dec(x, cs_y(9), cs_scene_at[2]);
        x = cs_text(x + CS_ADV, cs_y(9), "TAG", 3u) + CS_ADV;
        cs_hex(x, cs_y(9), cs_scene_at[3]);
        x = cs_text(CS_X0, cs_y(10), "CRUMB", 5u) + CS_ADV;
        cs_text(x, cs_y(10), cs_crumb, CS_COLS - 6u);
        x = cs_text(CS_X0, cs_y(11), "RAM", 3u) + CS_ADV;
        x = cs_dec(x, cs_y(11), cs_crumb_ram);
        x = cs_text(x + CS_ADV, cs_y(11), "KB  VRAM", 8u) + CS_ADV;
        x = cs_dec(x, cs_y(11), cs_crumb_vram);
        cs_text(x + CS_ADV, cs_y(11), "KB  AT THE CRUMB", 16u);
        x = cs_text(CS_X0, cs_y(12), "LOAD", 4u) + CS_ADV;
        cs_text(x, cs_y(12), stage, CS_COLS - 5u);
        x = cs_text(CS_X0, cs_y(13), "ASSET", 5u) + CS_ADV;
        cs_text(x, cs_y(13), asset, CS_COLS - 6u);
        cs_text(CS_X0, cs_y(14), cs_audio, CS_COLS);   /* #492: stream volumes, dry runs, steals, duck, music master, AICA free */
        for (uint32_t i = 0; i < CS_LOG_ROWS; i++) {   /* the newest console rows, oldest first */
            const uint32_t k = CS_ROWS - CS_LOG_ROWS + i;
            const char *row = cs_rows[(cs_row_next + k) & (CS_ROWS - 1u)];
            cs_text(CS_X0, cs_y(CS_LOG_LINE + (int)i), row, CS_COLS);
        }
        x = cs_pair(CS_X0, CS_DMAC_LINE, "DMAOR", dmac.dmaor);
        x = cs_pair(x, CS_DMAC_LINE, "CHCR0", dmac.chcr0);
        cs_pair(x, CS_DMAC_LINE, "CHCR2", dmac.chcr2);
        x = cs_pair(CS_X0, CS_DMAC_LINE + 1, "SAR2", dmac.sar2);
        x = cs_pair(x, CS_DMAC_LINE + 1, "DAR2", dmac.dar2);
        cs_pair(x, CS_DMAC_LINE + 1, "ISTERR", dmac.isterr);
        vid_waitvbl();
    }
}

static void cs_exc(irq_t code, irq_context_t *ctx, void *data) {
    (void)data;
    if (cs_once) for (;;) {}               /* a fault inside the page (EXC_DOUBLE_FAULT): stop, keep what is on screen */
    cs_once = 1;
    /* #494: KOS hands a fault inside an interrupt (a vblank handler, the watchdog) over as EXC_DOUBLE_FAULT; EXPEVT (0xff000024) still holds the real class */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    const uint32_t evt = code == EXC_DOUBLE_FAULT ? *(volatile uint32_t *)0xff000024u : (uint32_t)code;
#else
    const uint32_t evt = (uint32_t)code;
#endif
    cs_page(0, evt, ctx, *(volatile uint32_t *)0xff00000cu, NULL);   /* TEA: the faulting address */
}

/* A hang: the vblank interrupt stops whatever runs, often the idle thread while main()
   waits. A main thread that is not running shows its own saved registers, stack and wait. */
static void cs_hang_page(uint32_t vbls) {
    const kthread_t *main_thd = thd_by_tid(CS_MAIN_TID);
    if (!main_thd || main_thd == thd_current) {
        cs_page(1, vbls, irq_get_context(), 0, NULL);
        return;
    }
    cs_page(1, vbls, &main_thd->context, 0, main_thd);
}

/* The watchdog: runs in the vblank interrupt, so a main thread stuck waiting (the TA never finishing, a spin) cannot stop it. Armed by the first page flip: the boot before the
 * first frame (menu, VMU, language reads) draws nothing and is not watched. pvr_get_stats gives -1 while the PVR is shut down (a video change): the count restarts. */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
static volatile uint32_t cs_vbl_seen;   /* #504: vblanks seen (cs_tp) */
#endif
static void cs_vbl(uint32_t code, void *data) {
    static uint32_t last_flips, quiet;
    static int armed;
    (void)code; (void)data;
    pvr_stats_t s;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    cs_vbl_seen++;   /* #504: the timer interrupt's proof that vblank still runs (before the PVR-off return: a video change is not a stop) */
#endif
    if (pvr_get_stats(&s) < 0) { quiet = 0; return; }
    if (s.frame_count != last_flips) { last_flips = s.frame_count; quiet = 0; armed = 1; return; }
    if (!armed || ++quiet < CRASH_HANG_VBLS || cs_once) return;
    cs_once = 1;
    cs_hang_page(quiet);
}

/* #500 (b33 host, DCNet, in the lobby: CRASH expevt=640): DMAC channel 0 (KOS dmac.h: "reserved for hardware") raised its transfer-end interrupt and KOS has no
 * handler for it, so it went to the crash page. Acked here from boot, every MP build: CHCR written back with TE (bit 1, the SH7750 rule: read 1, write 0) and IE
 * (bit 2: no further channel 0 interrupt) cleared and DE (bit 0) as it was: never set by us, so a real SH7750 is not re-armed; Flycast clears its pending bit on that
 * write when DE was already set (dmac.cpp WriteCHCR). KOS's own ack (dmac.c dmac_irq_hnd) writes CHCR 0. One row, the first time, names the crumb and CHCR. */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* #504 (b35, Lamb's v41 server, 6-9 s into a match): the heartbeat thread, the WD and this file's vblank HANG page all went silent, so vblank (level 6) stopped too.
 * The primary timer (TMU0, level 15, KOS timer.c TIMER_PRIO) still runs under any mask below 15: chained ahead of KOS's scheduler callback (it fires at the scheduler's wakeups), it prints ONE row a boot
 * when vblank has not run for 2 s: the interrupted pc / pr / sr (sr bits 4-7 = the mask the stuck code holds), the running thread, the BBA's command and ring registers.
 * No row at all = the stuck code holds mask 15 or BL (case A: even this timer is held off). Release builds too: an error row, once. */
#define CS_NIC(reg) (0xa1000000u + 0x1700u + (reg))   /* broadband_adapter.c NIC() */
static timer_primary_callback_t cs_tp_next;
static void cs_tp(irq_context_t *c) {
    static uint32_t seen, since;
    static uint8_t said;
    const uint32_t now = (uint32_t)timer_ms_gettime64();
    if (cs_vbl_seen != seen || !seen) { seen = cs_vbl_seen; since = now; }
    else if (!said && now - since >= 2000u) {
        const kthread_t *cur = thd_get_current();
        said = 1;
        dbgio_printf("WDT vblank stopped %lums step=%s pc=%08lx pr=%08lx sr=%08lx thread=%s\n", (unsigned long)(now - since), cs_crumb,
                     (unsigned long)c->pc, (unsigned long)c->pr, (unsigned long)c->sr, cur ? cur->label : "?");   /* first: a G2 read that stalls must not hide it */
        /* RTL8139 INTRSTATUS is write-1-to-clear, not clear-on-read (assumed, boot check): reading it here does not eat the driver's pending bits */
        dbgio_printf("WDT bba cmd=%02x intr=%04x head=%04x tail=%04x\n", (unsigned)g2_read_8(CS_NIC(RT_CHIPCMD)), (unsigned)g2_read_16(CS_NIC(RT_INTRSTATUS)),
                     (unsigned)g2_read_16(CS_NIC(RT_RXBUFHEAD)), (unsigned)g2_read_16(CS_NIC(RT_RXBUFTAIL)));
    }
    if (cs_tp_next) cs_tp_next(c);
}
static void cs_dmte0(irq_t code, irq_context_t *c, void *d) {
    static uint8_t said;
    volatile uint32_t *const chcr0 = (volatile uint32_t *)0xffa0000cu;
    const uint32_t v = *chcr0;
    *chcr0 = v & ~6u;
    (void)code; (void)d;
    if (!said) { said = 1; dbgio_printf("DMTE0 acked step=%s chcr=%08lx pc=%08lx pr=%08lx\n", cs_crumb, (unsigned long)v, (unsigned long)c->pc, (unsigned long)c->pr); }   /* once a boot */
}
#endif
void crash_screen_init(void) {
    static int done;
    if (done) return;
    done = 1;
    irq_set_handler(EXC_UNHANDLED_EXC, cs_exc, NULL);
    irq_set_handler(EXC_DOUBLE_FAULT, cs_exc, NULL);    /* a fault while inside an interrupt (KOS irq.c): holds the page */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    irq_set_handler(EXC_DMAC_DMTE0, cs_dmte0, NULL);   /* #500: from boot, not only in a match (level.c mp_hang_watch_start's diag takes over there) */
#endif
    vblank_handler_add(cs_vbl, NULL);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    cs_tp_next = timer_primary_set_callback(cs_tp);   /* #504: chained, KOS's scheduler callback still runs at each primary-timer wakeup (timer.c:251-265) */
#endif
}
#else
void crash_screen_init(void) {}
#endif
