#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "save_preflight.h"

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

typedef struct FakeFs {
    int dir_status;
    int mkdir_calls;
    int mkdir_ret;
    int query_ret;
    SsVolumeInfo vol;
} FakeFs;

static int fake_stat(void *ctx, const char *dir_path)
{
    (void)dir_path;
    return ((FakeFs *)ctx)->dir_status;
}

static int fake_mkdir(void *ctx, const char *dir_path)
{
    FakeFs *f = (FakeFs *)ctx;
    (void)dir_path;
    f->mkdir_calls++;
    if (f->mkdir_ret == 0) {
        f->dir_status = SS_DIR_STATUS_EXISTS;
    }
    return f->mkdir_ret;
}

static int fake_query(void *ctx, const char *root, SsVolumeInfo *out_info)
{
    FakeFs *f = (FakeFs *)ctx;
    (void)root;
    if (f->query_ret != 0) {
        return f->query_ret;
    }
    *out_info = f->vol;
    return 0;
}

int main(void)
{
    FakeFs fs;
    SsPreflightFs ops = { &fs, fake_stat, fake_mkdir, fake_query };
    SsMemoryEnv mem_env;
    SsMemoryLayout mem_layout;
    SsSavePreflightReq req;
    SsSavePreflightResult res;

    memset(&mem_env, 0, sizeof(mem_env));
    mem_env.hw_model = 1;
    mem_env.model_explicitly_approved = 1;
    mem_env.total_ram_bytes = 64U * 1024U * 1024U;
    mem_env.cache_ownership_verified = 1;

    memset(&mem_layout, 0, sizeof(mem_layout));
    mem_layout.capture_main.start = 0x88000000U;
    mem_layout.capture_main.size = 0x02000000U;
    mem_layout.capture_extra.start = 0x0BC00000U;
    mem_layout.capture_extra.size = 0x00400000U;
    mem_layout.staging.start = 0x8A000000U;
    mem_layout.staging.size = 0x01C00000U;
    mem_layout.scratch.start = 0x040E0000U;
    mem_layout.scratch.size = 0x00010000U;
    mem_layout.min_staging_bytes = 0x01C00000U;
    mem_layout.min_scratch_bytes = 0x00010000U;

    memset(&req, 0, sizeof(req));
    req.plugin_origin = "ef0:/seplugins/pspstates.prx";
    req.content_kind = SS_CONTENT_UMD_DISC;
    req.content_id_or_path = "ULUS10041";
    req.slot_char = 'x';
    req.max_payload_bytes = 100000U;
    req.generation = 42U;
    req.mem_env = &mem_env;
    req.mem_layout = &mem_layout;

    /* 1. Missing directory created and exact reserve accepted. */
    memset(&fs, 0, sizeof(fs));
    fs.dir_status = SS_DIR_STATUS_MISSING;
    fs.vol.total_clusters = 100U;
    fs.vol.free_clusters = 5U; /* exact reserve for 100000 bytes at 32 KiB clusters */
    fs.vol.sectors_per_cluster = 64U;
    fs.vol.bytes_per_sector = 512U;
    ASSERT_EQ(ss_save_preflight(&req, &ops, &res), SS_PRE_OK, "missing dir created and exact reserve passes");
    ASSERT_EQ(fs.mkdir_calls, 1, "mkdir called once");
    ASSERT_EQ(res.lease.active, 1, "lease held on success");
    ASSERT_EQ(strcmp(res.slot_path, "ef0:/seplugins/SAVESTATE/ULUS10041_x.bin"), 0, "slot path matches ef0");
    ss_mem_release_lease(&res.lease);

    /* 2. Existing directory does not call mkdir. */
    fs.mkdir_calls = 0;
    fs.dir_status = SS_DIR_STATUS_EXISTS;
    ASSERT_EQ(ss_save_preflight(&req, &ops, &res), SS_PRE_OK, "existing dir succeeds");
    ASSERT_EQ(fs.mkdir_calls, 0, "mkdir skipped when dir exists");
    ss_mem_release_lease(&res.lease);

    /* 3. File collision / mkdir failure -> STORAGE_UNAVAILABLE and lease released. */
    fs.dir_status = SS_DIR_STATUS_NOT_DIR;
    ASSERT_EQ(ss_save_preflight(&req, &ops, &res), SS_PRE_ERR_STORAGE_UNAVAILABLE, "file collision refused");
    ASSERT_EQ(res.lease.active, 0, "lease released on dir collision");

    fs.dir_status = SS_DIR_STATUS_MISSING;
    fs.mkdir_ret = -1;
    ASSERT_EQ(ss_save_preflight(&req, &ops, &res), SS_PRE_ERR_STORAGE_UNAVAILABLE, "mkdir error refused");
    ASSERT_EQ(res.lease.active, 0, "lease released on mkdir error");

    /* 4. query_volume failure -> SPACE_UNKNOWN and lease released. */
    fs.dir_status = SS_DIR_STATUS_EXISTS;
    fs.mkdir_ret = 0;
    fs.query_ret = -1;
    ASSERT_EQ(ss_save_preflight(&req, &ops, &res), SS_PRE_ERR_SPACE_UNKNOWN, "query failure returns SPACE_UNKNOWN");
    ASSERT_EQ(res.lease.active, 0, "lease released on query failure");

    /* 5. Insufficient free space -> NO_SPACE and lease released. */
    fs.query_ret = 0;
    fs.vol.free_clusters = 4U;
    ASSERT_EQ(ss_save_preflight(&req, &ops, &res), SS_PRE_ERR_NO_SPACE, "insufficient space refused");
    ASSERT_EQ(res.lease.active, 0, "lease released on NO_SPACE");

    printf("test_preflight: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
