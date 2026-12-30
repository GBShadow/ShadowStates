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

#define SS_CTRL_DRIVER_PEEK_NID     0x3A622550U
#define SS_SYSCON_POWER_SUSPEND_NID 0x17E7753DU
#define SS_PART9_REQUIRED_BYTES     0x01800000U /* 24 MiB contiguous in part.9 */
#define SS_STAGE_DATA_CAP           0x017C0000U /* 23.75 MiB staging; top 256 KiB reserved for blob/stack/mailbox */
#define SS_VRAM_MAILBOX_ADDR        0x8B7DFF00U
#define SS_VRAM_BLOB_ADDR           0x8B7E0000U
#define SS_VRAM_BLOB_MAX_BYTES      0x0001F000U
#define SS_RAM_SEG0_ADDR            0x88000000U
#define SS_RAM_SEG1_ADDR            0x8BC00000U

/* Generated directly from ss_blobs/ by bin2c (fixes DEB-TEC-001). */
#include "ss_save_blob.c"
#include "ss_load_blob.c"

/* Count-only FastLZ stream validator from load_processing_data_src/fastlz_decompress.c. */
extern int fastlz_validate(const void *input, int length, int maxout);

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
static SsDiagState g_diag;
static SsCtrlState g_ctrl;
static SsOpCoordinator g_op;
static STMOD_HANDLER g_prev_stmod = NULL;
static SceUID g_stage_memid = -1;
static uint8_t *g_stage_buf = NULL;
static SceSize g_stage_size = 0;
static int g_sysevent_registered = 0;

static int g_impose_hooked = 0;
static u32 g_impose_stub_addr = 0;
static u32 g_impose_orig_w0 = 0;
static u32 g_impose_orig_w1 = 0;

static u32 g_susp_stub_addr = 0;
static u32 g_susp_orig_w0 = 0;
static u32 g_susp_orig_w1 = 0;
static int (*g_susp_orig_fn)(u32 a0, u32 a1) = NULL;

static volatile int g_susp_armed = 0;
static volatile int g_susp_mode = 0; /* 0=none, 1=save, 2=load */
static volatile int g_arm_alarm = 0;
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
static volatile int g_last_remount_f0 = 0;
static volatile int g_last_remount_f1 = 0;
static volatile int g_did_remount = 0;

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

static u32 psp_now_ms_u32(void)
{
    return sceKernelGetSystemTimeLow() / 1000U;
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

static void build_current_env(SsEnvIdentity *env)
{
    memset(env, 0, sizeof(*env));
    env->devkit_version = (uint32_t)sceKernelDevkitVersion();
    env->cfw_id = 1U;
    env->hw_model = (uint32_t)sceKernelGetModel();
    env->layout_id = 9U;
    strcpy(env->install_token, "local-psp3000");
    strcpy(env->profile_id, "660-ark4-m8");
    strcpy(env->build_id, "t18-stage2b");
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
        mb->seg1_len = SS_SEG1_RAW_BYTES;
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
        mb->saved_a0 = g_save_a0;
        mb->saved_a1 = g_save_a1;
        mb->saved_ra = g_save_ra;
        mb->resume_marker = 0U;
        mb->seg0_dst = SS_RAM_SEG0_ADDR;
        mb->seg0_raw = SS_SEG0_RAW_BYTES;
        mb->seg1_dst = SS_RAM_SEG1_ADDR;
        mb->seg1_raw = SS_SEG1_RAW_BYTES;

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

    if (ev_id == PSP_SYSEVENT_KERNEL_POWER_LOCK_PHASE1) {
        if (g_arm_alarm) {
            /* Give enough margin for compression (~3s) or decompression (~1s) before wakeup edge. */
            int wait_sec = (g_susp_mode == 1) ? 5 : 4;
            sceRtcGetCurrentTick(&cur_tick);
            sceRtcTickAddSeconds(&cur_tick, &cur_tick, wait_sec);
            g_last_alarm_ret = sceRtcSetAlarmTick(&cur_tick);
            g_arm_alarm = 0;
        }
    } else if (ev_id == PSP_SYSEVENT_RESUME_COMPLETED) {
        if (g_susp_armed) {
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
    u32 t_w0, t_w1;
    size_t payload_len, total_len;

    if (g_save_status != 1U) {
        snprintf(line, sizeof(line), "save=err reason=STATE_TOO_LARGE blob_st=%u comp_ms=%u\n",
                 (unsigned)g_save_status, (unsigned)g_t_comp_ms);
        ss_log_line(line);
        return;
    }

    if (ss_path_state_dir(g_root, dir, sizeof(dir)) != SS_PATH_OK || ensure_state_dir(dir) != 0) {
        ss_log_line("save=err reason=STORAGE_UNAVAILABLE\n");
        return;
    }

    payload_len = (size_t)g_save_seg0_comp + (size_t)g_save_seg1_comp;
    total_len = SS_ENV_HEADER_SIZE + payload_len;

    memset(&hdr, 0, sizeof(hdr));
    hdr.scope_global = g_active_global ? 1U : 0U;
    hdr.slot_char = (uint32_t)g_active_slot;
    hdr.persistent_gen = g_active_gen;
    strncpy(hdr.content_id, g_active_global ? "globalstate" : "TESTGAME", sizeof(hdr.content_id) - 1);
    build_current_env(&hdr.env);
    hdr.seg0.comp_size = g_save_seg0_comp;
    hdr.seg0.raw_size = SS_SEG0_RAW_BYTES;
    hdr.seg1.comp_size = g_save_seg1_comp;
    hdr.seg1.raw_size = SS_SEG1_RAW_BYTES;

    if (ss_env_seal(&hdr, g_stage_buf + SS_ENV_HEADER_SIZE, payload_len, g_stage_buf) != SS_FMT_OK) {
        ss_log_line("save=err reason=SEAL_FAILED\n");
        return;
    }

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

    snprintf(line, sizeof(line),
             "save_ok slot=%c pub=%d seg0=%u seg1=%u total=%u comp_ms=%u sleep_ms=%u write_ms=%u\n",
             g_active_slot, (int)pst,
             (unsigned)g_save_seg0_comp, (unsigned)g_save_seg1_comp,
             (unsigned)total_len,
             (unsigned)g_t_comp_ms,
             (unsigned)(g_t_resume_ms - g_t_req_ms),
             (unsigned)(t_w1 - t_w0));
    ss_log_line(line);
}

static int ss_worker_thread(SceSize args, void *argp)
{
    char line[192];
    (void)args;
    (void)argp;

    while (!g_stop_worker) {
        if (g_resume_ready) {
            u32 marker = (g_stage_buf != NULL) ? *(volatile u32 *)(g_stage_buf + 8U) : 0U;
            g_resume_ready = 0;

            if (marker == 0xFFFFFFFFU) {
                *(volatile u32 *)(g_stage_buf + 8U) = 0U;
                snprintf(line, sizeof(line),
                         "load_ok slot=%c resume_ms=%u alarm=0x%X remount=%d f0=0x%X f1=0x%X\n",
                         g_active_slot, (unsigned)(g_t_resume_ms - g_t_req_ms),
                         (unsigned)g_last_alarm_ret, (int)g_did_remount,
                         (unsigned)g_last_remount_f0, (unsigned)g_last_remount_f1);
                g_did_remount = 0;
                ss_log_line(line);
            } else {
                persist_after_save_resume();
            }

            g_susp_mode = 0;
            if (g_op.has_active) {
                (void)ss_op_finish(&g_op, g_op.active.generation, 0);
            }
        }

        if (g_op.has_active && g_op.phase == SS_OP_PREFLIGHT) {
            SsOpRequest req = g_op.active;
            strcpy(g_active_path, req.path);
            g_active_global = req.is_global;
            g_active_slot = req.slot_char;
            g_active_gen = req.generation;

            if (req.kind == SS_OP_KIND_SAVE) {
                if (ensure_stage_buffer() != 0) {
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
                        ss_log_line("save=err reason=NO_SPACE\n");
                        (void)ss_op_finish(&g_op, req.generation, -2);
                    } else if (arm_suspend_stub(1) != 0) {
                        ss_log_line("save=err reason=HOOK_CONFLICT\n");
                        (void)ss_op_finish(&g_op, req.generation, -3);
                    } else {
                        volatile SsSaveMailbox *mb = (volatile SsSaveMailbox *)SS_VRAM_MAILBOX_ADDR;
                        void (*entry)(void) = (void (*)(void))SS_VRAM_BLOB_ADDR;
                        ss_log_line("save_pre_selftest\n");
                        memset(g_stage_buf, 0, 8192);
                        mb->out_buf = (u32)(g_stage_buf + SS_ENV_HEADER_SIZE);
                        mb->out_cap = 4096U;
                        mb->seg0_src = (u32)g_stage_buf;
                        mb->seg0_len = 2048U;
                        mb->seg1_src = (u32)(g_stage_buf + 2048U);
                        mb->seg1_len = 1024U;
                        memcpy((void *)SS_VRAM_BLOB_ADDR, ss_save_blob, size_ss_save_blob);
                        ss_log_line("selftest_copied\n");
                        ClearCaches();
                        ss_log_line("selftest_exec\n");
                        entry();
                        ClearCaches();
                        snprintf(line, sizeof(line), "save_selftest st=%u c0=%u c1=%u\n",
                                 (unsigned)mb->status, (unsigned)mb->seg0_comp, (unsigned)mb->seg1_comp);
                        ss_log_line(line);

                        g_arm_alarm = 1;
                        g_t_req_ms = psp_now_ms_u32();
                        (void)ss_op_advance(&g_op, req.generation, SS_OP_CAPTURE);
                        ss_log_line("save_req\n");
                        scePowerRequestSuspend();
                    }
                }
            } else {
                SsLoadPreflightOps lops;
                SsEnvIdentity env;
                SsLoadDescriptor desc;
                SsLoadPreflightStatus lst;
                u32 t0;

                if (ensure_stage_buffer() != 0) {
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
                        &lops, req.path, g_stage_buf, SS_STAGE_DATA_CAP,
                        SS_SEG0_RAW_BYTES, SS_SEG1_RAW_BYTES,
                        &env, req.is_global, req.slot_char, "TESTGAME", req.generation, &desc
                    );
                    if (lst != SS_LOAD_OK || !desc.ready_to_restore) {
                        snprintf(line, sizeof(line), "load_refused slot=%c st=%d pre_ms=%u\n",
                                 req.slot_char, (int)lst, (unsigned)(psp_now_ms_u32() - t0));
                        ss_log_line(line);
                        (void)ss_op_finish(&g_op, req.generation, (int)lst);
                    } else if (arm_suspend_stub(2) != 0) {
                        ss_log_line("load=err reason=HOOK_CONFLICT\n");
                        (void)ss_op_finish(&g_op, req.generation, -3);
                    } else {
                        g_load_seg0_comp = desc.header.seg0.comp_size;
                        g_load_seg1_comp = desc.header.seg1.comp_size;
                        g_arm_alarm = 1;
                        g_t_req_ms = psp_now_ms_u32();
                        (void)ss_op_advance(&g_op, req.generation, SS_OP_RESTORE);
                        ss_log_line("load_req\n");
                        scePowerRequestSuspend();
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
        SsCtrlEvent ev;
        if (ss_ctrl_poll(&g_ctrl, pad_data->Buttons | SS_BTN_HOME, g_op.has_active, &ev)) {
            char slot_path[SS_MAX_PATH_LEN];
            SsContentKind kind = ev.is_global ? SS_CONTENT_GLOBAL : SS_CONTENT_UMD_DISC;
            if (ss_path_build_slot(
                    (g_root[0] == 'e') ? "ef0:/seplugins/pspstates.prx" : "ms0:/seplugins/pspstates.prx",
                    kind, "TESTGAME", ev.slot_char, slot_path, sizeof(slot_path)) == SS_PATH_OK) {
                uint32_t gen = 0;
                SsOpKind okind = (ev.kind == SS_CTRL_SAVE) ? SS_OP_KIND_SAVE : SS_OP_KIND_LOAD;
                (void)ss_op_submit(&g_op, okind, ev.is_global, ev.slot_char, slot_path, &gen);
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

    if (sceKernelRegisterSysEventHandler(&g_sysevent_handler) >= 0) {
        g_sysevent_registered = 1;
    }
    ss_op_enable(&g_op);
    g_stop_worker = 0;
    wth = sceKernelCreateThread("ss_worker_th", ss_worker_thread, 0x20, 0x4000, 0, NULL);
    if (wth >= 0) sceKernelStartThread(wth, 0, NULL);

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
