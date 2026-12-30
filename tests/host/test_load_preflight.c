#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "load_preflight.h"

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

typedef struct FakeLoadFs {
    int exists;
    uint8_t data[SS_ENV_HEADER_SIZE + 64];
    size_t len;
    int read_short;
    int stream_ok;
} FakeLoadFs;

static int fl_exists(void *ctx, const char *p) { (void)p; return ((FakeLoadFs *)ctx)->exists; }
static int fl_size(void *ctx, const char *p, size_t *out) { (void)p; *out = ((FakeLoadFs *)ctx)->len; return 0; }
static int fl_read(void *ctx, const char *p, uint8_t *buf, size_t expected)
{
    FakeLoadFs *f = (FakeLoadFs *)ctx;
    (void)p;
    if (f->read_short) return (int)(expected - 1);
    memcpy(buf, f->data, expected);
    return (int)expected;
}
static int g_stream_ok = 1;
static int fl_validate(const uint8_t *comp, size_t comp_len, uint32_t expected_raw)
{
    (void)comp; (void)comp_len; (void)expected_raw;
    return g_stream_ok;
}

int main(void)
{
    FakeLoadFs fs;
    SsLoadPreflightOps ops = { &fs, fl_exists, fl_size, fl_read, fl_validate };
    SsEnvIdentity env;
    SsSnapshotHeader hdr;
    uint8_t payload[16];
    uint8_t staging[SS_ENV_HEADER_SIZE + 64];
    SsLoadDescriptor desc;

    memset(&env, 0, sizeof(env));
    env.devkit_version = 0x06060110U;
    env.cfw_id = 1U;
    env.hw_model = 1U;
    strcpy(env.profile_id, "p1");
    strcpy(env.build_id, "b1");
    strcpy(env.install_token, "t1");
    strcpy(env.driver_id, "d1");
    strcpy(env.media_desc, "ms0:/ISO/g.iso");

    memset(&fs, 0, sizeof(fs));
    memset(&hdr, 0, sizeof(hdr));
    memset(payload, 0x33, sizeof(payload));
    hdr.scope_global = 0U;
    hdr.slot_char = 'u';
    strcpy(hdr.content_id, "ULUS10041");
    hdr.env = env;
    hdr.seg0.comp_size = 10U; hdr.seg0.raw_size = 1024U;
    hdr.seg1.comp_size = 6U;  hdr.seg1.raw_size = 256U;
    ASSERT_EQ(ss_env_seal(&hdr, payload, sizeof(payload), fs.data), SS_FMT_OK, "seal fixture");
    memcpy(fs.data + SS_ENV_HEADER_SIZE, payload, sizeof(payload));
    fs.len = SS_ENV_HEADER_SIZE + sizeof(payload);

    /* 1. Missing slot with RESIDUAL valid snapshot in staging returns SLOT_NOT_FOUND (SS-11). */
    memcpy(staging, fs.data, fs.len);
    fs.exists = 0;
    ASSERT_EQ(ss_load_preflight(&ops, "slot.bin", staging, sizeof(staging), 1024U, 256U, &env, 0, 'u', "ULUS10041", 5U, &desc),
              SS_LOAD_ERR_SLOT_NOT_FOUND, "missing slot ignores residual staging");
    ASSERT_EQ(desc.ready_to_restore, 0, "restore never armed when slot missing");

    /* 2. Valid slot passes and binds generation. */
    fs.exists = 1; g_stream_ok = 1;
    ASSERT_EQ(ss_load_preflight(&ops, "slot.bin", staging, sizeof(staging), 1024U, 256U, &env, 0, 'u', "ULUS10041", 9U, &desc),
              SS_LOAD_OK, "valid slot passes load preflight");
    ASSERT_EQ(desc.ready_to_restore, 1, "restore armed on valid slot");
    ASSERT_EQ(desc.generation, 9U, "generation bound");

    /* 3. Short read fails without arming restore. */
    fs.read_short = 1;
    ASSERT_EQ(ss_load_preflight(&ops, "slot.bin", staging, sizeof(staging), 1024U, 256U, &env, 0, 'u', "ULUS10041", 10U, &desc),
              SS_LOAD_ERR_IO, "short read fails");
    ASSERT_EQ(desc.ready_to_restore, 0, "restore not armed on short read");

    /* 4. Invalid compressed stream fails before restore. */
    fs.read_short = 0; g_stream_ok = 0;
    ASSERT_EQ(ss_load_preflight(&ops, "slot.bin", staging, sizeof(staging), 1024U, 256U, &env, 0, 'u', "ULUS10041", 11U, &desc),
              SS_LOAD_ERR_STATE_INVALID, "invalid codec stream rejected");
    ASSERT_EQ(desc.ready_to_restore, 0, "restore not armed on bad stream");

    /* 5. Incompatible environment fails. */
    g_stream_ok = 1;
    {
        SsEnvIdentity other = env;
        other.hw_model = 4U;
        ASSERT_EQ(ss_load_preflight(&ops, "slot.bin", staging, sizeof(staging), 1024U, 256U, &other, 0, 'u', "ULUS10041", 12U, &desc),
                  SS_LOAD_ERR_STATE_INCOMPATIBLE, "incompatible env rejected");
        ASSERT_EQ(desc.ready_to_restore, 0, "restore not armed on incompatible env");
    }

    printf("test_load_preflight: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
