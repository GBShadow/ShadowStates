#ifndef SHADOWSTATES_RUNTIME_PROFILE_H
#define SHADOWSTATES_RUNTIME_PROFILE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Maximum number of words in a hook instruction pattern signature. */
#define SS_MAX_PATTERN_WORDS 8

/* Number of instructions replaced by a 2-word MIPS jump/delay-slot stub. */
#define SS_HOOK_PATCH_WORDS 2

/* Status codes returned by profile resolution and dry-run hook planning. */
typedef enum SsProfileStatus {
    SS_PROFILE_OK = 0,
    SS_PROFILE_ERR_INVALID_ARG = 1,
    SS_PROFILE_ERR_UNSUPPORTED_ENV = 2,
    SS_PROFILE_ERR_MODULE_MISSING = 3,
    SS_PROFILE_ERR_TARGET_NOT_FOUND = 4,
    SS_PROFILE_ERR_TARGET_AMBIGUOUS = 5,
    SS_PROFILE_ERR_OUT_OF_RANGE = 6,
    SS_PROFILE_ERR_UNALIGNED = 7,
    SS_PROFILE_ERR_INSN_MISMATCH = 8
} SsProfileStatus;

/* Supported CFW family identifiers. */
typedef enum SsCfwId {
    SS_CFW_UNKNOWN = 0,
    SS_CFW_ARK4 = 1,
    SS_CFW_PROC2 = 2,
    SS_CFW_LME = 3
} SsCfwId;

/* Observed runtime environment provided by caller or platform adapter. */
typedef struct SsRuntimeEnv {
    uint32_t devkit_version;
    SsCfwId cfw_id;
    const char *cfw_revision;
    int hw_model;
    int is_game_runlevel;
} SsRuntimeEnv;

/* In-memory description of a loaded kernel module's text segment. */
typedef struct SsModuleTextView {
    const char *name;
    uint32_t text_addr;
    size_t text_size;
    const uint8_t *text_bytes;
} SsModuleTextView;

/* Expected instruction pattern and patch geometry for a single hook target. */
typedef struct SsHookSpec {
    const char *module_name;
    uint32_t pattern_words[SS_MAX_PATTERN_WORDS];
    uint32_t pattern_masks[SS_MAX_PATTERN_WORDS];
    size_t pattern_count;
    size_t patch_word_offset;       /* Word index relative to pattern match start. */
    uint32_t expected_orig[SS_HOOK_PATCH_WORDS];
    uint32_t continuation_offset;   /* Byte offset from patch address to resume point. */
} SsHookSpec;

/* Registered exact runtime profile (no wildcard CFW/firmware matching). */
typedef struct SsRuntimeProfile {
    const char *id;
    uint32_t devkit_version;
    SsCfwId cfw_id;
    const char *cfw_revision;
    int hw_model;
    SsHookSpec impose_hook;
    SsHookSpec power_hook;
} SsRuntimeProfile;

/* Dry-run resolution plan for one hook target (contains zero side effects). */
typedef struct SsHookPlan {
    int valid;
    const char *module_name;
    uint32_t target_addr;
    size_t target_offset;
    uint32_t continuation_addr;
    uint32_t orig_words[SS_HOOK_PATCH_WORDS];
} SsHookPlan;

/* Full dry-run plan for both required ShadowStates hooks. */
typedef struct SsProfilePlan {
    int applicable;
    const SsRuntimeProfile *profile;
    SsHookPlan impose;
    SsHookPlan power;
} SsProfilePlan;

/* Resolve an exact profile match for env against the given profile table. */
SsProfileStatus ss_resolve_profile(
    const SsRuntimeEnv *env,
    const SsRuntimeProfile *profiles,
    size_t profile_count,
    const SsRuntimeProfile **out_profile
);

/* Build a dry-run hook plan for a single target without modifying any memory. */
SsProfileStatus ss_plan_single_hook(
    const SsHookSpec *spec,
    const SsModuleTextView *modules,
    size_t module_count,
    SsHookPlan *out_plan
);

/* Resolve profile and validate both required hook targets without writing memory. */
SsProfileStatus ss_prepare_hook_plan(
    const SsRuntimeEnv *env,
    const SsRuntimeProfile *profiles,
    size_t profile_count,
    const SsModuleTextView *modules,
    size_t module_count,
    SsProfilePlan *out_plan
);

/* Return the built-in verified profile table (empty until HW-PERFIL completes). */
const SsRuntimeProfile *ss_builtin_profiles(size_t *out_count);

#ifdef __cplusplus
}
#endif

#endif /* SHADOWSTATES_RUNTIME_PROFILE_H */
