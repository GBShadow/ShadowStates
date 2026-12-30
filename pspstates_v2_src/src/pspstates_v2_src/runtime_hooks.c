#include "runtime_hooks.h"

#include <string.h>

void ss_encode_mips_jump_stub(uint32_t target_func_addr, uint32_t out_words[SS_HOOK_PATCH_WORDS])
{
    out_words[0] = 0x08000000U | ((target_func_addr & 0x0FFFFFFCU) >> 2);
    out_words[1] = 0x00000000U; /* NOP delay slot */
}

void ss_hook_txn_init(SsHookTxn *txn)
{
    if (txn != NULL) {
        memset(txn, 0, sizeof(*txn));
    }
}

static int patch_matches_words(
    const SsHookBackend *backend,
    uint32_t addr,
    const uint32_t expected[SS_HOOK_PATCH_WORDS]
)
{
    uint32_t w0 = 0;
    uint32_t w1 = 0;

    if (backend->read_word(backend->ctx, addr, &w0) != 0) {
        return 0;
    }
    if (backend->read_word(backend->ctx, addr + 4U, &w1) != 0) {
        return 0;
    }
    return (w0 == expected[0]) && (w1 == expected[1]);
}

static SsHookStatus rollback_patch_reverse(const SsHookBackend *backend, SsOwnedPatch *patch)
{
    uint32_t cur0 = 0;
    uint32_t cur1 = 0;
    int conflict = 0;

    if (!patch->applied) {
        return SS_HOOK_OK;
    }

    if (backend->read_word(backend->ctx, patch->addr, &cur0) != 0 ||
        backend->read_word(backend->ctx, patch->addr + 4U, &cur1) != 0) {
        return SS_HOOK_ERR_ROLLBACK_CONFLICT;
    }

    /* Restore word 1 only if we still own it. */
    if (cur1 == patch->patch_words[1]) {
        if (backend->write_word(backend->ctx, patch->addr + 4U, patch->orig_words[1]) != 0) {
            conflict = 1;
        }
    } else if (cur1 != patch->orig_words[1]) {
        conflict = 1;
    }

    /* Restore word 0 only if we still own it. */
    if (cur0 == patch->patch_words[0]) {
        if (backend->write_word(backend->ctx, patch->addr, patch->orig_words[0]) != 0) {
            conflict = 1;
        }
    } else if (cur0 != patch->orig_words[0]) {
        conflict = 1;
    }

    patch->applied = 0;
    return conflict ? SS_HOOK_ERR_ROLLBACK_CONFLICT : SS_HOOK_OK;
}

static SsHookStatus apply_single_patch(
    const SsHookBackend *backend,
    const SsHookPlan *plan,
    uint32_t stub_target,
    SsOwnedPatch *slot
)
{
    uint32_t stub[SS_HOOK_PATCH_WORDS];

    if (!plan->valid || (plan->target_addr & 3U) != 0U) {
        return SS_HOOK_ERR_PLAN_REJECTED;
    }

    /* Verify expected original bytes right before writing. */
    if (!patch_matches_words(backend, plan->target_addr, plan->orig_words)) {
        return SS_HOOK_ERR_CONFLICT;
    }

    ss_encode_mips_jump_stub(stub_target, stub);
    slot->addr = plan->target_addr;
    slot->orig_words[0] = plan->orig_words[0];
    slot->orig_words[1] = plan->orig_words[1];
    slot->patch_words[0] = stub[0];
    slot->patch_words[1] = stub[1];
    slot->applied = 1;

    if (backend->write_word(backend->ctx, plan->target_addr, stub[0]) != 0) {
        /* Nothing changed or partial failure; verify/restore owned bytes. */
        (void)rollback_patch_reverse(backend, slot);
        return SS_HOOK_ERR_WRITE_FAILED;
    }
    if (backend->write_word(backend->ctx, plan->target_addr + 4U, stub[1]) != 0) {
        (void)rollback_patch_reverse(backend, slot);
        return SS_HOOK_ERR_WRITE_FAILED;
    }

    return SS_HOOK_OK;
}

SsHookStatus ss_hook_uninstall(SsHookTxn *txn, const SsHookBackend *backend)
{
    SsHookStatus status = SS_HOOK_OK;
    int touched = 0;

    if (txn == NULL || backend == NULL ||
        backend->read_word == NULL || backend->write_word == NULL ||
        backend->clear_caches == NULL) {
        return SS_HOOK_ERR_INVALID_ARG;
    }

    /* Idempotent when already uninstalled or never active. */
    if (!txn->active && !txn->handler_installed && txn->patch_count == 0U) {
        return SS_HOOK_OK;
    }

    /* Restore start-module handler first (reverse of install order). */
    if (txn->handler_installed) {
        if (backend->restore_start_handler != NULL) {
            if (backend->restore_start_handler(
                    backend->ctx,
                    txn->installed_handler,
                    txn->previous_handler) != 0) {
                status = SS_HOOK_ERR_ROLLBACK_CONFLICT;
            }
        }
        txn->handler_installed = 0;
        txn->installed_handler = NULL;
        txn->previous_handler = NULL;
    }

    /* Restore owned patches in strict reverse order. */
    while (txn->patch_count > 0U) {
        size_t idx = txn->patch_count - 1U;
        SsHookStatus rs = rollback_patch_reverse(backend, &txn->patches[idx]);
        if (rs != SS_HOOK_OK) {
            status = rs;
        }
        touched = 1;
        txn->patch_count--;
    }

    if (touched) {
        backend->clear_caches(backend->ctx);
    }

    txn->active = 0;
    return status;
}

SsHookStatus ss_hook_install_plan(
    SsHookTxn *txn,
    const SsHookBackend *backend,
    const SsProfilePlan *plan,
    uint32_t impose_stub_target,
    uint32_t power_stub_target,
    void *start_handler
)
{
    SsHookStatus st;

    if (txn == NULL || backend == NULL || plan == NULL ||
        backend->read_word == NULL || backend->write_word == NULL ||
        backend->clear_caches == NULL) {
        return SS_HOOK_ERR_INVALID_ARG;
    }
    if (txn->active || txn->handler_installed || txn->patch_count > 0U) {
        return SS_HOOK_ERR_ALREADY_ACTIVE;
    }
    if (!plan->applicable || !plan->impose.valid || !plan->power.valid) {
        return SS_HOOK_ERR_PLAN_REJECTED;
    }
    if (start_handler != NULL && backend->set_start_handler == NULL) {
        return SS_HOOK_ERR_INVALID_ARG;
    }

    /* Pre-check both targets before performing any write. */
    if (!patch_matches_words(backend, plan->impose.target_addr, plan->impose.orig_words) ||
        !patch_matches_words(backend, plan->power.target_addr, plan->power.orig_words)) {
        return SS_HOOK_ERR_CONFLICT;
    }

    /* Step 1: impose hook. */
    st = apply_single_patch(backend, &plan->impose, impose_stub_target, &txn->patches[0]);
    if (st != SS_HOOK_OK) {
        backend->clear_caches(backend->ctx);
        ss_hook_txn_init(txn);
        return st;
    }
    txn->patch_count = 1U;

    /* Step 2: power hook. */
    st = apply_single_patch(backend, &plan->power, power_stub_target, &txn->patches[1]);
    if (st != SS_HOOK_OK) {
        (void)ss_hook_uninstall(txn, backend);
        return st;
    }
    txn->patch_count = 2U;

    /* Step 3: optional start-module handler chaining. */
    if (start_handler != NULL) {
        void *prev = NULL;
        if (backend->set_start_handler(backend->ctx, start_handler, &prev) != 0) {
            (void)ss_hook_uninstall(txn, backend);
            return SS_HOOK_ERR_HANDLER_FAILED;
        }
        txn->handler_installed = 1;
        txn->installed_handler = start_handler;
        txn->previous_handler = prev;
    }

    backend->clear_caches(backend->ctx);
    txn->active = 1;
    return SS_HOOK_OK;
}
