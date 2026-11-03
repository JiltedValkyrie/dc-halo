#ifndef DCE_SCENE_H
#define DCE_SCENE_H
#include <stdint.h>
int scene_init(void);
/* x added to the whole menu scene and overlay: 64 when the display is the 768x480 mode of the WIDE live test (the 640x480 layout centred), else 0. */
void scene_set_frame_offset(float x);
void scene_shutdown(void);
int scene_ready(void);
int scene_logo_ready(void);
/* xsq: the horizontal squeeze of the 640x480 frame for the TV's shape (menu.h video_xsq: 1 on 4:3, 0.833 on 16:10, 0.75 on 16:9); the user stretches the picture on the TV */
/* The title menu's selected row glow (menu_sink_frame.c records it): a translucent quad under the frame texture, pulsing without a redraw of the frame. */
void scene_set_glow(int on, int x, int y, int w, int h);
/* The wash under the frame (MW_WASH_*): Gouraud quads, no VRAM, no frame pixels, so a press stays cheap (F-MENU-REDO step 2). */
void scene_set_wash(int mode);
/* The next scene_render does not copy and upload the frame again: it is the same as the last upload (main.c menu_cache.c). Ignored until a frame was uploaded. */
void scene_hold_ui(void);
void scene_render(const uint16_t *ui, int compact_logo, uint64_t now, float xsq);
#endif
