#include "state_path.h"

#include <stdio.h>
#include <string.h>

static int is_safe_id_char(char c)
{
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '_' || c == '-') {
        return 1;
    }
    return 0;
}

static int has_prefix(const char *s, const char *prefix)
{
    size_t len = strlen(prefix);
    return strncmp(s, prefix, len) == 0;
}

static void fnv1a_32_append(unsigned int *h, const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    while (*p != '\0') {
        *h ^= (unsigned int)(*p);
        *h *= 16777619U;
        p++;
    }
}

int ss_path_is_valid_slot(char slot_char)
{
    const char *p = SS_VALID_SLOT_CHARS;
    while (*p != '\0') {
        if (*p == slot_char) {
            return 1;
        }
        p++;
    }
    return 0;
}

SsPathStatus ss_path_resolve_root(
    const char *plugin_origin,
    char *out_root,
    size_t out_root_size
)
{
    const char *root = NULL;

    if (out_root != NULL && out_root_size > 0U) {
        out_root[0] = '\0';
    }
    if (plugin_origin == NULL || out_root == NULL || out_root_size < 6U) {
        return SS_PATH_ERR_INVALID_ARG;
    }

    if (has_prefix(plugin_origin, "ms0:/")) {
        root = "ms0:/";
    } else if (has_prefix(plugin_origin, "ef0:/")) {
        root = "ef0:/";
    } else {
        /* Strictly refuse unknown/indeterminate origins with zero fallback. */
        return SS_PATH_ERR_STORAGE_UNAVAILABLE;
    }

    strcpy(out_root, root);
    return SS_PATH_OK;
}

SsPathStatus ss_path_canonical_id(
    SsContentKind kind,
    const char *raw_id_or_path,
    char *out_id,
    size_t out_id_size
)
{
    size_t i;
    size_t len;

    if (out_id != NULL && out_id_size > 0U) {
        out_id[0] = '\0';
    }
    if (out_id == NULL || out_id_size == 0U) {
        return SS_PATH_ERR_INVALID_ARG;
    }

    if (kind == SS_CONTENT_GLOBAL) {
        const char *g = "globalstate";
        if (strlen(g) + 1U > out_id_size) {
            return SS_PATH_ERR_TOO_LONG;
        }
        strcpy(out_id, g);
        return SS_PATH_OK;
    }

    if (raw_id_or_path == NULL || raw_id_or_path[0] == '\0') {
        return SS_PATH_ERR_INVALID_IDENTITY;
    }

    /* Reject path traversal markers. */
    if (strstr(raw_id_or_path, "..") != NULL) {
        return SS_PATH_ERR_INVALID_IDENTITY;
    }

    len = strlen(raw_id_or_path);

    if (kind == SS_CONTENT_UMD_DISC) {
        if (len > SS_MAX_ID_LEN) {
            return SS_PATH_ERR_TOO_LONG;
        }
        if (len + 1U > out_id_size) {
            return SS_PATH_ERR_TOO_LONG;
        }
        for (i = 0; i < len; i++) {
            if (!is_safe_id_char(raw_id_or_path[i])) {
                return SS_PATH_ERR_INVALID_IDENTITY;
            }
        }
        memcpy(out_id, raw_id_or_path, len + 1U);
        return SS_PATH_OK;
    }

    if (kind == SS_CONTENT_HOMEBREW) {
        /* Build deterministic "hb_<hash8>" so homebrew with identical prefixes never collide. */
        unsigned int h = 2166136261U;
        char prefix[12];
        size_t plen = 0;
        const char *slash = strrchr(raw_id_or_path, '/');
        const char *base = (slash != NULL && slash[1] != '\0') ? (slash + 1) : raw_id_or_path;
        int n;

        if (base[0] == '\0') {
            return SS_PATH_ERR_INVALID_IDENTITY;
        }

        fnv1a_32_append(&h, raw_id_or_path);
        for (i = 0; base[i] != '\0' && plen < 8U; i++) {
            char c = base[i];
            if (c == '.') {
                break;
            }
            if (!is_safe_id_char(c)) {
                return SS_PATH_ERR_INVALID_IDENTITY;
            }
            prefix[plen++] = c;
        }
        if (plen == 0U) {
            return SS_PATH_ERR_INVALID_IDENTITY;
        }
        prefix[plen] = '\0';

        n = snprintf(out_id, out_id_size, "hb_%s_%08x", prefix, h);
        if (n < 0 || (size_t)n >= out_id_size) {
            out_id[0] = '\0';
            return SS_PATH_ERR_TOO_LONG;
        }
        return SS_PATH_OK;
    }

    return SS_PATH_ERR_INVALID_ARG;
}

SsPathStatus ss_path_state_dir(
    const char *root,
    char *out_dir,
    size_t out_dir_size
)
{
    int n;

    if (out_dir != NULL && out_dir_size > 0U) {
        out_dir[0] = '\0';
    }
    if (root == NULL || out_dir == NULL || out_dir_size == 0U) {
        return SS_PATH_ERR_INVALID_ARG;
    }
    if (strcmp(root, "ms0:/") != 0 && strcmp(root, "ef0:/") != 0) {
        return SS_PATH_ERR_STORAGE_UNAVAILABLE;
    }

    n = snprintf(out_dir, out_dir_size, "%s%s", root, SS_STATE_DIR_SUFFIX);
    if (n < 0 || (size_t)n >= out_dir_size) {
        out_dir[0] = '\0';
        return SS_PATH_ERR_TOO_LONG;
    }
    return SS_PATH_OK;
}

SsPathStatus ss_path_build_slot(
    const char *plugin_origin,
    SsContentKind kind,
    const char *raw_id_or_path,
    char slot_char,
    char *out_path,
    size_t out_path_size
)
{
    char root[8];
    char dir[48];
    char id[SS_MAX_ID_LEN + 1];
    SsPathStatus st;
    int n;

    if (out_path != NULL && out_path_size > 0U) {
        out_path[0] = '\0';
    }
    if (out_path == NULL || out_path_size == 0U) {
        return SS_PATH_ERR_INVALID_ARG;
    }
    if (!ss_path_is_valid_slot(slot_char)) {
        return SS_PATH_ERR_INVALID_SLOT;
    }

    st = ss_path_resolve_root(plugin_origin, root, sizeof(root));
    if (st != SS_PATH_OK) {
        return st;
    }

    st = ss_path_state_dir(root, dir, sizeof(dir));
    if (st != SS_PATH_OK) {
        return st;
    }

    st = ss_path_canonical_id(kind, raw_id_or_path, id, sizeof(id));
    if (st != SS_PATH_OK) {
        return st;
    }

    n = snprintf(out_path, out_path_size, "%s/%s_%c.bin", dir, id, slot_char);
    if (n < 0 || (size_t)n >= out_path_size) {
        out_path[0] = '\0';
        return SS_PATH_ERR_TOO_LONG;
    }
    return SS_PATH_OK;
}
