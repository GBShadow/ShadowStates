// ShadowStates modernized GAME runtime (T18 Stage-2B: real 36 MiB RAM save/load + T20 timing).
// Zero hardcoded firmware offsets, zero flash writes, part.9-bounded (24 MiB), SHA-256 SHSTV1.

#include "pspstates.h"
#include "runtime_memory.h"
#include "state_path.h"
#include "state_capacity.h"
#include "save_preflight.h"
#include "state_format.h"
#include "state_write.h"
#include "state_publish.h"
#include "load_preflight.h"
#include "state_operation.h"
#include "controls_home.h"
#include "state_diagnostics.h"
#include "osd_ui.h"
#include <pspdisplay.h>

#define SS_CTRL_DRIVER_PEEK_NID     0x3A622550U
#define SS_SYSCON_POWER_SUSPEND_NID 0x17E7753DU
#define SS_DISPLAY_SET_FB_NID       0x289D82FEU
#define SS_DISPLAY_SET_FB_INT_NID   0x63E22A26U
#define SS_DISPLAY_GET_FB_INT_NID   0x5B5AEFADU
#define SS_PART9_REQUIRED_BYTES     0x01800000U /* 24 MiB contiguous in part.9 */
#define SS_STAGE_DATA_CAP           0x017C0000U /* 23.75 MiB staging; top 256 KiB reserved for blob/stack/mailbox */
#define SS_VRAM_MAILBOX_ADDR        0x8B7DFF00U
#define SS_LOAD_TEL_ADDR            0x8B7DFE00U /* part.9 scratch surviving seg0/seg1 restore */
#define SS_VRAM_BLOB_ADDR           0x8B7E0000U
#define SS_VRAM_BLOB_MAX_BYTES      0x0001F000U
#define SS_RAM_SEG0_ADDR            0x88000000U
/* Include part.8 (0x8BB00000, 1 MiB: sceImpose HOME overlay/font) + part.11 (0x8BC00000, 4 MiB)
 * as one contiguous 5 MiB segment so cross-game global loads preserve HOME text/glyphs cleanly. */
#define SS_RAM_SEG1_ADDR            0x8BB00000U
#define SS_HW_SEG1_RAW_BYTES        (5U * 1024U * 1024U)

/* Generated directly from ss_blobs/ by bin2c (fixes DEB-TEC-001). */
#include "ss_save_blob.c"
#include "ss_load_blob.c"

/* Count-only FastLZ stream validator from load_processing_data_src/fastlz_decompress.c. */
extern int fastlz_validate(const void *input, int length, int maxout);

typedef struct SsLoadTelemetry {
    uint32_t load_pre_ms;
    uint32_t alarm_ret;
    uint64_t rtc_phase1;
    uint64_t rtc_resume;
} SsLoadTelemetry;

typedef struct SsSaveMailbox {
    uint32_t out_buf;
    uint32_t out_cap;
    uint32_t seg0_src;
    uint32_t seg0_len;
    uint32_t seg1_src;
    uint32_t seg1_len;
    uint32_t status;
    uint32_t seg0_comp;
    uint32_t seg1_comp;
} SsSaveMailbox;

typedef struct SsLoadMailbox {
    uint32_t in_buf;
    uint32_t seg0_comp;
    uint32_t seg1_comp;
    uint32_t orig_suspend_fn;
    uint32_t saved_a0;
    uint32_t saved_a1;
    uint32_t saved_ra;
    uint32_t resume_marker;
    uint32_t seg0_dst;
    uint32_t seg0_raw;
    uint32_t seg1_dst;
    uint32_t seg1_raw;
} SsLoadMailbox;

static char g_root[8];
static char g_log_path[64];
static char g_active_path[SS_MAX_PATH_LEN];
static int g_content_resolved = 0;
static SsContentKind g_content_kind = SS_CONTENT_UMD_DISC;
static char g_content_raw[128];
static char g_content_id[SS_MAX_ID_LEN + 1];
static SsDiagState g_diag;
static SsCtrlState g_ctrl;
static SsOpCoordinator g_op;
static SsOsdState g_osd;
static char g_last_slot = 'u';
static int g_last_global = 0;
static STMOD_HANDLER g_prev_stmod = NULL;
static SceUID g_stage_memid = -1;
static uint8_t *g_stage_buf = NULL;
static SceSize g_stage_size = 0;
static int g_sysevent_registered = 0;

static int g_impose_hooked = 0;
static u32 g_impose_stub_addr = 0;
static u32 g_impose_orig_w0 = 0;
static u32 g_impose_orig_w1 = 0;

static int g_impose_disp_hooked = 0;
static u32 g_impose_disp_stub_addr = 0;
static u32 g_impose_disp_orig_w0 = 0;
static u32 g_impose_disp_orig_w1 = 0;
static int (*g_impose_disp_orig_fn)(int pri, void *topaddr, int bw, int fmt, int sync) = NULL;

static int g_game_disp_hooked = 0;
static int (*g_orig_set_fb)(void *topaddr, int bw, int fmt, int sync) = NULL;
static int (*g_get_fb_internal)(int pri, void **topaddr, int *bw, int *fmt, int *sync) = NULL;

static volatile u32 g_last_game_fb_ms = 0;
static volatile u32 g_last_impose_fb_ms = 0;
static volatile u32 g_game_setfb_calls = 0;
static volatile u32 g_impose_setfb_calls = 0;
static volatile int g_preview_suppress = 0;
static volatile int g_preview_held_prev = 0;
static volatile int g_del_latched = 0;
static volatile int g_pending_del = 0;
static volatile int g_pending_del_global = 0;
static volatile char g_pending_del_slot = 0;
static volatile uint16_t g_used_mask_local = 0;
static volatile uint16_t g_used_mask_global = 0;
static volatile int g_want_mask_refresh = 1;
static volatile int g_want_fb_probe = 0;
static int g_fb_probe_count = 0;

static uint32_t g_osd_bg_backup[SS_OSD_BACKUP_PIXELS];
static volatile int g_saved_bg_valid = 0;
static volatile u32 g_saved_bg_addr = 0;
static int g_saved_bg_bw = 0;
static int g_saved_bg_fmt = 0;
static int g_saved_bg_pri = -1;

static u32 g_susp_stub_addr = 0;
static u32 g_susp_orig_w0 = 0;
static u32 g_susp_orig_w1 = 0;
static int (*g_susp_orig_fn)(u32 a0, u32 a1) = NULL;

static volatile int g_susp_armed = 0;
static volatile int g_susp_mode = 0; /* 0=none, 1=save, 2=load */
static volatile int g_arm_alarm = 0;
static volatile int g_sysevent_phase1_seen = 0;
static volatile int g_last_sysevent_id = 0;
static volatile int g_resume_ready = 0;
static volatile u32 g_save_status = 0;
static volatile u32 g_save_seg0_comp = 0;
static volatile u32 g_save_seg1_comp = 0;
static volatile u32 g_save_a0 = 0;
static volatile u32 g_save_a1 = 0;
static volatile u32 g_save_ra = 0;
static volatile u32 g_load_seg0_comp = 0;
static volatile u32 g_load_seg1_comp = 0;
static volatile u32 g_t_req_ms = 0;
static volatile u32 g_t_comp_ms = 0;
static volatile u32 g_t_resume_ms = 0;
static volatile int g_active_global = 0;
static volatile char g_active_slot = 0;
static volatile uint32_t g_active_gen = 0;
static volatile int g_stop_worker = 0;
static volatile int g_last_alarm_ret = 0;
static volatile int g_post_alarm_ret = -999;
static volatile u64 g_rtc_phase1 = 0;
static volatile u64 g_rtc_resume = 0;
static volatile u32 g_load_pre_ms = 0;
static volatile int g_last_remount_f0 = 0;
static volatile int g_last_remount_f1 = 0;
static volatile int g_did_remount = 0;
static int g_save_seq = 0;

static u32 psp_now_ms_u32(void)
{
    return sceKernelGetSystemTimeLow() / 1000U;
}

static void osd_notify(const char *msg, SsOsdTone tone, char slot_char, int is_global, int sticky)
{
    uint16_t mask = is_global ? g_used_mask_global : g_used_mask_local;
    int intr = sceKernelCpuSuspendIntr();
    ss_osd_set_used_mask(&g_osd, mask);
    ss_osd_show(&g_osd, msg, tone, slot_char, is_global, sticky, psp_now_ms_u32());
    sceKernelCpuResumeIntr(intr);
}

static void osd_sync_used_mask(int is_global)
{
    uint16_t mask = is_global ? g_used_mask_global : g_used_mask_local;
    int intr = sceKernelCpuSuspendIntr();
    ss_osd_set_used_mask(&g_osd, mask);
    sceKernelCpuResumeIntr(intr);
}

static int osd_snapshot(SsOsdState *out, u32 now_ms)
{
    int intr = sceKernelCpuSuspendIntr();
    *out = g_osd;
    sceKernelCpuResumeIntr(intr);
    return ss_osd_is_visible(out, now_ms);
}

static int ss_display_set_fb_hook(void *topaddr, int bw, int fmt, int sync)
{
    u32 now = psp_now_ms_u32();
    g_last_game_fb_ms = now;
    g_game_setfb_calls++;
    /* Note: do NOT invalidate g_saved_bg_valid here because the overlay plane (p0/p1)
     * is separate from the game framebuffer (p2). */

    if (!g_susp_armed && topaddr != NULL) {
        SsOsdState snap;
        if (osd_snapshot(&snap, now)) {
            u32 uncached = ss_osd_map_uncached_addr((u32)topaddr, bw, fmt);
            if (uncached != 0U) {
                ss_osd_render(&snap, (void *)uncached, bw, fmt);
            }
        }
    }
    return g_orig_set_fb ? g_orig_set_fb(topaddr, bw, fmt, sync) : 0;
}

static int ss_impose_set_fb_hook(int pri, void *topaddr, int bw, int fmt, int sync)
{
    u32 now = psp_now_ms_u32();
    g_impose_setfb_calls++;
    g_saved_bg_valid = 0;

    if (topaddr != NULL) {
        g_last_impose_fb_ms = now;
        if (!g_susp_armed) {
            SsOsdState snap;
            if (osd_snapshot(&snap, now)) {
                u32 uncached = ss_osd_map_uncached_addr((u32)topaddr, bw, fmt);
                if (uncached != 0U) {
                    ss_osd_render(&snap, (void *)uncached, bw, fmt);
                }
            }
        }
    } else {
        g_last_impose_fb_ms = 0;
    }
    return g_impose_disp_orig_fn ? g_impose_disp_orig_fn(pri, topaddr, bw, fmt, sync) : 0;
}

/* On PSP-3000 6.61, sceDisplay priority 0 is the highest layer (sceImpose HOME overlay,
 * e.g. 0xABBBC000 ABGR5551 in part.8), priority 1 is secondary overlay, and priority 2 is
 * the game framebuffer (handled without flicker by ss_display_set_fb_hook). */
static int pick_overlay_fb(int *out_pri, void **out_fb, int *out_bw, int *out_fmt)
{
    if (g_get_fb_internal != NULL) {
        int pri;
        for (pri = 0; pri <= 1; pri++) {
            void *fb = NULL;
            int bw = 0;
            int fmt = 3;
            int sync = 0;
            if (g_get_fb_internal(pri, &fb, &bw, &fmt, &sync) >= 0 &&
                fb != NULL && bw >= 480 && bw <= 1024 && fmt >= 0 && fmt <= 3) {
                *out_pri = pri;
                *out_fb = fb;
                *out_bw = bw;
                *out_fmt = fmt;
                return 1;
            }
        }
    }
    return 0;
}

static int pick_fallback_game_fb(int *out_pri, void **out_fb, int *out_bw, int *out_fmt)
{
    void *fb = NULL;
    int bw = 0;
    int fmt = 3;
    if (sceDisplayGetFrameBuf(&fb, &bw, &fmt, PSP_DISPLAY_SETBUF_IMMEDIATE) >= 0 &&
        fb != NULL && bw >= 480 && bw <= 1024 && fmt >= 0 && fmt <= 3) {
        *out_pri = 2;
        *out_fb = fb;
        *out_bw = bw;
        *out_fmt = fmt;
        return 1;
    }
    return 0;
}

static void ss_log_line(const char *msg);

static void log_fb_probe(void)
{
    char line[220];
    void *fb0 = NULL, *fb1 = NULL, *fb2 = NULL;
    int bw0 = 0, bw1 = 0, bw2 = 0;
    int fmt0 = -1, fmt1 = -1, fmt2 = -1;
    int s0 = 0, s1 = 0, s2 = 0;
    int r0 = -1, r1 = -1, r2 = -1;

    if (g_get_fb_internal != NULL) {
        r0 = g_get_fb_internal(0, &fb0, &bw0, &fmt0, &s0);
        r1 = g_get_fb_internal(1, &fb1, &bw1, &fmt1, &s1);
        r2 = g_get_fb_internal(2, &fb2, &bw2, &fmt2, &s2);
    }
    snprintf(
        line, sizeof(line),
        "fb_probe game=%u imp=%u p0=%d:%p/%d/%d p1=%d:%p/%d/%d p2=%d:%p/%d/%d\n",
        (unsigned)g_game_setfb_calls, (unsigned)g_impose_setfb_calls,
        r0, fb0, bw0, fmt0,
        r1, fb1, bw1, fmt1,
        r2, fb2, bw2, fmt2
    );
    ss_log_line(line);
}

static int ss_osd_thread(SceSize args, void *argp)
{
    (void)args;
    (void)argp;

    while (!g_stop_worker) {
        if (g_want_fb_probe && g_fb_probe_count < 6) {
            g_want_fb_probe = 0;
            g_fb_probe_count++;
            log_fb_probe();
        } else {
            g_want_fb_probe = 0;
        }

        if (!g_susp_armed) {
            u32 now = psp_now_ms_u32();
            SsOsdState snap;
            int vis = osd_snapshot(&snap, now);

            if (vis) {
                int pri = -1, bw = 0, fmt = 3;
                void *fb = NULL;
                int have_ovl = pick_overlay_fb(&pri, &fb, &bw, &fmt);

                if (have_ovl) {
                    u32 uncached = ss_osd_map_uncached_addr((u32)fb, bw, fmt);
                    if (uncached != 0U) {
                        if (!g_saved_bg_valid ||
                            g_saved_bg_addr != uncached ||
                            g_saved_bg_bw != bw ||
                            g_saved_bg_fmt != fmt ||
                            g_saved_bg_pri != pri) {
                            ss_osd_save_bg((const void *)uncached, bw, fmt, g_osd_bg_backup);
                            g_saved_bg_addr = uncached;
                            g_saved_bg_bw = bw;
                            g_saved_bg_fmt = fmt;
                            g_saved_bg_pri = pri;
                            g_saved_bg_valid = 1;
                        }
                        ss_osd_render(&snap, (void *)uncached, bw, fmt);
                    }
                } else {
                    g_saved_bg_valid = 0;
                    if (!g_game_disp_hooked || (u32)(now - g_last_game_fb_ms) >= 60U) {
                        if (pick_fallback_game_fb(&pri, &fb, &bw, &fmt)) {
                            u32 uncached = ss_osd_map_uncached_addr((u32)fb, bw, fmt);
                            if (uncached != 0U) {
                                ss_osd_render(&snap, (void *)uncached, bw, fmt);
                            }
                        }
                    }
                }
                sceDisplayWaitVblankStart();
                continue;
            } else if (g_saved_bg_valid) {
                int pri = -1, bw = 0, fmt = 3;
                void *fb = NULL;
                if (pick_overlay_fb(&pri, &fb, &bw, &fmt)) {
                    u32 uncached = ss_osd_map_uncached_addr((u32)fb, bw, fmt);
                    if (uncached == g_saved_bg_addr &&
                        pri == g_saved_bg_pri &&
                        bw == g_saved_bg_bw &&
                        fmt == g_saved_bg_fmt) {
                        ss_osd_restore_bg((void *)uncached, bw, fmt, g_osd_bg_backup);
                    }
                }
                g_saved_bg_valid = 0;
                if (g_fb_probe_count < 6) {
                    g_fb_probe_count++;
                    log_fb_probe();
                }
            }
        }
        sceKernelDelayThread(40000);
    }
    return sceKernelExitDeleteThread(0);
}

static void ss_log_line(const char *msg)
{
    SceUID fd;
    if (g_log_path[0] == '\0' || msg == NULL) return;
    if (g_diag.op_bytes_used >= SS_DIAG_MAX_OP_BYTES) return;
    fd = sceIoOpen(g_log_path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777);
    if (fd >= 0) {
        size_t len = strlen(msg);
        if (len <= SS_DIAG_MAX_OP_BYTES - g_diag.op_bytes_used) {
            sceIoWrite(fd, msg, len);
            g_diag.op_bytes_used += len;
        }
        sceIoClose(fd);
    }
}

static uint64_t psp_now_ms(void *ctx)
{
    (void)ctx;
    return (uint64_t)psp_now_ms_u32();
}

static void psp_yield(void *ctx)
{
    (void)ctx;
    sceKernelDelayThread(1000);
}

static int psp_exists(void *ctx, const char *path)
{
    SceIoStat st;
    (void)ctx;
    memset(&st, 0, sizeof(st));
    return (sceIoGetstat(path, &st) >= 0) ? 1 : 0;
}

static int psp_file_size(void *ctx, const char *path, size_t *out)
{
    SceIoStat st;
    (void)ctx;
    memset(&st, 0, sizeof(st));
    if (sceIoGetstat(path, &st) < 0 || st.st_size < 0) return -1;
    *out = (size_t)st.st_size;
    return 0;
}

static int psp_open_temp(void *ctx, const char *tmp_path)
{
    (void)ctx;
    return sceIoOpen(tmp_path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
}

static int psp_write_chunk(void *ctx, int fd, const uint8_t *buf, size_t len)
{
    (void)ctx;
    return sceIoWrite(fd, buf, len);
}

static int psp_sync_file(void *ctx, int fd)
{
    (void)ctx;
    return (sceIoSync(g_root, 0) >= 0 || fd >= 0) ? 0 : -1;
}

static int psp_close_file(void *ctx, int fd)
{
    (void)ctx;
    return (sceIoClose(fd) >= 0) ? 0 : -1;
}

static int psp_remove_file(void *ctx, const char *path)
{
    (void)ctx;
    return (sceIoRemove(path) >= 0) ? 0 : -1;
}

static int psp_rename_file(void *ctx, const char *src, const char *dst)
{
    (void)ctx;
    return (sceIoRename(src, dst) >= 0) ? 0 : -1;
}

static int psp_verify_envelope_file(void *ctx, const char *path)
{
    SceIoStat st;
    (void)ctx;
    memset(&st, 0, sizeof(st));
    if (sceIoGetstat(path, &st) < 0) return 0;
    return (st.st_size >= (SceOff)SS_ENV_HEADER_SIZE) ? 1 : 0;
}

static int psp_read_all(void *ctx, const char *path, uint8_t *buf, size_t expected)
{
    SceUID fd;
    size_t got = 0;
    (void)ctx;
    fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0) return -1;
    while (got < expected) {
        int r = sceIoRead(fd, buf + got, expected - got);
        if (r <= 0) {
            sceIoClose(fd);
            return -1;
        }
        got += (size_t)r;
    }
    sceIoClose(fd);
    return (int)got;
}

static int psp_validate_fastlz(const uint8_t *comp, size_t comp_len, uint32_t expected_raw)
{
    int out = fastlz_validate(comp, (int)comp_len, (int)expected_raw);
    return (out == (int)expected_raw) ? 1 : 0;
}

static int extract_alnum_id(const char *raw, size_t max_in, char *out, size_t out_size)
{
    size_t i, n = 0;
    if (raw == NULL || out == NULL || out_size < 2U) return -1;
    for (i = 0; i < max_in && raw[i] != '\0'; i++) {
        char c = raw[i];
        if (c == '|' || c == '\r' || c == '\n' || c == ' ' || c == '\t') break;
        if (c == '-') continue;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '_') {
            if (n + 1U >= out_size) break;
            out[n++] = c;
        } else {
            break;
        }
    }
    out[n] = '\0';
    return (n >= 4U) ? 0 : -1;
}

static int ensure_content_identity(void)
{
    char line[192];
    int boot_from;
    const char *src = "fail";

    if (g_content_resolved && g_content_id[0] != '\0') {
        return 0;
    }

    g_content_raw[0] = '\0';
    g_content_id[0] = '\0';
    boot_from = sceKernelBootFrom();

    if (boot_from == PSP_BOOT_DISC) {
        SceUID fd = sceIoOpen("disc0:/UMD_DATA.BIN", PSP_O_RDONLY, 0);
        if (fd >= 0) {
            char buf[40];
            int rd;
            memset(buf, 0, sizeof(buf));
            rd = sceIoRead(fd, buf, sizeof(buf) - 1U);
            sceIoClose(fd);
            if (rd > 0 && extract_alnum_id(buf, (size_t)rd, g_content_raw, sizeof(g_content_raw)) == 0 &&
                ss_path_canonical_id(SS_CONTENT_UMD_DISC, g_content_raw, g_content_id, sizeof(g_content_id)) == SS_PATH_OK) {
                g_content_kind = SS_CONTENT_UMD_DISC;
                g_content_resolved = 1;
                src = "umd_bin";
            }
        }
        if (!g_content_resolved) {
            char *pvd = NULL;
            if (sceIoDevctl("umd0:", 0x01E28035, NULL, 0, &pvd, 4) >= 0 && pvd != NULL) {
                if (extract_alnum_id(pvd + 0x373, 12U, g_content_raw, sizeof(g_content_raw)) == 0 &&
                    ss_path_canonical_id(SS_CONTENT_UMD_DISC, g_content_raw, g_content_id, sizeof(g_content_id)) == SS_PATH_OK) {
                    g_content_kind = SS_CONTENT_UMD_DISC;
                    g_content_resolved = 1;
                    src = "umd_pvd";
                }
            }
        }
    } else if (boot_from == PSP_BOOT_MS || boot_from == 0x50 /* PSP_BOOT_EF */) {
        const char *fn = sceKernelInitFileName();
        if (fn != NULL && fn[0] != '\0') {
            strncpy(g_content_raw, fn, sizeof(g_content_raw) - 1U);
            g_content_raw[sizeof(g_content_raw) - 1U] = '\0';
            if (ss_path_canonical_id(SS_CONTENT_HOMEBREW, g_content_raw, g_content_id, sizeof(g_content_id)) == SS_PATH_OK) {
                g_content_kind = SS_CONTENT_HOMEBREW;
                g_content_resolved = 1;
                src = "init_fn";
            }
        }
    }

    snprintf(line, sizeof(line), "content_id src=%s boot=0x%X kind=%d id=%s\n",
             src, (unsigned)boot_from, (int)g_content_kind,
             g_content_resolved ? g_content_id : "NONE");
    ss_log_line(line);
    return g_content_resolved ? 0 : -1;
}

static void build_current_env(SsEnvIdentity *env)
{
    memset(env, 0, sizeof(*env));
    env->devkit_version = (uint32_t)sceKernelDevkitVersion();
    env->cfw_id = 1U;
    env->hw_model = (uint32_t)sceKernelGetModel();
    env->layout_id = 9U;
    strcpy(env->install_token, "local-psp3000");
    strcpy(env->profile_id, "660-ark4-m8");
    strcpy(env->build_id, "t18-part8");
    strcpy(env->driver_id, "inferno");
    strncpy(env->media_desc, g_root, sizeof(env->media_desc) - 1);
}

static int ensure_state_dir(const char *dir)
{
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    if (sceIoGetstat(dir, &st) >= 0) return FIO_S_ISDIR(st.st_mode) ? 0 : -1;
    return (sceIoMkdir(dir, 0777) >= 0) ? 0 : -1;
}

static int ensure_stage_buffer(void)
{
    SceSize p9_max;
    if (g_stage_buf != NULL && g_stage_size == SS_PART9_REQUIRED_BYTES) return 0;
    p9_max = sceKernelPartitionMaxFreeMemSize(9);
    if (p9_max < SS_PART9_REQUIRED_BYTES) return -1;
    g_stage_memid = sceKernelAllocPartitionMemory(9, "ss_stage", PSP_SMEM_Low, SS_PART9_REQUIRED_BYTES, NULL);
    if (g_stage_memid < 0) return -2;
    g_stage_buf = (uint8_t *)sceKernelGetBlockHeadAddr(g_stage_memid);
    g_stage_size = SS_PART9_REQUIRED_BYTES;
    return 0;
}

static void disarm_suspend_stub(void)
{
    if (g_susp_armed && g_susp_stub_addr != 0) {
        _sw(g_susp_orig_w0, g_susp_stub_addr);
        _sw(g_susp_orig_w1, g_susp_stub_addr + 4U);
        ClearCaches();
        g_susp_armed = 0;
    }
}

static int resolve_syscon_suspend_stub(SceModule *pwr)
{
    u32 stub, end;
    int matches = 0;
    if (pwr == NULL) return -1;
    stub = (u32)pwr->stub_top;
    end = stub + pwr->stub_size;
    while (stub + sizeof(SceLibraryStubTable) <= end) {
        SceLibraryStubTable *tbl = (SceLibraryStubTable *)stub;
        if (tbl->libname && strcmp(tbl->libname, "sceSyscon_driver") == 0) {
            int k;
            for (k = 0; k < tbl->stubcount; k++) {
                if (tbl->nidtable[k] == SS_SYSCON_POWER_SUSPEND_NID) {
                    u32 saddr = ((u32)tbl->stubtable) + ((u32)k * 8U);
                    u32 w0 = _lw(saddr);
                    u32 w1 = _lw(saddr + 4U);
                    if ((w0 & 0xFC000000U) == 0x08000000U && w1 == 0x00000000U) {
                        g_susp_stub_addr = saddr;
                        g_susp_orig_w0 = w0;
                        g_susp_orig_w1 = w1;
                        g_susp_orig_fn = (int (*)(u32, u32))(0x80000000U | ((w0 & 0x03FFFFFFU) << 2));
                        matches++;
                    }
                }
            }
        }
        if (tbl->len == 0) break;
        stub += (u32)tbl->len * 4U;
    }
    if (matches != 1) {
        g_susp_stub_addr = 0;
        g_susp_orig_fn = NULL;
        return -2;
    }
    return 0;
}

static int ss_syscon_suspend_hook(u32 a0, u32 a1)
{
    u32 ra;
    __asm__ volatile("move %0, $ra" : "=r"(ra));

    if (g_susp_mode == 1) {
        /* SAVE: compress 32 MiB + 4 MiB strictly bounded inside part.9 (24 MiB). */
        volatile SsSaveMailbox *mb = (volatile SsSaveMailbox *)SS_VRAM_MAILBOX_ADDR;
        void (*entry)(void) = (void (*)(void))SS_VRAM_BLOB_ADDR;
        u32 t0 = psp_now_ms_u32();

        *(volatile u32 *)(g_stage_buf + 8U) = 0U; /* SAVE_RESUME marker */
        mb->out_buf = (u32)(g_stage_buf + SS_ENV_HEADER_SIZE);
        mb->out_cap = (u32)(SS_STAGE_DATA_CAP - SS_ENV_HEADER_SIZE);
        mb->seg0_src = SS_RAM_SEG0_ADDR;
        mb->seg0_len = SS_SEG0_RAW_BYTES;
        mb->seg1_src = SS_RAM_SEG1_ADDR;
        mb->seg1_len = SS_HW_SEG1_RAW_BYTES;
        mb->status = 0U;
        mb->seg0_comp = 0U;
        mb->seg1_comp = 0U;

        g_save_a0 = a0;
        g_save_a1 = a1;
        g_save_ra = ra;

        memcpy((void *)SS_VRAM_BLOB_ADDR, ss_save_blob, size_ss_save_blob);
        ClearCaches();
        entry();
        ClearCaches();

        g_save_status = mb->status;
        g_save_seg0_comp = mb->seg0_comp;
        g_save_seg1_comp = mb->seg1_comp;
        g_t_comp_ms = psp_now_ms_u32() - t0;
        g_post_alarm_ret = 0;
        return g_susp_orig_fn ? g_susp_orig_fn(a0, a1) : -1;
    }

    if (g_susp_mode == 2) {
        /* LOAD: overwrite 32 MiB + 4 MiB from validated staging buffer and jump to real suspend. */
        volatile SsLoadMailbox *mb = (volatile SsLoadMailbox *)SS_VRAM_MAILBOX_ADDR;
        void (*entry)(void) = (void (*)(void))SS_VRAM_BLOB_ADDR;

        mb->in_buf = (u32)(g_stage_buf + SS_ENV_HEADER_SIZE);
        mb->seg0_comp = g_load_seg0_comp;
        mb->seg1_comp = g_load_seg1_comp;
        mb->orig_suspend_fn = (u32)g_susp_orig_fn;
        /* Always use live caller args/return address from the current scePower_Service frame;
         * g_save_a0/a1/ra are 0 when loading before any save in the current game session. */
        mb->saved_a0 = a0;
        mb->saved_a1 = a1;
        mb->saved_ra = ra;
        mb->resume_marker = 0U;
        mb->seg0_dst = SS_RAM_SEG0_ADDR;
        mb->seg0_raw = SS_SEG0_RAW_BYTES;
        mb->seg1_dst = SS_RAM_SEG1_ADDR;
        mb->seg1_raw = SS_HW_SEG1_RAW_BYTES;

        memcpy((void *)SS_VRAM_BLOB_ADDR, ss_load_blob, size_ss_load_blob);
        ClearCaches();
        entry(); /* does not return */
        while (1) { }
    }

    return g_susp_orig_fn ? g_susp_orig_fn(a0, a1) : -1;
}

static int arm_suspend_stub(int mode)
{
    if (g_susp_stub_addr == 0 || g_susp_orig_fn == NULL) return -1;
    if (g_susp_armed) return -2;
    if (_lw(g_susp_stub_addr) != g_susp_orig_w0 || _lw(g_susp_stub_addr + 4U) != g_susp_orig_w1) {
        return -3;
    }
    g_susp_mode = mode;
    MAKE_STUB(g_susp_stub_addr, ss_syscon_suspend_hook);
    ClearCaches();
    g_susp_armed = 1;
    return 0;
}

static int ss_sysevent_cb(int ev_id, char *ev_name, void *param, int *result)
{
    u64 cur_tick;
    (void)ev_name;
    (void)param;
    (void)result;

    g_last_sysevent_id = ev_id;
    if (ev_id == PSP_SYSEVENT_KERNEL_POWER_LOCK_PHASE1) {
        g_sysevent_phase1_seen = 1;
        sceRtcGetCurrentTick(&cur_tick);
        g_rtc_phase1 = cur_tick;
        if (g_susp_mode == 2) {
            ((volatile SsLoadTelemetry *)SS_LOAD_TEL_ADDR)->rtc_phase1 = cur_tick;
        }
        if (g_arm_alarm) {
            /* Round 3 measured margins (333/166 MHz, HASH_LOG=12 FastLZ):
             * SAVE comp ~1.5-2.6s -> +4s alarm (+~3s hardware wake floor -> ~7s wall);
             * LOAD decomp ~0.5-1.0s -> +2s alarm (+~3s hardware wake floor -> ~5s wall). */
            int wait_sec = (g_susp_mode == 1) ? 4 : 2;
            sceRtcTickAddSeconds(&cur_tick, &cur_tick, wait_sec);
            g_last_alarm_ret = sceRtcSetAlarmTick(&cur_tick);
            if (g_susp_mode == 2) {
                ((volatile SsLoadTelemetry *)SS_LOAD_TEL_ADDR)->alarm_ret = (uint32_t)g_last_alarm_ret;
            }
            g_arm_alarm = 0;
        }
    } else if (ev_id == PSP_SYSEVENT_RESUME_COMPLETED) {
        if (g_susp_armed) {
            sceRtcGetCurrentTick(&cur_tick);
            g_rtc_resume = cur_tick;
            if (g_stage_buf != NULL && *(volatile u32 *)(g_stage_buf + 8U) == 0xFFFFFFFFU) {
                ((volatile SsLoadTelemetry *)SS_LOAD_TEL_ADDR)->rtc_resume = cur_tick;
            }
            g_t_resume_ms = psp_now_ms_u32();
            disarm_suspend_stub();
            sceRtcSetAlarmTick(NULL);

            /* On LOAD resume, re-bind existing in-RAM lflash/flashfat drivers (zero flash writes)
             * so stale pre-snapshot driver state cannot trigger XMB registry reset on exit. */
            if (g_stage_buf != NULL && *(volatile u32 *)(g_stage_buf + 8U) == 0xFFFFFFFFU) {
                PspIoDrv *lflash = sctrlHENFindDriver("lflash");
                PspIoDrv *flashfat = sctrlHENFindDriver("flashfat");
                if (lflash != NULL && flashfat != NULL) {
                    (void)sceIoUnassign("flash0:");
                    (void)sceIoUnassign("flash1:");
                    (void)sceIoDelDrv("lflash");
                    (void)sceIoDelDrv("flashfat");
                    (void)sceIoAddDrv(lflash);
                    (void)sceIoAddDrv(flashfat);
                    g_last_remount_f0 = sceIoAssign("flash0:", "lflash0:0,0", "flashfat0:", IOASSIGN_RDONLY, NULL, 0);
                    g_last_remount_f1 = sceIoAssign("flash1:", "lflash0:0,1", "flashfat1:", IOASSIGN_RDWR, NULL, 0);
                    g_did_remount = 1;
                }
            }
            g_resume_ready = 1;
        }
    }
    return 0;
}

static PspSysEventHandler g_sysevent_handler = {
    sizeof(PspSysEventHandler),
    "ShadowStatesEvents",
    0x00FFFF00,
    ss_sysevent_cb
};

static void persist_after_save_resume(void)
{
    char dir[48], tmp_path[140], bak_path[140], line[220];
    SsSnapshotHeader hdr;
    SsPublishOps pops;
    SsPublishStatus pst;
    u32 t_s0, t_s1, t_w0, t_w1;
    u32 wall_ms = 0;
    size_t payload_len, total_len;

    if (g_save_status != 1U) {
        osd_notify("ESTADO MUITO GRANDE", SS_OSD_TONE_ERR, g_active_slot, g_active_global, 0);
        snprintf(line, sizeof(line), "save=err reason=STATE_TOO_LARGE blob_st=%u comp_ms=%u\n",
                 (unsigned)g_save_status, (unsigned)g_t_comp_ms);
        ss_log_line(line);
        return;
    }

    if (ss_path_state_dir(g_root, dir, sizeof(dir)) != SS_PATH_OK || ensure_state_dir(dir) != 0) {
        osd_notify("SEM ARMAZENAMENTO", SS_OSD_TONE_ERR, g_active_slot, g_active_global, 0);
        ss_log_line("save=err reason=STORAGE_UNAVAILABLE\n");
        return;
    }

    payload_len = (size_t)g_save_seg0_comp + (size_t)g_save_seg1_comp;
    total_len = SS_ENV_HEADER_SIZE + payload_len;

    memset(&hdr, 0, sizeof(hdr));
    hdr.scope_global = g_active_global ? 1U : 0U;
    hdr.slot_char = (uint32_t)g_active_slot;
    hdr.persistent_gen = g_active_gen;
    {
        const char *cid = g_active_global ? "globalstate" : g_content_id;
        size_t clen = strlen(cid);
        if (clen >= sizeof(hdr.content_id)) clen = sizeof(hdr.content_id) - 1U;
        memcpy(hdr.content_id, cid, clen);
        hdr.content_id[clen] = '\0';
    }
    build_current_env(&hdr.env);
    hdr.seg0.comp_size = g_save_seg0_comp;
    hdr.seg0.raw_size = SS_SEG0_RAW_BYTES;
    hdr.seg1.comp_size = g_save_seg1_comp;
    hdr.seg1.raw_size = SS_HW_SEG1_RAW_BYTES;

    t_s0 = psp_now_ms_u32();
    if (ss_env_seal(&hdr, g_stage_buf + SS_ENV_HEADER_SIZE, payload_len, g_stage_buf) != SS_FMT_OK) {
        osd_notify("ERRO AO SALVAR", SS_OSD_TONE_ERR, g_active_slot, g_active_global, 0);
        ss_log_line("save=err reason=SEAL_FAILED\n");
        return;
    }
    t_s1 = psp_now_ms_u32();

    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", g_active_path);
    snprintf(bak_path, sizeof(bak_path), "%s.bak", g_active_path);

    memset(&pops, 0, sizeof(pops));
    pops.write.open_temp = psp_open_temp;
    pops.write.write_chunk = psp_write_chunk;
    pops.write.sync_file = psp_sync_file;
    pops.write.close_file = psp_close_file;
    pops.write.remove_file = psp_remove_file;
    pops.write.now_ms = psp_now_ms;
    pops.write.yield_cpu = psp_yield;
    pops.exists = psp_exists;
    pops.rename_file = psp_rename_file;
    pops.remove_file = psp_remove_file;
    pops.verify_file = psp_verify_envelope_file;

    t_w0 = psp_now_ms_u32();
    pst = ss_publish_slot(&pops, g_active_path, tmp_path, bak_path, g_stage_buf, total_len);
    t_w1 = psp_now_ms_u32();

    if (pst == SS_PUB_OK || pst == SS_PUB_ERR_CLEANUP_PENDING) {
        g_want_mask_refresh = 1;
        osd_notify("ESTADO SALVO", SS_OSD_TONE_OK, g_active_slot, g_active_global, 0);
    } else if (pst == SS_PUB_ERR_NO_SPACE) {
        osd_notify("ESPACO INSUFICIENTE", SS_OSD_TONE_ERR, g_active_slot, g_active_global, 0);
    } else {
        osd_notify("ERRO AO SALVAR", SS_OSD_TONE_ERR, g_active_slot, g_active_global, 0);
    }

    if (g_rtc_resume >= g_rtc_phase1 && g_rtc_phase1 != 0ULL) {
        /* sceRtc ticks are 1 MHz (1000 ticks/ms); use low 32-bit delta safely for <4294s. */
        wall_ms = (u32)(g_rtc_resume - g_rtc_phase1) / 1000U;
    }
    snprintf(line, sizeof(line),
             "s#%d ok p=%d t=%u c=%u wall=%u seal=%u w=%u pa=0x%X clk=%d/%d\n",
             g_save_seq, (int)pst,
             (unsigned)total_len,
             (unsigned)g_t_comp_ms,
             (unsigned)wall_ms,
             (unsigned)(t_s1 - t_s0),
             (unsigned)(t_w1 - t_w0),
             (unsigned)g_post_alarm_ret,
             scePowerGetCpuClockFrequency(),
             scePowerGetBusClockFrequency());
    ss_log_line(line);
}

static void refresh_slot_used_masks(void)
{
    static const char slots[9] = { 'u', 'd', 'l', 'r', 'q', 't', 'x', 'c', 's' };
    const char *origin = (g_root[0] == 'e') ? "ef0:/seplugins/pspstates.prx" : "ms0:/seplugins/pspstates.prx";
    char path[SS_MAX_PATH_LEN];
    uint16_t gm = 0, lm = 0;
    int i;

    for (i = 0; i < 9; i++) {
        if (ss_path_build_slot(origin, SS_CONTENT_GLOBAL, "globalstate", slots[i], path, sizeof(path)) == SS_PATH_OK &&
            psp_exists(NULL, path)) {
            gm |= (uint16_t)(1U << i);
        }
    }
    g_used_mask_global = gm;

    if (ensure_content_identity() == 0) {
        for (i = 0; i < 9; i++) {
            if (ss_path_build_slot(origin, g_content_kind, g_content_raw, slots[i], path, sizeof(path)) == SS_PATH_OK &&
                psp_exists(NULL, path)) {
                lm |= (uint16_t)(1U << i);
            }
        }
    }
    g_used_mask_local = lm;
    osd_sync_used_mask(g_last_global);
}

static void handle_pending_delete(void)
{
    const char *origin = (g_root[0] == 'e') ? "ef0:/seplugins/pspstates.prx" : "ms0:/seplugins/pspstates.prx";
    char path[SS_MAX_PATH_LEN];
    char aux[140];
    char line[160];
    int glb = g_pending_del_global;
    char slot = g_pending_del_slot;
    int removed_any = 0;
    int err = 0;

    g_pending_del = 0;
    g_last_slot = slot;
    g_last_global = glb;

    if (glb) {
        if (ss_path_build_slot(origin, SS_CONTENT_GLOBAL, "globalstate", slot, path, sizeof(path)) != SS_PATH_OK) {
            osd_notify("ERRO AO APAGAR", SS_OSD_TONE_ERR, slot, glb, 0);
            return;
        }
    } else {
        if (ensure_content_identity() != 0 ||
            ss_path_build_slot(origin, g_content_kind, g_content_raw, slot, path, sizeof(path)) != SS_PATH_OK) {
            osd_notify("ID JOGO INVALIDO", SS_OSD_TONE_ERR, slot, glb, 0);
            return;
        }
    }

    if (psp_exists(NULL, path)) {
        if (sceIoRemove(path) >= 0) removed_any = 1;
        else err = 1;
    }
    snprintf(aux, sizeof(aux), "%s.tmp", path);
    if (psp_exists(NULL, aux)) {
        if (sceIoRemove(aux) >= 0) removed_any = 1;
    }
    snprintf(aux, sizeof(aux), "%s.bak", path);
    if (psp_exists(NULL, aux)) {
        if (sceIoRemove(aux) >= 0) removed_any = 1;
    }

    refresh_slot_used_masks();
    if (err) {
        osd_notify("ERRO AO APAGAR", SS_OSD_TONE_ERR, slot, glb, 0);
        snprintf(line, sizeof(line), "del_err slot=%c glb=%d\n", slot, glb);
    } else if (removed_any) {
        osd_notify("SLOT APAGADO", SS_OSD_TONE_OK, slot, glb, 0);
        snprintf(line, sizeof(line), "del_ok slot=%c glb=%d\n", slot, glb);
    } else {
        osd_notify("SLOT VAZIO", SS_OSD_TONE_WARN, slot, glb, 0);
        snprintf(line, sizeof(line), "del_empty slot=%c glb=%d\n", slot, glb);
    }
    ss_log_line(line);
}

static int ss_worker_thread(SceSize args, void *argp)
{
    char line[192];
    (void)args;
    (void)argp;

    while (!g_stop_worker) {
        if (g_want_mask_refresh && !g_susp_armed) {
            g_want_mask_refresh = 0;
            refresh_slot_used_masks();
        }
        if (g_pending_del && !g_op.has_active && !g_susp_armed) {
            handle_pending_delete();
        }
        if (g_resume_ready) {
            u32 marker = (g_stage_buf != NULL) ? *(volatile u32 *)(g_stage_buf + 8U) : 0U;
            g_resume_ready = 0;

            if (marker == 0xFFFFFFFFU) {
                volatile SsLoadTelemetry *lt = (volatile SsLoadTelemetry *)SS_LOAD_TEL_ADDR;
                u32 wall_ms = 0;
                *(volatile u32 *)(g_stage_buf + 8U) = 0U;
                if (lt->rtc_resume >= lt->rtc_phase1 && lt->rtc_phase1 != 0ULL) {
                    wall_ms = (u32)(lt->rtc_resume - lt->rtc_phase1) / 1000U;
                }
                osd_notify("ESTADO CARREGADO", SS_OSD_TONE_OK, g_active_slot, g_active_global, 0);
                snprintf(line, sizeof(line),
                         "load_ok slot=%c pre=%u wall=%u alm=0x%X rm=%d f1=0x%X\n",
                         g_active_slot, (unsigned)lt->load_pre_ms,
                         (unsigned)wall_ms,
                         (unsigned)lt->alarm_ret, (int)g_did_remount,
                         (unsigned)g_last_remount_f1);
                g_did_remount = 0;
                ss_log_line(line);
            } else {
                persist_after_save_resume();
            }

            g_susp_mode = 0;
            g_sysevent_phase1_seen = 0;
            if (g_op.has_active) {
                (void)ss_op_finish(&g_op, g_op.active.generation, 0);
            }
        }

        /* Never leave suspend stub armed indefinitely if a game/HOME defers scePowerRequestSuspend(). */
        if (g_op.has_active &&
            (g_op.phase == SS_OP_CAPTURE || g_op.phase == SS_OP_RESTORE) &&
            !g_resume_ready && !g_sysevent_phase1_seen &&
            (u32)(psp_now_ms_u32() - g_t_req_ms) >= 3500U) {
            disarm_suspend_stub();
            g_arm_alarm = 0;
            g_susp_mode = 0;
            osd_notify("SUSPEND BLOQUEADO", SS_OSD_TONE_ERR, g_active_slot, g_active_global, 0);
            snprintf(line, sizeof(line), "susp_timeout phase=%d ev=0x%X\n",
                     (int)g_op.phase, (unsigned)g_last_sysevent_id);
            ss_log_line(line);
            (void)ss_op_finish(&g_op, g_op.active.generation, -5);
        }

        if (g_op.has_active && g_op.phase == SS_OP_PREFLIGHT) {
            SsOpRequest req = g_op.active;
            int id_ok = 1;
            g_active_global = req.is_global;
            g_active_slot = req.slot_char;
            g_active_gen = req.generation;

            if (req.is_global) {
                strcpy(g_active_path, req.path);
            } else {
                const char *origin = (g_root[0] == 'e') ? "ef0:/seplugins/pspstates.prx" : "ms0:/seplugins/pspstates.prx";
                if (ensure_content_identity() != 0 ||
                    ss_path_build_slot(origin, g_content_kind, g_content_raw, req.slot_char,
                                       g_active_path, sizeof(g_active_path)) != SS_PATH_OK) {
                    id_ok = 0;
                    osd_notify("ID JOGO INVALIDO", SS_OSD_TONE_ERR, req.slot_char, 0, 0);
                    ss_log_line("op=err reason=INVALID_CONTENT_ID\n");
                    (void)ss_op_finish(&g_op, req.generation, -4);
                }
            }

            if (!id_ok) {
                /* Already finished above. */
            } else if (req.kind == SS_OP_KIND_SAVE) {
                g_last_slot = req.slot_char;
                g_last_global = req.is_global;
                osd_notify("SALVANDO...", SS_OSD_TONE_WARN, req.slot_char, req.is_global, 1);
                if (ensure_stage_buffer() != 0) {
                    osd_notify("RAM INDISPONIVEL", SS_OSD_TONE_ERR, req.slot_char, req.is_global, 0);
                    ss_log_line("save=err reason=RAM_UNAVAILABLE\n");
                    (void)ss_op_finish(&g_op, req.generation, -1);
                } else {
                    unsigned int devbuf[5];
                    unsigned int *pdev = devbuf;
                    uint64_t free_b = 0, res_b = 0;
                    SsVolumeInfo vol;
                    int cap_ok = 0;
                    memset(devbuf, 0, sizeof(devbuf));
                    if (sceIoDevctl(g_root, 0x02425818, &pdev, sizeof(pdev), NULL, 0) == 0) {
                        vol.total_clusters = devbuf[0];
                        vol.free_clusters = devbuf[1];
                        vol.bytes_per_sector = devbuf[3];
                        vol.sectors_per_cluster = devbuf[4];
                        cap_ok = (ss_cap_check_space(&vol, SS_PART9_REQUIRED_BYTES, &free_b, &res_b) == SS_CAP_OK);
                    }
                    if (!cap_ok) {
                        osd_notify("ESPACO INSUFICIENTE", SS_OSD_TONE_ERR, req.slot_char, req.is_global, 0);
                        ss_log_line("save=err reason=NO_SPACE\n");
                        (void)ss_op_finish(&g_op, req.generation, -2);
                    } else if (arm_suspend_stub(1) != 0) {
                        osd_notify("ERRO DE HOOK", SS_OSD_TONE_ERR, req.slot_char, req.is_global, 0);
                        ss_log_line("save=err reason=HOOK_CONFLICT\n");
                        (void)ss_op_finish(&g_op, req.generation, -3);
                    } else {
                        g_save_seq++;
                        g_sysevent_phase1_seen = 0;
                        g_last_sysevent_id = 0;
                        g_arm_alarm = 1;
                        g_t_req_ms = psp_now_ms_u32();
                        (void)ss_op_advance(&g_op, req.generation, SS_OP_CAPTURE);
                        {
                            int req_ret = scePowerRequestSuspend();
                            snprintf(line, sizeof(line), "s#%d r=0x%X\n", g_save_seq, (unsigned)req_ret);
                            ss_log_line(line);
                            if (req_ret < 0) {
                                disarm_suspend_stub();
                                g_arm_alarm = 0;
                                g_susp_mode = 0;
                                osd_notify("SUSPEND RECUSADO", SS_OSD_TONE_ERR, req.slot_char, req.is_global, 0);
                                (void)ss_op_finish(&g_op, req.generation, req_ret);
                            }
                        }
                    }
                }
            } else {
                SsLoadPreflightOps lops;
                SsEnvIdentity env;
                SsLoadDescriptor desc;
                SsLoadPreflightStatus lst;
                u32 t0;

                g_last_slot = req.slot_char;
                g_last_global = req.is_global;
                osd_notify("CARREGANDO...", SS_OSD_TONE_INFO, req.slot_char, req.is_global, 1);
                if (ensure_stage_buffer() != 0) {
                    osd_notify("RAM INDISPONIVEL", SS_OSD_TONE_ERR, req.slot_char, req.is_global, 0);
                    ss_log_line("load=err reason=RAM_UNAVAILABLE\n");
                    (void)ss_op_finish(&g_op, req.generation, -1);
                } else {
                    build_current_env(&env);
                    memset(&lops, 0, sizeof(lops));
                    lops.exists = psp_exists;
                    lops.file_size = psp_file_size;
                    lops.read_all = psp_read_all;
                    lops.validate_stream = psp_validate_fastlz;

                    t0 = psp_now_ms_u32();
                    lst = ss_load_preflight(
                        &lops, g_active_path, g_stage_buf, SS_STAGE_DATA_CAP,
                        SS_SEG0_RAW_BYTES, SS_HW_SEG1_RAW_BYTES,
                        &env, req.is_global, req.slot_char,
                        req.is_global ? "globalstate" : g_content_id,
                        req.generation, &desc
                    );
                    if (lst != SS_LOAD_OK || !desc.ready_to_restore) {
                        if (lst == SS_LOAD_ERR_SLOT_NOT_FOUND) {
                            osd_notify("SLOT VAZIO", SS_OSD_TONE_WARN, req.slot_char, req.is_global, 0);
                        } else if (lst == SS_LOAD_ERR_STATE_INCOMPATIBLE) {
                            osd_notify("ESTADO INCOMPATIVEL", SS_OSD_TONE_ERR, req.slot_char, req.is_global, 0);
                        } else {
                            osd_notify("ESTADO INVALIDO", SS_OSD_TONE_ERR, req.slot_char, req.is_global, 0);
                        }
                        snprintf(line, sizeof(line), "load_refused slot=%c st=%d pre_ms=%u\n",
                                 req.slot_char, (int)lst, (unsigned)(psp_now_ms_u32() - t0));
                        ss_log_line(line);
                        (void)ss_op_finish(&g_op, req.generation, (int)lst);
                    } else if (arm_suspend_stub(2) != 0) {
                        osd_notify("ERRO DE HOOK", SS_OSD_TONE_ERR, req.slot_char, req.is_global, 0);
                        ss_log_line("load=err reason=HOOK_CONFLICT\n");
                        (void)ss_op_finish(&g_op, req.generation, -3);
                    } else {
                        g_load_pre_ms = psp_now_ms_u32() - t0;
                        ((volatile SsLoadTelemetry *)SS_LOAD_TEL_ADDR)->load_pre_ms = g_load_pre_ms;
                        ((volatile SsLoadTelemetry *)SS_LOAD_TEL_ADDR)->rtc_phase1 = 0ULL;
                        ((volatile SsLoadTelemetry *)SS_LOAD_TEL_ADDR)->rtc_resume = 0ULL;
                        ((volatile SsLoadTelemetry *)SS_LOAD_TEL_ADDR)->alarm_ret = 0U;
                        g_load_seg0_comp = desc.header.seg0.comp_size;
                        g_load_seg1_comp = desc.header.seg1.comp_size;
                        g_sysevent_phase1_seen = 0;
                        g_last_sysevent_id = 0;
                        g_arm_alarm = 1;
                        g_t_req_ms = psp_now_ms_u32();
                        (void)ss_op_advance(&g_op, req.generation, SS_OP_RESTORE);
                        ss_log_line("load_req\n");
                        {
                            int req_ret = scePowerRequestSuspend();
                            snprintf(line, sizeof(line), "load_req_ret=0x%X\n", (unsigned)req_ret);
                            ss_log_line(line);
                            if (req_ret < 0) {
                                disarm_suspend_stub();
                                g_arm_alarm = 0;
                                g_susp_mode = 0;
                                osd_notify("SUSPEND RECUSADO", SS_OSD_TONE_ERR, req.slot_char, req.is_global, 0);
                                (void)ss_op_finish(&g_op, req.generation, req_ret);
                            }
                        }
                    }
                }
            }
        }

        sceKernelDelayThread(50000);
    }
    return sceKernelExitDeleteThread(0);
}

static int ss_ctrl_peek_hook(SceCtrlData *pad_data, int count)
{
    int res = sceCtrlPeekBufferPositive(pad_data, count);
    if (res > 0 && pad_data != NULL) {
        u32 btns = pad_data->Buttons;
        SsCtrlEvent ev;

        /* Live slot/mode preview and deliberate L+R+slot deletion inside HOME. */
        {
            int hr = (btns & SS_BTN_RTRIGGER) != 0U;
            int hl = (btns & SS_BTN_LTRIGGER) != 0U;
            int single_trigger = (hr != hl);
            int both_triggers = (hr && hl);
            int glb = (btns & SS_BTN_SELECT) != 0U;
            int slot_matches = 0;
            char slot_char = 0;
            u32 slot_mask = 0;

            if (btns & SS_BTN_UP)       { slot_matches++; slot_char = 'u'; slot_mask = SS_BTN_UP; }
            if (btns & SS_BTN_DOWN)     { slot_matches++; slot_char = 'd'; slot_mask = SS_BTN_DOWN; }
            if (btns & SS_BTN_LEFT)     { slot_matches++; slot_char = 'l'; slot_mask = SS_BTN_LEFT; }
            if (btns & SS_BTN_RIGHT)    { slot_matches++; slot_char = 'r'; slot_mask = SS_BTN_RIGHT; }
            if (btns & SS_BTN_SQUARE)   { slot_matches++; slot_char = 'q'; slot_mask = SS_BTN_SQUARE; }
            if (btns & SS_BTN_TRIANGLE) { slot_matches++; slot_char = 't'; slot_mask = SS_BTN_TRIANGLE; }
            if (btns & SS_BTN_CROSS)    { slot_matches++; slot_char = 'x'; slot_mask = SS_BTN_CROSS; }
            if (btns & SS_BTN_CIRCLE)   { slot_matches++; slot_char = 'c'; slot_mask = SS_BTN_CIRCLE; }
            if (btns & SS_BTN_START)    { slot_matches++; slot_char = 's'; slot_mask = SS_BTN_START; }

            if (!hr && !hl) {
                g_preview_suppress = 0;
                g_preview_held_prev = 0;
                g_del_latched = 0;
            } else if (!g_preview_held_prev) {
                g_preview_held_prev = 1;
                g_want_mask_refresh = 1;
                if (single_trigger) g_want_fb_probe = 1;
            }

            if (!both_triggers || slot_matches == 0) {
                g_del_latched = 0;
            }

            if (both_triggers && !g_op.has_active && !g_susp_armed && !g_pending_del && !g_preview_suppress) {
                char preview_slot = (slot_matches == 1) ? slot_char : g_last_slot;
                g_last_slot = preview_slot;
                g_last_global = glb;
                osd_notify(
                    glb ? "DEL GLOBAL: SLOT" : "DEL: APERTE SLOT",
                    SS_OSD_TONE_ERR, preview_slot, glb, 0
                );
                if (slot_matches == 1 && !g_del_latched) {
                    g_del_latched = 1;
                    g_preview_suppress = 1;
                    g_pending_del_global = glb;
                    g_pending_del_slot = slot_char;
                    g_pending_del = 1;
                    pad_data->Buttons &= ~(SS_BTN_LTRIGGER | SS_BTN_RTRIGGER | slot_mask | (glb ? SS_BTN_SELECT : 0U));
                }
            } else if (single_trigger && !g_op.has_active && !g_susp_armed && !g_pending_del && !g_preview_suppress) {
                char preview_slot = (slot_matches == 1) ? slot_char : g_last_slot;
                g_last_slot = preview_slot;
                g_last_global = glb;
                osd_notify(
                    hr ? (glb ? "SAVE GLOBAL: SLOT" : "SAVE: ESCOLHA SLOT")
                       : (glb ? "LOAD GLOBAL: SLOT" : "LOAD: ESCOLHA SLOT"),
                    hr ? SS_OSD_TONE_WARN : SS_OSD_TONE_INFO,
                    preview_slot, glb, 0
                );
            }
        }

        if (ss_ctrl_poll(&g_ctrl, btns | SS_BTN_HOME, g_op.has_active, &ev)) {
            char slot_path[SS_MAX_PATH_LEN];
            int path_ok = 1;
            g_preview_suppress = 1; /* Keep result banner visible until triggers are released. */
            g_last_slot = ev.slot_char;
            g_last_global = ev.is_global;
            if (ev.is_global) {
                path_ok = (ss_path_build_slot(
                    (g_root[0] == 'e') ? "ef0:/seplugins/pspstates.prx" : "ms0:/seplugins/pspstates.prx",
                    SS_CONTENT_GLOBAL, "globalstate", ev.slot_char, slot_path, sizeof(slot_path)) == SS_PATH_OK);
            } else {
                /* Local canonical ID is resolved lazily on the worker thread (zero I/O in input hook). */
                strcpy(slot_path, "pending");
            }
            if (path_ok) {
                uint32_t gen = 0;
                SsOpKind okind = (ev.kind == SS_CTRL_SAVE) ? SS_OP_KIND_SAVE : SS_OP_KIND_LOAD;
                if (ss_op_submit(&g_op, okind, ev.is_global, ev.slot_char, slot_path, &gen) == SS_OP_ERR_BUSY) {
                    osd_notify("OPERACAO EM CURSO", SS_OSD_TONE_WARN, ev.slot_char, ev.is_global, 0);
                }
            }
            pad_data->Buttons &= ~ev.consume_mask;
        }
    }
    return res;
}

static int find_unique_impose_peek_stub(SceModule *imp, u32 *out_addr, u32 *out_w0, u32 *out_w1)
{
    u32 peek_addr, target_j, off, found_addr = 0;
    int matches = 0;
    if (imp == NULL || imp->text_addr == 0 || imp->text_size < 8U) return -1;
    peek_addr = sctrlHENFindFunction("sceController_Service", "sceCtrl_driver", SS_CTRL_DRIVER_PEEK_NID);
    if (peek_addr == 0) return -2;
    target_j = 0x08000000U | ((peek_addr & 0x0FFFFFFCU) >> 2);
    for (off = 0; off + 8U <= imp->text_size; off += 4U) {
        if (_lw(imp->text_addr + off) == target_j && _lw(imp->text_addr + off + 4U) == 0x00000000U) {
            found_addr = imp->text_addr + off;
            matches++;
            if (matches > 1) return -3;
        }
    }
    if (matches != 1) return -4;
    *out_addr = found_addr;
    *out_w0 = target_j;
    *out_w1 = 0x00000000U;
    return 0;
}

static void inspect_and_hook_impose_display(SceModule *imp)
{
    u32 stub, end;
    int matches = 0;
    u32 found_addr = 0, found_w0 = 0, found_w1 = 0;
    char line[192];

    if (imp == NULL || g_impose_disp_hooked) return;
    stub = (u32)imp->stub_top;
    end = stub + imp->stub_size;
    while (stub + sizeof(SceLibraryStubTable) <= end) {
        SceLibraryStubTable *tbl = (SceLibraryStubTable *)stub;
        if (tbl->libname &&
            (strcmp(tbl->libname, "sceDisplay_driver") == 0 ||
             strcmp(tbl->libname, "sceDisplay") == 0)) {
            int k;
            for (k = 0; k < tbl->stubcount; k++) {
                u32 nid = tbl->nidtable[k];
                u32 saddr = ((u32)tbl->stubtable) + ((u32)k * 8U);
                if (nid == SS_DISPLAY_SET_FB_INT_NID) {
                    u32 w0 = _lw(saddr);
                    u32 w1 = _lw(saddr + 4U);
                    if ((w0 & 0xFC000000U) == 0x08000000U && w1 == 0x00000000U) {
                        found_addr = saddr;
                        found_w0 = w0;
                        found_w1 = w1;
                        matches++;
                    }
                }
            }
        }
        if (tbl->len == 0) break;
        stub += (u32)tbl->len * 4U;
    }

    if (matches == 1) {
        g_impose_disp_stub_addr = found_addr;
        g_impose_disp_orig_w0 = found_w0;
        g_impose_disp_orig_w1 = found_w1;
        g_impose_disp_orig_fn = (int (*)(int, void *, int, int, int))(
            0x80000000U | ((found_w0 & 0x03FFFFFFU) << 2));
        MAKE_STUB(found_addr, ss_impose_set_fb_hook);
        ClearCaches();
        g_impose_disp_hooked = 1;
        snprintf(line, sizeof(line), "hook.imp_disp=ok addr=0x%08X\n", (unsigned)found_addr);
        ss_log_line(line);
    } else {
        snprintf(line, sizeof(line), "hook.imp_disp=none matches=%d\n", matches);
        ss_log_line(line);
    }
}

static void uninstall_display_hooks_safe(void)
{
    if (g_impose_disp_hooked && g_impose_disp_stub_addr != 0) {
        u32 expected_j = 0x08000000U | (((u32)ss_impose_set_fb_hook & 0x0FFFFFFCU) >> 2);
        if (_lw(g_impose_disp_stub_addr) == expected_j &&
            _lw(g_impose_disp_stub_addr + 4U) == 0x00000000U) {
            _sw(g_impose_disp_orig_w0, g_impose_disp_stub_addr);
            _sw(g_impose_disp_orig_w1, g_impose_disp_stub_addr + 4U);
            ClearCaches();
        }
        g_impose_disp_hooked = 0;
    }
    if (g_game_disp_hooked && g_orig_set_fb != NULL) {
        sctrlHENPatchSyscall((void *)ss_display_set_fb_hook, (void *)g_orig_set_fb);
        ClearCaches();
        g_game_disp_hooked = 0;
    }
}

static int install_impose_hook_once(SceModule *imp)
{
    u32 stub_addr = 0, w0 = 0, w1 = 0;
    int rc;
    char line[96];
    if (g_impose_hooked) return 0;
    rc = find_unique_impose_peek_stub(imp, &stub_addr, &w0, &w1);
    if (rc != 0) {
        snprintf(line, sizeof(line), "hook.impose=refused rc=%d\n", rc);
        ss_log_line(line);
        return rc;
    }
    g_impose_stub_addr = stub_addr;
    g_impose_orig_w0 = w0;
    g_impose_orig_w1 = w1;
    MAKE_STUB(stub_addr, ss_ctrl_peek_hook);
    ClearCaches();
    g_impose_hooked = 1;
    snprintf(line, sizeof(line), "hook.impose=ok addr=0x%08X\n", (unsigned)stub_addr);
    ss_log_line(line);
    inspect_and_hook_impose_display(imp);
    return 0;
}

static void uninstall_impose_hook_safe(void)
{
    u32 expected_j;
    if (!g_impose_hooked || g_impose_stub_addr == 0) return;
    expected_j = 0x08000000U | (((u32)ss_ctrl_peek_hook & 0x0FFFFFFCU) >> 2);
    if (_lw(g_impose_stub_addr) == expected_j && _lw(g_impose_stub_addr + 4U) == 0x00000000U) {
        _sw(g_impose_orig_w0, g_impose_stub_addr);
        _sw(g_impose_orig_w1, g_impose_stub_addr + 4U);
        ClearCaches();
    }
    g_impose_hooked = 0;
}

int ss_hw_on_module_start(SceModule *module)
{
    if (module != NULL && strcmp(module->modname, "sceImpose_Driver") == 0) {
        (void)install_impose_hook_once(module);
    }
    return g_prev_stmod ? g_prev_stmod(module) : 0;
}

int ss_hw_gate_start(SceSize args, void *argp)
{
    const char *origin = (const char *)argp;
    int model, devkit;
    SceModule *imp, *pwr;
    SceUID wth;
    char line[160];

    (void)args;
    ss_diag_init(&g_diag, 1);
    ss_ctrl_init(&g_ctrl);
    ss_op_init(&g_op);
    ss_osd_init(&g_osd);
    memset(g_root, 0, sizeof(g_root));
    memset(g_log_path, 0, sizeof(g_log_path));

    if (sceKernelInitKeyConfig() != PSP_INIT_KEYCONFIG_GAME) return 1;
    if (ss_path_resolve_root(origin, g_root, sizeof(g_root)) != SS_PATH_OK) return 1;
    if (size_ss_save_blob > SS_VRAM_BLOB_MAX_BYTES || size_ss_load_blob > SS_VRAM_BLOB_MAX_BYTES) return 1;

    snprintf(g_log_path, sizeof(g_log_path), "%sseplugins/shadowstates.log", g_root);
    {
        SceUID fd = sceIoOpen(g_log_path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
        if (fd >= 0) sceIoClose(fd);
    }

    model = sceKernelGetModel();
    devkit = sceKernelDevkitVersion();
    snprintf(line, sizeof(line), "start root=%s devkit=0x%08X model=%d se_ver=0x%08X blobs=%u/%u\n",
             g_root, (unsigned)devkit, model, (unsigned)sctrlSEGetVersion(),
             (unsigned)size_ss_save_blob, (unsigned)size_ss_load_blob);
    ss_log_line(line);

    if (!ss_mem_model_is_candidate(model)) return 1;

    pwr = sceKernelFindModuleByName("scePower_Service");
    if (resolve_syscon_suspend_stub(pwr) != 0) {
        ss_log_line("hook.syscon_susp=refused\n");
        return 1;
    }

    g_get_fb_internal = (int (*)(int, void **, int *, int *, int *))sctrlHENFindFunction(
        "sceDisplay_Service", "sceDisplay_driver", SS_DISPLAY_GET_FB_INT_NID);
    g_orig_set_fb = (int (*)(void *, int, int, int))sctrlHENFindFunction(
        "sceDisplay_Service", "sceDisplay", SS_DISPLAY_SET_FB_NID);
    if (g_orig_set_fb != NULL) {
        sctrlHENPatchSyscall((void *)g_orig_set_fb, (void *)ss_display_set_fb_hook);
        ClearCaches();
        g_game_disp_hooked = 1;
    }
    snprintf(line, sizeof(line), "hook.game_disp=%d setfb=%p getint=%p\n",
             g_game_disp_hooked, (void *)g_orig_set_fb, (void *)g_get_fb_internal);
    ss_log_line(line);

    if (sceKernelRegisterSysEventHandler(&g_sysevent_handler) >= 0) {
        g_sysevent_registered = 1;
    }
    ss_op_enable(&g_op);
    g_stop_worker = 0;
    wth = sceKernelCreateThread("ss_worker_th", ss_worker_thread, 0x20, 0x4000, 0, NULL);
    if (wth >= 0) sceKernelStartThread(wth, 0, NULL);
    {
        SceUID oth = sceKernelCreateThread("ss_osd_th", ss_osd_thread, 0x28, 0x2000, 0, NULL);
        if (oth >= 0) sceKernelStartThread(oth, 0, NULL);
    }

    g_prev_stmod = sctrlHENSetStartModuleHandler(ss_hw_on_module_start);
    imp = sceKernelFindModuleByName("sceImpose_Driver");
    if (imp != NULL) (void)install_impose_hook_once(imp);

    ss_log_line("gate=ready mode=T18_STAGE2B_REAL_RAM_SHSTV1\n");
    return 0;
}

int ss_hw_gate_stop(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    g_stop_worker = 1;
    ss_op_disable(&g_op);
    sceKernelDelayThread(150000);
    disarm_suspend_stub();
    uninstall_display_hooks_safe();
    uninstall_impose_hook_safe();
    if (g_sysevent_registered) {
        sceKernelUnregisterSysEventHandler(&g_sysevent_handler);
        g_sysevent_registered = 0;
    }
    if (g_stage_memid >= 0) {
        int k1 = pspSdkSetK1(0);
        (void)sceKernelFreePartitionMemory(g_stage_memid);
        pspSdkSetK1(k1);
        g_stage_memid = -1;
        g_stage_buf = NULL;
        g_stage_size = 0;
    }
    ss_log_line("stop=ok\n");
    return 0;
}
