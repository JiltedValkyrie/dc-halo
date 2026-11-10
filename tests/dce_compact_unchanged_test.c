/* Host regression for a trailing unchanged compact unit delta.
 * Tests the production codec directly; no network, renderer, or game assets. */
#include "dce_compact.h"
#include <stdio.h>
#include <string.h>

static unsigned checks, failures;
#define CHECK(expr) do { ++checks; if (!(expr)) { ++failures; printf("FAIL line %u: %s\n", (unsigned)__LINE__, #expr); } } while (0)

int main(void) {
  struct dce_unit_chain enc={0}, dec[16]={{0}}, missing[16]={{0}}, saved;
  struct dce_unit u={0}, got={0};
  uint8_t wire[DCE_UNIT_MAX_BYTES], unchanged[3];
  int status;
  size_t n, used;
  u.player=1;u.flags=DCE_UNIT_ALIVE|DCE_UNIT_PLACED;
  u.unit_index=0x20001;u.body=16384;u.shield=16384;
  u.forward[0]=32767;u.up[2]=32767;

  n=dce_unit_encode(&enc,1,&u,wire,sizeof wire);status=-1;
  used=dce_unit_decode(dec,16,wire,n,&got,&status);
  CHECK(n>=4);CHECK(used==n && status==1);CHECK(dec[1].seq==enc.seq);
  n=dce_unit_encode(&enc,0,&u,wire,sizeof wire);
  CHECK(n==3 && (wire[0]&0x80) && wire[2]==0);
  memcpy(unchanged,wire,3);
  status=-1;used=dce_unit_decode(dec,16,wire,n,&got,&status);
  CHECK(used==3 && status==1);CHECK(dec[1].seq==enc.seq);
  CHECK(got.unit_index==u.unit_index && got.position[0]==0);

  /* A movement after the unchanged update must decode without requesting keys. */
  u.position[0]=256;n=dce_unit_encode(&enc,0,&u,wire,sizeof wire);status=-1;
  used=dce_unit_decode(dec,16,wire,n,&got,&status);
  CHECK(used==n && status==1);
  CHECK(got.position[0]==256 && dec[1].seq==enc.seq);

  /* The same unchanged delta as the LAST record of a batch (a key for another player first), then a movement: the chain of
   * the unchanged unit must still advance, so the next delta finds its base (the review's reproduction). */
  { struct dce_unit_chain e2={0}, d2[16]={{0}}; struct dce_unit v=u, g2={0};
    uint8_t batch[2*DCE_UNIT_MAX_BYTES]; size_t len=0, off=0, k;
    v.player=2;v.unit_index=0x20002;
    k=dce_unit_encode(&e2,1,&v,batch,sizeof batch);len+=k;
    k=dce_unit_encode(&e2,0,&v,batch+len,sizeof batch-len);CHECK(k==3);len+=k;   /* unchanged, last in the batch */
    status=-1;k=dce_unit_decode(d2,16,batch+off,len-off,&g2,&status);CHECK(k>=4 && status==1);off+=k;
    status=-1;k=dce_unit_decode(d2,16,batch+off,len-off,&g2,&status);CHECK(k==3 && status==1 && off+k==len);
    CHECK(d2[2].seq==e2.seq);
    v.position[0]=512;k=dce_unit_encode(&e2,0,&v,batch,sizeof batch);status=-1;
    k=dce_unit_decode(d2,16,batch,k,&g2,&status);CHECK(status==1 && g2.position[0]==512 && d2[2].seq==e2.seq); }

  /* Three-byte records still require their real base and reject truncated keys. */
  status=-1;used=dce_unit_decode(missing,16,unchanged,3,&got,&status);
  CHECK(used==3 && status==0 && !missing[1].valid);
  saved=dec[1];
  { const uint8_t key_cut[3]={1,99,DCE_UNIT_ALIVE};
    status=-1;used=dce_unit_decode(dec,16,key_cut,sizeof key_cut,&got,&status);
    CHECK(used==0);CHECK(!memcmp(&saved,&dec[1],sizeof saved)); }
  { const uint8_t delta_cut[2]={0x81,99};
    status=-1;used=dce_unit_decode(dec,16,delta_cut,sizeof delta_cut,&got,&status);
    CHECK(used==0);CHECK(!memcmp(&saved,&dec[1],sizeof saved)); }

  printf("compact unchanged delta: %u failures / %u checks\n",failures,checks);
  return failures!=0;
}
