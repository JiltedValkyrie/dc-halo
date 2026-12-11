/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include "opence_reports.h"
#include <string.h>
#include "../dce_mem.h"
void opence_reports_close(opence_reports_t *s) { if (s) dce_memset(s,0,sizeof *s); }
int opence_reports_begin(opence_reports_t *s,const opence_load_ticket_t *t,
        const opence_content_t *c,opence_content_read_fn read,void *user) {
    if (!s) return 0;
    opence_reports_close(s);
    if (!t || !c || !read || !t->generation || !t->revision ||
        t->sidecar_crc!=c->crc || c->damages>OPENCE_CONTENT_MAX_DAMAGES ||
        t->local_slot>=128 || t->count<1 || t->count>OPENCE_XP_PLAYERS) return 0;
    { unsigned i=0; while (i<t->count && t->slots[i]!=t->local_slot) i++; if (i==t->count) return 0; }
    for (unsigned i=0;i<c->damages;i++) if (!opence_content_damage(c,read,user,i,&s->damage[i])) {
        opence_reports_close(s); return 0;
    }
    s->damages=(uint8_t)c->damages;s->connection=t->generation;s->revision=t->revision;
    s->player=t->local_slot;s->active=1;s->epoch=1;s->observed_tick=s->completed_tick=-1;
    return 1;
}
int opence_reports_observe(opence_reports_t *s,uint32_t connection,uint32_t revision,
        int32_t tick,const opence_hit_report_t *r,uint32_t generation) {
    if (!s || !s->active || connection!=s->connection || revision!=s->revision ||
        tick<0 || tick<s->observed_tick || tick<s->completed_tick || !r ||
        r->damage.owner_player!=s->player || !generation) return 0;
    if (!s->clock || tick!=s->observed_tick) { s->observed=0;s->observed_tick=tick;s->clock=1; }
    if (s->count==OPENCE_REPORTS_CAPACITY || s->observed==OPENCE_REPORTS_CAPACITY) return 0;
    unsigned i=0;
    while (i<s->damages && (int32_t)s->damage[i]!=r->damage.definition_id) i++;
    if (i==s->damages) return 0;
    opence_report_entry_t *e=&s->entry[(s->head+s->count)%OPENCE_REPORTS_CAPACITY];
    if (!opence_dist_encode_hit(e->encoded,sizeof e->encoded,r)) return 0;
    if (s->epoch==UINT32_MAX) { opence_reports_close(s);return 0; }
    e->target=r->target_id;e->generation=generation;
    s->count++;s->observed++;s->peek=0;s->epoch++;
    return 1;
}
size_t opence_reports_take(opence_reports_t *s,int32_t post,
        opence_report_current_fn current,void *user,void *frame,size_t cap,
        opence_reports_receipt_t *receipt) {
    if (!s || !s->active || !current || !frame || !receipt || post<0 ||
        post<s->completed_tick || (s->clock && post<=s->observed_tick) ||
        cap<8+OPENCE_DIST_HIT_BYTES) return 0;
    if (s->epoch==UINT32_MAX) { opence_reports_close(s);return 0; }
    s->completed_tick=post;s->peek=0;s->epoch++;
    unsigned kept=0;
    for (unsigned i=0;i<s->count;i++) {
        const opence_report_entry_t *e=&s->entry[(s->head+i)%OPENCE_REPORTS_CAPACITY];
        if (current(user,e->target,e->generation)==1) {
            if (i!=kept) s->entry[(s->head+kept)%OPENCE_REPORTS_CAPACITY]=*e;
            kept++;
        }
    }
    s->count=(uint16_t)kept;
    if (!kept) return 0;
    if (cap>OPENCE_DIST_TCP_MAX) cap=OPENCE_DIST_TCP_MAX;
    unsigned n=(unsigned)((cap-8)/OPENCE_DIST_HIT_BYTES);
    if (n>kept) n=kept;
    uint8_t *out=frame;
    for (unsigned i=0;i<n;i++) dce_memcpy(out+8+i*OPENCE_DIST_HIT_BYTES,
        s->entry[(s->head+i)%OPENCE_REPORTS_CAPACITY].encoded,OPENCE_DIST_HIT_BYTES);
    size_t size=opence_dist_frame(frame,cap,OPENCE_DIST_HITS,(uint8_t)n,post,
        out+8,n*OPENCE_DIST_HIT_BYTES,OPENCE_DIST_TCP,OPENCE_DIST_FROM_CLIENT);
    if (!size) return 0;
    s->peek=(uint16_t)n;
    *receipt=(opence_reports_receipt_t){s->connection,s->revision,s->epoch,(uint16_t)n};
    return size;
}
int opence_reports_commit(opence_reports_t *s,const opence_reports_receipt_t *r) {
    if (!s || !s->active || !r || !r->count || r->count!=s->peek || r->count>s->count ||
        r->epoch!=s->epoch || r->connection!=s->connection || r->revision!=s->revision) return 0;
    if (s->epoch==UINT32_MAX) { opence_reports_close(s);return 0; }
    s->head=(uint16_t)((s->head+r->count)%OPENCE_REPORTS_CAPACITY);
    s->count-=r->count;s->peek=0;s->epoch++;
    return 1;
}
