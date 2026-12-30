#ifndef SHADOWSTATES_STATE_WRITE_H
#define SHADOWSTATES_STATE_WRITE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Maximum bytes written per cooperative I/O chunk (SS-16). */
#define SS_WRITE_CHUNK_BYTES (64U * 1024U)

/* Cooperative persistence budget in milliseconds (120 s, SS-16). */
#define SS_WRITE_BUDGET_MS 120000U

typedef enum SsWriteStatus {
    SS_WRITE_OK = 0,
    SS_WRITE_ERR_INVALID_ARG = 1,
    SS_WRITE_ERR_IO = 2,
    SS_WRITE_ERR_TIMEOUT = 3,
    SS_WRITE_ERR_CANCELLED = 4,
    SS_WRITE_ERR_NO_SPACE = 5
} SsWriteStatus;

/* Injectable I/O, monotonic clock, yield, and cancellation hooks. */
typedef struct SsWriteOps {
    void *ctx;
    int (*open_temp)(void *ctx, const char *tmp_path);         /* returns handle >= 0, or < 0 */
    int (*write_chunk)(void *ctx, int fd, const uint8_t *buf, size_t len); /* returns bytes written, or < 0 (-28=ENOSPC) */
    int (*sync_file)(void *ctx, int fd);                       /* returns 0 on ok, < 0 on err */
    int (*close_file)(void *ctx, int fd);                      /* returns 0 on ok, < 0 on err */
    int (*remove_file)(void *ctx, const char *path);           /* best-effort cleanup on failure */
    uint64_t (*now_ms)(void *ctx);                             /* monotonic clock ms */
    void (*yield_cpu)(void *ctx);                              /* called between chunks */
    int (*is_cancelled)(void *ctx);                            /* returns non-zero to abort at safe boundary */
} SsWriteOps;

/* Write data[0..len) cooperatively to tmp_path without touching any canonical slot. */
SsWriteStatus ss_write_temp_file(
    const SsWriteOps *ops,
    const char *tmp_path,
    const uint8_t *data,
    size_t len,
    size_t *out_bytes_written
);

#ifdef __cplusplus
}
#endif

#endif /* SHADOWSTATES_STATE_WRITE_H */
