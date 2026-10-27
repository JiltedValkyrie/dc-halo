/* Host test of src/ram32.h: the 32 MB RAM mod caps. Truth table over the totals KOS HW_MEMSIZE can report (16 MB stock,
 * 32 MB mod) and the 24 MB boundary. Run by tests/test_ram32.py. */
#include <assert.h>
#include <stdio.h>
#include "ram32.h"

int main(void) {
    const uint32_t mb = 1u << 20;
    /* stock console: nothing changes, every cap is today's value */
    assert(!ram32_active(16 * mb));
    assert(ram32_motion_card_ram_max(16 * mb) == 256u * 1024u);
    assert(ram32_sfx_block_read_max(16 * mb) == 128u << 10);
    /* 32 MB mod: both caps lifted */
    assert(ram32_active(32 * mb));
    assert(ram32_motion_card_ram_max(32 * mb) == 1024u * 1024u);
    assert(ram32_sfx_block_read_max(32 * mb) == 512u << 10);
    /* boundary: 24 MB and up is a mod, one byte below is not */
    assert(ram32_active(24 * mb));
    assert(!ram32_active(24 * mb - 1));
    assert(ram32_motion_card_ram_max(24 * mb - 1) == RAM32_MOTION_CARD_RAM_BASE);
    assert(ram32_sfx_block_read_max(24 * mb) == RAM32_SFX_BLOCK_READ_LIFTED);
    /* nonsense totals never lift */
    assert(!ram32_active(0));
    assert(ram32_motion_card_ram_max(0) == RAM32_MOTION_CARD_RAM_BASE);
    /* lifted is never smaller than stock */
    assert(RAM32_MOTION_CARD_RAM_LIFTED >= RAM32_MOTION_CARD_RAM_BASE);
    assert(RAM32_SFX_BLOCK_READ_LIFTED >= RAM32_SFX_BLOCK_READ_BASE);
    puts("ram32 ok");
    return 0;
}
