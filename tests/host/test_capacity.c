#include <stdio.h>
#include <stdint.h>

#include "state_capacity.h"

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

#define ASSERT_U64(actual, expected, msg) do { \
    if ((uint64_t)(actual) != (uint64_t)(expected)) { \
        fprintf(stderr, "FAIL: %s (line %d): expected %llu, got %llu\n", (msg), __LINE__, (unsigned long long)(expected), (unsigned long long)(actual)); \
        g_fail++; \
    } else { \
        g_pass++; \
    } \
} while (0)

int main(void)
{
    uint64_t cluster = 0;
    uint64_t free_b = 0;
    uint64_t reserve = 0;
    SsVolumeInfo vol;

    /* 32 KiB clusters (64 sectors * 512 bytes). */
    vol.total_clusters = 10000U;
    vol.sectors_per_cluster = 64U;
    vol.bytes_per_sector = 512U;

    /* Payload = 100000 bytes -> rounded up to 131072 (4 clusters) + 32768 (1 cluster) = 163840 (5 clusters). */
    ASSERT_EQ(ss_cap_compute_reserve(100000U, 32768U, &reserve), SS_CAP_OK, "reserve computed");
    ASSERT_U64(reserve, 163840U, "reserve rounded + 1 cluster");

    /* Exact boundary: free = 5 clusters (reserve) -> OK. */
    vol.free_clusters = 5U;
    ASSERT_EQ(ss_cap_check_space(&vol, 100000U, &free_b, &reserve), SS_CAP_OK, "free == reserve allowed");
    ASSERT_U64(free_b, 163840U, "free bytes exact");

    /* Below boundary: free = 4 clusters (< reserve) -> NO_SPACE. */
    vol.free_clusters = 4U;
    ASSERT_EQ(ss_cap_check_space(&vol, 100000U, &free_b, &reserve), SS_CAP_ERR_NO_SPACE, "free < reserve rejected");

    /* Above boundary: free = 6 clusters (> reserve) -> OK. */
    vol.free_clusters = 6U;
    ASSERT_EQ(ss_cap_check_space(&vol, 100000U, &free_b, &reserve), SS_CAP_OK, "free > reserve allowed");

    /* Reserve - 1 byte check via exact payload multiple. */
    vol.free_clusters = 5U;
    /* payload = 5 * 32768 -> reserve = 6 * 32768 -> NO_SPACE */
    ASSERT_EQ(ss_cap_check_space(&vol, 5U * 32768U, &free_b, &reserve), SS_CAP_ERR_NO_SPACE, "exact payload multiple needs +1 cluster");

    /* Invalid geometry / unmounted -> SPACE_UNKNOWN. */
    vol.free_clusters = vol.total_clusters + 1U;
    ASSERT_EQ(ss_cap_compute_volume(&vol, &cluster, &free_b), SS_CAP_ERR_SPACE_UNKNOWN, "free > total rejected");

    vol.free_clusters = 1U;
    vol.sectors_per_cluster = 0U;
    ASSERT_EQ(ss_cap_compute_volume(&vol, &cluster, &free_b), SS_CAP_ERR_SPACE_UNKNOWN, "zero sectors/cluster rejected");

    vol.sectors_per_cluster = 64U;
    vol.total_clusters = 0U;
    ASSERT_EQ(ss_cap_compute_volume(&vol, &cluster, &free_b), SS_CAP_ERR_SPACE_UNKNOWN, "zero total clusters rejected");

    /* Arithmetic overflow protection. */
    vol.total_clusters = 100U;
    vol.free_clusters = 100U;
    vol.sectors_per_cluster = 0xFFFFFFFFU;
    vol.bytes_per_sector = 0xFFFFFFFFU;
    ASSERT_EQ(ss_cap_compute_volume(&vol, &cluster, &free_b), SS_CAP_ERR_OVERFLOW, "cluster byte overflow caught");
    ASSERT_EQ(ss_cap_compute_reserve(UINT64_MAX - 10U, 32768U, &reserve), SS_CAP_ERR_OVERFLOW, "reserve overflow caught");

    printf("test_capacity: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
