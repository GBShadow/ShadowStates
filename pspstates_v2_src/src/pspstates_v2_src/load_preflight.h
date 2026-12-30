#ifndef SHADOWSTATES_LOAD_PREFLIGHT_H
#define SHADOWSTATES_LOAD_PREFLIGHT_H

#include <stddef.h>
#include <stdint.h>

#include "state_format.h"
#include "state_publish.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum SsLoadPreflightStatus {
    SS_LOAD_OK = 0,
    SS_LOAD_ERR_INVALID_ARG = 1,
    SS_LOAD_ERR_SLOT_NOT_FOUND = 2,
    SS_LOAD_ERR_STORAGE_UNAVAILABLE = 3,
    SS_LOAD_ERR_IO = 4,
    SS_LOAD_ERR_STATE_INVALID = 5,
    SS_LOAD_ERR_STATE_INCOMPATIBLE = 6,
    SS_LOAD_ERR_STATE_TOO_LARGE = 7
} SsLoadPreflightStatus;

/* Injectable read + codec validation operations for load preflight. */
typedef struct SsLoadPreflightOps {
    void *ctx;
    int (*exists)(void *ctx, const char *path);                 /* 1 exists, 0 missing, <0 err */
    int (*file_size)(void *ctx, const char *path, size_t *out); /* 0 ok, <0 err */
    int (*read_all)(void *ctx, const char *path, uint8_t *buf, size_t expected_len); /* returns bytes read, <0 err */
    int (*validate_stream)(const uint8_t *comp, size_t comp_len, uint32_t expected_raw); /* 1 ok, 0 invalid */
} SsLoadPreflightOps;

/* Verified load descriptor bound strictly to one operation generation. */
typedef struct SsLoadDescriptor {
    int ready_to_restore;
    uint32_t generation;
    size_t total_bytes;
    SsSnapshotHeader header;
} SsLoadDescriptor;

/* Open, read, validate envelope + SHA-256 + compatibility + both FastLZ streams.
 * Never arms restore on missing/invalid/incompatible slot (SS-11, SS-12, SS-13). */
SsLoadPreflightStatus ss_load_preflight(
    const SsLoadPreflightOps *ops,
    const char *canonical_path,
    uint8_t *staging_buf,
    size_t staging_cap,
    uint32_t expected_seg0_raw,
    uint32_t expected_seg1_raw,
    const SsEnvIdentity *current_env,
    int expect_global,
    char expected_slot_char,
    const char *expected_content_id,
    uint32_t generation,
    SsLoadDescriptor *out_desc
);

#ifdef __cplusplus
}
#endif

#endif /* SHADOWSTATES_LOAD_PREFLIGHT_H */
