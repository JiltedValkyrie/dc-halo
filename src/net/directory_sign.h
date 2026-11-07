#ifndef DCE_DIRECTORY_SIGN_H
#define DCE_DIRECTORY_SIGN_H
#include <stddef.h>
#include <stdint.h>
void directory_key_id(const uint8_t public_key[32],char out[17]);
void directory_server_id(const char key_id[17],const char instance[17],char out[17]);
int directory_authorization(const uint8_t secret[64],const uint8_t public_key[32],
    const uint8_t master_key[32],const char *method,const char *path,uint32_t utc,
    const uint8_t nonce[16],const uint8_t *body,size_t body_size,char out[257]);
#define DIRECTORY_PROOF_BYTES 121u
int directory_proof_reply(const uint8_t challenge[DIRECTORY_PROOF_BYTES],
    const uint8_t ticket[16],const uint8_t master_key[32],const uint8_t secret[64],
    uint8_t ack[DIRECTORY_PROOF_BYTES]);
#endif
