/* Test ELF only, never in an image: real KOS vmufs and vmu_pkg with a throwaway VMU. Server simulated in this file, no network. Result file DCONTEST read by the host. */
#include "net/directory_console.h"
#include "net/directory_seed.h"
#include <kos.h>
#include <dc/maple.h>
#include <dc/vmu_pkg.h>
#include <dc/vmufs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <arch/rtc.h>
#include <time.h>
KOS_INIT_FLAGS(INIT_DEFAULT);
void directory_console_kos_set_clock(uint32_t);
mutex_t lock=MUTEX_INITIALIZER;
static directory_seed_session_t session;
mutex_t *directory_platform_lock(void){return &lock;}
directory_seed_session_t *directory_platform_session(void){return &session;}
uint32_t directory_platform_heap_free(void){return UINT32_MAX;}
static uint32_t simulated=1793800000;
static int fake_time(void *c,const uint8_t r[64],uint32_t *u,uint8_t salt[32]){(void)c;(void)r;*u=simulated;memset(salt,0x5a,32);return 0;}
static const uint8_t test_master[32]={1,2,3,4};
static int fake_post(void *c,const char *route,const char *b,size_t n,char *o,size_t cap,size_t *len){(void)c;(void)route;(void)b;(void)n;(void)o;(void)cap;(void)len;return 1;}
static int result_write_named(maple_device_t *vmu,const char *name,const char *text) {
    vmu_pkg_t p;uint8_t *data=NULL;int n=0;memset(&p,0,sizeof p);
    strcpy(p.desc_short,"probe");strcpy(p.desc_long,"console setup probe");strcpy(p.app_id,"HaloDCE");
    p.data=(const uint8_t *)text;p.data_len=(int)strlen(text);
    if(vmu_pkg_build(&p,&data,&n)<0)return 0;
    const int r=vmufs_write(vmu,name,data,n,VMUFS_OVERWRITE)>=0;free(data);return r;
}
int main(void) {
    thd_sleep(800);
    maple_device_t *vmu=maple_enum_type(0,MAPLE_FUNC_MEMCARD);
    if(!vmu){puts("PROBE no vmu");return 1;}
    directory_console_ops_t o;directory_console_kos_vmu_ops(&o,vmu);
    o.signed_time=fake_time;o.post=fake_post;o.master_key=test_master;
    uint8_t root[32];for(unsigned i=0;i<32;i++)root[i]=(uint8_t)(0xA0+i); /* public test bytes */
    const time_t rtc_before=rtc_unix_secs();
    char out[200];
    static const char foreign[]="foreign save that must survive";
    result_write_named(vmu,"OTHERGME",foreign);
    const int free_before=vmufs_free_blocks(vmu);
    const int first=directory_console_setup(&o,root,1);
    const time_t now=time(NULL);
    const int free_after=vmufs_free_blocks(vmu);
    /* Second setup must keep HALONETK; sync must ratchet HALONETR through real files. */
    const int again=directory_console_setup(&o,root,1);
    simulated+=86400;
    const uint8_t extra[4]={1,2,3,4};
    const int sync=directory_console_sync(&o,extra,4);
    /* No-replace write of an existing file must fail in real vmufs. */
    uint8_t scratch[104]={0};
    const int overwrite=o.write(o.context,"HALONETK",scratch,sizeof scratch,0);
    const int full_write=directory_console_enroll(&o);
    const time_t rtc_after=rtc_unix_secs();
    snprintf(out,sizeof out,"first=%d again=%d sync=%d overwrite=%d enroll=%d free=%d/%d clock_ok=%d rtc_same=%d armed=%d\n",first,again,sync,overwrite,full_write,free_before,free_after,
        now>=(time_t)1793800000&&now<(time_t)1793800000+60,rtc_after-rtc_before<60,session.armed);
    puts(out);
    result_write_named(vmu,"DCONTEST",out);
    puts("PROBE DONE");
    for(;;)thd_sleep(1000);
    return 0;
}
