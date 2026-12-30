#ifndef SHADOWSTATES_STATE_PATH_H
#define SHADOWSTATES_STATE_PATH_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SS_MAX_PATH_LEN 128
#define SS_MAX_ID_LEN 64
#define SS_STATE_DIR_SUFFIX "seplugins/SAVESTATE"

/* Valid slot button characters: u/d/l/r/q/t/x/c/s. */
#define SS_VALID_SLOT_CHARS "udlrqtxcs"

typedef enum SsPathStatus {
    SS_PATH_OK = 0,
    SS_PATH_ERR_INVALID_ARG = 1,
    SS_PATH_ERR_STORAGE_UNAVAILABLE = 2,
    SS_PATH_ERR_INVALID_SLOT = 3,
    SS_PATH_ERR_INVALID_IDENTITY = 4,
    SS_PATH_ERR_TOO_LONG = 5
} SsPathStatus;

typedef enum SsContentKind {
    SS_CONTENT_GLOBAL = 0,
    SS_CONTENT_UMD_DISC = 1,
    SS_CONTENT_HOMEBREW = 2
} SsContentKind;

/* Resolve exact device root ("ms0:/" or "ef0:/") from plugin load origin.
 * Never falls back between devices or infers root from running game. */
SsPathStatus ss_path_resolve_root(
    const char *plugin_origin,
    char *out_root,
    size_t out_root_size
);

/* Validate that slot_char is one of the 9 supported HOME slot codes. */
int ss_path_is_valid_slot(char slot_char);

/* Derive a stable canonical content ID for local slots (never truncated to 9 chars for homebrew). */
SsPathStatus ss_path_canonical_id(
    SsContentKind kind,
    const char *raw_id_or_path,
    char *out_id,
    size_t out_id_size
);

/* Build "<root>seplugins/SAVESTATE" directory path. */
SsPathStatus ss_path_state_dir(
    const char *root,
    char *out_dir,
    size_t out_dir_size
);

/* Build canonical slot path "<root>seplugins/SAVESTATE/<id>_<slot>.bin". */
SsPathStatus ss_path_build_slot(
    const char *plugin_origin,
    SsContentKind kind,
    const char *raw_id_or_path,
    char slot_char,
    char *out_path,
    size_t out_path_size
);

#ifdef __cplusplus
}
#endif

#endif /* SHADOWSTATES_STATE_PATH_H */
