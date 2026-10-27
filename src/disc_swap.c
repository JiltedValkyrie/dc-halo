#include "disc_swap.h"

disc_swap_result_t disc_swap_run(const disc_swap_io_t *io, unsigned map, unsigned *prompts) {
    unsigned shown = 0;
    if (io->present(io->user, map)) {
        if (prompts) *prompts = 0;
        return DISC_SWAP_OK;
    }
    io->show(io->user, map, 0);
    shown++;
    int seen_open = io->lid(io->user) == DISC_LID_OPEN;   /* the lid is already open: the next ready disc is a new one */
    uint32_t last_look = io->now_ms(io->user);
    disc_swap_result_t result;
    for (;;) {
        io->wait(io->user);
        if (io->cancel(io->user)) { result = DISC_SWAP_CANCELLED; break; }
        const disc_lid_t lid = io->lid(io->user);
        if (lid == DISC_LID_OPEN) { seen_open = 1; continue; }
        if (lid == DISC_LID_BUSY) continue;
        const uint32_t now = io->now_ms(io->user);
        if (!seen_open && now - last_look < DISC_SWAP_RECHECK_MS) continue;
        const int swapped = seen_open;
        seen_open = 0;
        last_look = now;
        io->reset_fs(io->user);
        if (io->present(io->user, map)) { result = DISC_SWAP_OK; break; }
        if (swapped) { io->show(io->user, map, 1); shown++; }   /* a disc went in and it is not the one: say so */
    }
    if (prompts) *prompts = shown;
    return result;
}

int disc_swap_all_present(const disc_swap_io_t *io, unsigned count) {
    if (!count) return 0;
    for (unsigned map = 0; map < count; map++)
        if (!io->present(io->user, map)) return 0;
    return 1;
}

disc_swap_result_t disc_swap_ensure(const disc_swap_io_t *io, unsigned map, int single_image, unsigned *prompts) {
    if (single_image) {
        if (prompts) *prompts = 0;
        return DISC_SWAP_OK;
    }
    return disc_swap_run(io, map, prompts);
}
