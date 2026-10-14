#ifndef DCE_SCENE_H
#define DCE_SCENE_H
#include <stdint.h>
int scene_init(void);
void scene_shutdown(void);
int scene_ready(void);
int scene_logo_ready(void);
void scene_render(const uint16_t *ui, int compact_logo, uint64_t now);
#endif
