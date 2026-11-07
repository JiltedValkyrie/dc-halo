/* Dreamcast LCD presentation only; match ranking and scores belong to the game.
 * One player per three-second page keeps all uint16 counts legible at 48x32.
 * No retained roster, allocation or flash writes. */
#ifndef DCE_VMU_LEADERBOARD_H
#define DCE_VMU_LEADERBOARD_H
#include "vmu_loadout.h"

static inline void vmu_leaderboard_render(uint8_t *bmp, const char *name,
        unsigned place, unsigned page, unsigned count, uint16_t kills,
        uint16_t deaths, int you) {
    char line[16], label[9];
    memset(bmp, 0, VMU_LCD_BYTES);
    if (!name || !count || count>8 || page>=count || !place || place>8) {
        vmu_lcd_text(bmp, 1, 7, "LEADERBOARD", 1);
        vmu_lcd_text(bmp, 5, 19, "NO MATCH", 1);
        return;
    }
    unsigned n=0;
    while (n<8 && name[n]) {
        char c=name[n]; if (c>='a' && c<='z') c=(char)(c-'a'+'A');
        label[n++]=vmu_font_has(c)?c:'?';
    }
    if (n==8 && name[n]) label[7]='-';
    label[n]=0;
    vmu_lcd_fill(bmp,1,1,46,7);
    snprintf(line,sizeof line,"%u %s",place,label);
    vmu_lcd_text(bmp,1,2,line,0);
    snprintf(line,sizeof line,"KILLS %u",kills);
    vmu_lcd_text(bmp,1,8,line,1);
    snprintf(line,sizeof line,"DEATH %u",deaths);
    vmu_lcd_text(bmp,1,14,line,1);
    if (!deaths) strcpy(line,"K/D -");
    else {
        /* Integer round-to-nearest; input counts are uint16, multiplication fits. */
        unsigned ratio=(kills*100u+deaths/2u)/deaths;
        snprintf(line,sizeof line,"KD %u.%02u",ratio/100u,ratio%100u);
    }
    vmu_lcd_text(bmp,1,20,line,1);
    snprintf(line,sizeof line,"%s %u/%u",you?"YOU":"   ",page+1,count);
    vmu_lcd_text(bmp,1,26,line,1);
}
#endif
