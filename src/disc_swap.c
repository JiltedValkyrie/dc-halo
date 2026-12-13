#include "disc_swap.h"

#include <string.h>
#include "dce_mem.h"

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

void disc_image_parse(const uint8_t *bytes, unsigned n, disc_image_t *out) {
    static const char magic[6] = { 'D', 'C', 'E', 'I', 'M', 'G' };
    out->ok = 0; out->single = 0; out->content = 0;
    if (!bytes || n < DISC_IMAGE_MARKER_BYTES || memcmp(bytes, magic, sizeof(magic)) || bytes[6] != 1u) return;
    if (!(bytes[8] & DISC_IMAGE_ALL) || (bytes[8] & ~DISC_IMAGE_ALL)) return;   /* no half, or a bit this build does not know */
    out->ok = 1;
    out->single = (uint8_t)(bytes[7] & 1u);
    out->content = bytes[8];
}

int disc_image_single(const disc_image_t *marker, int (*all_present)(void *user), void *user) {
    if (marker && marker->ok) return marker->single;
    return all_present ? all_present(user) : 0;
}

unsigned disc_image_content(const disc_image_t *marker) {
    return marker && marker->ok && marker->single ? marker->content : DISC_IMAGE_ALL;
}

disc_hop_t disc_hop_route(int single_image, unsigned content, unsigned want) {
    if (!single_image) return DISC_HOP_PROMPT;
    return (content & want) ? DISC_HOP_GO : DISC_HOP_NOT_HERE;
}

disc_swap_result_t disc_swap_ensure(const disc_swap_io_t *io, unsigned map, int single_image, unsigned *prompts) {
    if (single_image) {
        if (prompts) *prompts = 0;
        return DISC_SWAP_OK;
    }
    return disc_swap_run(io, map, prompts);
}

disc_look_result_t disc_look_run(const disc_look_io_t *io, uint32_t limit_ms) {
    if (!io->start(io->user))
        return DISC_LOOK_LATE;
    const uint32_t started = io->now_ms(io->user);
    for (;;) {
        int found = 0;
        if (io->answered(io->user, &found))
            return found ? DISC_LOOK_FOUND : DISC_LOOK_MISSING;
        if (io->now_ms(io->user) - started >= limit_ms)
            return DISC_LOOK_LATE;
        io->frame(io->user);
    }
}

void disc_look_drain(const disc_look_io_t *io) {
    int found = 0;
    while (!io->answered(io->user, &found))
        io->frame(io->user);
}
