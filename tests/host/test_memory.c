#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "runtime_memory.h"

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

static SsMemoryLayout make_valid_layout(void)
{
    SsMemoryLayout l;
    memset(&l, 0, sizeof(l));
    l.capture_main.start = 0x88000000U;
    l.capture_main.size = 0x02000000U; /* 32 MiB */
    l.capture_extra.start = 0x0BC00000U;
    l.capture_extra.size = 0x00400000U; /* 4 MiB */
    l.staging.start = 0x8A000000U;
    l.staging.size = 0x01C00000U; /* 28 MiB */
    l.scratch.start = 0x040E0000U;
    l.scratch.size = 0x00010000U; /* 64 KiB */
    l.min_staging_bytes = 0x01C00000U;
    l.min_scratch_bytes = 0x00010000U;
    return l;
}

static SsMemoryEnv make_valid_env(int model)
{
    SsMemoryEnv e;
    memset(&e, 0, sizeof(e));
    e.hw_model = model;
    e.model_explicitly_approved = 1;
    e.total_ram_bytes = 64U * 1024U * 1024U;
    e.cache_ownership_verified = 1;
    e.requires_flash_replacement = 0;
    e.occupied_count = 0;
    return e;
}

int main(void)
{
    SsMemoryLayout layout = make_valid_layout();
    SsMemoryEnv env;
    SsMemoryLease lease;

    /* 1. PSP-1000 is always refused even if marked approved. */
    env = make_valid_env(0);
    ss_mem_lease_init(&lease);
    ASSERT_EQ(ss_mem_acquire_lease(&lease, &env, &layout, 1), SS_MEM_ERR_RAM_UNAVAILABLE, "PSP-1000 refused");
    ASSERT_EQ(lease.active, 0, "lease inactive on PSP-1000 refusal");

    /* 2. Unknown / E1000 model without explicit approval is refused. */
    env = make_valid_env(5);
    env.model_explicitly_approved = 0;
    ASSERT_EQ(ss_mem_acquire_lease(&lease, &env, &layout, 1), SS_MEM_ERR_MODEL_UNSUPPORTED, "unknown E1000 refused");
    ASSERT_EQ(ss_mem_model_is_candidate(5), 0, "unknown model not candidate");
    ASSERT_EQ(ss_mem_model_is_candidate(10), 0, "model 10 not candidate");

    /* 3. Candidate models 2000/3000/Go succeed when explicitly approved and free. */
    env = make_valid_env(1);
    ASSERT_EQ(ss_mem_acquire_lease(&lease, &env, &layout, 10), SS_MEM_OK, "PSP-2000 approved succeeds");
    ASSERT_EQ(lease.active, 1, "lease active");
    ASSERT_EQ(lease.generation, 10, "lease generation stored");
    ASSERT_EQ(ss_mem_acquire_lease(&lease, &env, &layout, 11), SS_MEM_ERR_ALREADY_LEASED, "double lease refused");
    ss_mem_release_lease(&lease);
    ASSERT_EQ(lease.active, 0, "lease released");
    ss_mem_release_lease(&lease); /* idempotent */

    env = make_valid_env(2);
    ASSERT_EQ(ss_mem_acquire_lease(&lease, &env, &layout, 12), SS_MEM_OK, "PSP-3000 approved succeeds");
    ss_mem_release_lease(&lease);

    env = make_valid_env(4);
    ASSERT_EQ(ss_mem_acquire_lease(&lease, &env, &layout, 13), SS_MEM_OK, "PSP Go approved succeeds");
    ss_mem_release_lease(&lease);

    /* 4. Unapproved candidate (e.g. missing HW-PERFIL proof) is refused. */
    env = make_valid_env(2);
    env.model_explicitly_approved = 0;
    ASSERT_EQ(ss_mem_acquire_lease(&lease, &env, &layout, 14), SS_MEM_ERR_MODEL_UNSUPPORTED, "unapproved PSP-3000 refused");

    /* 5. Cache conflict and flash replacement requirement refused (SS-22). */
    env = make_valid_env(1);
    env.cache_ownership_verified = 0;
    ASSERT_EQ(ss_mem_acquire_lease(&lease, &env, &layout, 15), SS_MEM_ERR_CACHE_CONFLICT, "unverified cache refused");

    env = make_valid_env(1);
    env.requires_flash_replacement = 1;
    ASSERT_EQ(ss_mem_acquire_lease(&lease, &env, &layout, 16), SS_MEM_ERR_CACHE_CONFLICT, "flash replacement refused");

    /* 6. Occupied region (including via kseg0/kseg1 alias) refused. */
    env = make_valid_env(1);
    env.occupied_count = 1;
    env.occupied[0].start = 0xAA001000U; /* uncached alias of 0x8A001000 inside staging */
    env.occupied[0].size = 0x00010000U;
    ASSERT_EQ(ss_mem_acquire_lease(&lease, &env, &layout, 17), SS_MEM_ERR_REGION_OCCUPIED, "aliased occupied staging refused");

    /* 7. Alias overlap between staging and capture source refused. */
    env = make_valid_env(1);
    {
        SsMemoryLayout bad = layout;
        bad.staging.start = 0x0A000000U; /* physical alias overlapping capture_main if moved */
        bad.capture_main.start = 0x8A000000U;
        ASSERT_EQ(ss_mem_acquire_lease(&lease, &env, &bad, 18), SS_MEM_ERR_ALIAS_OVERLAP, "aliased staging/source overlap refused");
    }

    /* 8. Lease too small refused. */
    env = make_valid_env(1);
    {
        SsMemoryLayout small = layout;
        small.staging.size = small.min_staging_bytes - 1U;
        ASSERT_EQ(ss_mem_acquire_lease(&lease, &env, &small, 19), SS_MEM_ERR_LEASE_TOO_SMALL, "undersized staging refused");
    }

    /* 9. Insufficient total RAM refused. */
    env = make_valid_env(1);
    env.total_ram_bytes = 32U * 1024U * 1024U;
    ASSERT_EQ(ss_mem_acquire_lease(&lease, &env, &layout, 20), SS_MEM_ERR_RAM_UNAVAILABLE, "32 MiB RAM refused");

    printf("test_memory: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
