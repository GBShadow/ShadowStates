#include "state_diagnostics.h"

#include <stdio.h>

void ss_diag_init(SsDiagState *st, int enabled)
{
    if (st != NULL) {
        st->enabled = enabled ? 1 : 0;
        st->op_bytes_used = 0U;
        st->file_bytes_used = 0U;
    }
}

void ss_diag_begin_op(SsDiagState *st)
{
    if (st != NULL) {
        st->op_bytes_used = 0U;
    }
}

size_t ss_diag_format_record(
    SsDiagState *st,
    const SsDiagRecord *rec,
    char *out_buf,
    size_t out_cap
)
{
    const char *prof;
    char slot;
    int n;
    size_t len;

    if (st == NULL || !st->enabled || rec == NULL || out_buf == NULL || out_cap == 0U) {
        return 0U;
    }
    if (st->op_bytes_used >= SS_DIAG_MAX_OP_BYTES ||
        st->file_bytes_used >= SS_DIAG_MAX_FILE_BYTES) {
        out_buf[0] = '\0';
        return 0U;
    }

    prof = (rec->profile_id != NULL && rec->profile_id[0] != '\0') ? rec->profile_id : "none";
    slot = (rec->slot_char >= 'a' && rec->slot_char <= 'z') ? rec->slot_char : '?';

    n = snprintf(
        out_buf,
        out_cap,
        "gen=%u code=%d phase=%d profile=%s slot=%c bytes=%u ms=%u\n",
        (unsigned)rec->generation,
        rec->code,
        rec->phase,
        prof,
        slot,
        (unsigned)rec->bytes,
        (unsigned)rec->duration_ms
    );
    if (n <= 0) {
        out_buf[0] = '\0';
        return 0U;
    }
    len = ((size_t)n >= out_cap) ? (out_cap - 1U) : (size_t)n;

    if (len > SS_DIAG_MAX_OP_BYTES - st->op_bytes_used ||
        len > SS_DIAG_MAX_FILE_BYTES - st->file_bytes_used) {
        out_buf[0] = '\0';
        return 0U;
    }

    st->op_bytes_used += len;
    st->file_bytes_used += len;
    return len;
}
