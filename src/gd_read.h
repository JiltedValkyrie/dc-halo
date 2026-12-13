/* The GD-ROM read bracket (vram_copy.c). GD-ROM reads and PVR DMA copies both run on the
 * SH-4's DMA channel 0, so a read shuts the copy queue's gate and starts once the channel is
 * idle; copies pushed meanwhile wait for the read's end. The cdrom read wraps call it. */
#ifndef GD_READ_H
#define GD_READ_H
/* 0: read now, then call vram_gd_read_end. -1: a copy kept the channel 2 s (a row says so);
 * do not read and do not call vram_gd_read_end. */
int vram_gd_read_begin(void);
void vram_gd_read_end(void);
#endif
