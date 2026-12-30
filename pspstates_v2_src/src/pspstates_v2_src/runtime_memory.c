#include "runtime_memory.h"

#include <string.h>

#define SS_MIN_EXTENDED_RAM_BYTES (64U * 1024U * 1024U)

uint32_t ss_mem_phys_addr(uint32_t addr)
{
    return addr & SS_PSP_PHYS_MASK;
}

static int range_valid(SsMemRange r)
{
    if (r.size == 0U) {
        return 0;
    }
    return r.start <= UINT32_MAX - r.size;
}

static int phys_range_valid(SsMemRange r, uint32_t *out_start, uint32_t *out_end)
{
    uint32_t ps;
    if (!range_valid(r)) {
        return 0;
    }
    ps = ss_mem_phys_addr(r.start);
    if (ps > UINT32_MAX - r.size) {
        return 0;
    }
    *out_start = ps;
    *out_end = ps + r.size;
    return 1;
}

int ss_mem_ranges_overlap(SsMemRange a, SsMemRange b)
{
    uint32_t a0, a1, b0, b1;
    if (!phys_range_valid(a, &a0, &a1) || !phys_range_valid(b, &b0, &b1)) {
        /* Fail closed: treat invalid/overflowing ranges as overlapping. */
        return 1;
    }
    return (a0 < b1) && (b0 < a1);
}

int ss_mem_model_is_candidate(int hw_model)
{
    /* PSP-2000 (1), PSP-3000 (2 / 09g TA-095 returns 8), PSP Go (4).
     * PSP-1000 (0) and unknown/E1000 remain refused until hardware evidence exists. */
    return (hw_model == 1) || (hw_model == 2) || (hw_model == 4) || (hw_model == 8);
}

void ss_mem_lease_init(SsMemoryLease *lease)
{
    if (lease != NULL) {
        memset(lease, 0, sizeof(*lease));
    }
}

void ss_mem_release_lease(SsMemoryLease *lease)
{
    if (lease != NULL) {
        memset(lease, 0, sizeof(*lease));
    }
}

SsMemoryStatus ss_mem_acquire_lease(
    SsMemoryLease *lease,
    const SsMemoryEnv *env,
    const SsMemoryLayout *layout,
    uint32_t generation
)
{
    size_t i;

    if (lease == NULL || env == NULL || layout == NULL) {
        return SS_MEM_ERR_INVALID_ARG;
    }
    if (lease->active) {
        return SS_MEM_ERR_ALREADY_LEASED;
    }
    if (env->occupied_count > SS_MAX_OCCUPIED_RANGES) {
        return SS_MEM_ERR_INVALID_ARG;
    }

    /* PSP-1000 is always refused due to missing extended RAM staging. */
    if (env->hw_model == 0) {
        return SS_MEM_ERR_RAM_UNAVAILABLE;
    }
    /* Unknown models (including unverified E1000/revisions) are never auto-enabled. */
    if (!ss_mem_model_is_candidate(env->hw_model) && !env->model_explicitly_approved) {
        return SS_MEM_ERR_MODEL_UNSUPPORTED;
    }
    if (!env->model_explicitly_approved) {
        return SS_MEM_ERR_MODEL_UNSUPPORTED;
    }

    /* Reject configurations requiring flash0:/kd/umdcache.prx replacement or unproven cache. */
    if (env->requires_flash_replacement || !env->cache_ownership_verified) {
        return SS_MEM_ERR_CACHE_CONFLICT;
    }

    if (env->total_ram_bytes < SS_MIN_EXTENDED_RAM_BYTES) {
        return SS_MEM_ERR_RAM_UNAVAILABLE;
    }

    if (!range_valid(layout->staging) || !range_valid(layout->scratch) ||
        !range_valid(layout->capture_main) || !range_valid(layout->capture_extra)) {
        return SS_MEM_ERR_INVALID_ARG;
    }

    if (layout->staging.size < layout->min_staging_bytes ||
        layout->scratch.size < layout->min_scratch_bytes) {
        return SS_MEM_ERR_LEASE_TOO_SMALL;
    }

    /* Ensure staging and scratch are physically disjoint from each other and capture sources. */
    if (ss_mem_ranges_overlap(layout->staging, layout->scratch) ||
        ss_mem_ranges_overlap(layout->staging, layout->capture_main) ||
        ss_mem_ranges_overlap(layout->staging, layout->capture_extra) ||
        ss_mem_ranges_overlap(layout->scratch, layout->capture_main) ||
        ss_mem_ranges_overlap(layout->scratch, layout->capture_extra)) {
        return SS_MEM_ERR_ALIAS_OVERLAP;
    }

    /* Check exclusivity against all known occupied regions (game, plugins, cache). */
    for (i = 0; i < env->occupied_count; i++) {
        SsMemRange occ = env->occupied[i];
        if (ss_mem_ranges_overlap(layout->staging, occ) ||
            ss_mem_ranges_overlap(layout->scratch, occ)) {
            return SS_MEM_ERR_REGION_OCCUPIED;
        }
    }

    lease->active = 1;
    lease->hw_model = env->hw_model;
    lease->staging = layout->staging;
    lease->scratch = layout->scratch;
    lease->generation = generation;
    return SS_MEM_OK;
}
