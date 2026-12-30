#include <stdio.h>
#include <string.h>

#include "state_path.h"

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

#define ASSERT_STR(actual, expected, msg) do { \
    if (strcmp((actual), (expected)) != 0) { \
        fprintf(stderr, "FAIL: %s (line %d): expected '%s', got '%s'\n", (msg), __LINE__, (expected), (actual)); \
        g_fail++; \
    } else { \
        g_pass++; \
    } \
} while (0)

int main(void)
{
    char root[16];
    char path_a[SS_MAX_PATH_LEN];
    char path_b[SS_MAX_PATH_LEN];
    char small[12];
    const char *slots = SS_VALID_SLOT_CHARS;
    size_t i;

    /* 1. ms0 and ef0 resolution; unknown origin refused without fallback. */
    ASSERT_EQ(ss_path_resolve_root("ms0:/seplugins/pspstates.prx", root, sizeof(root)), SS_PATH_OK, "ms0 origin accepted");
    ASSERT_STR(root, "ms0:/", "ms0 root exact");

    ASSERT_EQ(ss_path_resolve_root("ef0:/seplugins/pspstates.prx", root, sizeof(root)), SS_PATH_OK, "ef0 origin accepted");
    ASSERT_STR(root, "ef0:/", "ef0 root exact");

    ASSERT_EQ(ss_path_resolve_root("host0:/seplugins/pspstates.prx", root, sizeof(root)), SS_PATH_ERR_STORAGE_UNAVAILABLE, "unknown origin refused");
    ASSERT_EQ(ss_path_resolve_root("seplugins/pspstates.prx", root, sizeof(root)), SS_PATH_ERR_STORAGE_UNAVAILABLE, "prefixless origin refused");
    ASSERT_EQ(ss_path_resolve_root("flash0:/kd/pspstates.prx", root, sizeof(root)), SS_PATH_ERR_STORAGE_UNAVAILABLE, "flash0 origin refused");

    /* 2. All 9 valid slots accepted, invalid slot rejected. */
    for (i = 0; slots[i] != '\0'; i++) {
        ASSERT_EQ(ss_path_is_valid_slot(slots[i]), 1, "valid slot accepted");
    }
    ASSERT_EQ(ss_path_is_valid_slot('z'), 0, "invalid slot rejected");
    ASSERT_EQ(ss_path_build_slot("ms0:/seplugins/pspstates.prx", SS_CONTENT_GLOBAL, NULL, 'z', path_a, sizeof(path_a)),
              SS_PATH_ERR_INVALID_SLOT, "build rejects invalid slot");

    /* 3. Global and UMD local paths on both volumes. */
    ASSERT_EQ(ss_path_build_slot("ms0:/seplugins/pspstates.prx", SS_CONTENT_GLOBAL, NULL, 'x', path_a, sizeof(path_a)),
              SS_PATH_OK, "ms0 global path built");
    ASSERT_STR(path_a, "ms0:/seplugins/SAVESTATE/globalstate_x.bin", "ms0 global exact");

    ASSERT_EQ(ss_path_build_slot("ef0:/seplugins/pspstates.prx", SS_CONTENT_UMD_DISC, "ULUS10041", 'u', path_b, sizeof(path_b)),
              SS_PATH_OK, "ef0 local UMD path built");
    ASSERT_STR(path_b, "ef0:/seplugins/SAVESTATE/ULUS10041_u.bin", "ef0 local UMD exact");

    /* 4. Homebrew titles with identical 9-char prefix produce distinct paths. */
    ASSERT_EQ(ss_path_build_slot("ms0:/seplugins/pspstates.prx", SS_CONTENT_HOMEBREW, "ms0:/PSP/GAME/MYGAME_LONG_ALPHA/EBOOT.PBP", 's', path_a, sizeof(path_a)),
              SS_PATH_OK, "homebrew alpha path built");
    ASSERT_EQ(ss_path_build_slot("ms0:/seplugins/pspstates.prx", SS_CONTENT_HOMEBREW, "ms0:/PSP/GAME/MYGAME_LONG_BETA/EBOOT.PBP", 's', path_b, sizeof(path_b)),
              SS_PATH_OK, "homebrew beta path built");
    ASSERT_EQ(strcmp(path_a, path_b) != 0, 1, "homebrew with same prefix produce unique paths");

    /* 5. Invalid identity (traversal, bad chars, empty) and overlong buffer rejected. */
    ASSERT_EQ(ss_path_build_slot("ms0:/seplugins/pspstates.prx", SS_CONTENT_UMD_DISC, "../BADID", 'x', path_a, sizeof(path_a)),
              SS_PATH_ERR_INVALID_IDENTITY, "traversal id rejected");
    ASSERT_EQ(ss_path_build_slot("ms0:/seplugins/pspstates.prx", SS_CONTENT_UMD_DISC, "BAD/ID", 'x', path_a, sizeof(path_a)),
              SS_PATH_ERR_INVALID_IDENTITY, "slash id rejected");
    ASSERT_EQ(ss_path_build_slot("ms0:/seplugins/pspstates.prx", SS_CONTENT_UMD_DISC, "", 'x', path_a, sizeof(path_a)),
              SS_PATH_ERR_INVALID_IDENTITY, "empty id rejected");
    ASSERT_EQ(ss_path_build_slot("ms0:/seplugins/pspstates.prx", SS_CONTENT_UMD_DISC, "ULUS10041", 'x', small, sizeof(small)),
              SS_PATH_ERR_TOO_LONG, "small output buffer rejected");

    printf("test_path: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
