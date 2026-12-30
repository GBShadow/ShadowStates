#include "load_preflight.h"

#include <string.h>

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
)
{
    int ex;
    size_t fsize = 0;
    int r;
    SsFormatStatus fst;
    SsSnapshotHeader hdr;

    if (out_desc != NULL) {
        memset(out_desc, 0, sizeof(*out_desc));
    }
    if (ops == NULL || canonical_path == NULL || staging_buf == NULL ||
        current_env == NULL || out_desc == NULL ||
        ops->exists == NULL || ops->file_size == NULL ||
        ops->read_all == NULL || ops->validate_stream == NULL) {
        return SS_LOAD_ERR_INVALID_ARG;
    }

    ex = ops->exists(ops->ctx, canonical_path);
    if (ex < 0) {
        return SS_LOAD_ERR_STORAGE_UNAVAILABLE;
    }
    if (ex == 0) {
        /* Never inspect or restore residual RAM in staging_buf when slot is absent. */
        return SS_LOAD_ERR_SLOT_NOT_FOUND;
    }

    if (ops->file_size(ops->ctx, canonical_path, &fsize) != 0) {
        return SS_LOAD_ERR_IO;
    }
    if (fsize > staging_cap) {
        return SS_LOAD_ERR_STATE_TOO_LARGE;
    }
    if (fsize < SS_ENV_HEADER_SIZE) {
        return SS_LOAD_ERR_STATE_INVALID;
    }

    r = ops->read_all(ops->ctx, canonical_path, staging_buf, fsize);
    if (r < 0 || (size_t)r != fsize) {
        return SS_LOAD_ERR_IO;
    }

    fst = ss_env_parse_and_validate(
        staging_buf,
        fsize,
        staging_cap,
        expected_seg0_raw,
        expected_seg1_raw,
        &hdr
    );
    if (fst == SS_FMT_ERR_STATE_TOO_LARGE) {
        return SS_LOAD_ERR_STATE_TOO_LARGE;
    }
    if (fst != SS_FMT_OK) {
        return SS_LOAD_ERR_STATE_INVALID;
    }

    fst = ss_env_check_compatible(
        &hdr,
        current_env,
        expect_global,
        expected_slot_char,
        expected_content_id
    );
    if (fst != SS_FMT_OK) {
        return SS_LOAD_ERR_STATE_INCOMPATIBLE;
    }

    /* Validate both compressed streams with count-only grammar before arming restore. */
    if (!ops->validate_stream(staging_buf + hdr.seg0.offset, hdr.seg0.comp_size, hdr.seg0.raw_size) ||
        !ops->validate_stream(staging_buf + hdr.seg1.offset, hdr.seg1.comp_size, hdr.seg1.raw_size)) {
        return SS_LOAD_ERR_STATE_INVALID;
    }

    out_desc->ready_to_restore = 1;
    out_desc->generation = generation;
    out_desc->total_bytes = fsize;
    out_desc->header = hdr;
    return SS_LOAD_OK;
}
