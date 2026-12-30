#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "state_format.h"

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

static SsEnvIdentity make_env(void)
{
    SsEnvIdentity e;
    memset(&e, 0, sizeof(e));
    e.devkit_version = 0x06060110U;
    e.cfw_id = 1U;
    e.hw_model = 1U;
    e.layout_id = 10U;
    strcpy(e.install_token, "tok-local-01");
    strcpy(e.profile_id, "661-ark4-2000");
    strcpy(e.build_id, "commit-1095597");
    memset(e.plugins_digest, 0x42, sizeof(e.plugins_digest));
    strcpy(e.driver_id, "inferno");
    strcpy(e.media_desc, "ms0:/ISO/test.iso");
    return e;
}

static size_t build_valid_packet(uint8_t *buf, int is_global, const SsEnvIdentity *env, const char *content_id)
{
    SsSnapshotHeader hdr;
    uint8_t payload[16];
    memset(&hdr, 0, sizeof(hdr));
    memset(payload, 0xAB, sizeof(payload));

    hdr.scope_global = is_global ? 1U : 0U;
    hdr.slot_char = 'x';
    hdr.persistent_gen = 7U;
    strncpy(hdr.content_id, content_id, sizeof(hdr.content_id) - 1);
    hdr.env = *env;
    hdr.seg0.comp_size = 10U;
    hdr.seg0.raw_size = 1024U;
    hdr.seg1.comp_size = 6U;
    hdr.seg1.raw_size = 256U;

    ASSERT_EQ(ss_env_seal(&hdr, payload, sizeof(payload), buf), SS_FMT_OK, "seal envelope");
    memcpy(buf + SS_ENV_HEADER_SIZE, payload, sizeof(payload));
    return SS_ENV_HEADER_SIZE + sizeof(payload);
}

int main(void)
{
    uint8_t pkt[SS_ENV_HEADER_SIZE + 32];
    SsEnvIdentity env = make_env();
    SsSnapshotHeader parsed;
    size_t len = build_valid_packet(pkt, 0, &env, "ULUS10041");

    /* 1. Valid local envelope parses and passes compatibility. */
    ASSERT_EQ(ss_env_parse_and_validate(pkt, len, sizeof(pkt), 1024U, 256U, &parsed), SS_FMT_OK, "valid packet parses");
    ASSERT_EQ(ss_env_check_compatible(&parsed, &env, 0, 'x', "ULUS10041"), SS_FMT_OK, "compatible local env");

    /* 2. Too large rejected. */
    ASSERT_EQ(ss_env_parse_and_validate(pkt, len, len - 1U, 1024U, 256U, &parsed), SS_FMT_ERR_STATE_TOO_LARGE, "oversized packet rejected");

    /* 3. Truncated and extra trailing byte rejected. */
    ASSERT_EQ(ss_env_parse_and_validate(pkt, len - 1U, sizeof(pkt), 1024U, 256U, &parsed), SS_FMT_ERR_STATE_INVALID, "truncated packet rejected");
    pkt[len] = 0xFF;
    ASSERT_EQ(ss_env_parse_and_validate(pkt, len + 1U, sizeof(pkt), 1024U, 256U, &parsed), SS_FMT_ERR_STATE_INVALID, "extra byte rejected");

    /* 4. Legacy v2 magic rejected. */
    {
        uint8_t legacy[SS_ENV_HEADER_SIZE + 16];
        memcpy(legacy, pkt, len);
        legacy[0] = 0xDA; legacy[1] = 0xDA; legacy[2] = 0xDA; legacy[3] = 0xDA;
        legacy[4] = 0x33; legacy[5] = 0x33; legacy[6] = 0x33; legacy[7] = 0x33;
        ASSERT_EQ(ss_env_parse_and_validate(legacy, len, sizeof(legacy), 1024U, 256U, &parsed), SS_FMT_ERR_STATE_INVALID, "legacy v2 magic rejected");
    }

    /* 5. Corrupted payload byte breaks SHA-256. */
    {
        uint8_t bad[SS_ENV_HEADER_SIZE + 16];
        memcpy(bad, pkt, len);
        bad[SS_ENV_HEADER_SIZE + 3] ^= 0x01;
        ASSERT_EQ(ss_env_parse_and_validate(bad, len, sizeof(bad), 1024U, 256U, &parsed), SS_FMT_ERR_STATE_INVALID, "corrupted byte breaks hash");
    }

    /* 6. Raw size mismatch rejected. */
    ASSERT_EQ(ss_env_parse_and_validate(pkt, len, sizeof(pkt), 2048U, 256U, &parsed), SS_FMT_ERR_STATE_INVALID, "seg0 raw mismatch rejected");
    ASSERT_EQ(ss_env_parse_and_validate(pkt, len, sizeof(pkt), 1024U, 512U, &parsed), SS_FMT_ERR_STATE_INVALID, "seg1 raw mismatch rejected");

    /* 7. Single-field incompatibility checks (local & global). */
    {
        SsEnvIdentity diff = env;
        diff.devkit_version = 0x06060010U;
        ASSERT_EQ(ss_env_check_compatible(&parsed, &diff, 0, 'x', "ULUS10041"), SS_FMT_ERR_STATE_INCOMPATIBLE, "firmware diff rejected");

        diff = env; diff.cfw_id = 2U;
        ASSERT_EQ(ss_env_check_compatible(&parsed, &diff, 0, 'x', "ULUS10041"), SS_FMT_ERR_STATE_INCOMPATIBLE, "cfw diff rejected");

        diff = env; strcpy(diff.install_token, "other-token");
        ASSERT_EQ(ss_env_check_compatible(&parsed, &diff, 0, 'x', "ULUS10041"), SS_FMT_ERR_STATE_INCOMPATIBLE, "install token diff rejected");

        diff = env; diff.plugins_digest[0] ^= 1;
        ASSERT_EQ(ss_env_check_compatible(&parsed, &diff, 0, 'x', "ULUS10041"), SS_FMT_ERR_STATE_INCOMPATIBLE, "plugins digest diff rejected");

        ASSERT_EQ(ss_env_check_compatible(&parsed, &env, 0, 'x', "ULES99999"), SS_FMT_ERR_STATE_INCOMPATIBLE, "content id diff rejected on local");
    }

    /* 8. Global slot allows different game content_id, rejects different media_desc. */
    len = build_valid_packet(pkt, 1, &env, "globalstate");
    ASSERT_EQ(ss_env_parse_and_validate(pkt, len, sizeof(pkt), 1024U, 256U, &parsed), SS_FMT_OK, "global packet parses");
    ASSERT_EQ(ss_env_check_compatible(&parsed, &env, 1, 'x', "ANY_OTHER_TITLE"), SS_FMT_OK, "global allows different title");
    {
        SsEnvIdentity diff = env;
        strcpy(diff.media_desc, "ef0:/ISO/other.iso");
        ASSERT_EQ(ss_env_check_compatible(&parsed, &diff, 1, 'x', "ANY_OTHER_TITLE"), SS_FMT_ERR_STATE_INCOMPATIBLE, "global rejects different media");
    }

    printf("test_format: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
