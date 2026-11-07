/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Native generic hit queue. OpenCE899219cc network_damage.c:748-805,2872-2901.
 * Owner PLAYER is session scoped, so a thrown grenade survives its old unit.
 * Target generation is revalidated before reliable submission. No allocation. */
#ifndef DCE_OPENCE_REPORTS_H
#define DCE_OPENCE_REPORTS_H
#include "opence_content.h"
#include "opence_distributed.h"
#define OPENCE_REPORTS_CAPACITY 256u
typedef struct {
    uint8_t encoded[OPENCE_DIST_HIT_BYTES];
    int32_t target;
    uint32_t generation;
} opence_report_entry_t;
typedef struct {
    opence_report_entry_t entry[OPENCE_REPORTS_CAPACITY];
    uint32_t damage[OPENCE_CONTENT_MAX_DAMAGES];
    uint32_t connection, revision, epoch;
    int32_t observed_tick, completed_tick;
    uint16_t head, count, observed, peek;
    uint8_t damages, player, active, clock;
} opence_reports_t;
typedef struct { uint32_t connection, revision, epoch; uint16_t count; } opence_reports_receipt_t;
typedef int (*opence_report_current_fn)(void *, int32_t, uint32_t);
int opence_reports_begin(opence_reports_t *, const opence_load_ticket_t *,
    const opence_content_t *, opence_content_read_fn, void *);
void opence_reports_close(opence_reports_t *);
/* Only actual local damage observation. Caller maps actual loaded damage and
 * captures original owner PLAYER at projectile creation, not current life.
 * Returns1 copied,0 rejected/dropped. BOTH outcomes suppress native local harm. */
int opence_reports_observe(opence_reports_t *, uint32_t connection, uint32_t revision,
    int32_t actual_pre_tick, const opence_hit_report_t *, uint32_t target_generation);
/* Call only after a completed full tick. PEEK/enqueue/commit synchronous.
 * Rejected enqueue retains exact pending bytes. No life/pause reset. */
size_t opence_reports_take(opence_reports_t *, int32_t actual_post_tick,
    opence_report_current_fn, void *, void *, size_t, opence_reports_receipt_t *);
int opence_reports_commit(opence_reports_t *, const opence_reports_receipt_t *);
#endif
