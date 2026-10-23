/* Host: gcc -std=c99 -O2 -Isrc tests/opening_look_probe.c src/campaign.c -o probe; probe <a10.dccp> [dt] [difficulty]
 * Steps the REAL a10 opening and mirrors level.c's handlers of the events that gate the look: player_enable_input (CAMP_PLAYER_INPUT: player_input_off), cinematic_start / _stop
 * (CAMP_CAMERA_CINEMATIC: cinematic_on = player_input_off), camera_control (CAMP_CAMERA_CONTROL: scam.on) and camera_set (scam.have). Prints each change and the state at every help text. */
#include "campaign.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv) {
    static campaign_t c;
    float dt=argc>2?(float)atof(argv[2]):1.0f/30.0f,pos[3]={0,0,0};
    unsigned diff=argc>3?(unsigned)atoi(argv[3]):1;
    int input_off=0,cinematic_on=0,scam_on=0,scam_have=0;
    if(campaign_load(&c,argv[1])) { fprintf(stderr,"load: %s\n",c.error);return 2; }
    campaign_start(&c,diff);
    for(unsigned frame=0;frame<(unsigned)(120.0f/dt);++frame) {
        campaign_update(&c,dt,pos);
        unsigned budget=256;
        while(campaign_event(&c) && budget--) {
            campaign_event_t e=*campaign_event(&c);
            double t=frame*dt;
            if(e.type==CAMP_PLAYER && e.aux==CAMP_PLAYER_INPUT) { input_off=!e.arg;printf("%7.2fs player_enable_input %u -> input_off=%d\n",t,e.arg,input_off); }
            else if(e.type==CAMP_CAMERA && e.aux==CAMP_CAMERA_CINEMATIC) { cinematic_on=(int)e.arg;input_off=cinematic_on;printf("%7.2fs cinematic %s -> cinematic_on=%d input_off=%d\n",t,e.arg?"start":"stop",cinematic_on,input_off); }
            else if(e.type==CAMP_CAMERA && e.aux==CAMP_CAMERA_CONTROL) { scam_on=e.arg!=0;printf("%7.2fs camera_control %u -> scam.on=%d scam.have=%d\n",t,e.arg,scam_on,scam_have); }
            else if(e.type==CAMP_CAMERA && e.aux==CAMP_CAMERA_SET) { scam_have=1;printf("%7.2fs camera_set %u (scam.on=%d)\n",t,e.arg,scam_on); }
            else if(e.type==CAMP_HELP && e.aux==CAMP_HELP_TEXT) printf("%7.2fs HELP TEXT %u   [input_off=%d cinematic_on=%d scam.on=%d scam.have=%d] looks %#x\n",t,e.arg,input_off,cinematic_on,scam_on,scam_have,c.state.action_flags&CAMP_ACT_LOOK_ALL);
            else if(e.type==CAMP_HELP && e.aux==CAMP_HELP_SHOW) printf("%7.2fs HELP SHOW %u\n",t,e.arg);
            else if(e.type==CAMP_MOVIE) printf("%7.2fs MOVIE %u\n",t,e.arg);
            campaign_ack(&c,e.id);
            campaign_update(&c,0,pos);
        }
    }
    printf("end: input_off=%d cinematic_on=%d scam.on=%d scam.have=%d looks %#x stage %d\n",input_off,cinematic_on,scam_on,scam_have,c.state.action_flags&CAMP_ACT_LOOK_ALL,c.state.stage);
    return 0;
}
