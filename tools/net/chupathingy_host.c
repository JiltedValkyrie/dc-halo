/* HOST-ONLY ctypes bridge to the actual native C codec/lifecycle.
 * Admission only: deliberately no gameplay binding or readiness bypass. */
#include "chupathingy_flow.h"
#include <stdlib.h>
#include <string.h>
typedef struct {opence_session_t session;chupa_flow_t flow;} poc_host_t;
void *chupa_host_new(const char *name,const unsigned char token[16],unsigned now,unsigned version){
    poc_host_t*p=calloc(1,sizeof *p);if(!p)return NULL;
    if(!opence_session_init_version(&p->session,"Halo DCE POC",name,token,version)||
        chupa_flow_begin(&p->flow,1,1,&p->session,NULL,NULL,1,now,1)!=1){free(p);return NULL;}
    return p;
}
void chupa_host_free(void *opaque){poc_host_t*p=opaque;if(!p)return;
    chupa_flow_stop(&p->flow,CHUPA_CANCELLED);opence_session_close(&p->session);
    memset(p,0,sizeof *p);free(p);
}
int chupa_host_next(void*opaque,void*out,unsigned capacity,unsigned now){poc_host_t*p=opaque;int request=-1;
    if(!p || !out || chupa_flow_poll(&p->flow,now,&request)<0)return -1;
    if(request<0)return 0;
    return (int)opence_session_prepare(&p->session,(unsigned)request,out,capacity);
}
int chupa_host_sent(void*opaque){poc_host_t*p=opaque;return p?opence_session_sent(&p->session):0;}
int chupa_host_feed(void*opaque,const void*data,unsigned size,unsigned now){poc_host_t*p=opaque;
    if(!p || (!data&&size) || size>4096)return -1;
    unsigned at=0;while(at<size){size_t used=0;opence_session_event_t e;
        int r=opence_session_feed(&p->session,(const unsigned char*)data+at,size-at,&used,&e);
        if(r<0||!used||used>size-at)return -1;
        at+=(unsigned)used;
        if(r && chupa_flow_event(&p->flow,0,&e,now)<0)return -1;
    }return 1;
}
/* No names, addresses, tokens or raw data leave this interface. */
int chupa_host_info(void*opaque,unsigned*out,unsigned count){poc_host_t*p=opaque;if(!p||!out||count<8)return 0;
    out[0]=p->flow.phase;out[1]=p->flow.reason;out[2]=p->flow.rejection;
    out[3]=p->session.revision;out[4]=p->session.settings.player_count;
    out[5]=opence_session_local_player(&p->session)>=0;
    out[6]=p->session.precached;out[7]=p->session.loaded_revision;
    return p->session.phase==OPENCE_LOBBY && p->session.settings_valid &&
        p->session.settings_bytes==opence_session_settings_size(&p->session) && out[5];
}

int chupa_host_exit(void*opaque,void*out,unsigned capacity){poc_host_t*p=opaque;
    if(!p || !out)return -1;
    return (int)opence_session_prepare(&p->session,OPENCE_REQUEST_EXIT,out,capacity);
}
