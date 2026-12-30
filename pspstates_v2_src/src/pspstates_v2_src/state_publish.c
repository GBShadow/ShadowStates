#include "state_publish.h"

static SsPublishStatus map_write_status(SsWriteStatus st)
{
    switch (st) {
        case SS_WRITE_OK: return SS_PUB_OK;
        case SS_WRITE_ERR_INVALID_ARG: return SS_PUB_ERR_INVALID_ARG;
        case SS_WRITE_ERR_TIMEOUT: return SS_PUB_ERR_TIMEOUT;
        case SS_WRITE_ERR_CANCELLED: return SS_PUB_ERR_CANCELLED;
        case SS_WRITE_ERR_NO_SPACE: return SS_PUB_ERR_NO_SPACE;
        default: return SS_PUB_ERR_IO;
    }
}

SsPublishStatus ss_publish_recover_slot(
    const SsPublishOps *ops,
    const char *canonical_path,
    const char *tmp_path,
    const char *bak_path
)
{
    int tmp_exists;
    int can_exists;
    int bak_exists;
    int can_valid = 0;
    int bak_valid = 0;

    if (ops == NULL || canonical_path == NULL || tmp_path == NULL || bak_path == NULL ||
        ops->exists == NULL || ops->rename_file == NULL ||
        ops->remove_file == NULL || ops->verify_file == NULL) {
        return SS_PUB_ERR_INVALID_ARG;
    }

    /* Always discard orphaned temporary files; never promote tmp to canonical. */
    tmp_exists = ops->exists(ops->ctx, tmp_path);
    if (tmp_exists < 0) {
        return SS_PUB_ERR_IO;
    }
    if (tmp_exists > 0) {
        (void)ops->remove_file(ops->ctx, tmp_path);
    }

    can_exists = ops->exists(ops->ctx, canonical_path);
    bak_exists = ops->exists(ops->ctx, bak_path);
    if (can_exists < 0 || bak_exists < 0) {
        return SS_PUB_ERR_IO;
    }

    if (can_exists > 0) {
        can_valid = ops->verify_file(ops->ctx, canonical_path);
        if (can_valid < 0) {
            return SS_PUB_ERR_IO;
        }
    }

    if (can_valid > 0) {
        /* Canonical is valid; remove stale backup if present. */
        if (bak_exists > 0) {
            if (ops->remove_file(ops->ctx, bak_path) != 0) {
                return SS_PUB_ERR_CLEANUP_PENDING;
            }
        }
        return SS_PUB_OK;
    }

    /* Canonical is missing or invalid: restore valid backup if available. */
    if (bak_exists > 0) {
        bak_valid = ops->verify_file(ops->ctx, bak_path);
        if (bak_valid < 0) {
            return SS_PUB_ERR_IO;
        }
        if (bak_valid > 0) {
            if (can_exists > 0) {
                if (ops->remove_file(ops->ctx, canonical_path) != 0) {
                    return SS_PUB_ERR_IO;
                }
            }
            if (ops->rename_file(ops->ctx, bak_path, canonical_path) != 0) {
                return SS_PUB_ERR_IO;
            }
            return SS_PUB_OK;
        }
        /* Backup is corrupted; remove it so it cannot interfere. */
        (void)ops->remove_file(ops->ctx, bak_path);
    }

    return SS_PUB_OK;
}

SsPublishStatus ss_publish_slot(
    const SsPublishOps *ops,
    const char *canonical_path,
    const char *tmp_path,
    const char *bak_path,
    const uint8_t *data,
    size_t len
)
{
    SsPublishStatus rec_st;
    SsWriteStatus wr_st;
    int had_canonical;
    size_t written = 0;

    if (ops == NULL || canonical_path == NULL || tmp_path == NULL || bak_path == NULL ||
        ops->exists == NULL || ops->rename_file == NULL ||
        ops->remove_file == NULL || ops->verify_file == NULL) {
        return SS_PUB_ERR_INVALID_ARG;
    }

    /* 1. Recover any residual artifacts from a prior interrupted save. */
    rec_st = ss_publish_recover_slot(ops, canonical_path, tmp_path, bak_path);
    if (rec_st != SS_PUB_OK && rec_st != SS_PUB_ERR_CLEANUP_PENDING) {
        return rec_st;
    }

    /* 2. Cooperatively write full snapshot to temporary file. */
    wr_st = ss_write_temp_file(&ops->write, tmp_path, data, len, &written);
    if (wr_st != SS_WRITE_OK) {
        return map_write_status(wr_st);
    }

    /* 3. Verify temporary file integrity before touching the canonical slot. */
    if (ops->verify_file(ops->ctx, tmp_path) <= 0) {
        (void)ops->remove_file(ops->ctx, tmp_path);
        return SS_PUB_ERR_IO;
    }

    had_canonical = ops->exists(ops->ctx, canonical_path);
    if (had_canonical < 0) {
        (void)ops->remove_file(ops->ctx, tmp_path);
        return SS_PUB_ERR_IO;
    }

    /* 4. Move previous canonical slot to backup without truncating it. */
    if (had_canonical > 0) {
        if (ops->rename_file(ops->ctx, canonical_path, bak_path) != 0) {
            (void)ops->remove_file(ops->ctx, tmp_path);
            return SS_PUB_ERR_IO;
        }
    }

    /* 5. Promote validated temporary file to canonical path. */
    if (ops->rename_file(ops->ctx, tmp_path, canonical_path) != 0) {
        /* Roll back backup -> canonical to preserve previous generation. */
        if (had_canonical > 0) {
            (void)ops->rename_file(ops->ctx, bak_path, canonical_path);
        }
        (void)ops->remove_file(ops->ctx, tmp_path);
        return SS_PUB_ERR_IO;
    }

    /* 6. Confirm committed canonical before removing backup. */
    if (ops->verify_file(ops->ctx, canonical_path) <= 0) {
        if (had_canonical > 0) {
            (void)ops->remove_file(ops->ctx, canonical_path);
            (void)ops->rename_file(ops->ctx, bak_path, canonical_path);
        }
        return SS_PUB_ERR_IO;
    }

    if (had_canonical > 0) {
        if (ops->remove_file(ops->ctx, bak_path) != 0) {
            /* New canonical is already valid and committed. */
            return SS_PUB_ERR_CLEANUP_PENDING;
        }
    }

    return SS_PUB_OK;
}
