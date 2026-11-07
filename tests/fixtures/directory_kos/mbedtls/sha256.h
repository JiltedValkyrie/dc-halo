#ifndef TEST_DIRECTORY_SHA256_H
#define TEST_DIRECTORY_SHA256_H
#include <stdint.h>
#include <stddef.h>
int mbedtls_sha256(const uint8_t *,size_t,uint8_t[32],int);
#endif
