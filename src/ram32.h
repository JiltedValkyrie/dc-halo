#ifndef RAM32_H
#define RAM32_H
/* 32 MB RAM mod: two load-time caps lifted when the console really has 32 MB (her ruling 2026-10-26: automatic, no settings row,
 * no save byte). Detection is KallistiOS's own: kernel/arch/dreamcast/kernel/startup.S probes the mirror of the second 16 MB
 * at power-on and stores __arch_mem_top; arch.h HW_MEMSIZE (_arch_mem_top - 0x8c000000) is then 16 MB or 32 MB at run time
 * (our sh-elf-gcc predefines __KOS_GCC_PATCHLEVEL__ 2025062800, so _arch_mem_top is that variable, not the 0x8d000000 constant).
 * The game never touches an address itself: the extra RAM reaches it through malloc (mm_sbrk grows to _arch_mem_top). On a stock
 * console HW_MEMSIZE is 16 MB, ram32_active is 0 and every cap below is exactly the stock value.
 * Pure: the caller passes the total (level.c / sfx.c pass HW_MEMSIZE), so tests/ram32_test.c runs it on the host.
 * Not lifted (her rulings): CHIEF2_TIER_MAX, the VRAM caps (8 MB VRAM is the same on a mod), AICA pool, the baked paks. */
#include <stdint.h>

#define RAM32_MIN_BYTES (24u << 20)   /* between the two real sizes: 16 MB stock, 32 MB mod */

/* load_motion_cards: the retained scripted-card metadata (pose rows; the atlas textures go to VRAM and are capped by
 * CARD_VRAM_MAX, not by this). x4 on a mod: 1 MB out of a ~27 MB heap, where a stock console has ~11 MB for the whole map. */
#define RAM32_MOTION_CARD_RAM_BASE   (256u << 10)
#define RAM32_MOTION_CARD_RAM_LIFTED (1024u << 10)

/* sfx_preload_block: the one read buffer per block run. Stock 128 KB keeps it inside the mover's 320 KB transient reserve
 * (actor_mover.h); 512 KB on a mod takes the biggest footsteps block (c10 401 KB) in one read: fewer disc seeks at load, and a
 * 512 KB short-lived buffer is nothing to fragment on a 27 MB heap. AICA memory is unchanged (2 MB on every console). */
#define RAM32_SFX_BLOCK_READ_BASE   (128u << 10)
#define RAM32_SFX_BLOCK_READ_LIFTED (512u << 10)

static inline int ram32_active(uint32_t total_ram_bytes) {
    return total_ram_bytes >= RAM32_MIN_BYTES;
}
static inline uint32_t ram32_motion_card_ram_max(uint32_t total_ram_bytes) {
    return ram32_active(total_ram_bytes) ? RAM32_MOTION_CARD_RAM_LIFTED : RAM32_MOTION_CARD_RAM_BASE;
}
static inline uint32_t ram32_sfx_block_read_max(uint32_t total_ram_bytes) {
    return ram32_active(total_ram_bytes) ? RAM32_SFX_BLOCK_READ_LIFTED : RAM32_SFX_BLOCK_READ_BASE;
}

#endif
