#include "state_operation.h"

#include <string.h>

void ss_op_init(SsOpCoordinator *c)
{
    if (c != NULL) {
        memset(c, 0, sizeof(*c));
        c->phase = SS_OP_DISABLED;
        c->next_generation = 1U;
    }
}

void ss_op_enable(SsOpCoordinator *c)
{
    if (c != NULL && c->phase == SS_OP_DISABLED) {
        c->phase = SS_OP_IDLE;
        c->has_active = 0;
        c->cancel_requested = 0;
    }
}

void ss_op_disable(SsOpCoordinator *c)
{
    if (c != NULL) {
        c->phase = SS_OP_DISABLED;
        c->has_active = 0;
        c->cancel_requested = 0;
        memset(&c->active, 0, sizeof(c->active));
    }
}

SsOpStatus ss_op_submit(
    SsOpCoordinator *c,
    SsOpKind kind,
    int is_global,
    char slot_char,
    const char *path,
    uint32_t *out_generation
)
{
    size_t len;

    if (out_generation != NULL) {
        *out_generation = 0;
    }
    if (c == NULL || path == NULL || path[0] == '\0') {
        return SS_OP_ERR_INVALID_ARG;
    }
    if (kind != SS_OP_KIND_SAVE && kind != SS_OP_KIND_LOAD) {
        return SS_OP_ERR_INVALID_ARG;
    }
    if (c->phase == SS_OP_DISABLED) {
        return SS_OP_ERR_DISABLED;
    }
    if (c->has_active || c->phase != SS_OP_IDLE) {
        return SS_OP_ERR_BUSY;
    }

    len = strlen(path);
    if (len >= sizeof(c->active.path)) {
        return SS_OP_ERR_INVALID_ARG;
    }

    memset(&c->active, 0, sizeof(c->active));
    c->active.generation = c->next_generation++;
    c->active.kind = kind;
    c->active.is_global = is_global ? 1 : 0;
    c->active.slot_char = slot_char;
    memcpy(c->active.path, path, len + 1U);

    c->has_active = 1;
    c->cancel_requested = 0;
    c->phase = SS_OP_PREFLIGHT;

    if (out_generation != NULL) {
        *out_generation = c->active.generation;
    }
    return SS_OP_OK;
}

static int valid_transition(SsOpKind kind, SsOpPhase from, SsOpPhase to)
{
    if (from == SS_OP_PREFLIGHT) {
        if (kind == SS_OP_KIND_SAVE && to == SS_OP_CAPTURE) return 1;
        if (kind == SS_OP_KIND_LOAD && to == SS_OP_RESTORE) return 1;
        return 0;
    }
    if (kind == SS_OP_KIND_SAVE && from == SS_OP_CAPTURE && to == SS_OP_PERSIST) {
        return 1;
    }
    return 0;
}

SsOpStatus ss_op_advance(SsOpCoordinator *c, uint32_t generation, SsOpPhase next_phase)
{
    if (c == NULL || !c->has_active || c->active.generation != generation) {
        return SS_OP_ERR_INVALID_TRANSITION;
    }
    if (c->cancel_requested) {
        return SS_OP_ERR_CANCELLED;
    }
    if (!valid_transition(c->active.kind, c->phase, next_phase)) {
        return SS_OP_ERR_INVALID_TRANSITION;
    }
    c->phase = next_phase;
    return SS_OP_OK;
}

SsOpStatus ss_op_request_cancel(SsOpCoordinator *c, uint32_t generation)
{
    if (c == NULL || !c->has_active || c->active.generation != generation) {
        return SS_OP_ERR_INVALID_TRANSITION;
    }
    c->cancel_requested = 1;
    return SS_OP_OK;
}

SsOpStatus ss_op_finish(SsOpCoordinator *c, uint32_t generation, int result_code)
{
    if (c == NULL || !c->has_active || c->active.generation != generation) {
        return SS_OP_ERR_INVALID_TRANSITION;
    }

    c->last_result_code = result_code;
    c->last_generation = generation;
    c->completed_count++;
    c->has_active = 0;
    c->cancel_requested = 0;
    memset(&c->active, 0, sizeof(c->active));
    c->phase = SS_OP_IDLE;
    return SS_OP_OK;
}
