#include "save_preflight.h"

#include <string.h>

SsPreflightStatus ss_save_preflight(
    const SsSavePreflightReq *req,
    const SsPreflightFs *fs,
    SsSavePreflightResult *out_res
)
{
    SsPathStatus pst;
    SsCapacityStatus cst;
    SsMemoryStatus mst;
    SsVolumeInfo vol;
    int dir_st;

    if (out_res != NULL) {
        memset(out_res, 0, sizeof(*out_res));
    }
    if (req == NULL || fs == NULL || out_res == NULL ||
        fs->stat_dir == NULL || fs->mkdir_p == NULL || fs->query_volume == NULL ||
        req->mem_env == NULL || req->mem_layout == NULL) {
        return SS_PRE_ERR_INVALID_ARG;
    }

    pst = ss_path_resolve_root(req->plugin_origin, out_res->root, sizeof(out_res->root));
    if (pst != SS_PATH_OK) {
        return (pst == SS_PATH_ERR_STORAGE_UNAVAILABLE)
            ? SS_PRE_ERR_STORAGE_UNAVAILABLE
            : SS_PRE_ERR_INVALID_REQUEST;
    }

    pst = ss_path_state_dir(out_res->root, out_res->state_dir, sizeof(out_res->state_dir));
    if (pst != SS_PATH_OK) {
        return SS_PRE_ERR_STORAGE_UNAVAILABLE;
    }

    pst = ss_path_build_slot(
        req->plugin_origin,
        req->content_kind,
        req->content_id_or_path,
        req->slot_char,
        out_res->slot_path,
        sizeof(out_res->slot_path)
    );
    if (pst != SS_PATH_OK) {
        return (pst == SS_PATH_ERR_STORAGE_UNAVAILABLE)
            ? SS_PRE_ERR_STORAGE_UNAVAILABLE
            : SS_PRE_ERR_INVALID_REQUEST;
    }

    /* Acquire exclusive RAM lease before touching filesystem or arming suspend. */
    ss_mem_lease_init(&out_res->lease);
    mst = ss_mem_acquire_lease(&out_res->lease, req->mem_env, req->mem_layout, req->generation);
    if (mst != SS_MEM_OK) {
        return SS_PRE_ERR_MEMORY;
    }

    /* Ensure SAVESTATE directory exists before checking free space / suspending. */
    dir_st = fs->stat_dir(fs->ctx, out_res->state_dir);
    if (dir_st == SS_DIR_STATUS_NOT_DIR || dir_st < 0) {
        ss_mem_release_lease(&out_res->lease);
        return SS_PRE_ERR_STORAGE_UNAVAILABLE;
    }
    if (dir_st == SS_DIR_STATUS_MISSING) {
        if (fs->mkdir_p(fs->ctx, out_res->state_dir) != 0) {
            ss_mem_release_lease(&out_res->lease);
            return SS_PRE_ERR_STORAGE_UNAVAILABLE;
        }
    }

    /* Query volume capacity and validate conservative reserve. */
    memset(&vol, 0, sizeof(vol));
    if (fs->query_volume(fs->ctx, out_res->root, &vol) != 0) {
        ss_mem_release_lease(&out_res->lease);
        return SS_PRE_ERR_SPACE_UNKNOWN;
    }

    cst = ss_cap_check_space(&vol, req->max_payload_bytes, &out_res->free_bytes, &out_res->reserve_bytes);
    if (cst != SS_CAP_OK) {
        ss_mem_release_lease(&out_res->lease);
        return (cst == SS_CAP_ERR_NO_SPACE)
            ? SS_PRE_ERR_NO_SPACE
            : SS_PRE_ERR_SPACE_UNKNOWN;
    }

    return SS_PRE_OK;
}
