/* DCE directory v1: authenticated bounded schema, separate from native invites. */
#include "directory_dce.h"
#include "directory_json.h"
#include "net_proto.h"
#include <string.h>
#include "../dce_mem.h"
typedef directory_json_span_t span;
typedef directory_json_iter_t iter;
#define begin directory_json_begin
#define next directory_json_next
#define text directory_json_text
#define number directory_json_uint
static int literal(span s,const char *v) {char b[32];return text(s,b,sizeof b)&&!strcmp(b,v);}
static int boolean(span s,int *v) {
    if(s.n==4&&!memcmp(s.p,"true",4)){*v=1;return 1;}
    if(s.n==5&&!memcmp(s.p,"false",5)){*v=0;return 1;}return 0;
}
static int hex_text(span s,char *out,size_t size) {
    return text(s,out,size)&&strlen(out)==size-1&&directory_json_lower_hex(out,size-1);
}
static int timestamp(const char *s,uint32_t *out) {
    if(!s||!*s)return 0;
    return number((span){(const uint8_t *)s,strlen(s)},out);
}
static int ipv4(const char *address,uint32_t *ip) {
    uint32_t v=0;const char *c=address;
    for(unsigned part=0;part<4;part++) {
        unsigned x=0,digits=0;const char *start=c;
        while(*c>='0'&&*c<='9'){x=x*10+(unsigned)(*c++-'0');if(++digits>3||x>255)return 0;}
        if(!digits||(digits>1&&*start=='0')||(part<3?*c++!='.':*c!=0))return 0;
        v=(v<<8)|x;
    }
    /* Permit operator-reviewed LAN endpoints; never unspecified/multicast. */
    if(!(v>>24)||(v>>24)>=224||v==0xffffffffu)return 0;
    *ip=v;return 1;
}
static int endpoint(span s,uint32_t *ip,uint16_t *port) {
    iter it;span f;char key[32],address[16];int more;unsigned seen=0;uint32_t p=0;
    if(!begin(&it,s,'{'))return 0;
    while((more=next(&it,key,&f))>0) {
        unsigned bit=!strcmp(key,"ip")?1:!strcmp(key,"port")?2:0;
        if(!bit||(seen&bit))return 0;
        seen|=bit;
        if(bit==1&&!text(f,address,sizeof address))return 0;
        if(bit==2&&(!number(f,&p)||p<1024||p>65535))return 0;
    }
    if(more<0||seen!=3||!ipv4(address,ip))return 0;
    *port=(uint16_t)p;return 1;
}
static void hex16(const char in[33],uint8_t out[16]) {
    for(unsigned i=0;i<16;i++) {
        unsigned a=(unsigned char)in[i*2],b=(unsigned char)in[i*2+1];
        a=a<='9'?a-'0':a-'a'+10;b=b<='9'?b-'0':b-'a'+10;out[i]=(uint8_t)((a<<4)|b);
    }
}
static int relay_grant(span s,uint32_t *ip,uint16_t *port,uint8_t token[16]) {
    iter it;span f;char key[32],address[16],hex[33];int more;unsigned seen=0;uint32_t p=0;
    if(!begin(&it,s,'{'))return 0;
    while((more=next(&it,key,&f))>0) {
        unsigned bit=!strcmp(key,"host")?1:!strcmp(key,"port")?2:!strcmp(key,"token")?4:0;
        if(!bit||(seen&bit))return 0;
        seen|=bit;
        if(bit==1&&!text(f,address,sizeof address))return 0;
        if(bit==2&&(!number(f,&p)||p<1024||p>65535))return 0;
        if(bit==4&&!hex_text(f,hex,sizeof hex))return 0;
    }
    if(more<0||seen!=7||!ipv4(address,ip))return 0;
    *port=(uint16_t)p;hex16(hex,token);return 1;
}
static int entry(directory_dce_entry_t *out,span s,uint32_t now) {
    static const char *const names[]={"id","key_id","protocol","family","network_version",
        "build","map","map_crc","mode","score","players","capacity","name","sequence",
        "time","instance","game_port","endpoint","updated","expires","reachable","flags"};
    iter it;span f;char key[32];uint32_t seen=0,game_port=0;int more;
    dce_memset(out,0,sizeof *out);
    if(!begin(&it,s,'{'))return 0;
    while((more=next(&it,key,&f))>0) {
        unsigned i;uint32_t n=0;
        for(i=0;i<sizeof names/sizeof *names;i++)if(!strcmp(key,names[i]))break;
        if(i==sizeof names/sizeof *names||(seen&(1u<<i)))return 0;
        seen|=1u<<i;
        if(i==0||i==1||i==15) {if(!hex_text(f,i==0?out->id:i==1?out->key_id:out->instance,17))return 0;continue;}
        if(i==3){if(!literal(f,"dce-net"))return 0;continue;}
        if(i==12){if(!text(f,out->name,sizeof out->name)||!out->name[0])return 0;
            size_t len=strlen(out->name);if(out->name[0]==' '||out->name[len-1]==' ')return 0;
            for(size_t j=0;j<len;j++)if((unsigned char)out->name[j]<32||(unsigned char)out->name[j]>126)return 0;
            continue;}
        if(i==17){if(!endpoint(f,&out->ip,&out->port))return 0;continue;}
        if(i==20){int b;if(!boolean(f,&b)||!b)return 0;continue;}
        if(!number(f,&n))return 0;
        switch(i) {
        case 2:if(n!=1)return 0;break;
        case 4:if(n!=NET_DIRECTORY_VERSION)return 0;break;
        case 5:out->build=n;break;
        case 6:if(n>255)return 0;out->map=(uint8_t)n;break;
        case 7:out->map_crc=n;break;
        case 8:if(n>255)return 0;out->mode=(uint8_t)n;break;
        case 9:if(n>255)return 0;out->score=(uint8_t)n;break;
        case 10:if(n<1||n>NET_MAX_PLAYERS)return 0;out->players=(uint8_t)n;break;
        case 11:if(n<2||n>NET_MAX_PLAYERS)return 0;out->capacity=(uint8_t)n;break;
        case 21:if(n>3)return 0;out->flags=(uint8_t)n;break;
        case 13:if(!n)return 0;out->sequence=n;break;
        case 14:out->time=n;break;
        case 16:game_port=n;break;
        case 18:out->updated=n;break;
        case 19:out->expires=n;break;
        default:return 0;
        }
    }
    if(more<0||seen!=((1u<<22)-1)||!net_game_valid(out->mode,out->score)||out->players>out->capacity||game_port!=out->port||out->updated>UINT32_MAX-90||
       out->expires!=out->updated+90||out->expires<=now||out->updated>now||
       (out->time>out->updated?out->time-out->updated:out->updated-out->time)>300)return 0;
    return 1;
}
static int authenticate(const uint8_t *body,size_t n,const directory_headers_t *h,
    const directory_trust_t *trust,const directory_crypto_t *crypto,const char *stamp,char id[17],uint32_t *utc) {
    return trust&&trust->time_trusted==1&&trust->network_version==NET_DIRECTORY_VERSION&&
        timestamp(stamp,utc)&&directory_response_authenticate(body,n,h,trust->key,crypto,id)&&
        directory_json_valid(body,n);
}
int directory_dce_read(directory_dce_response_t *out,const uint8_t *body,size_t n,
    const directory_headers_t *h,const directory_trust_t *trust,const directory_crypto_t *crypto,const char *stamp) {
    if(!out)return 0;
    dce_memset(out,0,sizeof *out);
    char id[17],key[32];uint32_t utc=0,seen=0;iter it;span f,rows={0};int more;
    if(!authenticate(body,n,h,trust,crypto,stamp,id,&utc)||!begin(&it,(span){body,n},'{'))return 0;
    while((more=next(&it,key,&f))>0) {
        unsigned bit=!strcmp(key,"protocol")?1:!strcmp(key,"family")?2:!strcmp(key,"network_version")?4:
            !strcmp(key,"master")?8:!strcmp(key,"ttl")?16:!strcmp(key,"truncated")?32:!strcmp(key,"servers")?64:!strcmp(key,"nonce")?128:0;
        uint32_t value;int b;
        if(!bit||(seen&bit))goto fail;
        /* Signed echo of the client's nonce: only when asked for, and it must match. */
        if(bit==128){char echo[33];if(!trust->nonce||!hex_text(f,echo,sizeof echo)||strcmp(echo,trust->nonce))goto fail;}
        seen|=bit;
        if(bit==1&&(!number(f,&value)||value!=1))goto fail;
        if(bit==2&&!literal(f,"dce-net"))goto fail;
        if(bit==4&&(!number(f,&value)||value!=NET_DIRECTORY_VERSION))goto fail;
        if(bit==8&&!directory_json_master(f,id,trust->now,&out->master_time))goto fail;
        if(bit==16&&(!number(f,&value)||value!=90))goto fail;
        if(bit==32){if(!boolean(f,&b))goto fail;out->truncated=(uint8_t)b;}
        if(bit==64)rows=f;
    }
    if(more<0||(seen&127)!=127||(trust->nonce&&!(seen&128))||utc!=out->master_time||!begin(&it,rows,'['))goto fail;
    unsigned count=0;
    while((more=next(&it,NULL,&f))>0) {
        directory_dce_entry_t candidate;
        if(++count>DIRECTORY_ROWS_MAX)goto fail;
        if(!entry(&candidate,f,out->master_time))continue;
        for(unsigned i=0;i<out->count;i++)if(!strcmp(candidate.id,out->entries[i].id))goto fail;
        out->entries[out->count++]=candidate;
    }
    if(more<0)goto fail;
    return 1;
fail:dce_memset(out,0,sizeof *out);return 0;
}
int directory_dce_ticket_read(directory_dce_ticket_t *out,const uint8_t *body,size_t n,
    const directory_headers_t *h,const directory_trust_t *trust,const directory_crypto_t *crypto,const char *stamp) {
    if(!out)return 0;
    dce_memset(out,0,sizeof *out);
    char id[17],key[32],ticket[33];uint32_t utc=0,seen=0;iter it;span f;int more;
    if(!authenticate(body,n,h,trust,crypto,stamp,id,&utc)||!begin(&it,(span){body,n},'{'))return 0;
    while((more=next(&it,key,&f))>0) {
        unsigned bit=!strcmp(key,"protocol")?1:!strcmp(key,"family")?2:!strcmp(key,"id")?4:
            !strcmp(key,"master")?8:!strcmp(key,"ticket")?16:!strcmp(key,"expires")?32:
            !strcmp(key,"interval")?64:!strcmp(key,"ttl")?128:!strcmp(key,"relay")?256:0;
        uint32_t value;
        if(!bit||(seen&bit))goto fail;
        seen|=bit;
        if(bit==1&&(!number(f,&value)||value!=1))goto fail;
        if(bit==2&&!literal(f,"dce-net"))goto fail;
        if(bit==4&&!hex_text(f,out->id,sizeof out->id))goto fail;
        if(bit==8&&!directory_json_master(f,id,trust->now,&out->master_time))goto fail;
        if(bit==16&&!hex_text(f,ticket,sizeof ticket))goto fail;
        if(bit==32&&!number(f,&out->expires))goto fail;
        if(bit==64&&(!number(f,&value)||value!=30))goto fail;
        if(bit==128&&(!number(f,&value)||value!=90))goto fail;
        if(bit==256&&!relay_grant(f,&out->relay_ip,&out->relay_port,out->relay_token))goto fail;
    }
    if(more<0||(seen&255)!=255||utc!=out->master_time||utc>UINT32_MAX-30||out->expires!=utc+30)goto fail;
    hex16(ticket,out->ticket);
    return 1;
fail:dce_memset(out,0,sizeof *out);return 0;
}
int directory_dce_join_read(directory_dce_join_t *out,const char want[17],const uint8_t *body,size_t n,
    const directory_headers_t *h,const directory_trust_t *trust,const directory_crypto_t *crypto,const char *stamp) {
    if(!out||!want)return 0;
    dce_memset(out,0,sizeof *out);
    char id[17],key[32],got[17],address[16],token[33];uint32_t utc=0,seen=0,port=0,expires=0,master=0;iter it;span f;int more;
    if(!authenticate(body,n,h,trust,crypto,stamp,id,&utc)||!begin(&it,(span){body,n},'{'))return 0;
    while((more=next(&it,key,&f))>0) {
        unsigned bit=!strcmp(key,"protocol")?1:!strcmp(key,"family")?2:!strcmp(key,"id")?4:!strcmp(key,"master")?8:
            !strcmp(key,"host")?16:!strcmp(key,"port")?32:!strcmp(key,"token")?64:!strcmp(key,"expires")?128:0;
        uint32_t value;
        if(!bit||(seen&bit))goto fail;
        seen|=bit;
        if(bit==1&&(!number(f,&value)||value!=1))goto fail;
        if(bit==2&&!literal(f,"dce-net"))goto fail;
        if(bit==4&&!hex_text(f,got,sizeof got))goto fail;
        if(bit==8&&!directory_json_master(f,id,trust->now,&master))goto fail;
        if(bit==16&&!text(f,address,sizeof address))goto fail;
        if(bit==32&&(!number(f,&port)||port<1024||port>65535))goto fail;
        if(bit==64&&!hex_text(f,token,sizeof token))goto fail;
        if(bit==128&&!number(f,&expires))goto fail;
    }
    if(more<0||seen!=255||utc!=master||strcmp(got,want)||utc>UINT32_MAX-30||expires!=utc+30||!ipv4(address,&out->ip))goto fail;
    out->port=(uint16_t)port;hex16(token,out->token);
    return 1;
fail:dce_memset(out,0,sizeof *out);return 0;
}
