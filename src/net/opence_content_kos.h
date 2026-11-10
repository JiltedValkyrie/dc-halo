/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Actual staged-file verification, ONLY on the serialized admission worker.
 * OpenCE899219cc network_client_manager.c:1315-1344 checks cache-map presence
 * before precache; DCE uses its converted immutable DPM1 bundle instead.
 * OCID is independently produced from original source bytes by opence_stage;
 * it is not peer attestation. Original native maps are never needed on disc.
 */
#ifndef DCE_OPENCE_CONTENT_KOS_H
#define DCE_OPENCE_CONTENT_KOS_H
#include "opence_content.h"
#include "../net_manifest_io.h"

typedef struct {
    opence_content_t view;
    uint32_t manifest_crc;
    uint8_t source_sha256[32];
} opence_verified_content_t;
_Static_assert(sizeof(opence_verified_content_t) == 56, "native verified content budget");

/* Returns NET_DATA_*. Clears output on failure/cancellation. Reads the manifest header, OCID and
 * OCCT and opens OCCT; a missing or bad one is a refusal. The staged files themselves are checked
 * when the image is made (tools/net/net_version.py). Does not set precache, loaded or any capability.
 * Owns no thread, global mutable state, heap buffer, retained FILE, VRAM or AICA.
 * Temporary stack fits inside the EXISTING 16 KiB admission worker. The caller
 * must keep the staged bundle immutable through real loading/play.
 */
int opence_content_verify(const char *root, const char *map,
                           opence_verified_content_t *out,
                           net_manifest_continue_fn keep_going, void *user);

/* Loader-only file adapter for opence_content_* lookups/ticket creation.
 * ctx is FILE* opened through disc_fopen on the exact verified sidecar. Caller
 * closes it before leaving the loader; never invoke from a frame callback.
 * The view does not authenticate a subsequently replaced file. */
int opence_content_file_read(void *ctx, uint32_t offset, void *out, size_t size);

#endif
