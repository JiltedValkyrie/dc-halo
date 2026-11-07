/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include "opence_content_kos.h"
#include <limits.h>

/* SHA-256 (FIPS180-4 sections4.1.2/4.2.2/6.2), worker-local streaming state.
 * DCE/KOS have no SHA256 dependency; do not pull all of native mbedTLS into the
 * image. Standard padding vectors and hashlib cross-checks cover this code.
 * No authentication claim: these digests compare LOCAL staged bytes only.
 */
typedef struct {
    uint32_t h[8];
    uint64_t bytes;
    uint8_t block[64];
    unsigned used;
} content_sha256_t;
static uint32_t rotate(uint32_t x, unsigned n) { return (x >> n) | (x << (32 - n)); }
static uint32_t big32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}
static void sha_block(content_sha256_t *s) {
    static const uint32_t k[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
    };
    uint32_t w[16], a=s->h[0], b=s->h[1], c=s->h[2], d=s->h[3];
    uint32_t e=s->h[4], f=s->h[5], g=s->h[6], h=s->h[7];
    for (unsigned i=0; i<64; ++i) {
        unsigned j=i&15;
        if (i<16) w[j]=big32(s->block+i*4);
        else {
            uint32_t x=w[(i+1)&15], y=w[(i+14)&15];
            w[j] += (rotate(x,7)^rotate(x,18)^(x>>3)) + w[(i+9)&15] +
                (rotate(y,17)^rotate(y,19)^(y>>10));
        }
        uint32_t t1=h+(rotate(e,6)^rotate(e,11)^rotate(e,25))+((e&f)^(~e&g))+k[i]+w[j];
        uint32_t t2=(rotate(a,2)^rotate(a,13)^rotate(a,22))+((a&b)^(a&c)^(b&c));
        h=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
    }
    s->h[0]+=a; s->h[1]+=b; s->h[2]+=c; s->h[3]+=d;
    s->h[4]+=e; s->h[5]+=f; s->h[6]+=g; s->h[7]+=h;
}
static void sha_begin(content_sha256_t *s) {
    static const uint32_t initial[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
        0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    memcpy(s->h,initial,sizeof initial); s->bytes=0; s->used=0;
}
static void sha_add(content_sha256_t *s, const uint8_t *data, size_t size) {
    s->bytes += size;
    while (size) {
        size_t n=64-s->used; if (n>size) n=size;
        memcpy(s->block+s->used,data,n); s->used+=(unsigned)n; data+=n; size-=n;
        if (s->used==64) { sha_block(s); s->used=0; }
    }
}
static void sha_end(content_sha256_t *s, uint8_t digest[32]) {
    uint64_t bits=s->bytes*8;
    s->block[s->used++]=0x80;
    if (s->used>56) { memset(s->block+s->used,0,64-s->used); sha_block(s); s->used=0; }
    memset(s->block+s->used,0,56-s->used);
    for (unsigned i=0;i<8;++i) s->block[63-i]=(uint8_t)(bits>>(i*8));
    sha_block(s);
    for (unsigned i=0;i<32;++i) digest[i]=(uint8_t)(s->h[i/4]>>(24-(i&3)*8));
}
static int file_digest(const char *path, uint8_t digest[32],
                        net_manifest_continue_fn keep, void *user) {
    if (keep && !keep(user)) return NET_DATA_CANCEL;
    FILE *f=disc_fopen(path,"rb");
    if (!f) return NET_DATA_IO;
    uint8_t block[2048] __attribute__((aligned(32)));
    content_sha256_t s; sha_begin(&s);
    int result=NET_DATA_OK;
    for (;;) {
        size_t n=disc_fread(block,1,sizeof block,f);
        if (ferror(f)) { result=NET_DATA_IO; break; }
        if (s.bytes>UINT32_MAX-n) { result=NET_DATA_FORMAT; break; }
        sha_add(&s,block,n);
        if (keep && !keep(user)) { result=NET_DATA_CANCEL; break; }
        if (n<sizeof block) { if (!feof(f)) result=NET_DATA_IO; break; }
    }
    if (result==NET_DATA_OK) sha_end(&s,digest);
    if (fclose(f) && result==NET_DATA_OK) result=NET_DATA_IO;
    return result;
}

int opence_content_file_read(void *ctx, uint32_t offset, void *out, size_t size) {
    FILE *f=(FILE *)ctx;
    if (!f || !out || offset>INT32_MAX || size>INT32_MAX-offset) return 0;
    return fseek(f,(long)offset,SEEK_SET)==0 && disc_fread(out,1,size,f)==size && !ferror(f);
}
static int map_path(char path[256], const char *root, const char *map, const char *file) {
    char rel[160];
    int n=snprintf(rel,sizeof rel,"%s/%s",map,file);
    return n>0 && n<(int)sizeof rel && net_manifest_join_path(path,root,rel);
}
/* Require both additional native records in the canonical DPM1. Otherwise
 * ordinary full verification could pass while skipping our extra files. */
static int native_records(const char *root, const char *map, uint32_t *sidecar_size,
                            net_manifest_continue_fn keep, void *user) {
    char path[256]; uint8_t row[NET_MANIFEST_RECORD]; net_manifest_t manifest;
    if (!map_path(path,root,map,"pvp_manifest.bin")) return NET_DATA_FORMAT;
    FILE *f=disc_fopen(path,"rb"); if (!f) return NET_DATA_IO;
    int result=NET_DATA_FORMAT; unsigned found=0;
    if (disc_fread(row,1,16,f)!=16 || !net_manifest_begin(&manifest,row,16)) goto done;
    while (manifest.read<manifest.count) {
        if (keep && !keep(user)) { result=NET_DATA_CANCEL; goto done; }
        if (disc_fread(row,1,sizeof row,f)!=sizeof row || !net_manifest_record(&manifest,row,map)) goto done;
        size_t n=strlen(map);
        if (!strncmp((char *)row,map,n) && row[n]=='/') {
            const char *name=(char *)row+n+1;
            if (!strcmp(name,"opence_content.bin")) { found|=1; *sidecar_size=net_get32(row+128); }
            else if (!strcmp(name,"opence_source.bin")) {
                if (net_get32(row+128)!=48) goto done;
                found|=2;
            }
        }
    }
    if (found==3 && net_manifest_finish(&manifest) && !disc_fread(row,1,1,f) && !ferror(f)) result=NET_DATA_OK;
done:
    if (fclose(f) && result==NET_DATA_OK) result=NET_DATA_IO;
    return result;
}
typedef struct {
    FILE *file;
    net_manifest_continue_fn keep;
    void *user;
    int cancelled;
} content_reader_t;
static int cancellable_read(void *ctx, uint32_t offset, void *out, size_t size) {
    content_reader_t *r=ctx;
    if (r->keep && !r->keep(r->user)) { r->cancelled=1; return 0; }
    return opence_content_file_read(r->file,offset,out,size);
}
int opence_content_verify(const char *root, const char *map, opence_verified_content_t *out,
                           net_manifest_continue_fn keep, void *user) {
    if (!out) return NET_DATA_FORMAT;
    memset(out,0,sizeof *out);
    /* Stock maps only: the folder comes from our table, no peer path enters I/O. */
    if (!root || !map || !opence_content_folder_map(map)) return NET_DATA_FORMAT;
    if (keep && !keep(user)) return NET_DATA_CANCEL;
    uint32_t bytes=0, crc=0;
    int result=native_records(root,map,&bytes,keep,user);
    if (result) return result;
    result=net_manifest_verify(root,map,&crc,keep,user);
    if (result) return result;
    char path[256]; uint8_t hashes[96], scratch[128];
    if (!map_path(path,root,map,"opence_source.bin")) return NET_DATA_FORMAT;
    FILE *f=disc_fopen(path,"rb"); if (!f) return NET_DATA_IO;
    int valid=disc_fread(scratch,1,48,f)==48 && !disc_fread(scratch+48,1,1,f) && !ferror(f);
    if (fclose(f)) return NET_DATA_IO;
    if (!valid || memcmp(scratch,"OCID",4) || net_get16(scratch+4)!=1 ||
        net_get16(scratch+6)!=48 || (!net_get32(scratch+8) && !net_get32(scratch+12))) return NET_DATA_FORMAT;
    memcpy(hashes,scratch+16,32);
    if (!map_path(path,root,map,"tagindex.bin")) return NET_DATA_FORMAT;
    result=file_digest(path,hashes+32,keep,user); if (result) return result;
    if (!map_path(path,root,map,"weapons.bin")) return NET_DATA_FORMAT;
    result=file_digest(path,hashes+64,keep,user); if (result) return result;
    if (!map_path(path,root,map,"opence_content.bin")) return NET_DATA_FORMAT;
    f=disc_fopen(path,"rb"); if (!f) return NET_DATA_IO;
    content_reader_t reader={f,keep,user,0}; opence_content_t view;
    valid=opence_content_open(&view,cancellable_read,&reader,bytes,hashes,scratch);
    result=reader.cancelled?NET_DATA_CANCEL:(valid?NET_DATA_OK:NET_DATA_MISMATCH);
    if (fclose(f) && !result) result=NET_DATA_IO;
    if (!result && keep && !keep(user)) result=NET_DATA_CANCEL;
    if (!result) { out->view=view; out->manifest_crc=crc; memcpy(out->source_sha256,hashes,32); }
    return result;
}
