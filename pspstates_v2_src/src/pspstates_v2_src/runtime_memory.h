#ifndef SHADOWSTATES_RUNTIME_MEMORY_H
#define SHADOWSTATES_RUNTIME_MEMORY_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Maximum number of occupied ranges checked during reservation. */
#define SS_MAX_OCCUPIED_RANGES 16

/* Canonical alias mask stripping MIPS kseg0/kseg1/cached top bits (PSP 0x0FFFFFFF / 0x1FFFFFFF). */
#define SS_PSP_PHYS_MASK 0x1FFFFFFFU

/* Status codes for memory capability checks and lease acquisition. */
typedef enum SsMemoryStatus {
    SS_MEM_OK = 0,
    SS_MEM_ERR_INVALID_ARG = 1,
    SS_MEM_ERR_MODEL_UNSUPPORTED = 2,
    SS_MEM_ERR_RAM_UNAVAILABLE = 3,
    SS_MEM_ERR_REGION_OCCUPIED = 4,
    SS_MEM_ERR_ALIAS_OVERLAP = 5,
    SS_MEM_ERR_LEASE_TOO_SMALL = 6,
    SS_MEM_ERR_CACHE_CONFLICT = 7,
    SS_MEM_ERR_ALREADY_LEASED = 8
} SsMemoryStatus;

/* Half-open memory interval [start, start + size). */
typedef struct SsMemRange {
    uint32_t start;
    uint32_t size;
} SsMemRange;

/* Hardware/cache capability snapshot observed before reserving regions. */
typedef struct SsMemoryEnv {
    int hw_model;                   /* 0=1000, 1=2000, 2=3000, 4=Go, others unknown/E1000 */
    int model_explicitly_approved;  /* 1 only when profile has verified hardware evidence */
    uint32_t total_ram_bytes;       /* Must cover extended RAM requirement */
    int cache_ownership_verified;   /* 1 when UMD/ISO cache does not conflict with staging/scratch */
    int requires_flash_replacement; /* Must be 0; flashing is forbidden (SS-22) */
    size_t occupied_count;
    SsMemRange occupied[SS_MAX_OCCUPIED_RANGES];
} SsMemoryEnv;

/* Required layout for staging, scratch, and blob execution stack. */
typedef struct SsMemoryLayout {
    SsMemRange capture_main;    /* e.g. 32 MiB source region */
    SsMemRange capture_extra;   /* e.g. 4 MiB extra source region */
    SsMemRange staging;         /* compressed snapshot staging buffer */
    SsMemRange scratch;         /* executable blob + scratch + FastLZ stack */
    uint32_t min_staging_bytes;
    uint32_t min_scratch_bytes;
} SsMemoryLayout;

/* Exclusive lease held for the lifetime of an active save/load operation. */
typedef struct SsMemoryLease {
    int active;
    int hw_model;
    SsMemRange staging;
    SsMemRange scratch;
    uint32_t generation;
} SsMemoryLease;

/* Normalize a PSP virtual address (kuseg/kseg0/kseg1/uncached) to physical offset. */
uint32_t ss_mem_phys_addr(uint32_t addr);

/* Return 1 if two ranges overlap in physical/aliased space, 0 otherwise. */
int ss_mem_ranges_overlap(SsMemRange a, SsMemRange b);

/* Return 1 if hw_model is eligible as a candidate (never auto-approves unknown/E1000). */
int ss_mem_model_is_candidate(int hw_model);

/* Initialize an empty memory lease. */
void ss_mem_lease_init(SsMemoryLease *lease);

/* Acquire an exclusive lease if model, RAM, cache, and all regions are safe and disjoint. */
SsMemoryStatus ss_mem_acquire_lease(
    SsMemoryLease *lease,
    const SsMemoryEnv *env,
    const SsMemoryLayout *layout,
    uint32_t generation
);

/* Release an active memory lease (idempotent). */
void ss_mem_release_lease(SsMemoryLease *lease);

#ifdef __cplusplus
}
#endif

#endif /* SHADOWSTATES_RUNTIME_MEMORY_H */
