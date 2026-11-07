# EVIDENCE ONLY, never linked into a shipped image. usage: qa_dma_row.py cdrom.c
# Row for who left dma_in_progress set (F-MP-DMA-STUCK), counters along the chain, and qa_amp: a test-only spin in the window between
# the sector read's first command submit and its first status check (microseconds, set at boot from the VMU, 0 = off).
import sys
p = sys.argv[1]; s = open(p).read()
def sub(a, b):
    global s
    assert s.count(a) == 1, a
    s = s.replace(a, b)
head = 'unsigned qadbg_set,qadbg_irq,qadbg_irq_off,qadbg_vb,qadbg_rows,qadbg_rs,qa_amp,qadbg_reads,qadbg_else,qadbg_else_ms,qadbg_start_open,qadbg_start_ms,qadbg_else_resp,qadbg_first_ms;\n'
if 're4dc_cdrom_stale_done' not in s: head += 'unsigned re4dc_cdrom_stale_done, re4dc_cdrom_early_done;\n'
sub('static asic_evt_handler_entry_t old_dma_irq', head + 'static asic_evt_handler_entry_t old_dma_irq')
sub('    dma_in_progress = true;\n    dma_blocking = true;\n', '''    dma_in_progress = true;
    dma_blocking = true;
    qadbg_set = 1; qadbg_reads++;
    if(qa_amp) { uint64_t t_ = timer_us_gettime64(); while(timer_us_gettime64() - t_ < qa_amp) {} }
''')
sub('        if(sem_count(&dma_done) > 0) {\n', '        qadbg_else++; qadbg_else_ms = (unsigned)timer_ms_gettime64(); qadbg_else_resp = (unsigned)cmd_response;\n        if(sem_count(&dma_done) > 0) {\n')
sub('        dma_in_progress = true;\n        dma_blocking = block;\n', '        dma_in_progress = true;\n        qadbg_set = block ? 2 : 3;\n        dma_blocking = block;\n')
sub('        rs = syscall_gdrom_dma_transfer(cmd_hnd, &params);\n', '        rs = syscall_gdrom_dma_transfer(cmd_hnd, &params);\n        qadbg_rs = (unsigned)rs;\n')
sub('    params.sec = sector;\n    params.num = cnt;\n\n    if(stream_enabled) {', '    params.sec = sector;\n    params.num = cnt;\n    if(dma_in_progress) { qadbg_start_open++; qadbg_start_ms = (unsigned)timer_ms_gettime64(); }\n\n    if(stream_enabled) {')
a = '        dbglog(DBG_ERROR, "cdrom_stream_request: Previous DMA request is in progress.\\n");\n'
sub(a, a + r'''        if(!qadbg_rows) qadbg_first_ms = (unsigned)timer_ms_gettime64();
        if(qadbg_rows++ % 200 == 0) {
            cd_cmd_chk_status_t st_; size_t rem_ = 0; int live_ = syscall_gdrom_check_command(cmd_hnd, &st_); int chk_ = syscall_gdrom_dma_check(cmd_hnd, &rem_);
            printf("QADMA row=%u set=%u blocking=%d auto=%d stream=%d hnd=%d resp=%d err=%d,%d live=%d lerr=%d,%d chk=%d rem=%u gdst=%lu gden=%lu irq=%u irqoff=%u vb=%u rs=%d size=%u reads=%u else=%u else_ms=%u else_resp=%u start_open=%u start_ms=%u first_ms=%u\n", qadbg_rows, qadbg_set, dma_blocking, dma_auto_unlock, stream_enabled, (int)cmd_hnd, (int)cmd_response, (int)cmd_status.err1, (int)cmd_status.err2, live_, (int)st_.err1, (int)st_.err2, chk_, (unsigned)rem_, (unsigned long)*(volatile uint32_t *)0xa05f7418, (unsigned long)*(volatile uint32_t *)0xa05f7414, qadbg_irq, qadbg_irq_off, qadbg_vb, (int)qadbg_rs, (unsigned)size, qadbg_reads, qadbg_else, qadbg_else_ms, qadbg_else_resp, qadbg_start_open, qadbg_start_ms, qadbg_first_ms);
        }
''')
i = s.index('static void cdrom_vblank('); j = s.index('dma_in_progress = false;', i)
s = s[:j] + 'dma_in_progress = false; qadbg_vb++;' + s[j + len('dma_in_progress = false;'):]
i = s.index('static void g1_dma_irq_hnd('); j = s.index('dma_in_progress = false;', i)
s = s[:j] + 'dma_in_progress = false; qadbg_irq++;' + s[j + len('dma_in_progress = false;'):]
sub('    else if(old_dma_irq.hdl) {', '    else if((qadbg_irq_off++, 0)) {}\n    else if(old_dma_irq.hdl) {')
s = '#include <stdio.h>\n#include <arch/timer.h>\n' + s
open(p, 'w').write(s)
