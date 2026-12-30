#ifndef SHADOWSTATES_STATE_DIAGNOSTICS_H
#define SHADOWSTATES_STATE_DIAGNOSTICS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* SS-18 hard caps: <= 4 KiB per operation, <= 256 KiB per log file. */
#define SS_DIAG_MAX_OP_BYTES   4096U
#define SS_DIAG_MAX_FILE_BYTES (256U * 1024U)

typedef struct SsDiagRecord {
    uint32_t generation;
    int code;
    int phase;
    const char *profile_id;
    char slot_char;
    uint32_t bytes;
    uint32_t duration_ms;
} SsDiagRecord;

typedef struct SsDiagState {
    int enabled;
    size_t op_bytes_used;
    size_t file_bytes_used;
} SsDiagState;

void ss_diag_init(SsDiagState *st, int enabled);
void ss_diag_begin_op(SsDiagState *st);

/* Format sanitized metadata line (no RAM, keys, install token, or snapshot bytes).
 * Returns bytes written to out_buf, or 0 if disabled/capped. */
size_t ss_diag_format_record(
    SsDiagState *st,
    const SsDiagRecord *rec,
    char *out_buf,
    size_t out_cap
);

#ifdef __cplusplus
}
#endif

#endif /* SHADOWSTATES_STATE_DIAGNOSTICS_H */
