#ifndef SHADOWSTATES_RUNTIME_HOOKS_H
#define SHADOWSTATES_RUNTIME_HOOKS_H

#include <stddef.h>
#include <stdint.h>

#include "runtime_profile.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Maximum number of hooks managed inside a single transaction. */
#define SS_MAX_MANAGED_HOOKS 4

/* Status codes for transactional hook install/rollback/uninstall. */
typedef enum SsHookStatus {
    SS_HOOK_OK = 0,
    SS_HOOK_ERR_INVALID_ARG = 1,
    SS_HOOK_ERR_PLAN_REJECTED = 2,
    SS_HOOK_ERR_ALREADY_ACTIVE = 3,
    SS_HOOK_ERR_CONFLICT = 4,
    SS_HOOK_ERR_WRITE_FAILED = 5,
    SS_HOOK_ERR_HANDLER_FAILED = 6,
    SS_HOOK_ERR_ROLLBACK_CONFLICT = 7
} SsHookStatus;

/* Abstract memory/cache/handler operations injected by platform or host test. */
typedef struct SsHookBackend {
    void *ctx;
    int (*read_word)(void *ctx, uint32_t addr, uint32_t *out_word);
    int (*write_word)(void *ctx, uint32_t addr, uint32_t word);
    void (*clear_caches)(void *ctx);
    int (*set_start_handler)(void *ctx, void *handler, void **out_prev);
    int (*restore_start_handler)(void *ctx, void *expected_current, void *prev);
} SsHookBackend;

/* Record of a single owned patch slot. */
typedef struct SsOwnedPatch {
    int applied;
    uint32_t addr;
    uint32_t orig_words[SS_HOOK_PATCH_WORDS];
    uint32_t patch_words[SS_HOOK_PATCH_WORDS];
} SsOwnedPatch;

/* Transactional state tracking owned hooks and chained start-module handler. */
typedef struct SsHookTxn {
    int active;
    int handler_installed;
    void *installed_handler;
    void *previous_handler;
    size_t patch_count;
    SsOwnedPatch patches[SS_MAX_MANAGED_HOOKS];
} SsHookTxn;

/* Build a 2-word MIPS J <target>; NOP stub. */
void ss_encode_mips_jump_stub(uint32_t target_func_addr, uint32_t out_words[SS_HOOK_PATCH_WORDS]);

/* Initialize an empty hook transaction. */
void ss_hook_txn_init(SsHookTxn *txn);

/* Install a validated dry-run plan atomically; roll back owned writes on any failure. */
SsHookStatus ss_hook_install_plan(
    SsHookTxn *txn,
    const SsHookBackend *backend,
    const SsProfilePlan *plan,
    uint32_t impose_stub_target,
    uint32_t power_stub_target,
    void *start_handler
);

/* Uninstall owned hooks in reverse order without overwriting foreign patches. */
SsHookStatus ss_hook_uninstall(SsHookTxn *txn, const SsHookBackend *backend);

#ifdef __cplusplus
}
#endif

#endif /* SHADOWSTATES_RUNTIME_HOOKS_H */
