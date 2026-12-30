#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "runtime_profile.h"

static int g_pass = 0;
static int g_fail = 0;

#define ASSERT_EQ(actual, expected, msg) do { \
    if ((actual) != (expected)) { \
        fprintf(stderr, "FAIL: %s (line %d): expected %d, got %d\n", (msg), __LINE__, (int)(expected), (int)(actual)); \
        g_fail++; \
    } else { \
        g_pass++; \
    } \
} while (0)

#define ASSERT_U32(actual, expected, msg) do { \
    if ((uint32_t)(actual) != (uint32_t)(expected)) { \
        fprintf(stderr, "FAIL: %s (line %d): expected 0x%08X, got 0x%08X\n", (msg), __LINE__, (unsigned)(expected), (unsigned)(actual)); \
        g_fail++; \
    } else { \
        g_pass++; \
    } \
} while (0)

static void write_le32(uint8_t *buf, size_t offset, uint32_t v)
{
    buf[offset + 0] = (uint8_t)(v & 0xFFU);
    buf[offset + 1] = (uint8_t)((v >> 8) & 0xFFU);
    buf[offset + 2] = (uint8_t)((v >> 16) & 0xFFU);
    buf[offset + 3] = (uint8_t)((v >> 24) & 0xFFU);
}

static SsRuntimeProfile make_synthetic_profile(void)
{
    SsRuntimeProfile p;
    memset(&p, 0, sizeof(p));
    p.id = "synth-661-ark4-2000";
    p.devkit_version = 0x06060110U;
    p.cfw_id = SS_CFW_ARK4;
    p.cfw_revision = "r123-synth";
    p.hw_model = 1;

    p.impose_hook.module_name = "sceImpose_Driver";
    p.impose_hook.pattern_words[0] = 0x27BDFFE0U;
    p.impose_hook.pattern_masks[0] = 0xFFFFFFFFU;
    p.impose_hook.pattern_words[1] = 0xAFB00010U;
    p.impose_hook.pattern_masks[1] = 0xFFFFFFFFU;
    p.impose_hook.pattern_words[2] = 0x00808021U;
    p.impose_hook.pattern_masks[2] = 0xFFFFFFFFU;
    p.impose_hook.pattern_count = 3;
    p.impose_hook.patch_word_offset = 1;
    p.impose_hook.expected_orig[0] = 0xAFB00010U;
    p.impose_hook.expected_orig[1] = 0x00808021U;
    p.impose_hook.continuation_offset = 8U;

    p.power_hook.module_name = "scePower_Service";
    p.power_hook.pattern_words[0] = 0x27BDFFD0U;
    p.power_hook.pattern_masks[0] = 0xFFFFFFFFU;
    p.power_hook.pattern_words[1] = 0xAFBF0024U;
    p.power_hook.pattern_masks[1] = 0xFFFFFFFFU;
    p.power_hook.pattern_words[2] = 0xAFB10020U;
    p.power_hook.pattern_masks[2] = 0xFFFFFFFFU;
    p.power_hook.pattern_count = 3;
    p.power_hook.patch_word_offset = 0;
    p.power_hook.expected_orig[0] = 0x27BDFFD0U;
    p.power_hook.expected_orig[1] = 0xAFBF0024U;
    p.power_hook.continuation_offset = 8U;
    return p;
}

static void fill_valid_texts(uint8_t *impose_buf, uint8_t *power_buf)
{
    memset(impose_buf, 0, 32);
    write_le32(impose_buf, 8, 0x27BDFFE0U);
    write_le32(impose_buf, 12, 0xAFB00010U);
    write_le32(impose_buf, 16, 0x00808021U);

    memset(power_buf, 0, 32);
    write_le32(power_buf, 4, 0x27BDFFD0U);
    write_le32(power_buf, 8, 0xAFBF0024U);
    write_le32(power_buf, 12, 0xAFB10020U);
}

int main(void)
{
    SsRuntimeProfile prof = make_synthetic_profile();
    SsRuntimeEnv env = { 0x06060110U, SS_CFW_ARK4, "r123-synth", 1, 1 };
    uint8_t impose_buf[32];
    uint8_t power_buf[32];
    uint8_t impose_copy[32];
    uint8_t power_copy[32];
    SsModuleTextView mods[2];
    SsProfilePlan plan;
    size_t builtin_count = 99;
    const SsRuntimeProfile *builtin;

    /* Built-in table must stay empty until HW-PERFIL completes. */
    builtin = ss_builtin_profiles(&builtin_count);
    ASSERT_EQ(builtin == NULL, 1, "builtin profiles pointer NULL");
    ASSERT_EQ(builtin_count, 0, "builtin profiles count zero");

    fill_valid_texts(impose_buf, power_buf);
    memcpy(impose_copy, impose_buf, sizeof(impose_buf));
    memcpy(power_copy, power_buf, sizeof(power_buf));

    mods[0].name = "sceImpose_Driver";
    mods[0].text_addr = 0x08800000U;
    mods[0].text_size = sizeof(impose_buf);
    mods[0].text_bytes = impose_buf;

    mods[1].name = "scePower_Service";
    mods[1].text_addr = 0x08810000U;
    mods[1].text_size = sizeof(power_buf);
    mods[1].text_bytes = power_buf;

    /* 1. Valid exact profile with unique targets. */
    ASSERT_EQ(ss_prepare_hook_plan(&env, &prof, 1, mods, 2, &plan), SS_PROFILE_OK, "valid profile resolves");
    ASSERT_EQ(plan.applicable, 1, "valid plan marked applicable");
    ASSERT_U32(plan.impose.target_addr, 0x0880000CU, "impose target address");
    ASSERT_U32(plan.impose.continuation_addr, 0x08800014U, "impose continuation address");
    ASSERT_U32(plan.impose.orig_words[0], 0xAFB00010U, "impose orig word 0");
    ASSERT_U32(plan.impose.orig_words[1], 0x00808021U, "impose orig word 1");
    ASSERT_U32(plan.power.target_addr, 0x08810004U, "power target address");
    ASSERT_U32(plan.power.continuation_addr, 0x0881000CU, "power continuation address");
    ASSERT_EQ(memcmp(impose_buf, impose_copy, sizeof(impose_buf)), 0, "dry-run does not modify impose bytes");
    ASSERT_EQ(memcmp(power_buf, power_copy, sizeof(power_buf)), 0, "dry-run does not modify power bytes");

    /* 2. Divergent firmware version / model / CFW revision / runlevel. */
    {
        SsRuntimeEnv bad = env;
        bad.devkit_version = 0x06060010U;
        ASSERT_EQ(ss_prepare_hook_plan(&bad, &prof, 1, mods, 2, &plan), SS_PROFILE_ERR_UNSUPPORTED_ENV, "firmware mismatch rejected");
        ASSERT_EQ(plan.applicable, 0, "firmware mismatch not applicable");

        bad = env;
        bad.hw_model = 2;
        ASSERT_EQ(ss_prepare_hook_plan(&bad, &prof, 1, mods, 2, &plan), SS_PROFILE_ERR_UNSUPPORTED_ENV, "model mismatch rejected");
        ASSERT_EQ(plan.applicable, 0, "model mismatch not applicable");

        bad = env;
        bad.cfw_revision = "r999-other";
        ASSERT_EQ(ss_prepare_hook_plan(&bad, &prof, 1, mods, 2, &plan), SS_PROFILE_ERR_UNSUPPORTED_ENV, "cfw revision mismatch rejected");
        ASSERT_EQ(plan.applicable, 0, "cfw revision mismatch not applicable");

        bad = env;
        bad.is_game_runlevel = 0;
        ASSERT_EQ(ss_prepare_hook_plan(&bad, &prof, 1, mods, 2, &plan), SS_PROFILE_ERR_UNSUPPORTED_ENV, "non-GAME runlevel rejected");
        ASSERT_EQ(plan.applicable, 0, "non-GAME runlevel not applicable");
    }

    /* 3. Module missing. */
    ASSERT_EQ(ss_prepare_hook_plan(&env, &prof, 1, mods, 1, &plan), SS_PROFILE_ERR_MODULE_MISSING, "missing power module rejected");
    ASSERT_EQ(plan.applicable, 0, "missing module not applicable");

    /* 4. Zero candidates. */
    memset(impose_buf, 0, sizeof(impose_buf));
    ASSERT_EQ(ss_prepare_hook_plan(&env, &prof, 1, mods, 2, &plan), SS_PROFILE_ERR_TARGET_NOT_FOUND, "zero candidates rejected");
    ASSERT_EQ(plan.applicable, 0, "zero candidates not applicable");

    /* 5. Two candidates (ambiguous). */
    fill_valid_texts(impose_buf, power_buf);
    write_le32(impose_buf, 20, 0x27BDFFE0U);
    write_le32(impose_buf, 24, 0xAFB00010U);
    write_le32(impose_buf, 28, 0x00808021U);
    ASSERT_EQ(ss_prepare_hook_plan(&env, &prof, 1, mods, 2, &plan), SS_PROFILE_ERR_TARGET_AMBIGUOUS, "ambiguous target rejected");
    ASSERT_EQ(plan.applicable, 0, "ambiguous target not applicable");

    /* 6. Unaligned module text address. */
    fill_valid_texts(impose_buf, power_buf);
    mods[0].text_addr = 0x08800002U;
    ASSERT_EQ(ss_prepare_hook_plan(&env, &prof, 1, mods, 2, &plan), SS_PROFILE_ERR_UNALIGNED, "unaligned text_addr rejected");
    ASSERT_EQ(plan.applicable, 0, "unaligned target not applicable");
    mods[0].text_addr = 0x08800000U;

    /* 7. Target patch outside module text bounds. */
    {
        SsRuntimeProfile oob_prof = prof;
        oob_prof.power_hook.patch_word_offset = 10;
        ASSERT_EQ(ss_prepare_hook_plan(&env, &oob_prof, 1, mods, 2, &plan), SS_PROFILE_ERR_OUT_OF_RANGE, "out-of-bounds patch offset rejected");
        ASSERT_EQ(plan.applicable, 0, "out-of-bounds plan not applicable");
    }

    /* 8. Unexpected instruction bytes at patch location. */
    {
        SsRuntimeProfile bad_insn = prof;
        bad_insn.impose_hook.expected_orig[1] = 0x00000000U;
        ASSERT_EQ(ss_prepare_hook_plan(&env, &bad_insn, 1, mods, 2, &plan), SS_PROFILE_ERR_INSN_MISMATCH, "unexpected instruction rejected");
        ASSERT_EQ(plan.applicable, 0, "unexpected instruction not applicable");
    }

    printf("test_profile: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
