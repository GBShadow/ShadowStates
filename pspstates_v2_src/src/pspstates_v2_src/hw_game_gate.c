// ShadowStates modernized GAME runtime gate (T17).
// Zero hardcoded firmware offsets, zero flash writes, safe rollback on stop.

#include "pspstates.h"
#include "runtime_memory.h"
#include "state_path.h"
#include "state_capacity.h"
#include "controls_home.h"
#include "state_diagnostics.h"

#define SS_CTRL_DRIVER_PEEK_NID 0x3A622550U
#define SS_PART9_REQUIRED_BYTES 0x01800000U /* 24 MiB verified contiguous on PSP-3000 */

static SceUID g_log_fd = -1;
static char g_root[8];
static char g_log_path[64];
static SsDiagState g_diag;
static SsCtrlState g_ctrl;
static STMOD_HANDLER g_prev_stmod = NULL;

static int g_impose_hooked = 0;
static u32 g_impose_stub_addr = 0;
static u32 g_impose_orig_w0 = 0;
static u32 g_impose_orig_w1 = 0;

static volatile u32 g_hook_calls = 0;
static volatile u32 g_last_buttons = 0;
static volatile int g_pending_edge = 0;
static volatile int g_edge_kind = 0;
static volatile int g_edge_global = 0;
static volatile char g_edge_slot = 0;
static volatile int g_stop_log_thread = 0;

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
    (void)g_log_fd;
}

/* Flush hook diagnostics safely outside sceImpose_Driver's input call. */
static int ss_log_thread(SceSize args, void *argp)
{
    u32 last_reported_calls = 0;
    char line[128];
    (void)args;
    (void)argp;

    while (!g_stop_log_thread) {
        if (g_pending_edge) {
            int k = g_edge_kind;
            int g = g_edge_global;
            char s = g_edge_slot;
            g_pending_edge = 0;
            snprintf(line, sizeof(line),
                     "home_edge kind=%d global=%d slot=%c calls=%u\n",
                     k, g, s, (unsigned)g_hook_calls);
            ss_log_line(line);
        } else if (g_hook_calls != last_reported_calls && g_hook_calls <= 5U) {
            last_reported_calls = g_hook_calls;
            snprintf(line, sizeof(line),
                     "hook_alive calls=%u last_btns=0x%08X\n",
                     (unsigned)g_hook_calls, (unsigned)g_last_buttons);
            ss_log_line(line);
        }
        sceKernelDelayThread(100000);
    }
    return sceKernelExitDeleteThread(0);
}

static int ss_ctrl_peek_hook(SceCtrlData *pad_data, int count)
{
    int res = sceCtrlPeekBufferPositive(pad_data, count);
    g_hook_calls++;
    if (res > 0 && pad_data != NULL) {
        SsCtrlEvent ev;
        /* Inside sceImpose_Driver, HOME is already open; PSP_CTRL_HOME is not held. */
        u32 btns = pad_data->Buttons;
        g_last_buttons = btns;
        if (ss_ctrl_poll(&g_ctrl, btns | SS_BTN_HOME, 0, &ev)) {
            g_edge_kind = (int)ev.kind;
            g_edge_global = ev.is_global;
            g_edge_slot = ev.slot_char;
            g_pending_edge = 1;
            pad_data->Buttons &= ~ev.consume_mask;
        }
    }
    return res;
}

/* Locate unique `j sceCtrlPeekBufferPositive; nop` stub inside sceImpose_Driver.
 * Returns 0 on exact unique match, negative on missing/ambiguous/out-of-range. */
static int find_unique_impose_peek_stub(SceModule *imp, u32 *out_addr, u32 *out_w0, u32 *out_w1)
{
    u32 peek_addr;
    u32 target_j;
    u32 off;
    u32 found_addr = 0;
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
        u32 w0 = _lw(imp->text_addr + off);
        u32 w1 = _lw(imp->text_addr + off + 4U);
        if (w0 == target_j && w1 == 0x00000000U) {
            found_addr = imp->text_addr + off;
            matches++;
            if (matches > 1) {
                return -3; /* ambiguous target: refuse */
            }
        }
    }

    if (matches != 1) {
        return -4;
    }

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

    if (g_impose_hooked) {
        return 0;
    }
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
    u32 cur0, cur1;
    u32 expected_j;

    if (!g_impose_hooked || g_impose_stub_addr == 0) {
        return;
    }
    expected_j = 0x08000000U | (((u32)ss_ctrl_peek_hook & 0x0FFFFFFCU) >> 2);
    cur0 = _lw(g_impose_stub_addr);
    cur1 = _lw(g_impose_stub_addr + 4U);

    /* Restore only if we still own the stub (never overwrite foreign patch). */
    if (cur0 == expected_j && cur1 == 0x00000000U) {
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
    if (module != NULL) {
        if (strcmp(module->modname, "sceImpose_Driver") == 0) {
            (void)install_impose_hook_once(module);
        }
    }
    return g_prev_stmod ? g_prev_stmod(module) : 0;
}

int ss_hw_gate_start(SceSize args, void *argp)
{
    const char *origin = (const char *)argp;
    int model;
    int devkit;
    SceSize p9_max;
    SceModule *imp;
    unsigned int devbuf[5];
    unsigned int *pdev = devbuf;
    int dev_ret;
    SsVolumeInfo vol;
    uint64_t free_bytes = 0, reserve_bytes = 0;
    char line[128];

    (void)args;
    ss_diag_init(&g_diag, 1);
    ss_ctrl_init(&g_ctrl);
    memset(g_root, 0, sizeof(g_root));
    memset(g_log_path, 0, sizeof(g_log_path));

    if (sceKernelInitKeyConfig() != PSP_INIT_KEYCONFIG_GAME) {
        return 1;
    }

    if (ss_path_resolve_root(origin, g_root, sizeof(g_root)) != SS_PATH_OK) {
        return 1;
    }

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

    /* Check storage capacity via verified devctl contract (devbuf[3]=bps, devbuf[4]=spc). */
    memset(devbuf, 0, sizeof(devbuf));
    dev_ret = sceIoDevctl(g_root, 0x02425818, &pdev, sizeof(pdev), NULL, 0);
    if (dev_ret == 0) {
        vol.total_clusters = devbuf[0];
        vol.free_clusters = devbuf[1];
        vol.bytes_per_sector = devbuf[3];
        vol.sectors_per_cluster = devbuf[4];
        if (ss_cap_check_space(&vol, SS_PART9_REQUIRED_BYTES, &free_bytes, &reserve_bytes) == SS_CAP_OK) {
            snprintf(line, sizeof(line), "storage=ok free_mb=%u reserve_mb=%u\n",
                     (unsigned)(free_bytes / (1024U * 1024U)),
                     (unsigned)(reserve_bytes / (1024U * 1024U)));
        } else {
            snprintf(line, sizeof(line), "storage=no_space free_mb=%u reserve_mb=%u\n",
                     (unsigned)(free_bytes / (1024U * 1024U)),
                     (unsigned)(reserve_bytes / (1024U * 1024U)));
        }
        ss_log_line(line);
    } else {
        snprintf(line, sizeof(line), "storage=unknown ret=0x%08X\n", (unsigned)dev_ret);
        ss_log_line(line);
    }

    /* Chain start-module handler and also handle sceImpose_Driver if already loaded. */
    g_prev_stmod = sctrlHENSetStartModuleHandler(ss_hw_on_module_start);
    imp = sceKernelFindModuleByName("sceImpose_Driver");
    if (imp != NULL) {
        (void)install_impose_hook_once(imp);
    }

    /* Start async log flusher so input hook performs zero I/O. */
    g_stop_log_thread = 0;
    {
        SceUID lth = sceKernelCreateThread("ss_log_th", ss_log_thread, 0x20, 0x2000, 0, NULL);
        if (lth >= 0) {
            sceKernelStartThread(lth, 0, NULL);
        }
    }

    ss_log_line("gate=ready mode=T17_SAFE_NO_SUSPEND\n");
    return 0;
}

int ss_hw_gate_stop(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    g_stop_log_thread = 1;
    sceKernelDelayThread(150000);
    uninstall_impose_hook_safe();
    ss_log_line("stop=ok\n");
    return 0;
}
