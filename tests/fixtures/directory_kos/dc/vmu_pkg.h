#ifndef TEST_DIRECTORY_VMU_PKG_H
#define TEST_DIRECTORY_VMU_PKG_H
#include <stddef.h>
#include <stdint.h>
typedef struct {char desc_short[32],desc_long[64],app_id[32];uint8_t *data;unsigned data_len;} vmu_pkg_t;
int vmu_pkg_parse(void *,size_t,vmu_pkg_t *);
int vmu_pkg_build(vmu_pkg_t *,uint8_t **,int *);
#endif
