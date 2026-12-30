#ifndef SHADOWSTATES_STATE_CAPACITY_H
#define SHADOWSTATES_STATE_CAPACITY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Status codes for storage free-space and minimum-reserve checks. */
typedef enum SsCapacityStatus {
    SS_CAP_OK = 0,
    SS_CAP_ERR_INVALID_ARG = 1,
    SS_CAP_ERR_SPACE_UNKNOWN = 2,
    SS_CAP_ERR_NO_SPACE = 3,
    SS_CAP_ERR_OVERFLOW = 4
} SsCapacityStatus;

/* Raw cluster geometry returned by volume devctl (PSP 0x02425818 contract). */
typedef struct SsVolumeInfo {
    uint32_t total_clusters;
    uint32_t free_clusters;
    uint32_t sectors_per_cluster;
    uint32_t bytes_per_sector;
} SsVolumeInfo;

/* Compute cluster size in bytes and free bytes using overflow-checked 64-bit arithmetic. */
SsCapacityStatus ss_cap_compute_volume(
    const SsVolumeInfo *info,
    uint64_t *out_cluster_bytes,
    uint64_t *out_free_bytes
);

/* Compute conservative reserve: round_up(max_payload_bytes, cluster_bytes) + cluster_bytes. */
SsCapacityStatus ss_cap_compute_reserve(
    uint64_t max_payload_bytes,
    uint64_t cluster_bytes,
    uint64_t *out_reserve_bytes
);

/* Check if volume has enough space for max_payload_bytes (inclusive: free == reserve succeeds). */
SsCapacityStatus ss_cap_check_space(
    const SsVolumeInfo *info,
    uint64_t max_payload_bytes,
    uint64_t *out_free_bytes,
    uint64_t *out_reserve_bytes
);

#ifdef __cplusplus
}
#endif

#endif /* SHADOWSTATES_STATE_CAPACITY_H */
