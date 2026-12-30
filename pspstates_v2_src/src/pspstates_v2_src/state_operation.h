#ifndef SHADOWSTATES_STATE_OPERATION_H
#define SHADOWSTATES_STATE_OPERATION_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum SsOpPhase {
    SS_OP_DISABLED = 0,
    SS_OP_IDLE = 1,
    SS_OP_PREFLIGHT = 2,
    SS_OP_CAPTURE = 3,
    SS_OP_PERSIST = 4,
    SS_OP_RESTORE = 5
} SsOpPhase;

typedef enum SsOpKind {
    SS_OP_KIND_NONE = 0,
    SS_OP_KIND_SAVE = 1,
    SS_OP_KIND_LOAD = 2
} SsOpKind;

typedef enum SsOpStatus {
    SS_OP_OK = 0,
    SS_OP_ERR_INVALID_ARG = 1,
    SS_OP_ERR_DISABLED = 2,
    SS_OP_ERR_BUSY = 3,
    SS_OP_ERR_INVALID_TRANSITION = 4,
    SS_OP_ERR_CANCELLED = 5
} SsOpStatus;

/* Immutable descriptor of the currently active operation. */
typedef struct SsOpRequest {
    uint32_t generation;
    SsOpKind kind;
    int is_global;
    char slot_char;
    char path[128];
} SsOpRequest;

/* Serialized operation coordinator state machine (reusable across unlimited ops). */
typedef struct SsOpCoordinator {
    SsOpPhase phase;
    uint32_t next_generation;
    int has_active;
    int cancel_requested;
    int last_result_code;
    uint32_t last_generation;
    uint32_t completed_count;
    SsOpRequest active;
} SsOpCoordinator;

void ss_op_init(SsOpCoordinator *c);
void ss_op_enable(SsOpCoordinator *c);
void ss_op_disable(SsOpCoordinator *c);

/* Submit a single immutable request; returns SS_OP_ERR_BUSY while active. */
SsOpStatus ss_op_submit(
    SsOpCoordinator *c,
    SsOpKind kind,
    int is_global,
    char slot_char,
    const char *path,
    uint32_t *out_generation
);

SsOpStatus ss_op_advance(SsOpCoordinator *c, uint32_t generation, SsOpPhase next_phase);
SsOpStatus ss_op_request_cancel(SsOpCoordinator *c, uint32_t generation);
SsOpStatus ss_op_finish(SsOpCoordinator *c, uint32_t generation, int result_code);

#ifdef __cplusplus
}
#endif

#endif /* SHADOWSTATES_STATE_OPERATION_H */
