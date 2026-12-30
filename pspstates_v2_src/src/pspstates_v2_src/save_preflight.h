#ifndef SHADOWSTATES_SAVE_PREFLIGHT_H
#define SHADOWSTATES_SAVE_PREFLIGHT_H

#include <stddef.h>
#include <stdint.h>

#include "runtime_memory.h"
#include "state_capacity.h"
#include "state_path.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SS_DIR_STATUS_EXISTS 1
#define SS_DIR_STATUS_MISSING 0
#define SS_DIR_STATUS_NOT_DIR 2

typedef enum SsPreflightStatus {
    SS_PRE_OK = 0,
    SS_PRE_ERR_INVALID_ARG = 1,
    SS_PRE_ERR_INVALID_REQUEST = 2,
    SS_PRE_ERR_STORAGE_UNAVAILABLE = 3,
    SS_PRE_ERR_NO_SPACE = 4,
    SS_PRE_ERR_SPACE_UNKNOWN = 5,
    SS_PRE_ERR_MEMORY = 6
} SsPreflightStatus;

/* Injectable filesystem operations for save preflight. */
typedef struct SsPreflightFs {
    void *ctx;
    int (*stat_dir)(void *ctx, const char *dir_path); /* returns SS_DIR_STATUS_*, or <0 on error */
    int (*mkdir_p)(void *ctx, const char *dir_path);  /* returns 0 on success/EEXIST, <0 on error */
    int (*query_volume)(void *ctx, const char *root, SsVolumeInfo *out_info); /* returns 0 on success, <0 on error */
} SsPreflightFs;

/* Inputs describing a requested save operation. */
typedef struct SsSavePreflightReq {
    const char *plugin_origin;
    SsContentKind content_kind;
    const char *content_id_or_path;
    char slot_char;
    uint64_t max_payload_bytes;
    uint32_t generation;
    const SsMemoryEnv *mem_env;
    const SsMemoryLayout *mem_layout;
} SsSavePreflightReq;

/* Validated save preflight output (holds active memory lease on SS_PRE_OK). */
typedef struct SsSavePreflightResult {
    char root[8];
    char state_dir[48];
    char slot_path[SS_MAX_PATH_LEN];
    uint64_t free_bytes;
    uint64_t reserve_bytes;
    SsMemoryLease lease;
} SsSavePreflightResult;

/* Prepare directory, check lease and conservative free space BEFORE suspending. */
SsPreflightStatus ss_save_preflight(
    const SsSavePreflightReq *req,
    const SsPreflightFs *fs,
    SsSavePreflightResult *out_res
);

#ifdef __cplusplus
}
#endif

#endif /* SHADOWSTATES_SAVE_PREFLIGHT_H */
