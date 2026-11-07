/* Actual native signature/SHA256 callbacks; no TLS or randomness required for
 * verification. Dependency preparation: tools/net/prepare_directory_crypto.py.
 * No build target enables this provider in a game image yet. */
#ifndef DCE_DIRECTORY_CRYPTO_H
#define DCE_DIRECTORY_CRYPTO_H
#include "directory_response.h"
/* Fill caller-owned callback descriptor; no heap, singleton or mutable state.
 * The caller still supplies trusted UTC, pinned master key and validated TLS. */
void directory_crypto_native(directory_crypto_t *);
#endif
