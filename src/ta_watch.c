#include <kos.h>
#include <dc/asic.h>
#include <stdio.h>
#include "ta_watch.h"
#include "dce_mem.h"

static volatile uint32_t isp_count, opb_count, input_count;
static uint32_t isp_seen, opb_seen, input_seen, frame_no;
static uint64_t last_print_ms;

static void ta_event(uint32_t code, void *data) {
    (void)data;
    if (code == ASIC_EVT_PVR_ISP_OUTOFMEM) isp_count++;
    else if (code == ASIC_EVT_PVR_OPB_OUTOFMEM) {
        opb_count++;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        /* #502: b34 guest hung in the draw wait on this error before ta_watch_frame could print; one row from the interrupt names it.
         * It names the hang only: KOS has no way to abort the stuck render. */
        if (opb_count == 1u) dbgio_printf("TA OPB out of memory: the render will not finish (frame %lu)\n", (unsigned long)frame_no);
#endif
    }
    else if (code == ASIC_EVT_PVR_TA_INPUT_OVERFLOW) input_count++;
}

void ta_watch_start(void) {
    isp_count = opb_count = input_count = 0;
    isp_seen = opb_seen = input_seen = 0;
    asic_evt_set_handler(ASIC_EVT_PVR_ISP_OUTOFMEM, ta_event, NULL);
    asic_evt_enable(ASIC_EVT_PVR_ISP_OUTOFMEM, ASIC_IRQ_DEFAULT);
    asic_evt_set_handler(ASIC_EVT_PVR_OPB_OUTOFMEM, ta_event, NULL);
    asic_evt_enable(ASIC_EVT_PVR_OPB_OUTOFMEM, ASIC_IRQ_DEFAULT);
    asic_evt_set_handler(ASIC_EVT_PVR_TA_INPUT_OVERFLOW, ta_event, NULL);
    asic_evt_enable(ASIC_EVT_PVR_TA_INPUT_OVERFLOW, ASIC_IRQ_DEFAULT);
}

void ta_watch_frame(void) {
    frame_no++;
    const uint32_t isp = isp_count, opb = opb_count, input = input_count;
    if (isp == isp_seen && opb == opb_seen && input == input_seen) return;
    const uint64_t now = timer_ms_gettime64();
    if (now - last_print_ms < 1000) return;
    last_print_ms = now;
    pvr_stats_t stats;
    const int ok = pvr_get_stats(&stats) == 0;
    printf("TA WATCH frame %lu: ISP out of memory +%lu (%lu), OPB out of memory +%lu (%lu), input overflow +%lu (%lu); vertex buffer last frame %lu KB, peak %lu KB\n",
           (unsigned long)frame_no, (unsigned long)(isp - isp_seen), (unsigned long)isp, (unsigned long)(opb - opb_seen), (unsigned long)opb,
           (unsigned long)(input - input_seen), (unsigned long)input, ok ? (unsigned long)(stats.vtx_buffer_used / 1024) : 0ul, ok ? (unsigned long)(stats.vtx_buffer_used_max / 1024) : 0ul);
    isp_seen = isp; opb_seen = opb; input_seen = input;
}
