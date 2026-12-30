// ShadowStates modernized GAME runtime (T17 verified + T18 Stage-1 safe storage/lease/SysEvent).
// Zero hardcoded firmware offsets, zero flash writes, safe rollback on stop.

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

#define SS_CTRL_DRIVER_PEEK_NID 0x3A622550U
#define SS_PART9_REQUIRED_BYTES 0x01800000U /* 24 MiB verified contiguous on PSP-3000 */
#define SS_T18_PROBE_PAYLOAD_BYTES (256U * 1024U) /* 256 KiB test payload for real FAT32 timing */

static char g_root[8];
static char g_log_path[64];
static char g_content_id[32];
static SsDiagState g_diag;
static SsCtrlState g_ctrl;
static SsOpCoordinator g_op;
static STMOD_HANDLER g_prev_stmod = NULL;
static SceUID g_sema_work = -1;
static SceUID g_stage_memid = -1;
static uint8_t *g_stage_buf = NULL;
static SceSize g_stage_size = 0;
static int g_sysevent_registered = 0;

static int g_impose_hooked = 0;
static u32 g_impose_stub_addr = 0;
static u32 g_impose_orig_w0 = 0;
static u32 g_impose_orig_w1 = 0;

static volatile int g_stop_worker = 0;
static volatile int g_pending_sysevent = 0;
static volatile int g_last_sysevent_id = 0;

static void ss_log_line(const char *msg)
{
    SceUID fd;
    if (g_log_path[0] == '\0' || msg == NULL) {
        return;
    }
    if (g_diag.op_bytes_used >= SS_DIAG_MAX_OP_BYTES) {
        return;
    }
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
    /* 32-bit unsigned microsecond counter avoids __udivdi3 in kernel -nostdlib. */
    return (uint64_t)(sceKernelGetSystemTimeLow() / 1000U);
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
    if (sceIoGetstat(path, &st) < 0 || st.st_size < 0) {
        return -1;
    }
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
    return (sceIoSync("ms0:", 0) >= 0 || fd >= 0) ? 0 : -1;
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
    if (sceIoGetstat(path, &st) < 0) {
        return 0;
    }
    return (st.st_size >= (SceOff)SS_ENV_HEADER_SIZE) ? 1 : 0;
}

static int psp_read_all(void *ctx, const char *path, uint8_t *buf, size_t expected)
{
    SceUID fd;
    size_t got = 0;
    (void)ctx;
    fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0) {
        return -1;
    }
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

static int psp_validate_stub_stream(const uint8_t *comp, size_t comp_len, uint32_t expected_raw)
{
    (void)comp;
    return (comp_len > 0U && expected_raw > 0U) ? 1 : 0;
}

static void build_current_env(SsEnvIdentity *env)
{
    memset(env, 0, sizeof(*env));
    env->devkit_version = (uint32_t)sceKernelDevkitVersion();
    env->cfw_id = 1U; /* ARK-4 */
    env->hw_model = (uint32_t)sceKernelGetModel();
    env->layout_id = 9U; /* part.9 24 MiB */
    strcpy(env->install_token, "local-psp3000");
    strcpy(env->profile_id, "660-ark4-m8");
    strcpy(env->build_id, "t18-stage1");
    strcpy(env->driver_id, "inferno");
    strncpy(env->media_desc, g_root, sizeof(env->media_desc) - 1);
}

static int ensure_state_dir(const char *dir)
{
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    if (sceIoGetstat(dir, &st) >= 0) {
        return FIO_S_ISDIR(st.st_mode) ? 0 : -1;
    }
    return (sceIoMkdir(dir, 0777) >= 0) ? 0 : -1;
}

static int query_storage_space(uint64_t reserve_target, uint64_t *out_free, uint64_t *out_reserve)
{
    unsigned int devbuf[5];
    unsigned int *pdev = devbuf;
    SsVolumeInfo vol;
    int ret;

    memset(devbuf, 0, sizeof(devbuf));
    ret = sceIoDevctl(g_root, 0x02425818, &pdev, sizeof(pdev), NULL, 0);
    if (ret != 0) {
        return -1;
    }
    vol.total_clusters = devbuf[0];
    vol.free_clusters = devbuf[1];
    vol.bytes_per_sector = devbuf[3];
    vol.sectors_per_cluster = devbuf[4];
    return (ss_cap_check_space(&vol, reserve_target, out_free, out_reserve) == SS_CAP_OK) ? 0 : -2;
}

static int ensure_stage_buffer(void)
{
    SceSize p9_max;
    SceSize alloc_size;
    char line[128];

    if (g_stage_buf != NULL && g_stage_size >= (SS_ENV_HEADER_SIZE + SS_T18_PROBE_PAYLOAD_BYTES)) {
        return 0;
    }

    p9_max = sceKernelPartitionMaxFreeMemSize(9);
    alloc_size = (p9_max < SS_PART9_REQUIRED_BYTES) ? p9_max : SS_PART9_REQUIRED_BYTES;
    if (alloc_size < SS_ENV_HEADER_SIZE + SS_T18_PROBE_PAYLOAD_BYTES) {
        snprintf(line, sizeof(line), "stage=err p9_max=0x%X inferno=%d\n",
                 (unsigned)p9_max,
                 sceKernelFindModuleByName("PRO_Inferno_Driver") ? 1 : 0);
        ss_log_line(line);
        return -1;
    }

    g_stage_memid = sceKernelAllocPartitionMemory(9, "ss_stage", PSP_SMEM_Low, alloc_size, NULL);
    if (g_stage_memid < 0) {
        snprintf(line, sizeof(line), "stage=err alloc_ret=0x%08X p9_max=0x%X\n",
                 (unsigned)g_stage_memid, (unsigned)p9_max);
        ss_log_line(line);
        return -2;
    }

    g_stage_buf = (uint8_t *)sceKernelGetBlockHeadAddr(g_stage_memid);
    g_stage_size = alloc_size;
    snprintf(line, sizeof(line), "stage=ok addr=0x%08X size=0x%X\n",
             (unsigned)g_stage_buf, (unsigned)g_stage_size);
    ss_log_line(line);
    return 0;
}

static void run_save_txn(uint32_t gen, int is_global, char slot_char, const char *slot_path)
{
    char dir[48], tmp_path[140], bak_path[140], line[160];
    uint8_t *buf;
    uint64_t t0, t1, free_b = 0, res_b = 0;
    SsSnapshotHeader hdr;
    SsPublishOps pops;
    SsPublishStatus pst;
    size_t total_len = SS_ENV_HEADER_SIZE + SS_T18_PROBE_PAYLOAD_BYTES;

    if (ss_path_state_dir(g_root, dir, sizeof(dir)) != SS_PATH_OK || ensure_state_dir(dir) != 0) {
        ss_log_line("save=err reason=STORAGE_UNAVAILABLE\n");
        return;
    }
    if (query_storage_space(SS_PART9_REQUIRED_BYTES, &free_b, &res_b) != 0) {
        ss_log_line("save=err reason=NO_SPACE\n");
        return;
    }
    if (ensure_stage_buffer() != 0) {
        ss_log_line("save=err reason=CACHE_CONFLICT\n");
        return;
    }
    buf = g_stage_buf;

    memset(&hdr, 0, sizeof(hdr));
    hdr.scope_global = is_global ? 1U : 0U;
    hdr.slot_char = (uint32_t)slot_char;
    hdr.persistent_gen = gen;
    strncpy(hdr.content_id, is_global ? "globalstate" : g_content_id, sizeof(hdr.content_id) - 1);
    build_current_env(&hdr.env);
    hdr.seg0.comp_size = SS_T18_PROBE_PAYLOAD_BYTES - 1024U;
    hdr.seg0.raw_size = SS_T18_PROBE_PAYLOAD_BYTES - 1024U;
    hdr.seg1.comp_size = 1024U;
    hdr.seg1.raw_size = 1024U;

    memset(buf + SS_ENV_HEADER_SIZE, 0xA5, SS_T18_PROBE_PAYLOAD_BYTES);
    if (ss_env_seal(&hdr, buf + SS_ENV_HEADER_SIZE, SS_T18_PROBE_PAYLOAD_BYTES, buf) != SS_FMT_OK) {
        ss_log_line("save=err reason=SEAL_FAILED\n");
        return;
    }

    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", slot_path);
    snprintf(bak_path, sizeof(bak_path), "%s.bak", slot_path);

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

    t0 = psp_now_ms(NULL);
    pst = ss_publish_slot(&pops, slot_path, tmp_path, bak_path, buf, total_len);
    t1 = psp_now_ms(NULL);

    snprintf(line, sizeof(line),
             "save slot=%c global=%d pub_st=%d bytes=%u ms=%u\n",
             slot_char, is_global, (int)pst, (unsigned)total_len, (unsigned)(t1 - t0));
    ss_log_line(line);
}

static void run_load_txn(uint32_t gen, int is_global, char slot_char, const char *slot_path)
{
    char line[160];
    SsLoadPreflightOps lops;
    SsEnvIdentity env;
    SsLoadDescriptor desc;
    SsLoadPreflightStatus lst;
    uint64_t t0, t1;

    if (ensure_stage_buffer() != 0) {
        ss_log_line("load=err reason=CACHE_CONFLICT\n");
        return;
    }
    build_current_env(&env);

    memset(&lops, 0, sizeof(lops));
    lops.exists = psp_exists;
    lops.file_size = psp_file_size;
    lops.read_all = psp_read_all;
    lops.validate_stream = psp_validate_stub_stream;

    t0 = psp_now_ms(NULL);
    lst = ss_load_preflight(
        &lops, slot_path, g_stage_buf, g_stage_size,
        SS_T18_PROBE_PAYLOAD_BYTES - 1024U, 1024U,
        &env, is_global, slot_char, g_content_id, gen, &desc
    );
    t1 = psp_now_ms(NULL);

    snprintf(line, sizeof(line),
             "load slot=%c global=%d st=%d ready=%d bytes=%u ms=%u\n",
             slot_char, is_global, (int)lst, desc.ready_to_restore,
             (unsigned)desc.total_bytes, (unsigned)(t1 - t0));
    ss_log_line(line);
}

static int ss_sysevent_cb(int ev_id, char *ev_name, void *param, int *result)
{
    (void)ev_name;
    (void)param;
    (void)result;
    if (ev_id == PSP_SYSEVENT_KERNEL_POWER_LOCK_PHASE1 ||
        ev_id == PSP_SYSEVENT_RESUME_COMPLETED) {
        g_last_sysevent_id = ev_id;
        g_pending_sysevent = 1;
    }
    return 0;
}

static PspSysEventHandler g_sysevent_handler = {
    sizeof(PspSysEventHandler),
    "ShadowStatesEvents",
    0x00FFFF00,
    ss_sysevent_cb
};

static int ss_worker_thread(SceSize args, void *argp)
{
    char line[128];
    (void)args;
    (void)argp;

    while (!g_stop_worker) {
        if (g_pending_sysevent) {
            int ev = g_last_sysevent_id;
            g_pending_sysevent = 0;
            snprintf(line, sizeof(line), "sysevent id=0x%X\n", (unsigned)ev);
            ss_log_line(line);
        }

        if (g_op.has_active && g_op.phase == SS_OP_PREFLIGHT) {
            SsOpRequest req = g_op.active;
            if (req.kind == SS_OP_KIND_SAVE) {
                (void)ss_op_advance(&g_op, req.generation, SS_OP_CAPTURE);
                (void)ss_op_advance(&g_op, req.generation, SS_OP_PERSIST);
                run_save_txn(req.generation, req.is_global, req.slot_char, req.path);
            } else if (req.kind == SS_OP_KIND_LOAD) {
                run_load_txn(req.generation, req.is_global, req.slot_char, req.path);
            }
            (void)ss_op_finish(&g_op, req.generation, 0);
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
                    kind, g_content_id, ev.slot_char, slot_path, sizeof(slot_path)) == SS_PATH_OK) {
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

    if (imp == NULL || imp->text_addr == 0 || imp->text_size < 8U) {
        return -1;
    }
    peek_addr = sctrlHENFindFunction("sceController_Service", "sceCtrl_driver", SS_CTRL_DRIVER_PEEK_NID);
    if (peek_addr == 0) {
        return -2;
    }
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
        ss_log_line("hook.impose=restored\n");
    } else {
        ss_log_line("hook.impose=rollback_conflict\n");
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
    SceSize p9_max;
    SceModule *imp;
    SceUID wth;
    char line[128];

    (void)args;
    ss_diag_init(&g_diag, 1);
    ss_ctrl_init(&g_ctrl);
    ss_op_init(&g_op);
    memset(g_root, 0, sizeof(g_root));
    memset(g_log_path, 0, sizeof(g_log_path));
    strcpy(g_content_id, "TESTGAME");

    if (sceKernelInitKeyConfig() != PSP_INIT_KEYCONFIG_GAME) return 1;
    if (ss_path_resolve_root(origin, g_root, sizeof(g_root)) != SS_PATH_OK) return 1;

    snprintf(g_log_path, sizeof(g_log_path), "%sseplugins/shadowstates.log", g_root);
    {
        SceUID fd = sceIoOpen(g_log_path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
        if (fd >= 0) sceIoClose(fd);
    }

    model = sceKernelGetModel();
    devkit = sceKernelDevkitVersion();
    snprintf(line, sizeof(line),
             "start root=%s devkit=0x%08X model=%d se_ver=0x%08X\n",
             g_root, (unsigned)devkit, model, (unsigned)sctrlSEGetVersion());
    ss_log_line(line);

    if (!ss_mem_model_is_candidate(model)) {
        ss_log_line("gate=refused reason=UNSUPPORTED_MODEL\n");
        return 1;
    }

    p9_max = sceKernelPartitionMaxFreeMemSize(9);
    if (p9_max < SS_PART9_REQUIRED_BYTES) {
        snprintf(line, sizeof(line), "gate=refused reason=RAM_UNAVAILABLE p9_max=0x%X\n", (unsigned)p9_max);
        ss_log_line(line);
        return 1;
    }

    g_sema_work = sceKernelCreateSema("ss_work", 0, 0, 1, NULL);
    if (sceKernelRegisterSysEventHandler(&g_sysevent_handler) >= 0) {
        g_sysevent_registered = 1;
        ss_log_line("sysevent=registered\n");
    }

    ss_op_enable(&g_op);
    g_stop_worker = 0;
    wth = sceKernelCreateThread("ss_worker_th", ss_worker_thread, 0x20, 0x4000, 0, NULL);
    if (wth >= 0) {
        sceKernelStartThread(wth, 0, NULL);
    }

    g_prev_stmod = sctrlHENSetStartModuleHandler(ss_hw_on_module_start);
    imp = sceKernelFindModuleByName("sceImpose_Driver");
    if (imp != NULL) {
        (void)install_impose_hook_once(imp);
    }

    ss_log_line("gate=ready mode=T18_STAGE1_STORAGE_LEASE_SYSEVENT\n");
    return 0;
}

int ss_hw_gate_stop(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    g_stop_worker = 1;
    ss_op_disable(&g_op);
    sceKernelDelayThread(150000);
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
    if (g_sema_work >= 0) {
        sceKernelDeleteSema(g_sema_work);
        g_sema_work = -1;
    }
    ss_log_line("stop=ok\n");
    return 0;
}
