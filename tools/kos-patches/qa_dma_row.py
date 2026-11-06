# EVIDENCE ONLY. usage: dbg.py cdrom.c  adds the stuck-flag row
import sys
p = sys.argv[1]; s = open(p).read()
def sub(a, b):
    global s
    assert s.count(a) == 1, a
    s = s.replace(a, b)
sub('static asic_evt_handler_entry_t old_dma_irq', 'unsigned qadbg_set,qadbg_irq,qadbg_irq_off,qadbg_vb,qadbg_rows,qadbg_rs;\nstatic asic_evt_handler_entry_t old_dma_irq')
sub('    dma_in_progress = true;\n    dma_blocking = true;\n', '    dma_in_progress = true;\n    dma_blocking = true;\n    qadbg_set = 1;\n')
sub('        dma_in_progress = true;\n        dma_blocking = block;\n', '        dma_in_progress = true;\n        qadbg_set = block ? 2 : 3;\n        dma_blocking = block;\n')
sub('        rs = syscall_gdrom_dma_transfer(cmd_hnd, &params);\n', '        rs = syscall_gdrom_dma_transfer(cmd_hnd, &params);\n        qadbg_rs = (unsigned)rs;\n')
a = '        dbglog(DBG_ERROR, "cdrom_stream_request: Previous DMA request is in progress.\\n");\n'
sub(a, a + r'''        if(qadbg_rows++ % 200 == 0) {
            cd_cmd_chk_status_t st_; size_t rem_ = 0; int live_ = syscall_gdrom_check_command(cmd_hnd, &st_); int chk_ = syscall_gdrom_dma_check(cmd_hnd, &rem_);
            printf("QADMA row=%u set=%u blocking=%d auto=%d stream=%d hnd=%d resp=%d err=%d,%d live=%d lerr=%d,%d chk=%d rem=%u gdst=%lu gden=%lu irq=%u irqoff=%u vb=%u rs=%d size=%u\n", qadbg_rows, qadbg_set, dma_blocking, dma_auto_unlock, stream_enabled, (int)cmd_hnd, (int)cmd_response, (int)cmd_status.err1, (int)cmd_status.err2, live_, (int)st_.err1, (int)st_.err2, chk_, (unsigned)rem_, (unsigned long)*(volatile uint32_t *)0xa05f7418, (unsigned long)*(volatile uint32_t *)0xa05f7414, qadbg_irq, qadbg_irq_off, qadbg_vb, (int)qadbg_rs, (unsigned)size);
        }
''')
i = s.index('static void cdrom_vblank('); j = s.index('dma_in_progress = false;', i)
s = s[:j] + 'dma_in_progress = false; qadbg_vb++;' + s[j + len('dma_in_progress = false;'):]
i = s.index('static void g1_dma_irq_hnd('); j = s.index('dma_in_progress = false;', i)
s = s[:j] + 'dma_in_progress = false; qadbg_irq++;' + s[j + len('dma_in_progress = false;'):]
sub('    else if(old_dma_irq.hdl) {', '    else if((qadbg_irq_off++, 0)) {}\n    else if(old_dma_irq.hdl) {')
s = '#include <stdio.h>\n' + s
open(p, 'w').write(s)
