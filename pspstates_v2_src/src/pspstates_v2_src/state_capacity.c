#include "state_capacity.h"

#include <stddef.h>

static int mul_u64_checked(uint64_t a, uint64_t b, uint64_t *out)
{
    if (a != 0U) {
        /* Avoid __udivdi3 in kernel -nostdlib when operands fit in 32 bits. */
        if (a <= 0xFFFFFFFFULL && b <= 0xFFFFFFFFULL) {
            *out = a * b;
            return 1;
        }
        if (b > UINT64_MAX / a) {
            return 0;
        }
    }
    *out = a * b;
    return 1;
}

static int add_u64_checked(uint64_t a, uint64_t b, uint64_t *out)
{
    if (a > UINT64_MAX - b) {
        return 0;
    }
    *out = a + b;
    return 1;
}

/* Kernel-safe 64-bit modulo without pulling in __umoddi3. */
static uint64_t mod_u64_kernel(uint64_t num, uint64_t den)
{
    uint64_t bit = den;
    if ((den & (den - 1U)) == 0U) {
        return num & (den - 1U);
    }
    while (bit <= (num >> 1)) {
        bit <<= 1;
    }
    while (bit >= den) {
        if (num >= bit) {
            num -= bit;
        }
        bit >>= 1;
    }
    return num;
}

SsCapacityStatus ss_cap_compute_volume(
    const SsVolumeInfo *info,
    uint64_t *out_cluster_bytes,
    uint64_t *out_free_bytes
)
{
    uint64_t cluster_bytes = 0;
    uint64_t free_bytes = 0;

    if (out_cluster_bytes != NULL) {
        *out_cluster_bytes = 0;
    }
    if (out_free_bytes != NULL) {
        *out_free_bytes = 0;
    }
    if (info == NULL || out_cluster_bytes == NULL || out_free_bytes == NULL) {
        return SS_CAP_ERR_INVALID_ARG;
    }

    /* Zero geometry or free > total indicates an unreliable/unmounted volume report. */
    if (info->total_clusters == 0U ||
        info->sectors_per_cluster == 0U ||
        info->bytes_per_sector == 0U ||
        info->free_clusters > info->total_clusters) {
        return SS_CAP_ERR_SPACE_UNKNOWN;
    }

    if (!mul_u64_checked((uint64_t)info->sectors_per_cluster,
                         (uint64_t)info->bytes_per_sector,
                         &cluster_bytes)) {
        return SS_CAP_ERR_OVERFLOW;
    }

    if (!mul_u64_checked((uint64_t)info->free_clusters, cluster_bytes, &free_bytes)) {
        return SS_CAP_ERR_OVERFLOW;
    }

    *out_cluster_bytes = cluster_bytes;
    *out_free_bytes = free_bytes;
    return SS_CAP_OK;
}

SsCapacityStatus ss_cap_compute_reserve(
    uint64_t max_payload_bytes,
    uint64_t cluster_bytes,
    uint64_t *out_reserve_bytes
)
{
    uint64_t rem;
    uint64_t rounded;
    uint64_t reserve;

    if (out_reserve_bytes != NULL) {
        *out_reserve_bytes = 0;
    }
    if (out_reserve_bytes == NULL || cluster_bytes == 0U) {
        return SS_CAP_ERR_SPACE_UNKNOWN;
    }

    rem = mod_u64_kernel(max_payload_bytes, cluster_bytes);
    if (rem == 0U) {
        rounded = max_payload_bytes;
    } else {
        if (!add_u64_checked(max_payload_bytes, cluster_bytes - rem, &rounded)) {
            return SS_CAP_ERR_OVERFLOW;
        }
    }

    /* Add one extra cluster for directory/FAT metadata while preserving old slot file. */
    if (!add_u64_checked(rounded, cluster_bytes, &reserve)) {
        return SS_CAP_ERR_OVERFLOW;
    }

    *out_reserve_bytes = reserve;
    return SS_CAP_OK;
}

SsCapacityStatus ss_cap_check_space(
    const SsVolumeInfo *info,
    uint64_t max_payload_bytes,
    uint64_t *out_free_bytes,
    uint64_t *out_reserve_bytes
)
{
    uint64_t cluster_bytes = 0;
    uint64_t free_bytes = 0;
    uint64_t reserve_bytes = 0;
    SsCapacityStatus st;

    st = ss_cap_compute_volume(info, &cluster_bytes, &free_bytes);
    if (st != SS_CAP_OK) {
        if (out_free_bytes != NULL) *out_free_bytes = 0;
        if (out_reserve_bytes != NULL) *out_reserve_bytes = 0;
        return st;
    }

    st = ss_cap_compute_reserve(max_payload_bytes, cluster_bytes, &reserve_bytes);
    if (st != SS_CAP_OK) {
        if (out_free_bytes != NULL) *out_free_bytes = free_bytes;
        if (out_reserve_bytes != NULL) *out_reserve_bytes = 0;
        return st;
    }

    if (out_free_bytes != NULL) {
        *out_free_bytes = free_bytes;
    }
    if (out_reserve_bytes != NULL) {
        *out_reserve_bytes = reserve_bytes;
    }

    /* Inclusive boundary: free == reserve is eligible. */
    if (free_bytes < reserve_bytes) {
        return SS_CAP_ERR_NO_SPACE;
    }
    return SS_CAP_OK;
}
