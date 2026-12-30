#include "runtime_profile.h"

#include <string.h>

static uint32_t read_le32(const uint8_t *p)
{
    return ((uint32_t)p[0]) |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static int str_equal(const char *a, const char *b)
{
    if (a == NULL || b == NULL) {
        return 0;
    }
    return strcmp(a, b) == 0;
}

static const SsModuleTextView *find_module(
    const SsModuleTextView *modules,
    size_t module_count,
    const char *name
)
{
    size_t i;
    if (modules == NULL || name == NULL) {
        return NULL;
    }
    for (i = 0; i < module_count; i++) {
        if (str_equal(modules[i].name, name)) {
            return &modules[i];
        }
    }
    return NULL;
}

const SsRuntimeProfile *ss_builtin_profiles(size_t *out_count)
{
    /* No modern offset or ABI is enabled until HW-PERFIL evidence is collected. */
    if (out_count != NULL) {
        *out_count = 0;
    }
    return NULL;
}

SsProfileStatus ss_resolve_profile(
    const SsRuntimeEnv *env,
    const SsRuntimeProfile *profiles,
    size_t profile_count,
    const SsRuntimeProfile **out_profile
)
{
    size_t i;

    if (out_profile != NULL) {
        *out_profile = NULL;
    }
    if (env == NULL || out_profile == NULL) {
        return SS_PROFILE_ERR_INVALID_ARG;
    }
    if (!env->is_game_runlevel) {
        return SS_PROFILE_ERR_UNSUPPORTED_ENV;
    }
    if (env->cfw_id == SS_CFW_UNKNOWN || env->cfw_revision == NULL || env->cfw_revision[0] == '\0') {
        return SS_PROFILE_ERR_UNSUPPORTED_ENV;
    }
    if (profiles == NULL || profile_count == 0) {
        return SS_PROFILE_ERR_UNSUPPORTED_ENV;
    }

    for (i = 0; i < profile_count; i++) {
        const SsRuntimeProfile *p = &profiles[i];
        if (p->devkit_version == env->devkit_version &&
            p->cfw_id == env->cfw_id &&
            p->hw_model == env->hw_model &&
            str_equal(p->cfw_revision, env->cfw_revision)) {
            *out_profile = p;
            return SS_PROFILE_OK;
        }
    }

    return SS_PROFILE_ERR_UNSUPPORTED_ENV;
}

SsProfileStatus ss_plan_single_hook(
    const SsHookSpec *spec,
    const SsModuleTextView *modules,
    size_t module_count,
    SsHookPlan *out_plan
)
{
    const SsModuleTextView *mod;
    size_t pattern_bytes;
    size_t patch_byte_delta;
    size_t pos;
    size_t matches = 0;
    size_t match_offset = 0;
    size_t patch_offset;
    uint32_t target_addr;
    uint32_t orig0;
    uint32_t orig1;

    if (out_plan != NULL) {
        memset(out_plan, 0, sizeof(*out_plan));
    }
    if (spec == NULL || out_plan == NULL || spec->module_name == NULL) {
        return SS_PROFILE_ERR_INVALID_ARG;
    }
    if (spec->pattern_count == 0 || spec->pattern_count > SS_MAX_PATTERN_WORDS) {
        return SS_PROFILE_ERR_INVALID_ARG;
    }

    mod = find_module(modules, module_count, spec->module_name);
    if (mod == NULL || mod->text_bytes == NULL) {
        return SS_PROFILE_ERR_MODULE_MISSING;
    }
    if ((mod->text_addr & 3U) != 0U) {
        return SS_PROFILE_ERR_UNALIGNED;
    }

    pattern_bytes = spec->pattern_count * 4U;
    if (mod->text_size < pattern_bytes) {
        return SS_PROFILE_ERR_OUT_OF_RANGE;
    }

    for (pos = 0; pos <= mod->text_size - pattern_bytes; pos += 4U) {
        size_t w;
        int matched = 1;
        for (w = 0; w < spec->pattern_count; w++) {
            uint32_t insn = read_le32(mod->text_bytes + pos + (w * 4U));
            if ((insn & spec->pattern_masks[w]) != (spec->pattern_words[w] & spec->pattern_masks[w])) {
                matched = 0;
                break;
            }
        }
        if (matched) {
            matches++;
            match_offset = pos;
            if (matches > 1U) {
                return SS_PROFILE_ERR_TARGET_AMBIGUOUS;
            }
        }
    }

    if (matches == 0U) {
        return SS_PROFILE_ERR_TARGET_NOT_FOUND;
    }

    if (spec->patch_word_offset > (SIZE_MAX / 4U)) {
        return SS_PROFILE_ERR_OUT_OF_RANGE;
    }
    patch_byte_delta = spec->patch_word_offset * 4U;
    if (match_offset > SIZE_MAX - patch_byte_delta) {
        return SS_PROFILE_ERR_OUT_OF_RANGE;
    }
    patch_offset = match_offset + patch_byte_delta;

    /* Ensure both patched 32-bit instructions sit inside the module text bounds. */
    if (mod->text_size < (SS_HOOK_PATCH_WORDS * 4U) ||
        patch_offset > mod->text_size - (SS_HOOK_PATCH_WORDS * 4U)) {
        return SS_PROFILE_ERR_OUT_OF_RANGE;
    }
    if ((patch_offset & 3U) != 0U) {
        return SS_PROFILE_ERR_UNALIGNED;
    }

    if (mod->text_addr > UINT32_MAX - (uint32_t)patch_offset) {
        return SS_PROFILE_ERR_OUT_OF_RANGE;
    }
    target_addr = mod->text_addr + (uint32_t)patch_offset;
    if ((target_addr & 3U) != 0U) {
        return SS_PROFILE_ERR_UNALIGNED;
    }

    orig0 = read_le32(mod->text_bytes + patch_offset);
    orig1 = read_le32(mod->text_bytes + patch_offset + 4U);
    if (orig0 != spec->expected_orig[0] || orig1 != spec->expected_orig[1]) {
        return SS_PROFILE_ERR_INSN_MISMATCH;
    }

    if (target_addr > UINT32_MAX - spec->continuation_offset) {
        return SS_PROFILE_ERR_OUT_OF_RANGE;
    }

    out_plan->valid = 1;
    out_plan->module_name = spec->module_name;
    out_plan->target_addr = target_addr;
    out_plan->target_offset = patch_offset;
    out_plan->continuation_addr = target_addr + spec->continuation_offset;
    out_plan->orig_words[0] = orig0;
    out_plan->orig_words[1] = orig1;
    return SS_PROFILE_OK;
}

SsProfileStatus ss_prepare_hook_plan(
    const SsRuntimeEnv *env,
    const SsRuntimeProfile *profiles,
    size_t profile_count,
    const SsModuleTextView *modules,
    size_t module_count,
    SsProfilePlan *out_plan
)
{
    const SsRuntimeProfile *profile = NULL;
    SsProfileStatus st;

    if (out_plan != NULL) {
        memset(out_plan, 0, sizeof(*out_plan));
    }
    if (env == NULL || out_plan == NULL) {
        return SS_PROFILE_ERR_INVALID_ARG;
    }

    st = ss_resolve_profile(env, profiles, profile_count, &profile);
    if (st != SS_PROFILE_OK) {
        return st;
    }

    st = ss_plan_single_hook(&profile->impose_hook, modules, module_count, &out_plan->impose);
    if (st != SS_PROFILE_OK) {
        memset(out_plan, 0, sizeof(*out_plan));
        return st;
    }

    st = ss_plan_single_hook(&profile->power_hook, modules, module_count, &out_plan->power);
    if (st != SS_PROFILE_OK) {
        memset(out_plan, 0, sizeof(*out_plan));
        return st;
    }

    out_plan->applicable = 1;
    out_plan->profile = profile;
    return SS_PROFILE_OK;
}
