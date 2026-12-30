#include "state_write.h"

SsWriteStatus ss_write_temp_file(
    const SsWriteOps *ops,
    const char *tmp_path,
    const uint8_t *data,
    size_t len,
    size_t *out_bytes_written
)
{
    int fd;
    size_t written = 0;
    uint64_t start_ms;
    SsWriteStatus status = SS_WRITE_OK;

    if (out_bytes_written != NULL) {
        *out_bytes_written = 0;
    }
    if (ops == NULL || tmp_path == NULL || (data == NULL && len > 0U) ||
        ops->open_temp == NULL || ops->write_chunk == NULL ||
        ops->sync_file == NULL || ops->close_file == NULL || ops->now_ms == NULL) {
        return SS_WRITE_ERR_INVALID_ARG;
    }

    start_ms = ops->now_ms(ops->ctx);

    if (ops->is_cancelled != NULL && ops->is_cancelled(ops->ctx)) {
        return SS_WRITE_ERR_CANCELLED;
    }

    fd = ops->open_temp(ops->ctx, tmp_path);
    if (fd < 0) {
        return SS_WRITE_ERR_IO;
    }

    while (written < len) {
        size_t remaining = len - written;
        size_t chunk = (remaining > SS_WRITE_CHUNK_BYTES) ? SS_WRITE_CHUNK_BYTES : remaining;
        uint64_t now;
        int n;

        if (ops->is_cancelled != NULL && ops->is_cancelled(ops->ctx)) {
            status = SS_WRITE_ERR_CANCELLED;
            break;
        }

        now = ops->now_ms(ops->ctx);
        if (now >= start_ms && (now - start_ms) >= (uint64_t)SS_WRITE_BUDGET_MS) {
            status = SS_WRITE_ERR_TIMEOUT;
            break;
        }

        n = ops->write_chunk(ops->ctx, fd, data + written, chunk);
        if (n == -28) {
            status = SS_WRITE_ERR_NO_SPACE;
            break;
        }
        /* Reject negative, zero (no progress), or short writes as I/O failure. */
        if (n <= 0 || (size_t)n != chunk) {
            status = SS_WRITE_ERR_IO;
            break;
        }

        written += (size_t)n;

        if (written < len && ops->yield_cpu != NULL) {
            ops->yield_cpu(ops->ctx);
        }
    }

    if (status == SS_WRITE_OK) {
        if (ops->sync_file(ops->ctx, fd) != 0) {
            status = SS_WRITE_ERR_IO;
        }
    }

    if (ops->close_file(ops->ctx, fd) != 0 && status == SS_WRITE_OK) {
        status = SS_WRITE_ERR_IO;
    }

    if (status != SS_WRITE_OK && ops->remove_file != NULL) {
        (void)ops->remove_file(ops->ctx, tmp_path);
    }

    if (out_bytes_written != NULL) {
        *out_bytes_written = written;
    }
    return status;
}
