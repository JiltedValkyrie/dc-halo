#ifndef DCE_MENU_BANNER_H
#define DCE_MENU_BANNER_H
/* The level banners of the title menu (F-MENU-BANNERS): one set resident at a time in video memory, loaded by the page that asks for it (menu_sink_frame.c
 * frame_image) and freed when the page does not (or at scene_shutdown, before a level). The pack format is menu_banner_pack.h. */
#include <kos.h>

#define MENU_BANNER_VRAM_RESERVE (480u * 1024u)   /* VRAM that stays free after a set is loaded (the title's own textures and the next page's): a set that would leave less is refused */

/* Loads the set (MW_IMAGE_SP / MW_IMAGE_MP) from /cd/menu_banners_<sp|mp>.pak when it is not resident; any other set is freed first. 1 when the set is resident
 * after the call, 0 when it is refused (no pack, a bad pack, no video memory above the reserve, no main RAM for the read buffer): the page then has no banner. */
int menu_banner_load(int set);
void menu_banner_free(void);
/* The texture header of banner `id` of the resident set `set`, or NULL when that set is not resident or the id is not in it. */
pvr_poly_hdr_t *menu_banner_header(int set, int id);

#endif
