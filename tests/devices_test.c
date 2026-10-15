#include <assert.h>
#include <math.h>
#include "devices.h"
int main(void) {
    devices_t d; devices_init(&d);
    float p[3]={0,0,0},r[9]={1,0,0,0,1,0,0,0,1},lo[3]={-.1f,-1,0},hi[3]={.1f,1,2};
    assert(!devices_add(&d,4,p,r,lo,hi));
    float a[3]={-2,0,1},b[3]={2,0,1},n[3]={0};
    assert(devices_trace(&d,a,b,.2f,n)<.43f && n[0]<0);
    devices_set_position(&d,4,1,1); assert(devices_trace(&d,a,b,.2f,n)==1);
    devices_clear_area(&d); assert(d.position[4]==1);
    assert(!devices_add(&d,4,p,r,lo,hi));
    devices_set_position(&d,4,0,1); devices_set_power(&d,4,0);
    devices_update(&d,.1f,p); assert(d.position[4]==0);
    float inside[3]={0,0,1}; assert(devices_trace(&d,inside,b,.2f,n)==1);
    assert(devices_add(&d,DEVICE_NAMES,p,r,lo,hi)<0);
    /* A scripted close on an automatic door must still reopen by proximity.
     * mission_tunnel waits on its actual position after closing it. */
    devices_set_power(&d,4,1);d.automatic[4]=1;
    devices_set_position(&d,4,0,1);
    for(int i=0;i<6;i++) devices_update(&d,.1f,p);
    assert(d.position[4]>.9f && devices_trace(&d,a,b,.2f,n)==1);
    d.automatic[4]=0;devices_set_position(&d,4,0,1);
    assert(devices_trace(&d,b,a,.2f,n)<.43f && n[0]>0);
    return 0;
}
