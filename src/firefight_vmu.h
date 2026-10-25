/* FIREFIGHT's record file HALOFIRE on the first memory card (firefight_vmu.c). 0 ok, -1 no card / no file / a bad file (load leaves the table empty). */
#ifndef DCE_FIREFIGHT_VMU_H
#define DCE_FIREFIGHT_VMU_H
#include "firefight_record.h"
int firefight_vmu_load(ffr_table_t *t);
int firefight_vmu_save(const ffr_table_t *t);
#endif
