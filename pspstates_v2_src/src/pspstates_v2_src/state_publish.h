#ifndef SHADOWSTATES_STATE_PUBLISH_H
#define SHADOWSTATES_STATE_PUBLISH_H

#include <stddef.h>
#include <stdint.h>

#include "state_write.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum SsPublishStatus {
    SS_PUB_OK = 0,
    SS_PUB_ERR_INVALID_ARG = 1,
    SS_PUB_ERR_IO = 2,
    SS_PUB_ERR_TIMEOUT = 3,
    SS_PUB_ERR_CANCELLED = 4,
    SS_PUB_ERR_NO_SPACE = 5,
    SS_PUB_ERR_CLEANUP_PENDING = 6
} SsPublishStatus;

typedef struct SsPublishOps {
    void *ctx;
    SsWriteOps write;
    int (*exists)(void *ctx, const char *path);               /* 1 exists, 0 missing, <0 err */
    int (*rename_file)(void *ctx, const char *src, const char *dst); /* 0 ok, <0 err */
    int (*remove_file)(void *ctx, const char *path);          /* 0 ok, <0 err */
    int (*verify_file)(void *ctx, const char *path);          /* 1 valid, 0 invalid, <0 err */
} SsPublishOps;

/* Recover orphaned tmp/backup files deterministically for one slot.
 * Never promotes an incomplete tmp file to canonical slot. */
SsPublishStatus ss_publish_recover_slot(
    const SsPublishOps *ops,
    const char *canonical_path,
    const char *tmp_path,
    const char *bak_path
);

/* Transactional slot publish: write tmp -> verify -> backup old -> promote tmp -> remove backup.
 * On any failure before commit, preserves previous valid generation. */
SsPublishStatus ss_publish_slot(
    const SsPublishOps *ops,
    const char *canonical_path,
    const char *tmp_path,
    const char *bak_path,
    const uint8_t *data,
    size_t len
);

#ifdef __cplusplus
}
#endif

#endif /* SHADOWSTATES_STATE_PUBLISH_H */
