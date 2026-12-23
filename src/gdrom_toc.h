/* GD-ROM images: the game's files are in the high-density area, and the set is two discs. */
#ifndef GDROM_TOC_H
#define GDROM_TOC_H

/* 1 once a GD-ROM has been mounted, 0 on a CD-R. */
int gdrom_mounted(void);
/* The number to ask for: the CD-R set's campaign discs 1 and 2 are GD-ROM 1, its disc 3 is 2. */
unsigned gdrom_disc_number(unsigned cdr_disc);

#endif
