#include <assert.h>
#include <stdio.h>
#include "weapon_audio.h"
#include "sfx.h"
static int starts, loops, kills, stops, available=1;
int sfx_block_find(const char *name,sfx_block_t *b) { (void)name; b->first=42;b->count=1;b->loop=1;return available?0:-1; }
int sfx_preload_block(uint32_t first,uint32_t count) { assert(first==42 && count==1);return 1; }
int sfx_play(uint32_t tag,int volume,int pan) { assert(tag==7 && volume==200 && pan==128);starts++;return 3; }
uint32_t sfx_duration_ms(uint32_t tag) { assert(tag==7);return 100; }
void sfx_stop(int chan) { assert(chan==3);stops++; }
int sfx_loop_start(uint32_t entry,int volume,int pan) { assert(entry==42 && volume==200 && pan==128);loops++;return 9; }
void sfx_loop_kill(int chan) { if(chan>=0) { assert(chan==9);kills++; } }
int main(void) {
    weapon_audio_load();
    weapon_audio_update(1,1,7,.01f);assert(starts==1 && loops==0);
    weapon_audio_update(1,0,7,.05f);assert(loops==0);
    weapon_audio_update(1,0,7,.06f);assert(loops==1);
    for(int i=0;i<500;i++) weapon_audio_update(1,0,7,.033f);
    assert(loops==1 && starts==1);
    weapon_audio_update(0,0,7,.033f);assert(kills==1 && stops==0);
    weapon_audio_update(1,1,7,.01f);weapon_audio_silence();assert(stops==1);
    weapon_audio_update(1,0,7,.03f);assert(loops==2); /* resume held charge, no repeated start */
    weapon_audio_load();assert(kills==2); /* area teardown */
    available=0;weapon_audio_load();weapon_audio_update(1,0,7,.03f);assert(loops==2);
    puts("weapon audio ok");return 0;
}
