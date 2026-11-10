#include <assert.h>
#include <stdio.h>
#include "vmu_leaderboard.h"
static void save(const char *dir,const char *name,const uint8_t *b) {
    char path[1024]; snprintf(path,sizeof path,"%s/%s.pgm",dir,name);
    FILE *f=fopen(path,"wb"); assert(f); fprintf(f,"P5\n48 32\n255\n");
    for(int y=0;y<32;y++)for(int x=0;x<48;x++)fputc(b[y*6+x/8]&(128>>(x%8))?0:255,f);
    fclose(f);
}
int main(int argc,char **argv) {
    struct { uint8_t pre[8],b[192],post[8]; } guarded;
    memset(&guarded,0xa5,sizeof guarded);
    uint8_t expected[192]={0};
    vmu_leaderboard_render(guarded.b,"LAMB",1,0,2,17,4,1);
    if(argc>1)save(argv[1],"local",guarded.b);
    vmu_lcd_text(expected,1,20,"KD 4.25",1);
    assert(!memcmp(guarded.b+20*6,expected+20*6,5*6));
    vmu_leaderboard_render(guarded.b,"LongPlayerName",8,7,8,65535,1,0);
    if(argc>1)save(argv[1],"maximum",guarded.b);
    memset(expected,0,sizeof expected);vmu_lcd_fill(expected,1,1,46,7);vmu_lcd_text(expected,1,2,"8 LONGPLAY",0);
    assert(!memcmp(guarded.b,expected,8*6));   /* a long name is cut at 8, no dash (Gouache 2026-11-09: BELLADON) */
    memset(expected,0,sizeof expected);vmu_lcd_text(expected,1,20,"KD 65535.00",1);
    assert(!memcmp(guarded.b+20*6,expected+20*6,5*6));
    {   /* her names 2026-11-10: the three new bots, cut at 8, every letter a glyph (no '?'), no dash */
        static const char *const names[3]={"Sandbagger","AceReddick","Baronmind"}, *const cut[3]={"2 SANDBAGG","2 ACEREDDI","2 BARONMIN"};
        for(int k=0;k<3;k++) {
            for(const char *c=cut[k]+2;*c;c++) assert(vmu_font_has(*c));
            vmu_leaderboard_render(guarded.b,names[k],2,1,8,10,4,0);
            memset(expected,0,sizeof expected);vmu_lcd_fill(expected,1,1,46,7);vmu_lcd_text(expected,1,2,cut[k],0);
            assert(!memcmp(guarded.b,expected,8*6));
        }
    }
    vmu_leaderboard_render(guarded.b,"PEER",1,1,2,0,0,0);
    if(argc>1)save(argv[1],"zero",guarded.b);
    memset(expected,0,sizeof expected);vmu_lcd_text(expected,1,20,"K/D -",1);
    assert(!memcmp(guarded.b+20*6,expected+20*6,5*6));
    vmu_leaderboard_render(guarded.b,NULL,0,0,0,0,0,0);
    if(argc>1)save(argv[1],"unavailable",guarded.b);
    for(int i=0;i<8;i++)assert(guarded.pre[i]==0xa5&&guarded.post[i]==0xa5);
    puts("VMU leaderboard renderer PASS");return 0;
}
