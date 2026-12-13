/* Real session envelope and damage channel under deterministic loss/reordering.
 * This fixture deliberately does not stand in for the gameplay consumer. */
#include <stdio.h>
#include <stdlib.h>
#include "mp_damage.h"
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#c);exit(1); } } while (0)
static mp_damage_tx_t tx;
static mp_damage_rx_t rx;
static net_session_t host,guest;
static const uint32_t nonce=7,seed=19;
static mp_damage_event_t hit(unsigned n) {
    mp_damage_event_t e={.life=4,.tick=100+n,.effect=n,.source={1,2,3},
        .impulse={.25f,-.5f,2},.stun=.5f,.scale=1,.stun_ticks=9};
    return e;
}
static void reset(void) {
    memset(&tx,0,sizeof tx);memset(&rx,0,sizeof rx);
    /* Already admitted session; handshake/lifecycle are separate existing tests. */
    net_session_init(&host,NET_ROLE_HOST,1,123,2,5151,0);
    net_session_init(&guest,NET_ROLE_GUEST,1,123,1,5150,0);
    host.state=guest.state=NET_S_JOINED;
}
static int deliver(net_session_t *from,net_session_t *to,int kind,const uint8_t *payload,unsigned len,uint8_t *received) {
    uint8_t packet[NET_MAX_PACKET],reply[NET_MAX_PACKET];
    unsigned n=net_session_wrap(from,kind,payload,len,packet),body_len,reply_len;
    int actual;const uint8_t *body;
    CHECK(n && n<=NET_MAX_PACKET);
    int result=net_session_recv(to,packet,n,from==&host?1u:2u,from==&host?5150:5151,500,
        &actual,&body,&body_len,reply,&reply_len);
    CHECK(!reply_len);
    if(result==NET_RX_DATA) { CHECK(actual==kind && body_len==len);memcpy(received,body,len); }
    return result;
}
static void loss_and_order(void) {
    reset();uint8_t data[MP_DAMAGE_BYTES],wire[MP_DAMAGE_BYTES],ack[MP_DAMAGE_ACK_BYTES];
    uint8_t dropped[NET_MAX_PACKET];
    for(unsigned i=1;i<=10;i++) { mp_damage_event_t e=hit(i);CHECK(mp_damage_push(&tx,&e)); }
    CHECK(mp_damage_send(&tx,nonce,seed,0,1,data)==MP_DAMAGE_BYTES); /* drop first batch */
    CHECK(net_session_wrap(&host,NET_K_DAMAGE,data,MP_DAMAGE_BYTES,dropped));
    CHECK(!mp_damage_send(&tx,nonce,seed,0,1,data));
    for(unsigned ms=400;ms<=1200;ms+=400) {
        unsigned n=mp_damage_send(&tx,nonce,seed,ms,1,data);
        CHECK(deliver(&host,&guest,NET_K_DAMAGE,data,n,wire)==NET_RX_DATA);
        CHECK(mp_damage_receive(&rx,nonce,seed,wire,n));
        CHECK(!mp_damage_peek(&rx) && !mp_damage_ack_send(&rx,nonce,seed,ms,1,ack));
    }
    /* New snapshots push the lost outer packet beyond the 16-packet window.
     * Retrying its application records must use a fresh outer sequence. */
    for(unsigned k=0;k<25;k++) CHECK(deliver(&host,&guest,NET_K_SNAP,data,4,wire)==NET_RX_DATA);
    unsigned n=mp_damage_send(&tx,nonce,seed,1600,1,data);
    CHECK(deliver(&host,&guest,NET_K_DAMAGE,data,n,wire)==NET_RX_DATA);
    CHECK(mp_damage_receive(&rx,nonce,seed,wire,n));
    CHECK(!mp_damage_ack_send(&rx,nonce,seed,1600,1,ack)); /* receipt is not application */
    float impulse=0;
    for(unsigned i=1;i<=10;i++) {
        const mp_damage_event_t *e=mp_damage_peek(&rx);CHECK(e && e->effect==i && e->life==4);
        impulse+=e->impulse[2];CHECK(mp_damage_applied(&rx,500));
    }
    CHECK(impulse==20 && !mp_damage_peek(&rx) && !mp_damage_applied(&rx,500));
    CHECK(mp_damage_ack_send(&rx,nonce,seed,1600,1,ack)==MP_DAMAGE_ACK_BYTES); /* drop ACK */
    CHECK(net_session_wrap(&guest,NET_K_DAMAGE_ACK,ack,sizeof ack,dropped));
    CHECK(!mp_damage_ack_send(&rx,nonce,seed,1600,1,ack));
    n=mp_damage_send(&tx,nonce,seed,2000,1,data);
    CHECK(deliver(&host,&guest,NET_K_DAMAGE,data,n,wire)==NET_RX_DATA);
    CHECK(mp_damage_receive(&rx,nonce,seed,wire,n) && !mp_damage_peek(&rx));
    CHECK(mp_damage_ack_send(&rx,nonce,seed,2000,1,ack)==MP_DAMAGE_ACK_BYTES);
    CHECK(deliver(&guest,&host,NET_K_DAMAGE_ACK,ack,sizeof ack,wire)==NET_RX_DATA);
    CHECK(mp_damage_ack_receive(&tx,nonce,seed,wire,sizeof ack));
    CHECK(tx.ack==10 && tx.guest_tick_valid && tx.guest_tick==500);
    CHECK(!mp_damage_send(&tx,nonce,seed,2400,1,data));
    net_put32(ack+12,999);CHECK(mp_damage_ack_receive(&tx,nonce,seed,ack,sizeof ack));
    CHECK(tx.guest_tick==500); /* repeated ACK cannot move the prediction fence */
    net_put32(ack+8,9);CHECK(mp_damage_ack_receive(&tx,nonce,seed,ack,sizeof ack));
    CHECK(tx.ack==10 && tx.guest_tick==500);
}
static void atomic_validation(void) {
    reset();uint8_t data[MP_DAMAGE_BYTES],bad[MP_DAMAGE_BYTES],ack[MP_DAMAGE_ACK_BYTES];
    for(unsigned i=0;i<3;i++) { mp_damage_event_t e=hit(i);CHECK(mp_damage_push(&tx,&e)); }
    unsigned n=mp_damage_send(&tx,nonce,seed,0,0,data);CHECK(n==MP_DAMAGE_BYTES);
    const mp_damage_rx_t before=rx;
    CHECK(!mp_damage_receive(&rx,nonce+1,seed,data,n));
    CHECK(!mp_damage_receive(&rx,nonce,seed+1,data,n));
    for(unsigned len=0;len<n;len++) CHECK(!mp_damage_receive(&rx,nonce,seed,data,len));
    memcpy(bad,data,n);bad[15]=1;CHECK(!mp_damage_receive(&rx,nonce,seed,bad,n));
    memcpy(bad,data,n);bad[12]=4;CHECK(!mp_damage_receive(&rx,nonce,seed,bad,n));
    memcpy(bad,data,n);net_put32(bad+8,33);CHECK(!mp_damage_receive(&rx,nonce,seed,bad,n));
    const unsigned fields[]={12,16,20,24,28,32,36,40};
    for(unsigned i=0;i<sizeof fields/sizeof fields[0];i++) {
        memcpy(bad,data,n);net_put32(bad+16+48+fields[i],UINT32_C(0x7fc00001));
        CHECK(!mp_damage_receive(&rx,nonce,seed,bad,n));
    }
    memcpy(bad,data,n);net_put32(bad+16+36,UINT32_C(0x40000000));CHECK(!mp_damage_receive(&rx,nonce,seed,bad,n));
    memcpy(bad,data,n);net_put16(bad+16+44,301);CHECK(!mp_damage_receive(&rx,nonce,seed,bad,n));
    memcpy(bad,data,n);net_put16(bad+16+46,4);CHECK(!mp_damage_receive(&rx,nonce,seed,bad,n));
    CHECK(!memcmp(&rx,&before,sizeof rx));
    CHECK(mp_damage_receive(&rx,nonce,seed,data,n));
    mp_damage_rx_t accepted=rx;
    memcpy(bad,data,n);net_put32(bad+16+8,123);CHECK(!mp_damage_receive(&rx,nonce,seed,bad,n));
    CHECK(!memcmp(&rx,&accepted,sizeof rx));
    CHECK(mp_damage_receive(&rx,nonce,seed,data,n));
    CHECK(!memcmp(&rx,&accepted,sizeof rx));
    memset(ack,0,sizeof ack);net_put32(ack,nonce);net_put32(ack+4,seed);net_put32(ack+8,4);
    const mp_damage_tx_t host_before=tx;
    CHECK(!mp_damage_ack_receive(&tx,nonce,seed,ack,sizeof ack));
    net_put32(ack+8,3);CHECK(!mp_damage_ack_receive(&tx,nonce+1,seed,ack,sizeof ack));
    CHECK(!mp_damage_ack_receive(&tx,nonce,seed+1,ack,sizeof ack));
    CHECK(!mp_damage_ack_receive(&tx,nonce,seed,ack,sizeof ack-1));
    CHECK(!memcmp(&tx,&host_before,sizeof tx));
}
static void saturation_and_wrap(void) {
    reset();uint8_t data[MP_DAMAGE_BYTES],ack[MP_DAMAGE_ACK_BYTES];
    mp_damage_event_t e=hit(1);
    for(unsigned i=0;i<MP_DAMAGE_QUEUE;i++) CHECK(mp_damage_push(&tx,&e));
    const mp_damage_tx_t full=tx;CHECK(!mp_damage_push(&tx,&e));CHECK(!memcmp(&tx,&full,sizeof tx));
    memset(ack,0,sizeof ack);net_put32(ack,nonce);net_put32(ack+4,seed);net_put32(ack+8,1);
    CHECK(!mp_damage_ack_receive(&tx,nonce,seed,ack,sizeof ack)); /* queued but unsent */
    reset();tx.ack=tx.written=tx.sent=tx.cursor=rx.applied=UINT32_MAX-2;
    for(unsigned i=0;i<4;i++) { e=hit(i);CHECK(mp_damage_push(&tx,&e)); }
    unsigned n=mp_damage_send(&tx,nonce,seed,UINT32_MAX-299,1,data);
    CHECK(mp_damage_receive(&rx,nonce,seed,data,n));
    CHECK(!mp_damage_send(&tx,nonce,seed,99,1,data));
    n=mp_damage_send(&tx,nonce,seed,100,1,data);CHECK(n);
    CHECK(mp_damage_receive(&rx,nonce,seed,data,n));
    for(unsigned i=0;i<4;i++) { CHECK(mp_damage_peek(&rx)->effect==i);CHECK(mp_damage_applied(&rx,10)); }
    CHECK(rx.applied==1 && !mp_damage_peek(&rx));
    CHECK(mp_damage_ack_send(&rx,nonce,seed,100,1,ack));
    CHECK(mp_damage_ack_receive(&tx,nonce,seed,ack,sizeof ack) && tx.ack==1);
    reset();e=hit(1);CHECK(mp_damage_push(&tx,&e));
    CHECK(mp_damage_send(&tx,nonce,seed,0,0,data));
    CHECK(!mp_damage_send(&tx,nonce,seed,99,0,data));
    CHECK(mp_damage_send(&tx,nonce,seed,100,0,data));
}
static void session_guards(void) {
    reset();uint8_t data[MP_DAMAGE_BYTES]={0},wire[NET_MAX_PACKET],out[NET_MAX_PACKET];
    net_session_t before=host;
    CHECK(deliver(&guest,&host,NET_K_DAMAGE,data,16,wire)==NET_RX_DROP);
    CHECK(!memcmp(&host,&before,sizeof host));
    before=guest;
    CHECK(deliver(&host,&guest,NET_K_DAMAGE_ACK,data,16,wire)==NET_RX_DROP);
    CHECK(!memcmp(&guest,&before,sizeof guest));
    for(unsigned proto=NET_PROTO_LEGACY;proto<NET_PROTO;proto++) {
        reset();guest.proto=(uint8_t)proto;
        before=guest;
        CHECK(!net_session_wrap(&guest,NET_K_DAMAGE,data,16,out));
        CHECK(!net_session_wrap(&guest,NET_K_DAMAGE_ACK,data,16,out));
        CHECK(!memcmp(&guest,&before,sizeof guest));
        CHECK(deliver(&host,&guest,NET_K_DAMAGE,data,16,wire)==NET_RX_DROP);
        CHECK(!memcmp(&guest,&before,sizeof guest));
    }
}
/* #569 ITEMS: Zanzibar's 65 spots (the camouflage is spot 64), the gate's bit 72 and (v11) a coil's
 * bit cross the wire; a v10 24 B frame is refused. */
static void items_zanzibar(void) {
    uint32_t sent[MP_ITEM_SYNC_WORDS]={0},got[MP_ITEM_SYNC_WORDS]={0},newest=0;
    for(unsigned s=0;s<65;s+=2) sent[s>>5]|=UINT32_C(1)<<(s&31u);
    sent[MP_ITEM_SYNC_GATE_BIT>>5]|=UINT32_C(1)<<(MP_ITEM_SYNC_GATE_BIT&31u);
    const unsigned coil=MP_ITEM_SYNC_COIL_BIT+38u;   /* Waterworks' last coil */
    sent[coil>>5]|=UINT32_C(1)<<(coil&31u);
    uint8_t data[MP_ITEM_SYNC_BYTES];
    CHECK(MP_ITEM_SYNC_BYTES==32);
    mp_item_sync_put(data,7,9,100,sent);
    CHECK(!mp_item_sync_take(got,&newest,7,9,data,24));   /* the v10 length */
    CHECK(mp_item_sync_take(got,&newest,7,9,data,sizeof data) && newest==100);
    for(unsigned s=0;s<65;s++) CHECK(mp_item_sync_bit(got,s)==!(s&1u));
    CHECK(mp_item_sync_bit(got,64) && mp_item_sync_bit(got,MP_ITEM_SYNC_GATE_BIT) && !mp_item_sync_bit(got,71) && !mp_item_sync_bit(got,96));
    CHECK(mp_item_sync_bit(got,coil) && !mp_item_sync_bit(got,coil-1u) && !mp_item_sync_bit(got,MP_ITEM_SYNC_COIL_BIT+63u));
    CHECK(!mp_item_sync_take(got,&newest,7,8,data,sizeof data));   /* another session */
}
int main(void) {
    loss_and_order();atomic_validation();saturation_and_wrap();session_guards();items_zanzibar();
    printf("PASS damage wire: ordered application, loss/retry, atomic rejection, wrap, bounded queue, cadence, roles and legacy; %zu B channel, %u B payload\n",sizeof(mp_damage_channel_t),MP_DAMAGE_BYTES);
    return 0;
}
